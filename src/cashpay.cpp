// Money paid by the game itself, the way Menyoo does it: BuckMe gets a payment from "Unknown" (notice, instant HUD,
// app entry); pocket cash gets the game's "give this character cash" (cash sound, counter pops up). Both tested in game.
//
// Found on build 1.0.2.1 (research\cash\NOTICE.md):
//   02EDE700()                         -> the player's inventory manager (reads the player record at 0AB56E38)
//   01BDFA40(manager, u32* handle, params*, u8* flags)  creates and submits a payment transaction (object class 06394160)
// Params (class 0670ED20, 0x40 bytes), copied from real payments (identical every time):
//   +08 u64 0x74B31BE3_00000000, +10 u32 definition 644AFCBE, +14 u8 1, +18 u32 652BB85A, +1C u32 0,
//   +20/+24/+28 list of 12-byte entries {u32 64C35A35, float amount, u32 0}, +30/+34/+38 list of u32 (empty).
// The amount is a float: whole dollars are exact up to 2^24, so larger amounts go as several payments.
#include "kerosene.h"
#include <windows.h>
#include <cstdint>
#include <cstring>

namespace cashpay {
namespace {
constexpr uint64_t kManagerRva = 0x02EDE700, kSubmitRva = 0x01BDFA40, kParamsVtRva = 0x0670ED20;
constexpr uint32_t kBankEntry = 0x64C35A35u;   // the entry real BuckMe payments carry
constexpr int64_t kChunk = 16000000;            // below 2^24, so the float holds it exactly
const uint8_t kSubmitSig[] = {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x4D, 0x89, 0xCE};
const uint8_t kManagerSig[] = {0x48, 0x8B, 0x05, 0x31, 0x87, 0xC7, 0x07, 0x48};

struct Entry {
    uint32_t hash;
    float amount;
    uint32_t zero;
};
static_assert(sizeof(Entry) == 12, "entry size");

uint64_t g_base = 0;
int g_ok = 0;  // 0 unchecked, 1 ok, -1 not this build

bool ready() {
    if (g_ok) return g_ok > 0;
    g_ok = -1;
    g_base = reinterpret_cast<uint64_t>(getGameBase());
    if (!g_base) return false;
    __try {
        if (memcmp(reinterpret_cast<void*>(g_base + kSubmitRva), kSubmitSig, sizeof kSubmitSig) != 0 ||
            memcmp(reinterpret_cast<void*>(g_base + kManagerRva), kManagerSig, sizeof kManagerSig) != 0) {
            util::log("cash pay: the game's payment code isn't the expected one (not build 1.0.2.1?)");
            return false;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    g_ok = 1;
    return true;
}

struct Kind { uint64_t head8; uint32_t definition; uint8_t set; uint32_t f18; };
// BuckMe: copied from real payments. Pocket cash: the game's "give a ped cash" (0333C930), which for a ped with an
// inventory pays definition BC9403C8 / E9458527 instead of the old 16-bit ped money field.
const Kind kBuckMe = {0x74B31BE300000000ull, 0x644AFCBEu, 1, 0x652BB85Au};
const Kind kPocket = {0, 0xBC9403C8u, 0, 0xE9458527u};

bool submit(const Kind& k, uint32_t entryHash, int64_t amount) {
    __try {
        const uint64_t mgr = reinterpret_cast<uint64_t(__fastcall*)()>(g_base + kManagerRva)();
        if (!mgr) { util::log("cash pay: no inventory manager (no player?)"); return false; }
        Entry e = {entryHash, static_cast<float>(amount), 0};
        alignas(16) uint8_t p[0x40] = {};
        *reinterpret_cast<uint64_t*>(p + 0x00) = g_base + kParamsVtRva;
        *reinterpret_cast<uint64_t*>(p + 0x08) = k.head8;
        *reinterpret_cast<uint32_t*>(p + 0x10) = k.definition;
        p[0x14] = k.set;
        *reinterpret_cast<uint32_t*>(p + 0x18) = k.f18;
        *reinterpret_cast<uint32_t*>(p + 0x20) = 1;  // capacity
        *reinterpret_cast<uint32_t*>(p + 0x24) = 1;  // count
        *reinterpret_cast<Entry**>(p + 0x28) = &e;
        uint32_t handle = 0;
        uint8_t flags = 0;  // the game's wrapper adds 2
        reinterpret_cast<void(__fastcall*)(uint64_t, uint32_t*, void*, uint8_t*)>(g_base + kSubmitRva)(mgr, &handle, p, &flags);
        util::log("cash pay: submitted $%lld (definition %08X), handle %08X", (long long)amount, k.definition, handle);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        util::log("cash pay: the game's payment call faulted");
        return false;
    }
}

bool pay(const Kind& k, uint32_t entryHash, int64_t amount) {
    if (amount <= 0 || !ready()) return false;
    while (amount > 0) {
        const int64_t part = amount > kChunk ? kChunk : amount;
        if (!submit(k, entryHash, part)) return false;
        amount -= part;
    }
    return true;
}
}  // namespace

bool supported() { return ready(); }
// The game's own "remove N from this item stack" (01 14A4C0, what Menyoo's removals go through): builds a transaction of
// class 06393C80 (params 066E4B30: definition 8F86DE4F, the item's 16-byte id, the quantity, the item type) and submits it,
// so the game shows the red "- $X" with the account's icon. The 16-byte id is the item record's +0x20 (as 02EC0C50 passes it).
bool removeStack(uint64_t item, int64_t qty) {
    if (!item || qty <= 0 || !ready()) return false;
    __try {
        static const uint8_t kSig[] = {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x58, 0x48, 0x89, 0xCF};
        if (memcmp(reinterpret_cast<void*>(g_base + 0x0114A4C0), kSig, sizeof kSig) != 0) { util::log("cash pay: unexpected code at 0114A4C0"); return false; }
        const uint64_t mgr = reinterpret_cast<uint64_t(__fastcall*)()>(g_base + kManagerRva)();
        if (!mgr) return false;
        alignas(16) uint8_t id[16];
        memcpy(id, reinterpret_cast<const void*>(item + 0x20), 16);
        uint32_t handle = 0;
        reinterpret_cast<void(__fastcall*)(uint64_t, uint32_t*, const void*, int64_t, uint32_t)>(g_base + 0x0114A4C0)(mgr, &handle, id, qty, 0x8F86DE4Fu);
        util::log("cash pay: removal of %lld from stack %08X%08X submitted, handle %08X", (long long)qty,
                  *reinterpret_cast<uint32_t*>(id + 12), *reinterpret_cast<uint32_t*>(id + 8), handle);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        util::log("cash pay: the game's removal faulted");
        return false;
    }
}
bool buckMe(int64_t amount) { return pay(kBuckMe, kBankEntry, amount); }
bool pocket(int64_t amount) { return pay(kPocket, kBankEntry, amount); }
}  // namespace cashpay
