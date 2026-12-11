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
#include <cstring>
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
    return util::fmt("%s: ped %llX:%llX, model %016llX (%s), inventory %d (0x%08X)", who, (unsigned long long)p.a, (unsigned long long)p.b,
                     (unsigned long long)m, peds::pedName(p).c_str(), inv, (unsigned)inv);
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

void report(const char* why) {
    const Ped me = game::me();
    const Ped jason = storyPed(0x072B3FF4u), lucia = storyPed(0xD058819Fu);
    util::log("swap watch: --- %s ---", why);
    util::log("swap watch: %s", pedLine("you", me).c_str());
    util::log("swap watch: %s", pedLine("Jason", jason).c_str());
    util::log("swap watch: %s", pedLine("Lucia", lucia).c_str());
    util::log("swap watch: PureKerosene's own model change active: %s", game::transformed() ? "yes" : "no");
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
}

}  // namespace

bool* flag() { return &g_on; }

void toggled() {
    if (g_on) {
        g_last = Ped{};
        g_lastInv = -1;
        g_next = 0;
        util::log("swap watch: on");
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
