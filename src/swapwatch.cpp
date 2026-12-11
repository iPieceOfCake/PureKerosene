// PureKerosene - Model Swap Watch (Maintenance, off by default): learn how another menu's model swap keeps the story
// character's money, weapons and inventory, from a working example (research\METHOD.md), as BuckMe was learned.
// Read only: nothing in the game is written, no hooks. While on, every 0.2 s it looks at the ped you control:
//  - when it changes (a swap or a restore, by any menu or by the game), or its inventory ID changes, it logs
//    the ped, its model, its inventory ID (_INVENTORY_GET_INVENTORY_ID_FROM_PED), Jason's and Lucia's peds and their
//    inventory IDs, the balances the game reports, the save's limits and the weapons the ped has;
//  - it reads the first 0x4000 bytes of the controlled ped's object and logs where Jason's, Lucia's and its own
//    inventory ID appear in it (4-byte values), then reads it again 1 s and 5 s later and logs what changed, so a menu
//    that links the model to the story character's inventory shows which field it set.
#include "kerosene.h"
#include <windows.h>
#include <cstring>
#include <set>
#include <vector>

namespace swapwatch {
namespace {

bool g_on = false;
double g_next = 0;
Ped g_last;
int g_lastInv = -1;
constexpr size_t kBytes = 0x4000;
std::vector<uint8_t> g_snap;
uint64_t g_snapAddr = 0;
double g_followAt[2] = {0, 0};
int g_followStep = 2;  // 2: nothing pending

Ped storyPed(uint32_t hash) { return PERSCHAR::_GET_PERSCHAR_PED_INDEX(PERSCHAR::VI_GET_PERSISTENT_CHARACTER(hash)); }
int invOf(const Ped& p) { return game::exists(p) ? INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED(p) : -1; }

std::string pedLine(const char* who, const Ped& p) {
    if (!game::exists(p)) return util::fmt("%s: none", who);
    const uint64_t m = game::modelOf(p);
    const int inv = invOf(p);
    std::string line = util::fmt("%s: ped %llX:%llX, model %016llX (%s), inventory %d (0x%08X)", who, (unsigned long long)p.a, (unsigned long long)p.b,
                     (unsigned long long)m, peds::pedName(p).c_str(), inv, (unsigned)inv);
    wallet::PedLink l;
    const uint64_t base = wallet::gameBase();
    if (wallet::pedLink(p.a, p.b, &l) && l.ok)
        line += util::fmt("; script object %llX, +9C handle %08X, physical object %llX (vtable game+%llX, inventory function game+%llX), "
                          "its +8 = 0x%08X, the game's lookup says 0x%08X",
                          (unsigned long long)l.script, l.handle, (unsigned long long)l.phys, (unsigned long long)(l.vtbl ? l.vtbl - base : 0),
                          (unsigned long long)(l.vfn1 ? l.vfn1 - base : 0), (unsigned)l.at8, (unsigned)l.invId);
    else
        line += "; its objects couldn't be read";
    return line;
}

// Where a 4-byte value sits in the snapshot (at most 16 places).
std::string where(const std::vector<uint8_t>& b, int v) {
    if (v == -1 || v == 0) return "-";
    std::string out;
    int n = 0;
    for (size_t o = 0; o + 4 <= b.size() && n < 16; o += 4) {
        int32_t x;
        memcpy(&x, &b[o], 4);
        if (x == v) { out += util::fmt(" +%zX", o); ++n; }
    }
    return out.empty() ? "nowhere" : out;
}

void snapshot(const Ped& me, const Ped& jason, const Ped& lucia) {
    g_snap.assign(kBytes, 0);
    if (!wallet::playerPedBytes(&g_snapAddr, g_snap.data(), kBytes)) {
        util::log("swap watch: the controlled ped's object couldn't be read");
        g_snap.clear();
        return;
    }
    const int own = invOf(me), j = invOf(jason), l = invOf(lucia);
    util::log("swap watch: ped object at %llX; its own inventory ID at%s; Jason's at%s; Lucia's at%s", (unsigned long long)g_snapAddr,
              where(g_snap, own).c_str(), j == own ? " (same as its own)" : where(g_snap, j).c_str(),
              l == own ? " (same as its own)" : where(g_snap, l).c_str());
    const double now = util::now();
    g_followAt[0] = now + 1.0, g_followAt[1] = now + 5.0;
    g_followStep = 0;
}

// The same object again: the 4-byte fields that changed since the snapshot (at most 64).
void follow() {
    if (g_snap.empty()) return;
    std::vector<uint8_t> now(kBytes, 0);
    uint64_t addr = 0;
    if (!wallet::playerPedBytes(&addr, now.data(), kBytes) || addr != g_snapAddr) {
        util::log("swap watch: +%ds: the controlled ped changed or can't be read", g_followStep == 0 ? 1 : 5);
        return;
    }
    std::string out;
    int n = 0, total = 0;
    for (size_t o = 0; o + 4 <= kBytes; o += 4) {
        int32_t a, b;
        memcpy(&a, &g_snap[o], 4);
        memcpy(&b, &now[o], 4);
        if (a == b) continue;
        ++total;
        if (n < 64) { out += util::fmt(" +%zX:%08X>%08X", o, (unsigned)a, (unsigned)b); ++n; }
    }
    util::log("swap watch: +%ds: %d fields changed in the ped object%s", g_followStep == 0 ? 1 : 5, total, out.c_str());
}

// The game's code for _INVENTORY_GET_INVENTORY_ID_FROM_PED (handler at game+0x3E8A2D0, from ViceHook's console `info`,
// 2026-12-11) and the functions it calls, copied into the log once, to be disassembled offline: it shows where a ped
// keeps its inventory ID. Read only; each page is checked with VirtualQuery first.
constexpr uint64_t kInvIdHandlerRva = 0x3E8A2D0;
bool codeReadable(uint64_t p, size_t n) {
    for (uint64_t a = p & ~0xFFFull; a < p + n; a += 0x1000) {
        MEMORY_BASIC_INFORMATION mi{};
        if (!VirtualQuery(reinterpret_cast<void*>(a), &mi, sizeof mi) || mi.State != MEM_COMMIT || (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)))
            return false;
    }
    return true;
}
void dumpCode(uint64_t base, uint64_t rva, int depth, std::set<uint64_t>& seen) {
    if (seen.count(rva) || seen.size() >= 14) return;
    seen.insert(rva);
    constexpr size_t kLen = 0x200;
    uint8_t b[kLen];
    const uint64_t at = base + rva;
    if (!codeReadable(at, kLen)) { util::log("swap watch: code at game+%llX isn't readable", (unsigned long long)rva); return; }
    memcpy(b, reinterpret_cast<const void*>(at), kLen);
    for (size_t o = 0; o < kLen; o += 32) {
        std::string hex;
        for (size_t i = 0; i < 32; ++i) hex += util::fmt("%02X", b[o + i]);
        util::log("swap watch: code game+%llX: %s", (unsigned long long)(rva + o), hex.c_str());
    }
    if (depth <= 0) return;
    for (size_t o = 0; o + 5 <= kLen; ++o) {
        if (b[o] != 0xE8 && b[o] != 0xE9) continue;
        int32_t rel;
        memcpy(&rel, &b[o + 1], 4);
        const uint64_t t = rva + o + 5 + int64_t(rel);
        if (t < 0x1000 || t > 0x10000000) continue;  // inside the game image only
        dumpCode(base, t, depth - 1, seen);
    }
}
void dumpInventoryCode() {
    static bool done = false;
    if (done) return;
    done = true;
    const uint64_t base = reinterpret_cast<uint64_t>(getGameBase());
    if (!base) return;
    std::set<uint64_t> seen;
    util::log("swap watch: the game's code behind _INVENTORY_GET_INVENTORY_ID_FROM_PED (handler game+%llX) and what it calls:",
              (unsigned long long)kInvIdHandlerRva);
    dumpCode(base, kInvIdHandlerRva, 2, seen);
    util::log("swap watch: code copied: %zu functions", seen.size());
}

// One second after a swap: the controlled ped's handle entry (0x40), its script object (0x300) and the story
// character's inventory owner (0x530, one whole object), as hex, to compare another menu's swap with ours offline.
Ped g_dumpPed;
double g_dumpAt = 0;
void hexDump(const char* what, uint64_t addr, size_t n) {
    std::vector<uint8_t> b(n);
    if (!wallet::readBytes(addr, b.data(), n)) { util::log("swap watch: dump %s at %llX: not readable", what, (unsigned long long)addr); return; }
    for (size_t o = 0; o < n; o += 32) {
        std::string hex;
        for (size_t i = 0; i < 32 && o + i < n; ++i) hex += util::fmt("%02X", b[o + i]);
        util::log("swap watch: dump %s +%03zX: %s", what, o, hex.c_str());
    }
}
void dumpObjects() {
    const Ped me = game::me();
    if (!game::exists(me) || me != g_dumpPed) return;
    wallet::PedLink l, j;
    if (!wallet::pedLink(me.a, me.b, &l) || !l.ok) return;
    const Ped jason = storyPed(0x072B3FF4u), lucia = storyPed(0xD058819Fu);
    const Ped story = game::exists(jason) && jason != me ? jason : lucia;
    wallet::pedLink(story.a, story.b, &j);
    util::log("swap watch: dumps of the ped you control (handle %08X) and %s's inventory owner %llX", l.handle,
              story == jason ? "Jason" : "Lucia", (unsigned long long)j.phys);
    hexDump("entry", wallet::handleEntry(l.handle), 0x40);
    hexDump("script", l.script, 0x300);
    uint64_t p138 = 0;  // Menyoo's model has a pointer here (2026-12-11); Jason as the player has 0: what is it?
    if (wallet::readBytes(l.script + 0x138, &p138, 8) && p138) {
        util::log("swap watch: script+138 points at %llX", (unsigned long long)p138);
        hexDump("s138", p138, 0x200);
        uint64_t vt = 0;
        const uint64_t base = wallet::gameBase();
        if (wallet::readBytes(p138, &vt, 8) && base && vt > base) util::log("swap watch: script+138 object's vtable game+%llX", (unsigned long long)(vt - base));
    }
    if (j.ok && j.phys) hexDump("owner", j.phys, 0x530);
}

void report(const char* why) {
    const Ped me = game::me();
    const Ped jason = storyPed(0x072B3FF4u), lucia = storyPed(0xD058819Fu);
    util::log("swap watch: --- %s ---", why);
    util::log("swap watch: %s", pedLine("you", me).c_str());
    util::log("swap watch: %s", pedLine("Jason", jason).c_str());
    util::log("swap watch: %s", pedLine("Lucia", lucia).c_str());
    util::log("swap watch: PureKerosene's own model change active: %s", game::transformed() ? "yes" : "no");
    {  // once: the physical object's inventory function itself (what the game's lookup calls)
        static bool vfnDumped = false;
        wallet::PedLink l;
        const uint64_t base = wallet::gameBase();
        if (!vfnDumped && base && wallet::pedLink(me.a, me.b, &l) && l.ok && l.vfn1 > base) {
            vfnDumped = true;
            std::set<uint64_t> seen;
            util::log("swap watch: the physical object's inventory function:");
            dumpCode(base, l.vfn1 - base, 1, seen);
        }
    }
    int64_t b[4] = {};
    if (wallet::balances(b) == wallet::Result::Ok)
        util::log("swap watch: balances the game reports: pocket %lld, BuckMe %lld, stash %lld, total %lld", (long long)b[0], (long long)b[1],
                  (long long)b[2], (long long)b[3]);
    else
        util::log("swap watch: balances: can't be read now");
    const wallet::Limits l = wallet::limits();
    util::log("swap watch: limits: pocket %lld, BuckMe %lld", (long long)l.pocket, (long long)l.bank);
    if (game::exists(me)) util::log("swap watch: weapons you have: %s", weapons::inventory(me).c_str());
    snapshot(me, jason, lucia);
    g_dumpPed = me, g_dumpAt = util::now() + 1.0;  // a second later: dumps (the first look gives the baseline)
}

}  // namespace

bool* flag() { return &g_on; }

void toggled() {
    if (g_on) {
        g_last = Ped{};
        g_lastInv = -1;
        g_next = 0;
        util::log("swap watch: on");
        dumpInventoryCode();
        util::notify("Model Swap Watch on: swaps are written to ViceHook.log");
    } else {
        g_followStep = 2;
        g_snap.clear();
        util::log("swap watch: off");
        util::notify("Model Swap Watch off");
    }
}

// Script thread, every frame.
void tick(double now) {
    if (!g_on) return;
    if (g_followStep < 2 && now >= g_followAt[g_followStep]) {
        follow();
        ++g_followStep;
    }
    if (g_dumpAt && now >= g_dumpAt) { g_dumpAt = 0; dumpObjects(); }
    if (now < g_next) return;
    g_next = now + 0.2;
    const Ped me = game::me();
    if (!game::exists(me)) return;
    const int inv = invOf(me);
    if (!g_last.valid()) {
        g_last = me, g_lastInv = inv;
        report("first look");
        return;
    }
    if (me != g_last) {
        g_last = me, g_lastInv = inv;
        report("the ped you control changed");
    } else if (inv != g_lastInv) {
        util::log("swap watch: the inventory ID of the ped you control changed: %d -> %d", g_lastInv, inv);
        g_lastInv = inv;
        report("inventory ID changed");
    }
}

}  // namespace swapwatch
