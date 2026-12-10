// Diagnostic: logs every money transaction the game commits (who started it, its class and its parameters), to learn
// how a removal is built. Only the game's side is read: the transaction object handed to the game's own wallet
// commit (RVA 00B7C840, build 1.0.2.1). Off by default; switched on from Player > Cash & Bank.
//
// The hook is a plain inline detour (13 stolen bytes, no relative operands), read-only apart from that patch.
#include "kerosene.h"
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace moneytrace {
bool g_enabled = false;

namespace {
constexpr uint64_t kCommitRva = 0x00B7C840;
constexpr uint64_t kImageSize = 0x0B06D000ull;
constexpr size_t kStolen = 13;
const uint8_t kProlog[kStolen] = {0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x89, 0xCE};

struct Hook {
    uint64_t rva;
    uint8_t prolog[13];  // 13 stolen bytes, no relative operands
    void* detour;
    uint8_t* target;
    uint8_t* tramp;
    bool on;
};
typedef void(__fastcall* CommitFn)(void* record);
typedef uint8_t(__fastcall* SubmitFn)(void* manager, void* transaction);
CommitFn g_orig = nullptr;
SubmitFn g_origSubmit = nullptr;
bool g_installed = false;
volatile long g_count = 0, g_submits = 0;

bool readable(const void* p, size_t n) {
    MEMORY_BASIC_INFORMATION mi = {};
    if (!p || !VirtualQuery(p, &mi, sizeof mi) || mi.State != MEM_COMMIT || (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS))) return false;
    return reinterpret_cast<uint64_t>(p) + n <= reinterpret_cast<uint64_t>(mi.BaseAddress) + mi.RegionSize;
}

// "game+RVA", or the module's file name for code outside the game (no offsets: only which module it was)
void where(uint64_t base, uint64_t f, char* out, size_t n) {
    if (f >= base && f < base + kImageSize) { snprintf(out, n, "%llX", (unsigned long long)(f - base)); return; }
    HMODULE m = nullptr;
    char path[MAX_PATH] = "?";
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCSTR>(f), &m) && m)
        GetModuleFileNameA(m, path, sizeof path);
    const char* name = strrchr(path, '\\');
    snprintf(out, n, "[%s]", name ? name + 1 : path);
}

void dumpObject(long id, uint64_t obj, uint64_t base);
void dump(const uint8_t* rec) {
    const long id = InterlockedIncrement(&g_count);
    if (id > 200) return;
    const uint64_t base = reinterpret_cast<uint64_t>(getGameBase());
    const int64_t d8 = *reinterpret_cast<const int64_t*>(rec + 8), d10 = *reinterpret_cast<const int64_t*>(rec + 0x10),
                  d18 = *reinterpret_cast<const int64_t*>(rec + 0x18);
    util::log("money trace #%ld: change +8 %lld, +0x10 %lld, +0x18 %lld, tag %08X", id, (long long)d8, (long long)d10, (long long)d18,
              *reinterpret_cast<const uint32_t*>(rec));

    void* frames[28] = {};
    const USHORT n = RtlCaptureStackBackTrace(2, 28, frames, nullptr);
    char line[900]; int len = 0;
    for (USHORT i = 0; i < n && len < 840; i++) {
        char w[80];
        where(base, reinterpret_cast<uint64_t>(frames[i]), w, sizeof w);
        len += snprintf(line + len, sizeof line - len, " %s", w);
    }
    util::log("money trace #%ld: called from:%s", id, line);

    dumpObject(id, *reinterpret_cast<const uint64_t*>(rec + 0x28), base);
}

void dumpObject(long id, uint64_t obj, uint64_t base) {
    if (!obj || !readable(reinterpret_cast<void*>(obj), 0x1C0)) { util::log("money trace #%ld: no object", id); return; }
    const uint64_t vt = *reinterpret_cast<const uint64_t*>(obj);
    char hx[900]; int hl = 0;
    for (int k = 0x150; k < 0x1C0; k += 4) hl += snprintf(hx + hl, sizeof hx - hl, " %08X", *reinterpret_cast<const uint32_t*>(obj + k));
    util::log("money trace #%ld: object class game+%llX, +0x150..:%s", id, (unsigned long long)(vt - base), hx);
    const uint64_t pvt = *reinterpret_cast<const uint64_t*>(obj + 0x150);
    if (pvt >= base && pvt < base + kImageSize) util::log("money trace #%ld: params class game+%llX", id, (unsigned long long)(pvt - base));
    // lists as the payment classes keep them: +0x174/+0x178 (12-byte entries), +0x184/+0x188 (u32)
    const uint32_t n1 = *reinterpret_cast<const uint32_t*>(obj + 0x174), n2 = *reinterpret_cast<const uint32_t*>(obj + 0x184);
    const uint8_t* l1 = *reinterpret_cast<uint8_t* const*>(obj + 0x178);
    const uint8_t* l2 = *reinterpret_cast<uint8_t* const*>(obj + 0x188);
    if (n1 && n1 <= 8 && readable(l1, n1 * 12)) {
        hl = 0;
        for (uint32_t i = 0; i < n1; i++)
            for (int k = 0; k < 12; k += 4) hl += snprintf(hx + hl, sizeof hx - hl, " %08X", *reinterpret_cast<const uint32_t*>(l1 + i * 12 + k));
        util::log("money trace #%ld: list1 (%u):%s", id, n1, hx);
    }
    if (n2 && n2 <= 8 && readable(l2, n2 * 4)) {
        hl = 0;
        for (uint32_t i = 0; i < n2; i++) hl += snprintf(hx + hl, sizeof hx - hl, " %08X", *reinterpret_cast<const uint32_t*>(l2 + i * 4));
        util::log("money trace #%ld: list2 (%u):%s", id, n2, hx);
    }
}

void logCallers(const char* what, long id) {
    const uint64_t base = reinterpret_cast<uint64_t>(getGameBase());
    void* frames[28] = {};
    const USHORT n = RtlCaptureStackBackTrace(2, 28, frames, nullptr);
    char line[900]; int len = 0;
    for (USHORT i = 0; i < n && len < 840; i++) {
        char w[80];
        where(base, reinterpret_cast<uint64_t>(frames[i]), w, sizeof w);
        len += snprintf(line + len, sizeof line - len, " %s", w);
    }
    util::log("money trace %s%ld: called from:%s", what, id, line);
}

// Every transaction the game submits (pickups, payments, purchases, rewards, removals) passes through 00DAAC10.
uint8_t __fastcall submitDetour(void* manager, void* tx) {
    __try {
        const long id = InterlockedIncrement(&g_submits);
        if (id <= 200) {
            const uint64_t base = reinterpret_cast<uint64_t>(getGameBase());
            util::log("money trace S%ld: transaction submitted", id);
            logCallers("S", id);
            dumpObject(1000 + id, reinterpret_cast<uint64_t>(tx), base);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        util::log("money trace: reading a submitted transaction faulted (skipped)");
    }
    return g_origSubmit(manager, tx);
}

void __fastcall detour(void* record) {
    __try {
        dump(static_cast<const uint8_t*>(record));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        util::log("money trace: reading a change faulted (skipped)");
    }
    g_orig(record);
}

Hook g_hooks[2] = {
    {0x00B7C840, {0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x89, 0xCE}, reinterpret_cast<void*>(&detour), nullptr, nullptr, false},
    {0x00DAAC10, {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B, 0x01, 0x48, 0x89, 0xD7}, reinterpret_cast<void*>(&submitDetour), nullptr, nullptr, false},
};

bool prepare(Hook& h, uint64_t base) {
    h.target = reinterpret_cast<uint8_t*>(base + h.rva);
    __try {
        if (memcmp(h.target, h.prolog, kStolen) != 0) {
            util::log("money trace: the game's code at %08llX isn't the expected one (another mod may patch it), skipped", (unsigned long long)h.rva);
            return false;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    if (!h.tramp) {  // kept for the session: a game thread may still be inside it after removal
        h.tramp = static_cast<uint8_t*>(VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
        if (!h.tramp) return false;
        memcpy(h.tramp, h.prolog, kStolen);
        uint8_t* p = h.tramp + kStolen;
        p[0] = 0xFF; p[1] = 0x25; *reinterpret_cast<uint32_t*>(p + 2) = 0;  // jmp [rip+0]
        *reinterpret_cast<uint64_t*>(p + 6) = reinterpret_cast<uint64_t>(h.target + kStolen);
    }
    return true;
}

bool patch(Hook& h) {
    uint8_t code[kStolen];
    memset(code, 0x90, sizeof code);
    code[0] = 0x48; code[1] = 0xB8; *reinterpret_cast<uint64_t*>(code + 2) = reinterpret_cast<uint64_t>(h.detour);  // mov rax, detour
    code[10] = 0xFF; code[11] = 0xE0;                                                                         // jmp rax
    DWORD old = 0;
    if (!VirtualProtect(h.target, kStolen, PAGE_EXECUTE_READWRITE, &old)) return false;
    memcpy(h.target, code, kStolen);
    FlushInstructionCache(GetCurrentProcess(), h.target, kStolen);
    VirtualProtect(h.target, kStolen, old, &old);
    h.on = true;
    return true;
}

void unpatch(Hook& h) {
    if (!h.on) return;
    DWORD old = 0;
    if (VirtualProtect(h.target, kStolen, PAGE_EXECUTE_READWRITE, &old)) {
        memcpy(h.target, h.prolog, kStolen);
        FlushInstructionCache(GetCurrentProcess(), h.target, kStolen);
        VirtualProtect(h.target, kStolen, old, &old);
    }
    h.on = false;
}

bool install() {
    if (g_installed) return true;
    const uint64_t base = reinterpret_cast<uint64_t>(getGameBase());
    if (!base) return false;
    // trampolines are set before the jump goes in, so the detours always have an original to call
    bool ready[2] = {prepare(g_hooks[0], base), prepare(g_hooks[1], base)};
    g_orig = reinterpret_cast<CommitFn>(g_hooks[0].tramp);
    g_origSubmit = reinterpret_cast<SubmitFn>(g_hooks[1].tramp);
    for (int i = 0; i < 2; i++)
        if (ready[i]) patch(g_hooks[i]);
    if (!g_hooks[0].on && !g_hooks[1].on) return false;
    g_installed = true;
    g_count = 0;
    g_submits = 0;
    util::log("money trace: on (commit %d, submit %d)", g_hooks[0].on ? 1 : 0, g_hooks[1].on ? 1 : 0);
    return true;
}

void uninstall() {
    if (!g_installed) return;
    for (Hook& h : g_hooks) unpatch(h);
    g_installed = false;
    util::log("money trace: off (%ld changes, %ld transactions seen)", (long)g_count, (long)g_submits);
}
}  // namespace

void set(bool on) {
    g_enabled = on;
    if (on) {
        if (!install()) { g_enabled = false; util::notify("Money trace could not be switched on (see the log)"); }
    } else {
        uninstall();
    }
}
}  // namespace moneytrace
