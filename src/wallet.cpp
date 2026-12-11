// Kerosene - the wallet: read and change story-mode cash through the game's own inventory code.
//
// Why this and not a native: GTA VI has no MONEY:: natives, SET_PED_MONEY writes a separate 16-bit carried-cash
// field, and scanning memory for the wallet froze the game (research\cash\NOTES.md). The balance is an int64 on
// the player's cash inventory item. Two open projects found how to reach that item without scanning: ask the game
// itself, by walking the player's inventory with the game's own functions, then write the one number.
//   KillianG/gta6-mod-sdk, src/game/wallet.cpp (MIT)   - the walk, the item checks, the HUD update call
//   letilav0/VISE, plugins/vise-menu/src/scarlett_runtime.cpp (MIT) - the same item and RVAs, and the bucket hashes
// Both are for this exact build (PE timestamp 0x6AF783D4 = 1794606036, Xbox Series 1.0.2.1), and so is this file.
//
// What keeps it from hurting anything:
//  - nothing is called unless the image has this build's timestamp and size, AND the first bytes of every game
//    function used match what the two projects recorded;
//  - every call into the game and every raw read is under SEH, and a fault switches the feature off for the session;
//  - the item is checked before anything is written (its definition's type hash is the cash item, the balance is
//    plausible), and the write is read back;
//  - nothing here runs until you press a menu row (or a lab command). No hooks, no scanning, no timer.
// The cash on the HUD redraws on the next real purchase; the game's own bookkeeping (the four balance getters)
// is re-read after a write and the HUD's "wallet updated" message is posted, as the game's own handler does.
#include "kerosene.h"

#include <algorithm>
#include <cstddef>
#include <cstring>

namespace wallet {

const char* text(Result r) {
    switch (r) {
        case Result::Ok: return "ok";
        case Result::Unsupported: return "not available on this game build";
        case Result::NoPlayer: return "no player character right now";
        case Result::NotReady: return "the inventory isn't ready yet";
        case Result::NoCashItem: return "no cash item in your wallet (it may be empty at $0): get some money any normal way first";
        case Result::Invalid: return "that amount can't be applied (it has to leave at least $1)";
        case Result::AtLimit: return "already full (the wallet holds at most $20,000)";
        case Result::Faulted: return "the game code faulted; cash editing is off until you restart";
    }
    return "?";
}

#if defined(_WIN32) && (defined(_MSC_VER) || defined(__clang__))  // Zig (clang, MinGW) builds it too: __try needs -fms-extensions
namespace {
constexpr uint32_t kImageSize = 0x0B06D000u;
constexpr uint32_t kMoneyItem = 0x7C407083u;      // joaat("currency_cash"): the item's type
constexpr uint32_t kBucketHash[3] = {0x96F2DE61u, 0x545AA73Au, 0xA1768710u};  // wallet, bank, stash (VISE's PATHSET_PLAYER_CURRENCY[_BANK|_STASH])
constexpr uint64_t kQtyOff = 0x18, kDefOff = 0x38, kDefHashOff = 0x08;  // item: int64 quantity, -> definition, whose +8 is the type
constexpr uint64_t kInfoRva = 0x0AB56E38;         // the local player's physical entity; +0x9C is its ped handle
constexpr uint64_t kPedHandleOff = 0x9C;
constexpr uint64_t kEntityFromHandleRva = 0x050AB0D0;  // entity* (uint32 handle)
constexpr uint64_t kBankRva = 0x00B7C910, kStashRva = 0x00B7C990, kCashRva = 0x00B7C9E0, kTotalRva = 0x00B7CA30;  // int64 ()
constexpr uint64_t kReadyRva = 0x00129270;        // uint32 (uint32 ped[+0x0C], uint64 ped[+0x10]): the inventory is usable
constexpr uint64_t kCurrencyDefRva = 0x03338D40;  // void* (uint32 currency hash)
constexpr uint64_t kForEachRva = 0x02EB7360;      // void (ped, currency definition, callback*)
constexpr uint64_t kItemLookupRva = 0x02EB6CA0;   // item* (items, uint16 count, uint32 type, uint32 variant)
constexpr uint64_t kCopy16Rva = 0x008D04C0, kNoopRva = 0x00004380;  // the game's in-place callback copy / destroy
constexpr uint64_t kHudRva = 0x00B7CA60;          // void (int64 total, cash, stash, bank): the HUD's "wallet updated"
constexpr int64_t kMaxCash = 2000000000LL;        // clear of any 32-bit arithmetic on the HUD side

struct Sig { uint32_t rva; uint8_t b[12]; };
const Sig kSigs[] = {
    {uint32_t(kHudRva), {0x48, 0x83, 0xEC, 0x48, 0x48, 0x8D, 0x44, 0x24, 0x40, 0x4C, 0x8D, 0x5C}},
    {uint32_t(kBankRva), {0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x05, 0x1D, 0xA5, 0xFD, 0x09, 0x48}},
    {uint32_t(kStashRva), {0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x05, 0x9D, 0xA4, 0xFD, 0x09, 0x48}},
    {uint32_t(kCashRva), {0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x05, 0x4D, 0xA4, 0xFD, 0x09, 0x48}},
    {uint32_t(kTotalRva), {0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x05, 0xFD, 0xA3, 0xFD, 0x09, 0x48}},
    {uint32_t(kReadyRva), {0x48, 0x89, 0xD0, 0x48, 0x85, 0xD2, 0x74, 0x0A, 0x89, 0xCA, 0x48, 0x89}},
    {uint32_t(kCurrencyDefRva), {0x56, 0x48, 0x8B, 0x05, 0x58, 0xE8, 0x87, 0x07, 0x48, 0x85, 0xC0, 0x74}},
    {uint32_t(kForEachRva), {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0xF8, 0x00, 0x00, 0x00}},
    {uint32_t(kItemLookupRva), {0x56, 0x57, 0x66, 0x85, 0xD2, 0x74, 0x6D, 0x0F, 0xB7, 0xD2, 0xC1, 0xE2}},
    {uint32_t(kCopy16Rva), {0x48, 0x85, 0xC9, 0x74, 0x08, 0xC5, 0xF8, 0x10, 0x02, 0xC5, 0xF8, 0x11}},
    {uint32_t(kNoopRva), {0xC3, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC}},
    {uint32_t(kEntityFromHandleRva), {0x48, 0x83, 0xEC, 0x28, 0xE8, 0x17, 0x00, 0x00, 0x00, 0x48, 0x85, 0xC0}},
};

using BalanceFn = int64_t(__fastcall*)();
using ReadyFn = uint32_t(__fastcall*)(uint32_t id, uint64_t storage);
using CurrencyDefFn = void*(__fastcall*)(uint32_t hash);
using ForEachFn = void(__fastcall*)(uint64_t owner, void* definition, void* callback);
using ItemLookupFn = uint64_t(__fastcall*)(uint64_t items, uint16_t count, uint32_t type, uint32_t variant);
using HudFn = void(__fastcall*)(int64_t total, int64_t cash, int64_t stash, int64_t bank);
using EntityFn = uint64_t(__fastcall*)(uint32_t handle);

// The game's in-place callback object: a 0x50-byte buffer whose payload starts at the first 16-byte boundary,
// then invoke / copy / destroy pointers. invoke(payload, element, variant) returns nonzero to keep going.
struct alignas(16) Callback {
    void* payload[10];
    void* invoke;
    void* copy;
    void* destroy;
};
static_assert(offsetof(Callback, invoke) == 0x50, "callback layout");
static_assert(offsetof(Callback, destroy) == 0x60, "callback layout");

struct Scan {
    ItemLookupFn lookup;
    uint32_t count;
    uint64_t items[8];
};

uint64_t g_base = 0;
int g_state = 0;  // 0 not checked, 1 usable, -1 not usable
bool g_faulted = false;
std::string g_why;

bool readable(uint64_t p, size_t n) {
    if (p < 0x10000 || p + n < p) return false;
    MEMORY_BASIC_INFORMATION mi;
    for (uint64_t q = p & ~0xFFFull; q < p + n; q += 0x1000)
        if (!VirtualQuery(reinterpret_cast<void*>(q), &mi, sizeof(mi)) || mi.State != MEM_COMMIT ||
            (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) || !(mi.Protect & 0xEE))
            return false;
    return true;
}
bool writable(uint64_t p, size_t n) {
    if (p < 0x10000 || p + n < p) return false;
    MEMORY_BASIC_INFORMATION mi;
    for (uint64_t q = p & ~0xFFFull; q < p + n; q += 0x1000)
        if (!VirtualQuery(reinterpret_cast<void*>(q), &mi, sizeof(mi)) || mi.State != MEM_COMMIT ||
            (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) || !(mi.Protect & (PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)))
            return false;
    return true;
}
bool peek(uint64_t p, void* out, size_t n) {
    if (!readable(p, n)) return false;
    memcpy(out, reinterpret_cast<const void*>(p), n);
    return true;
}

// Is this the build the addresses are for, and does every function start with the bytes recorded for it?
bool check() {
    if (g_state) return g_state > 0;
    g_state = -1;
    g_base = reinterpret_cast<uint64_t>(getGameBase());
    uint32_t pe = 0, stamp = 0, size = 0;
    if (!g_base || !peek(g_base + 0x3C, &pe, 4) || pe < 0x40 || pe > 0x1000 || !peek(g_base + pe + 8, &stamp, 4) ||
        !peek(g_base + pe + 0x18 + 0x38, &size, 4)) {
        g_why = "the game image can't be read";
        return false;
    }
    if (stamp != KEROSENE_GAME_BUILD || size != kImageSize) {
        g_why = util::fmt("needs game build 1.0.2.1 (this one is %08X)", stamp);
        return false;
    }
    for (const Sig& s : kSigs) {
        uint8_t now[12] = {};
        if (!peek(g_base + s.rva, now, 12) || memcmp(now, s.b, 12) != 0) {
            g_why = util::fmt("the game's code at %08X isn't the expected one", s.rva);
            util::log("wallet: locked: the bytes at RVA %08X don't match", s.rva);
            return false;
        }
    }
    g_state = 1;
    util::log("wallet: bound (image %llX)", static_cast<unsigned long long>(g_base));
    return true;
}

// ---- guarded calls into the game. No C++ objects live in these functions (SEH rules). ---------------------
bool guardedBalance(uint64_t rva, int64_t* out) {
    __try {
        *out = reinterpret_cast<BalanceFn>(g_base + rva)();
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool guardedHud(int64_t total, int64_t cash, int64_t stash, int64_t bank) {
    __try {
        reinterpret_cast<HudFn>(g_base + kHudRva)(total, cash, stash, bank);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool guardedPed(uint64_t* out) {
    *out = 0;
    __try {
        const uint64_t info = *reinterpret_cast<const uint64_t*>(g_base + kInfoRva);
        if (!info) return false;
        const uint32_t handle = *reinterpret_cast<const uint32_t*>(info + kPedHandleOff);
        if (!handle) return false;
        *out = reinterpret_cast<EntityFn>(g_base + kEntityFromHandleRva)(handle);
        return *out != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *out = 0;
        return false;
    }
}

uint32_t __fastcall collectItem(void* payload, uint64_t element, uint32_t variant) {
    Scan* scan = *static_cast<Scan**>(payload);
    const uint64_t list = *reinterpret_cast<const uint64_t*>(element + 0x08);
    const uint16_t count = *reinterpret_cast<const uint16_t*>(element + 0x10);
    const uint64_t item = scan->lookup(list, count, kMoneyItem, variant);
    if (item && scan->count < 8) scan->items[scan->count++] = item;
    return 1;
}

// 0 ok, 1 inventory not ready, 2 currency unknown, 3 fault.
int guardedCollect(uint64_t ped, uint32_t bucketHash, Scan* scan) {
    __try {
        const uint32_t id = *reinterpret_cast<const uint32_t*>(ped + 0x0C);
        const uint64_t storage = *reinterpret_cast<const uint64_t*>(ped + 0x10);
        if (!reinterpret_cast<ReadyFn>(g_base + kReadyRva)(id, storage)) return 1;
        void* def = reinterpret_cast<CurrencyDefFn>(g_base + kCurrencyDefRva)(bucketHash);
        if (!def) return 2;
        Callback cb{};
        cb.payload[0] = scan;
        cb.invoke = reinterpret_cast<void*>(&collectItem);
        cb.copy = reinterpret_cast<void*>(g_base + kCopy16Rva);
        cb.destroy = reinterpret_cast<void*>(g_base + kNoopRva);
        reinterpret_cast<ForEachFn>(g_base + kForEachRva)(ped, def, &cb);
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 3;
    }
}

bool guardedWrite64(uint64_t address, int64_t value) {
    __try {
        *reinterpret_cast<volatile int64_t*>(address) = value;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

Result faulted(const char* where) {
    g_faulted = true;
    util::log("wallet: %s faulted; cash editing is off for this session", where);
    return Result::Faulted;
}

// Add `v` to a bucket (absolute = false) or make it exactly `v` (absolute = true). `before` / `after` are what the game's own getter
// reports (cash for the wallet, bank for BuckMe, whose total counts every bank stack); the wallet is held to the save's pocket limit, bank to
// BuckMe's ceiling (both read live: pocketCap, bankCap).
Result apply(Bucket bucket, bool absolute, int64_t v, int64_t* beforeOut, int64_t* afterOut, std::vector<Take>* plan = nullptr) {
    if (g_faulted) return Result::Faulted;
    if (!check()) return Result::Unsupported;
    if (v < 0 || (v == 0 && !absolute)) return Result::Invalid;  // Set may ask for 0 (the game may then delete the emptied item: Add needs a cash item to exist)
    const bool isWallet = bucket == Bucket::Wallet;
    const int64_t limit = isWallet ? pocketCap() : bankCap();  // the save's own limits, read live
    if (v > limit && absolute) v = limit;

    uint64_t ped = 0;
    if (!guardedPed(&ped)) return Result::NoPlayer;
    Scan scan{};
    scan.lookup = reinterpret_cast<ItemLookupFn>(g_base + kItemLookupRva);
    const int walked = guardedCollect(ped, kBucketHash[int(bucket)], &scan);
    if (walked == 3) return faulted("the inventory walk");
    if (walked != 0) return Result::NotReady;
    if (scan.count == 0) return Result::NoCashItem;

    // Every stack must be what we think it is before a byte is written.
    int64_t q[8] = {};
    for (uint32_t k = 0; k < scan.count; ++k) {
        uint64_t def = 0;
        uint32_t type = 0;
        if (!peek(scan.items[k] + kDefOff, &def, 8) || !def || !peek(def + kDefHashOff, &type, 4) || type != kMoneyItem ||
            !peek(scan.items[k] + kQtyOff, &q[k], 8) || q[k] < 0 || q[k] > 1000000000000LL) {
            util::log("wallet: blocked: a cash item failed its checks (type %08X)", type);
            return Result::Invalid;
        }
    }
    int64_t qty = q[0], sum = 0;
    for (uint32_t k = 0; k < scan.count; ++k) sum += q[k];
    // What the bucket holds now, as the game counts it: the game's own getter for the wallet and for bank (it sums every stack,
    // and for bank also counts a little the stacks don't hold), so "set" ends with the game showing exactly the amount.
    int64_t now = qty, extra = 0;
    if (isWallet && !guardedBalance(kCashRva, &now)) return faulted("the balance getter");
    if (!isWallet && bucket == Bucket::Bank) {
        if (!guardedBalance(kBankRva, &now)) return faulted("the balance getter");
        extra = now - sum;  // not in any stack; left alone
    }
    if (beforeOut) *beforeOut = now;

    if (!absolute && now >= limit) return Result::AtLimit;
    int64_t target = absolute ? v : now + v;
    if (target > limit) target = limit;
    // Change the first stack by the difference. Bank (BuckMe plus any savings stack): when "set" is below what the other stacks
    // hold, they are lowered too (each keeps at least 1) so the total the game shows is the amount.
    int64_t nq[8] = {};
    for (uint32_t k = 0; k < scan.count; ++k) nq[k] = q[k];
    int64_t delta = target - now;
    if (delta >= 0 || isWallet) {
        nq[0] = qty + delta;
        if (target == 0 && nq[0] < 0) nq[0] = 0;  // asked for 0: empty it, never below
        if (nq[0] < (target == 0 ? 0 : 1)) return Result::Invalid;  // takes away more than it holds (or empties it when 0 wasn't asked for)
    } else {
        int64_t cut = -delta;
        for (int k = int(scan.count) - 1; k >= 0 && cut > 0; --k) {
            const int64_t take = std::min(nq[k] - (target == 0 ? 0 : 1), cut);
            if (take > 0) { nq[k] -= take; cut -= take; }
        }
        // Asked for 0: every stack is emptied. What the game's getter counts beyond the stacks (`extra`) isn't in any stack,
        // so it can't be taken; that is no reason to refuse.
        if (cut > 0 && target != 0) return Result::Invalid;
    }
    if (plan) {  // plan only: which stacks lose how much, for the game's own removal (cashpay::removeStack)
        for (uint32_t k = 0; k < scan.count; ++k)
            if (nq[k] < q[k]) plan->push_back({scan.items[k], q[k] - nq[k]});
        if (afterOut) *afterOut = target;
        return Result::Ok;
    }
    for (uint32_t k = 0; k < scan.count; ++k) {
        if (nq[k] == q[k]) continue;
        if (!writable(scan.items[k] + kQtyOff, 8) || !guardedWrite64(scan.items[k] + kQtyOff, nq[k])) return faulted("the balance write");
    }
    const int64_t newQty = nq[0];

    int64_t after = newQty, cash = -1, bank = 0, stash = 0, total = 0;
    bool hud = false;
    if (guardedBalance(kCashRva, &cash) && guardedBalance(kBankRva, &bank) && guardedBalance(kStashRva, &stash) &&
        guardedBalance(kTotalRva, &total)) {
        if (isWallet) after = cash;
        else if (bucket == Bucket::Bank) after = bank;
        // The "wallet updated" message is only posted for the wallet. After a bank change the screens showed about double the
        // balance (2026-12-05) while the game's getters read it right; the message is the suspect, so the bank is left to the game.
        if (isWallet) hud = guardedHud(total, cash, stash, bank);
    }
    if (afterOut) *afterOut = after;
    std::string stacks;  // every stack of this container, first one is the one changed (BuckMe is the first Bank stack)
    for (uint32_t i = 0; i < scan.count; ++i) {
        int64_t sq = -1;
        peek(scan.items[i] + kQtyOff, &sq, 8);
        stacks += (i ? "," : "") + std::to_string(sq);
    }
    util::log("wallet: %s %s %lld: %u item(s) [%s], stack %lld -> %lld; game cash %lld bank %lld stash %lld total %lld; HUD message %s",
              isWallet ? "wallet" : (bucket == Bucket::Bank ? "bank" : "stash"), absolute ? "set" : "add", static_cast<long long>(v), scan.count,
              stacks.c_str(), static_cast<long long>(qty), static_cast<long long>(newQty), static_cast<long long>(cash), static_cast<long long>(bank),
              static_cast<long long>(stash), static_cast<long long>(total), hud ? "posted" : "not posted");
    if ((isWallet || bucket == Bucket::Bank) && after != target) util::log("wallet: the game reports %lld, not the %lld that was written", static_cast<long long>(after), static_cast<long long>(target));
    return Result::Ok;
}
}  // namespace

bool supported(std::string* why) {
    if (g_faulted) {
        if (why) *why = "switched off after a fault";
        return false;
    }
    const bool ok = check();
    if (!ok && why) *why = g_why;
    return ok;
}

Result read(int64_t* cash) {
    if (g_faulted) return Result::Faulted;
    if (!check()) return Result::Unsupported;
    int64_t v = 0;
    uint64_t ped = 0;
    if (!guardedPed(&ped)) return Result::NoPlayer;
    if (!guardedBalance(kCashRva, &v)) return faulted("the balance getter");
    if (cash) *cash = v;
    return Result::Ok;
}

Result readBucket(Bucket bucket, int64_t* quantity, int* stacks) {
    if (g_faulted) return Result::Faulted;
    if (!check()) return Result::Unsupported;
    uint64_t ped = 0;
    if (!guardedPed(&ped)) return Result::NoPlayer;
    Scan scan{};
    scan.lookup = reinterpret_cast<ItemLookupFn>(g_base + kItemLookupRva);
    const int walked = guardedCollect(ped, kBucketHash[int(bucket)], &scan);
    if (walked == 3) return faulted("the inventory walk");
    if (walked != 0) return Result::NotReady;
    if (stacks) *stacks = static_cast<int>(scan.count);
    if (scan.count == 0) return Result::NoCashItem;
    uint64_t def = 0;
    uint32_t type = 0;
    int64_t qty = 0;
    if (!peek(scan.items[0] + kDefOff, &def, 8) || !def || !peek(def + kDefHashOff, &type, 4) || type != kMoneyItem ||
        !peek(scan.items[0] + kQtyOff, &qty, 8) || qty < 0)
        return Result::Invalid;
    if (quantity) *quantity = qty;
    return Result::Ok;
}

// Diagnostic: the cash stacks of any currency container, by the hash of its name (PATHSET_PLAYER_CURRENCY[_X]). Invalid: the game has no
// such container; NoCashItem: it has one and it is empty. Nothing is written.
Result probe(uint32_t bucketHash, std::vector<int64_t>* stacks) {
    if (g_faulted) return Result::Faulted;
    if (!check()) return Result::Unsupported;
    uint64_t ped = 0;
    if (!guardedPed(&ped)) return Result::NoPlayer;
    Scan scan{};
    scan.lookup = reinterpret_cast<ItemLookupFn>(g_base + kItemLookupRva);
    const int walked = guardedCollect(ped, bucketHash, &scan);
    if (walked == 3) return faulted("the inventory walk");
    if (walked == 2) return Result::Invalid;
    if (walked != 0) return Result::NotReady;
    if (stacks) stacks->clear();
    if (scan.count == 0) return Result::NoCashItem;
    for (uint32_t k = 0; k < scan.count; ++k) {
        int64_t qty = -1;
        peek(scan.items[k] + kQtyOff, &qty, 8);
        if (stacks) stacks->push_back(qty);
    }
    return Result::Ok;
}

// The save's cash limits, read live from the limits table the cash items share (item->[+0x38]->[+0x40]). On a save
// early in the story (found 2026-12-09, again 2026-12-11) it holds +0x60 = 100,000, +0xA0 = 20,000 (pocket cash),
// +0xF0 = 100,000, +0x110 = 1,000,000. +0x60 is the BuckMe account's limit: the app shows "Limit $100K" on that save
// (screenshot, 2026-12-11), and a payment above it is paid as $1. +0x110 is not the account's limit (maybe the top tier).
// Menyoo DX12 (3.7.0 to 4.0.1 notes) found the limits change by chapter (Ch1 to Ch4), so nothing here is fixed: each
// is read each time, and the whole table is logged when it changes, so a later chapter shows which slots grow.
// A slot that can't be read or looks wrong is 0 (the callers then use kWalletCap / kBuckMeCap).
// The raw table, under SEH (no C++ objects here). False: not readable.
bool guardedLimitsTable(uint64_t ped, int32_t* raw, size_t bytes) {
    __try {
        Scan scan{};
        scan.lookup = reinterpret_cast<ItemLookupFn>(g_base + kItemLookupRva);
        if (guardedCollect(ped, 0x545AA73Au, &scan) != 0 || scan.count == 0) return false;
        uint64_t idef = 0, table = 0;
        if (!peek(scan.items[0] + 0x38, &idef, 8) || !idef || !peek(idef + 0x40, &table, 8) || !table) return false;
        return peek(table + 0x40, raw, bytes);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
Limits limits() {
    Limits l;
    if (g_faulted || !check()) return l;
    uint64_t ped = 0;
    if (!guardedPed(&ped)) return l;
    int32_t raw[0x48] = {};  // +0x40 .. +0x160, 4 bytes each
    const bool got = guardedLimitsTable(ped, raw, sizeof raw);
    if (!got) return l;
    auto at = [&](int off) { return int64_t(raw[(off - 0x40) / 4]); };
    auto sane = [](int64_t v) { return v >= 1000 && v <= 2000000000LL ? v : int64_t(0); };
    l.pocket = sane(at(0xA0));
    l.bank = sane(at(0x60));  // the BuckMe app's "Limit"
    static int32_t last[0x48] = {};
    static bool logged = false;
    if (!logged || memcmp(last, raw, sizeof raw) != 0) {
        logged = true;
        memcpy(last, raw, sizeof raw);
        util::log("cash limits on this save: pocket %lld (+0xA0), BuckMe %lld (+0x60); +0xF0 = %d, +0x110 = %d",
                  (long long)l.pocket, (long long)l.bank, raw[(0xF0 - 0x40) / 4], raw[(0x110 - 0x40) / 4]);
        std::string row;
        for (int i = 0; i < 0x48; ++i) {
            if (!raw[i]) continue;
            row += util::fmt(" +%X=%d", 0x40 + i * 4, raw[i]);
        }
        util::log("cash limits table (non-zero int32 slots):%s", row.c_str());
    }
    return l;
}
// Model Swap Watch: the game's own path from a ped to its inventory ID, read from _INVENTORY_GET_INVENTORY_ID_FROM_PED's
// code (handler game+3E8A2D0 -> 3EA8150, 2026-12-11): the ped's 16-byte handle -> its script object (526E340, which
// checks it's a ped), whose +0x9C is a 32-bit handle -> the physical object (50AB0D0, the one guardedPed uses), whose
// second virtual function returns the inventory ID. Each step is read back here; nothing is written.
constexpr uint64_t kScriptObjRva = 0x0526E340, kInvIdOfRva = 0x03EA8150;
const uint8_t kScriptObjSig[12] = {0x56, 0x48, 0x83, 0xEC, 0x20, 0xE8, 0x86, 0x8F, 0x1C, 0xFB, 0x48, 0x85};
const uint8_t kInvIdOfSig[12] = {0x48, 0x83, 0xEC, 0x38, 0x48, 0x8B, 0x01, 0x48, 0x8B, 0x49, 0x08, 0x48};
using ScriptObjFn = uint64_t(__fastcall*)(const void* guid);
using InvIdOfFn = int32_t(__fastcall*)(const void* guid);
bool guardedPedLink(const uint64_t guid[2], PedLink* o) {
    __try {
        alignas(16) uint64_t g[2] = {guid[0], guid[1]};
        o->script = reinterpret_cast<ScriptObjFn>(g_base + kScriptObjRva)(g);
        if (!o->script) return false;
        if (!peek(o->script + 0x9C, &o->handle, 4) || !o->handle) return true;
        o->phys = reinterpret_cast<EntityFn>(g_base + kEntityFromHandleRva)(o->handle);
        if (o->phys) {
            peek(o->phys, &o->vtbl, 8);
            if (o->vtbl) peek(o->vtbl + 8, &o->vfn1, 8);
            peek(o->phys + 8, &o->at8, 4);
        }
        alignas(16) uint64_t g2[2] = {guid[0], guid[1]};
        o->invId = reinterpret_cast<InvIdOfFn>(g_base + kInvIdOfRva)(g2);
        o->ok = true;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool pedLink(uint64_t a, uint64_t b, PedLink* out) {
    *out = PedLink{};
    if (g_faulted || !check()) return false;
    uint8_t x[12], y[12];
    if (!peek(g_base + kScriptObjRva, x, 12) || memcmp(x, kScriptObjSig, 12) != 0 || !peek(g_base + kInvIdOfRva, y, 12) ||
        memcmp(y, kInvIdOfSig, 12) != 0) {
        util::log("swap watch: the game's ped-to-inventory code isn't the expected one: not read");
        return false;
    }
    const uint64_t guid[2] = {a, b};
    return guardedPedLink(guid, out);
}
uint64_t gameBase() { return check() ? g_base : 0; }

// ---- Model Changer: the model uses the story character's inventory (2026-12-11, learned from Menyoo DX12's swap) ----
// A ped's money, weapons and items hang off its inventory owner: the object at entry+0x18 of its 32-bit handle's entry in
// the game's handle table (game+50AB0F0 finds the entry; 50AB0D0 returns entry+0x18), whose +8 is the inventory ID
// (0xC0000003 Jason, 0xC0000002 Lucia; a new ped gets 0xC0000001, empty). Menyoo's model pointed its entry at Jason's
// object, and kept his money, weapons and items (Model Swap Watch, in game). linkInventory does the same and returns
// what it replaced; unlinkInventory puts it back. It must be put back before the model is deleted: the game would
// otherwise tear down the story character's inventory owner with it.
constexpr uint64_t kHandleEntryRva = 0x050AB0F0;
const uint8_t kHandleEntrySig[12] = {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D, 0x00, 0x00, 0x06, 0x00};
using HandleEntryFn = uint64_t(__fastcall*)(uint32_t handle);
bool guardedEntry(uint32_t handle, uint64_t* out) {
    __try {
        *out = reinterpret_cast<HandleEntryFn>(g_base + kHandleEntryRva)(handle);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *out = 0;
        return false;
    }
}
bool guardedSwap(uint64_t where, uint64_t expect, uint64_t value) {
    __try {
        auto* slot = reinterpret_cast<volatile uint64_t*>(where);
        if (*slot != expect) return false;
        *slot = value;
        return *slot == value;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool entryCodeOk() {
    uint8_t b[12];
    return check() && peek(g_base + kHandleEntryRva, b, 12) && memcmp(b, kHandleEntrySig, 12) == 0;
}
// The inventory owner's "AI" flag (2026-12-11, from the reload's refill check game+14F2070 on owner+0x190): an encoded
// bit in the bytes at owner+0x44C (value) and +0x44D (key). x = b44C ^ rol8(b44D, 1); the flag is bit k of x, where
// s = (rol8(b44D, 1) & 3) + 5 and k = (8 - (4 + s) % 8) % 8; set: a player's inventory (reloads use the reserve), clear: an AI
// ped's (reloads give the rounds back, the wheel shows "+"). Jason in play: D1/17 (set); after Menyoo's swap 2B/6A (set);
// after ours AB/6A (clear: the game marks the ped you leave as AI when control moves, and the model inherited it).
uint8_t rol8(uint8_t v, int n) { n &= 7; return uint8_t((v << n) | (v >> ((8 - n) & 7))); }
bool ownerIsPlayer(uint8_t b44c, uint8_t b44d, int* bit) {
    const uint8_t key = rol8(b44d, 1);
    const int s = (key & 3) + 5, k = (8 - (4 + s) % 8) % 8;
    if (bit) *bit = k;
    return ((b44c ^ key) >> k) & 1;
}
// Marks the owner as a player's inventory, the game's encoding kept (only the flag's bit changes). True if it is one now.
bool markOwnerPlayer(uint64_t owner) {
    uint8_t b[2] = {};
    if (!peek(owner + 0x44C, b, 2)) return false;
    int k = 0;
    if (ownerIsPlayer(b[0], b[1], &k)) return true;
    const uint8_t now = uint8_t(b[0] ^ (1u << k));
    if (!writable(owner + 0x44C, 1)) return false;
    __try {
        *reinterpret_cast<volatile uint8_t*>(owner + 0x44C) = now;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    uint8_t c[2] = {};
    const bool ok = peek(owner + 0x44C, c, 2) && ownerIsPlayer(c[0], c[1], nullptr);
    util::log("inventory link: the owner was marked as an AI ped's (%02X/%02X): now %02X/%02X, %s", b[0], b[1], c[0], c[1],
              ok ? "a player's" : "NOT a player's");
    return ok;
}
bool linkInventory(uint64_t ma, uint64_t mb, uint64_t oa, uint64_t ob, InvLink* out) {
    *out = InvLink{};
    if (g_faulted || !entryCodeOk()) { util::log("inventory link: the game's handle code isn't the expected one: not linked"); return false; }
    PedLink m, o;
    if (!pedLink(ma, mb, &m) || !m.ok || !m.handle || !m.phys) { util::log("inventory link: the model's objects can't be read"); return false; }
    if (!pedLink(oa, ob, &o) || !o.ok || !o.phys) { util::log("inventory link: the story character's objects can't be read"); return false; }
    if (m.phys == o.phys) { util::log("inventory link: already linked"); return false; }
    uint64_t entry = 0;
    if (!guardedEntry(m.handle, &entry) || !entry || !writable(entry + 0x18, 8)) { util::log("inventory link: the model's handle entry can't be reached"); return false; }
    uint64_t now = 0;
    if (!peek(entry + 0x18, &now, 8) || now != m.phys) { util::log("inventory link: the model's entry doesn't hold its own object"); return false; }
    if (!guardedSwap(entry + 0x18, m.phys, o.phys)) { util::log("inventory link: the write didn't hold"); return false; }
    out->entry = entry, out->own = m.phys, out->story = o.phys, out->handle = m.handle;
    // The other half (Menyoo's swap, compared field by field 2026-12-11): the owner's +0x130 points back at the script
    // object of the ped that uses it (Lucia's owner: Lucia's; after Menyoo's swap, Jason's owner: the model's). Without it
    // the game treats the model's guns as an NPC's: unlimited ammo, the wheel shows "+" instead of the reserve.
    out->storyScript = o.script, out->modelScript = m.script;
    uint64_t back = 0;
    if (peek(o.phys + 0x130, &back, 8) && back == o.script && writable(o.phys + 0x130, 8) && guardedSwap(o.phys + 0x130, o.script, m.script))
        out->back = true;
    else
        util::log("inventory link: the owner's back-pointer (+130 = %llX) isn't the story character's script object %llX: left alone",
                  (unsigned long long)back, (unsigned long long)o.script);
    markOwnerPlayer(o.phys);  // the model's guns use the reserve on reload, as the story character's do
    PedLink after;
    pedLink(ma, mb, &after);
    util::log("inventory link: model handle %08X entry %llX now uses the story character's inventory owner %llX (was its own %llX); "
              "inventory %08X -> %08X; owner's back-pointer %s", m.handle, (unsigned long long)entry, (unsigned long long)o.phys, (unsigned long long)m.phys,
              (unsigned)m.invId, (unsigned)after.invId, out->back ? "now the model" : "unchanged");
    return true;
}
// What the model's entry points at now: 0 can't be read, else the object (compare with own / story).
uint64_t linkTarget(const InvLink& l) {
    if (!l.entry || g_faulted || !entryCodeOk()) return 0;
    uint64_t entry = 0, now = 0;
    if (!guardedEntry(l.handle, &entry) || entry != l.entry) return 0;
    return peek(entry + 0x18, &now, 8) ? now : 0;
}
// Model Swap Watch: a ped's handle entry address (0 if unknown). Read only.
uint64_t handleEntry(uint32_t handle) {
    if (!handle || g_faulted || !entryCodeOk()) return 0;
    uint64_t e = 0;
    return guardedEntry(handle, &e) ? e : 0;
}
// Model Swap Watch: `n` bytes at `addr` (VirtualQuery checked). Read only.
bool readBytes(uint64_t addr, void* out, size_t n) { return addr && peek(addr, out, n); }
bool unlinkInventory(const InvLink& l) {
    if (!l.entry) return true;
    if (g_faulted || !entryCodeOk()) return false;
    if (l.back) {  // the owner's back-pointer first: the story character's own script object again
        uint64_t b = 0;
        if (peek(l.story + 0x130, &b, 8) && b == l.modelScript && writable(l.story + 0x130, 8) && guardedSwap(l.story + 0x130, l.modelScript, l.storyScript))
            util::log("inventory link: the owner's back-pointer is the story character's again");
        else
            util::log("inventory link: the owner's back-pointer holds %llX, not the model's script object: left alone", (unsigned long long)b);
    }
    uint64_t entry = 0;
    if (!guardedEntry(l.handle, &entry) || entry != l.entry || !writable(entry + 0x18, 8)) {
        util::log("inventory link: the model's handle entry moved or is gone: nothing put back");
        return false;
    }
    uint64_t now = 0;
    peek(entry + 0x18, &now, 8);
    if (now == l.own) {
        util::log("inventory link: model handle %08X already had its own inventory owner back (the game put it back)", l.handle);
        return true;
    }
    if (!guardedSwap(entry + 0x18, l.story, l.own)) {
        util::log("inventory link: the entry holds %llX, not the story character's owner %llX nor the model's own %llX: nothing put back",
                  (unsigned long long)now, (unsigned long long)l.story, (unsigned long long)l.own);
        return false;
    }
    util::log("inventory link: model handle %08X has its own inventory owner %llX back", l.handle, (unsigned long long)l.own);
    return true;
}

// Model Swap Watch (swapwatch.cpp): the controlled ped's object and its first `n` bytes, read only (VirtualQuery checks
// every page first). False when there's no player ped or the memory can't be read.
bool playerPedBytes(uint64_t* addr, void* out, size_t n) {
    *addr = 0;
    if (g_faulted || !check()) return false;
    uint64_t ped = 0;
    if (!guardedPed(&ped) || !ped) return false;
    *addr = ped;
    return peek(ped, out, n);
}
int64_t bankLimit() { return limits().bank; }
int64_t pocketCap() { const int64_t v = limits().pocket; return v ? v : kWalletCap; }
int64_t bankCap() { const int64_t v = limits().bank; return v ? v : kBuckMeCap; }

Result balances(int64_t out[4]) {
    if (g_faulted) return Result::Faulted;
    if (!check()) return Result::Unsupported;
    static const uint64_t kRvas[4] = {kCashRva, kBankRva, kStashRva, kTotalRva};
    for (int i = 0; i < 4; ++i) {
        out[i] = 0;
        if (!guardedBalance(kRvas[i], &out[i])) return faulted("the balance getter");
    }
    return Result::Ok;
}

Result add(int64_t amount, int64_t* before, int64_t* after, Bucket bucket) { return apply(bucket, false, amount, before, after); }
Result set(int64_t value, int64_t* before, int64_t* after, Bucket bucket) { return apply(bucket, true, value, before, after); }
Result planSet(int64_t value, std::vector<Take>* plan, int64_t* before, Bucket bucket) { return apply(bucket, true, value, before, nullptr, plan); }

#else  // the simulator, and builds that aren't MSVC: nothing to call
bool supported(std::string* why) {
    if (why) *why = "needs the MSVC build on Windows";
    return false;
}
Result readBucket(Bucket, int64_t*, int*) { return Result::Unsupported; }
Result probe(uint32_t, std::vector<int64_t>*) { return Result::Unsupported; }
int64_t bankLimit() { return 0; }
bool playerPedBytes(uint64_t* addr, void*, size_t) { *addr = 0; return false; }
bool pedLink(uint64_t, uint64_t, PedLink* out) { *out = PedLink{}; return false; }
uint64_t gameBase() { return 0; }
bool linkInventory(uint64_t, uint64_t, uint64_t, uint64_t, InvLink* out) { *out = InvLink{}; return false; }
bool unlinkInventory(const InvLink&) { return true; }
uint64_t linkTarget(const InvLink&) { return 0; }
uint64_t handleEntry(uint32_t) { return 0; }
bool readBytes(uint64_t, void*, size_t) { return false; }
Limits limits() { return Limits{}; }
int64_t pocketCap() { return kWalletCap; }
int64_t bankCap() { return kBuckMeCap; }
Result balances(int64_t*) { return Result::Unsupported; }
Result read(int64_t*) { return Result::Unsupported; }
Result add(int64_t, int64_t*, int64_t*, Bucket) { return Result::Unsupported; }
Result set(int64_t, int64_t*, int64_t*, Bucket) { return Result::Unsupported; }
Result planSet(int64_t, std::vector<Take>*, int64_t*, Bucket) { return Result::Unsupported; }
#endif


}  // namespace wallet
