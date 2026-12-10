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
#include <cstdio>

namespace cashnotice {
bool g_enabled = false;
int g_variant = 1;  // 0: values learned from the last real change, 1: no source (flag 0, mask 1FFFF), 2: no source and id 0

namespace {
constexpr uint64_t kCommitRva = 0x00B7C840;
constexpr size_t kStolen = 13;  // push r14/rsi/rdi/rbp/rbx, sub rsp,30h, mov rsi,rcx: no relative operands
const uint8_t kProlog[kStolen] = {0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x89, 0xCE};

typedef void(__fastcall* CommitFn)(void* record);
uint8_t* g_target = nullptr;
CommitFn g_orig = nullptr;     // trampoline
uint8_t* g_tramp = nullptr;
bool g_installed = false;
// What the game's cash notice call needs, copied from the object while a real change is being handled.
volatile bool g_have = false;
volatile uint32_t g_type = 0, g_id = 0, g_mask = 0x1FFFF, g_seen = 0;
volatile uint8_t g_flag = 0;
typedef void(__fastcall* PostFn)(uint32_t type, int64_t bank, int64_t cash, uint32_t id, uint8_t flag, uint32_t mask);

// A real BuckMe payment's parameters (the transaction object keeps a copy at +0x150: +0x158..+0x16F = params +8..+0x1F,
// +0x170/+0x174/+0x178 = list of 12-byte entries, +0x180/+0x184/+0x188 = list of u32).
struct PayTemplate {
    uint8_t head[0x18];      // params +8 .. +0x1F
    uint32_t n1, n2;
    uint8_t e1[4][12];
    uint32_t e2[4];
};
PayTemplate g_tpl;
volatile bool g_haveTpl = false;

void capturePayment(uint64_t obj) {
    PayTemplate t = {};
    memcpy(t.head, reinterpret_cast<const void*>(obj + 0x158), sizeof t.head);
    t.n1 = *reinterpret_cast<const uint32_t*>(obj + 0x174);
    t.n2 = *reinterpret_cast<const uint32_t*>(obj + 0x184);
    if (t.n1 > 4 || t.n2 > 4) { util::log("cash pay: real payment has %u/%u entries, not kept", t.n1, t.n2); return; }
    if (t.n1) memcpy(t.e1, *reinterpret_cast<void* const*>(obj + 0x178), t.n1 * 12);
    if (t.n2) memcpy(t.e2, *reinterpret_cast<void* const*>(obj + 0x188), t.n2 * 4);
    g_tpl = t;
    g_haveTpl = true;
    char hx[400]; int hl = 0;
    for (int k = 0; k < 0x18; k += 4) hl += snprintf(hx + hl, sizeof hx - hl, " %08X", *reinterpret_cast<const uint32_t*>(t.head + k));
    hl += snprintf(hx + hl, sizeof hx - hl, " | list1:");
    for (uint32_t i = 0; i < t.n1; i++)
        for (int k = 0; k < 12; k += 4) hl += snprintf(hx + hl, sizeof hx - hl, " %08X", *reinterpret_cast<const uint32_t*>(t.e1[i] + k));
    hl += snprintf(hx + hl, sizeof hx - hl, " | list2:");
    for (uint32_t i = 0; i < t.n2; i++) hl += snprintf(hx + hl, sizeof hx - hl, " %08X", t.e2[i]);
    util::log("cash pay: kept a real payment:%s", hx);
}

void __fastcall detour(void* record) {
    __try {
        const uint64_t obj = *reinterpret_cast<const uint64_t*>(reinterpret_cast<uint8_t*>(record) + 0x28);
        if (obj) {
            const uint64_t vt = *reinterpret_cast<const uint64_t*>(obj);
            const uint64_t desc = reinterpret_cast<uint64_t(__fastcall*)(uint64_t)>(*reinterpret_cast<const uint64_t*>(vt + 0x68))(obj);
            const uint8_t flag = reinterpret_cast<uint8_t(__fastcall*)(uint64_t, uint32_t)>(*reinterpret_cast<const uint64_t*>(vt + 0x90))(obj, 0x97039A97u);
            const uint8_t* r = reinterpret_cast<const uint8_t*>(record);
            const int64_t bankD = *reinterpret_cast<const int64_t*>(r + 8), cashD = *reinterpret_cast<const int64_t*>(r + 0x18);
            static int logged = 0;
            if (logged < 40) {
                logged++;
                util::log("cash notice: change #%d: bank %lld, +0x10 %lld, cash %lld, tag %u, type %08X id %08X flag %u mask %X", logged, (long long)bankD,
                          (long long)*reinterpret_cast<const int64_t*>(r + 0x10), (long long)cashD, *reinterpret_cast<const uint32_t*>(r),
                          desc ? *reinterpret_cast<const uint32_t*>(desc + 0x10) : 0u, *reinterpret_cast<const uint32_t*>(obj + 0x118), flag,
                          flag ? *reinterpret_cast<const uint32_t*>(obj + 0x16C) : 0x1FFFFu);
            }
            if (logged <= 12) {
                // who called the game's wallet commit: the game's own path for this change, as offsets into the game
                void* frames[24] = {};
                const USHORT n = RtlCaptureStackBackTrace(1, 24, frames, nullptr);
                const uint64_t base = reinterpret_cast<uint64_t>(getGameBase());
                char line[700]; int len = 0;
                for (USHORT i = 0; i < n && len < 640; i++) {
                    const uint64_t f = reinterpret_cast<uint64_t>(frames[i]);
                    if (f >= base && f < base + 0x0B06D000ull) len += snprintf(line + len, sizeof line - len, " %llX", (unsigned long long)(f - base));
                    else len += snprintf(line + len, sizeof line - len, " ext");
                }
                line[len] = 0;
                util::log("cash notice: change #%d called from:%s", logged, line);
                util::log("cash notice: change #%d list count %u, +0x20 %u", logged, *reinterpret_cast<const uint32_t*>(r + 0x34), r[0x20]);
                // the transaction object's own copy of its parameters (+0x150 params vtable, +0x158 = params+8, ..., +0x170 list)
                const uint64_t base2 = reinterpret_cast<uint64_t>(getGameBase());
                char hx[600]; int hl = 0;
                for (int k = 0x150; k < 0x190; k += 4) hl += snprintf(hx + hl, sizeof hx - hl, " %08X", *reinterpret_cast<const uint32_t*>(obj + k));
                util::log("cash notice: change #%d object vtable game+%llX params:%s", logged, (unsigned long long)(vt - base2), hx);
                const uint32_t cnt = *reinterpret_cast<const uint32_t*>(obj + 0x174);
                const uint32_t* lst = *reinterpret_cast<uint32_t* const*>(obj + 0x178);
                if (cnt && cnt < 16 && lst) {
                    hl = 0;
                    for (uint32_t k = 0; k < cnt; k++) hl += snprintf(hx + hl, sizeof hx - hl, " %08X", lst[k]);
                    util::log("cash notice: change #%d list:%s", logged, hx);
                }
            }
            if (vt - reinterpret_cast<uint64_t>(getGameBase()) == 0x06394160ull) capturePayment(obj);
            if (desc && (bankD > 0 || cashD > 0)) {
                g_type = *reinterpret_cast<const uint32_t*>(desc + 0x10);
                g_id = *reinterpret_cast<const uint32_t*>(obj + 0x118);
                g_flag = flag;
                g_mask = flag ? *reinterpret_cast<const uint32_t*>(obj + 0x16C) : 0x1FFFFu;
                g_have = true;
                if (g_seen++ < 3) util::log("cash notice: learned type %08X id %08X flag %u mask %05X", g_type, g_id, flag, g_mask);
            }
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

bool armed() { return g_installed && g_have; }
bool installed() { return g_installed; }

// The game's own cash event for a gain (the call it makes at the end of a pickup or transfer).
bool post(int64_t bank, int64_t cash) {
    if (!g_installed || !g_have || (bank <= 0 && cash <= 0)) return false;
    __try {
        const uint64_t base = reinterpret_cast<uint64_t>(getGameBase());
        // a real pickup puts the amount in the first field (a $12 pickup logged "bank 12, cash 0"), whichever account gets it
        const int64_t amount = bank > 0 ? bank : cash;
        // The learned mask is the id of the object the real money came from (it changes with every pickup), so a replay
        // points at something that no longer exists. The game's own code uses flag 0 / mask 1FFFF when there's no source.
        const uint8_t flag = g_variant == 0 ? g_flag : 0;
        const uint32_t mask = g_variant == 0 ? g_mask : 0x1FFFFu;
        const uint32_t id = g_variant == 2 ? 0u : g_id;
        reinterpret_cast<PostFn>(base + 0x03326090)(g_type, amount, 0, id, flag, mask);
        util::log("cash notice: posted variant %d: type %08X amount %lld id %X flag %u mask %X", g_variant, g_type, (long long)amount, id, flag, mask);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        util::log("cash notice: the game's call faulted, notice off");
        g_have = false;
        return false;
    }
}

// ---- The game's own BuckMe payment (no hook needed) ----
// RVAs read off build 1.0.2.1: 02EDE700() -> the player's inventory manager (reads the player record at 0AB56E38);
// 02ED5D60(manager, u32* handle, params*, u32 flags) creates and submits a "payment" transaction (class IsA 97039A97),
// the same thing a real BuckMe payment goes through. Params layout from the game's own filler (03EA20C0):
// +0 vtable 0655D180, +8 i64 amount, +10 u32 reason hash (default C53CD33B), +14 u8 reason set, +18 u32, +1C u32 entity
// (1FFFF = none), +20/+24 u32 list capacity/count, +28 u32* list.
int g_payFlags = 0;     // index into kPayFlags
int g_payTarget = 0;    // 0: leave +18 at 0, 1: the wallet bucket hash
namespace {
const uint32_t kPayFlags[] = {0x04, 0x84, 0x02, 0x00};
struct PayParams {
    uint64_t vt;
    int64_t amount;
    uint32_t reason;
    uint8_t reasonSet, pad[3];
    uint32_t f18;
    uint32_t entity;
    uint32_t cap, count;
    uint32_t* list;
};
static_assert(sizeof(PayParams) == 0x30, "params size");
}  // namespace

bool gamePayment(int64_t amount) {
    const uint64_t base = reinterpret_cast<uint64_t>(getGameBase());
    if (!base || amount <= 0) return false;
    __try {
        static const uint8_t kSig[] = {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x44, 0x89, 0xCB};
        if (memcmp(reinterpret_cast<void*>(base + 0x02ED5D60), kSig, sizeof kSig) != 0) {
            util::log("cash pay: the game's payment code isn't the expected one");
            return false;
        }
        const uint64_t mgr = reinterpret_cast<uint64_t(__fastcall*)()>(base + 0x02EDE700)();
        if (!mgr) { util::log("cash pay: no inventory manager"); return false; }
        PayParams p = {};
        p.vt = base + 0x0655D180;
        p.amount = amount;
        p.reason = 0xC53CD33Bu;
        p.reasonSet = 0;
        p.f18 = g_payTarget == 1 ? 0x96F2DE61u : 0u;
        p.entity = 0x1FFFFu;
        uint32_t handle = 0;
        const uint32_t flags = kPayFlags[g_payFlags & 3];
        reinterpret_cast<void(__fastcall*)(uint64_t, uint32_t*, PayParams*, uint32_t)>(base + 0x02ED5D60)(mgr, &handle, &p, flags);
        util::log("cash pay: submitted $%lld (flags %X, +18 %08X), manager %llX, handle %08X", (long long)amount, flags, p.f18,
                  (unsigned long long)mgr, handle);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        util::log("cash pay: faulted");
        return false;
    }
}

bool haveTemplate() { return g_haveTpl; }

// Replays the last real BuckMe payment through the game's own create-and-submit (01BDFA40), optionally with the
// 8 bytes after the first list entry's hash set to `amount` (where the amount is expected to be).
bool replayPayment(int64_t amount) {
    const uint64_t base = reinterpret_cast<uint64_t>(getGameBase());
    if (!base || !g_haveTpl) return false;
    __try {
        static const uint8_t kSig[] = {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x4D, 0x89, 0xCE};
        if (memcmp(reinterpret_cast<void*>(base + 0x01BDFA40), kSig, sizeof kSig) != 0) { util::log("cash pay: unexpected code at 01BDFA40"); return false; }
        const uint64_t mgr = reinterpret_cast<uint64_t(__fastcall*)()>(base + 0x02EDE700)();
        if (!mgr) { util::log("cash pay: no inventory manager"); return false; }
        PayTemplate t = g_tpl;
        if (amount > 0 && t.n1) memcpy(t.e1[0] + 4, &amount, 8);
        alignas(16) uint8_t p[0x40] = {};
        *reinterpret_cast<uint64_t*>(p) = base + 0x0670ED20;
        memcpy(p + 8, t.head, sizeof t.head);
        *reinterpret_cast<uint32_t*>(p + 0x20) = t.n1;
        *reinterpret_cast<uint32_t*>(p + 0x24) = t.n1;
        *reinterpret_cast<void**>(p + 0x28) = t.n1 ? t.e1 : nullptr;
        *reinterpret_cast<uint32_t*>(p + 0x30) = t.n2;
        *reinterpret_cast<uint32_t*>(p + 0x34) = t.n2;
        *reinterpret_cast<void**>(p + 0x38) = t.n2 ? t.e2 : nullptr;
        uint32_t handle = 0;
        uint8_t flags = 0;
        reinterpret_cast<void(__fastcall*)(uint64_t, uint32_t*, void*, uint8_t*)>(base + 0x01BDFA40)(mgr, &handle, p, &flags);
        util::log("cash pay: replayed the real payment%s (amount field %lld), handle %08X", amount > 0 ? " with a new amount" : "",
                  (long long)amount, handle);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        util::log("cash pay: replay faulted");
        return false;
    }
}
}  // namespace cashnotice
