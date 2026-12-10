// BuckMe payments made by the game itself: the money arrives the way a real payment does, with the notice, the instant
// HUD update and an entry from "Unknown" in the BuckMe app (the same result Menyoo shows).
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
constexpr uint32_t kCashItem = 0x7C407083u;    // joaat("CURRENCY_CASH"), the pocket cash item (test only)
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

bool submit(uint32_t entryHash, int64_t amount) {
    __try {
        const uint64_t mgr = reinterpret_cast<uint64_t(__fastcall*)()>(g_base + kManagerRva)();
        if (!mgr) { util::log("cash pay: no inventory manager (no player?)"); return false; }
        Entry e = {entryHash, static_cast<float>(amount), 0};
        alignas(16) uint8_t p[0x40] = {};
        *reinterpret_cast<uint64_t*>(p + 0x00) = g_base + kParamsVtRva;
        *reinterpret_cast<uint64_t*>(p + 0x08) = 0x74B31BE300000000ull;
        *reinterpret_cast<uint32_t*>(p + 0x10) = 0x644AFCBEu;
        p[0x14] = 1;
        *reinterpret_cast<uint32_t*>(p + 0x18) = 0x652BB85Au;
        *reinterpret_cast<uint32_t*>(p + 0x20) = 1;  // capacity
        *reinterpret_cast<uint32_t*>(p + 0x24) = 1;  // count
        *reinterpret_cast<Entry**>(p + 0x28) = &e;
        uint32_t handle = 0;
        uint8_t flags = 0;  // the game's wrapper adds 2
        reinterpret_cast<void(__fastcall*)(uint64_t, uint32_t*, void*, uint8_t*)>(g_base + kSubmitRva)(mgr, &handle, p, &flags);
        util::log("cash pay: submitted $%lld (entry %08X), handle %08X", (long long)amount, entryHash, handle);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        util::log("cash pay: the game's payment call faulted");
        return false;
    }
}

bool pay(uint32_t entryHash, int64_t amount) {
    if (amount <= 0 || !ready()) return false;
    while (amount > 0) {
        const int64_t part = amount > kChunk ? kChunk : amount;
        if (!submit(entryHash, part)) return false;
        amount -= part;
    }
    return true;
}
}  // namespace

bool supported() { return ready(); }
bool buckMe(int64_t amount) { return pay(kBankEntry, amount); }
bool pocketTest(int64_t amount) { return pay(kCashItem, amount); }
}  // namespace cashpay
