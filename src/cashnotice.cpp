// The game's own "you received money" notice: the sound, the +$ flash and the instant counter update.
//
// The game finishes every wallet change with RVA 00B7C840(record). With a positive pocket-cash change it posts a cash
// event (type, bank change, cash change, id, flag, mask) that the HUD and the sound system act on; with a positive
// bank change it also runs the "received" notice. The record's [+0x28] is an object that only exists while the game
// handles a real change, so this module hooks the function once (a normal inline detour, no debug registers), keeps that
// object pointer from the first real pickup, and replays the same call with a record of its own after Kerosene's Add.
//
// Record layout (read off the game's code, RVA B7C840 / B7CCA0): +0x00 u32 source tag (0 = ask the object), +0x08 i64
// bank change, +0x10 i64, +0x18 i64 cash change, +0x20 u8, +0x28 object*, +0x30/+0x34 u32 list capacity/count, +0x38 list*.
// Off by default; every call into the game is under SEH.
#include "kerosene.h"
#include <windows.h>
#include <cstdint>
#include <cstring>

namespace cashnotice {
bool g_enabled = false;

namespace {
constexpr uint64_t kCommitRva = 0x00B7C840;
constexpr size_t kStolen = 13;  // push r14/rsi/rdi/rbp/rbx, sub rsp,30h, mov rsi,rcx: no relative operands
const uint8_t kProlog[kStolen] = {0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x89, 0xCE};

typedef void(__fastcall* CommitFn)(void* record);
uint8_t* g_target = nullptr;
CommitFn g_orig = nullptr;     // trampoline
uint8_t* g_tramp = nullptr;
bool g_installed = false;
volatile uint64_t g_obj = 0;   // the object from the last real change
volatile uint64_t g_vt = 0;
volatile uint32_t g_seen = 0;

void __fastcall detour(void* record) {
    __try {
        const uint64_t obj = *reinterpret_cast<const uint64_t*>(reinterpret_cast<uint8_t*>(record) + 0x28);
        if (obj && *reinterpret_cast<const uint64_t*>(obj)) {
            g_obj = obj;
            g_vt = *reinterpret_cast<const uint64_t*>(obj);
            g_seen = g_seen + 1;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    g_orig(record);
}

bool install() {
    if (g_installed) return true;
    const uint64_t base = reinterpret_cast<uint64_t>(getGameBase());
    if (!base) return false;
    g_target = reinterpret_cast<uint8_t*>(base + kCommitRva);
    __try {
        if (memcmp(g_target, kProlog, kStolen) != 0) {
            util::log("cash notice: the game's code at RVA %08llX isn't the expected one, hook not installed", (unsigned long long)kCommitRva);
            return false;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    g_tramp = static_cast<uint8_t*>(VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!g_tramp) return false;
    memcpy(g_tramp, kProlog, kStolen);
    uint8_t* p = g_tramp + kStolen;
    p[0] = 0xFF; p[1] = 0x25; *reinterpret_cast<uint32_t*>(p + 2) = 0;                     // jmp [rip+0]
    *reinterpret_cast<uint64_t*>(p + 6) = reinterpret_cast<uint64_t>(g_target + kStolen);
    g_orig = reinterpret_cast<CommitFn>(g_tramp);

    uint8_t patch[kStolen];
    memset(patch, 0x90, sizeof patch);
    patch[0] = 0x48; patch[1] = 0xB8; *reinterpret_cast<uint64_t*>(patch + 2) = reinterpret_cast<uint64_t>(&detour);  // mov rax, detour
    patch[10] = 0xFF; patch[11] = 0xE0;                                                                          // jmp rax
    DWORD old = 0;
    if (!VirtualProtect(g_target, kStolen, PAGE_EXECUTE_READWRITE, &old)) return false;
    memcpy(g_target, patch, kStolen);
    FlushInstructionCache(GetCurrentProcess(), g_target, kStolen);
    VirtualProtect(g_target, kStolen, old, &old);
    g_installed = true;
    util::log("cash notice: hook installed at game+%llX", (unsigned long long)kCommitRva);
    return true;
}

void uninstall() {
    if (!g_installed) return;
    DWORD old = 0;
    if (VirtualProtect(g_target, kStolen, PAGE_EXECUTE_READWRITE, &old)) {
        memcpy(g_target, kProlog, kStolen);
        FlushInstructionCache(GetCurrentProcess(), g_target, kStolen);
        VirtualProtect(g_target, kStolen, old, &old);
    }
    g_installed = false;  // the trampoline stays allocated: a game thread may still be inside it
    util::log("cash notice: hook removed");
}
}  // namespace

void set(bool on) {
    g_enabled = on;
    if (on) {
        if (!install()) { g_enabled = false; util::notify("Cash notice hook could not be installed (see the log)"); }
    } else {
        uninstall();
    }
}

bool armed() { return g_installed && g_obj && g_seen; }
bool installed() { return g_installed; }

// Replays the game's own end-of-change call for a gain. bank / cash are the positive changes.
bool post(int64_t bank, int64_t cash) {
    if (!g_installed || !g_obj || (bank <= 0 && cash <= 0)) return false;
    __try {
        // the object must still be the same kind of thing we saw
        if (*reinterpret_cast<const uint64_t*>(g_obj) != g_vt) { g_obj = 0; return false; }
        alignas(16) uint8_t rec[0x40];
        memset(rec, 0, sizeof rec);
        *reinterpret_cast<int64_t*>(rec + 0x08) = bank > 0 ? bank : 0;
        *reinterpret_cast<int64_t*>(rec + 0x18) = bank > 0 ? 0 : cash;
        *reinterpret_cast<uint64_t*>(rec + 0x28) = g_obj;
        g_orig(rec);  // the original function, so our own detour doesn't see it
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        util::log("cash notice: the game's call faulted, notice off");
        g_obj = 0;
        return false;
    }
}
}  // namespace cashnotice
