// Kerosene - extras: nitro (infinite / restore), clean character, the three buffs with a full restore,
// and the in-hand item spawner (Apple, Protein Bar, Protein Shake, Raine Water).
// Added on top of Kerosene 0.10.0-alpha. Natives are called by id through vh::invoke where the SDK has no wrapper.
#include "kerosene.h"

#include <cstring>

namespace extras {
namespace {

// natives the SDK header has no wrapper for (ids from the GTA VI native table, game build 1.0.2.1)
constexpr uint64_t N_SET_NITROUS_LEVEL   = 0xF8608BD96BB7A1E7ull;  // (vehicle, float level)
constexpr uint64_t N_HEALTH_BOOST        = 0xB47AFE1F79A7F3ABull;  // (ped, bool, bool)
constexpr uint64_t N_STAMINA_BOOST       = 0x5C7300FDB87C96D6ull;  // (ped, bool, bool)
constexpr uint64_t N_SPECIAL_BOOST       = 0x21568C7116B0B85Bull;  // (ped, bool, bool)   (Focus)
constexpr uint64_t N_SET_SPECIAL_METER   = 0x74C5D2DAF356C98Eull;  // (ped, int, float)
constexpr uint64_t N_START_ITEM_INTERACT = 0xABA16E88DDC31078ull;  // (ped, record*) -> bool
constexpr uint64_t N_CLEAR_ITEM_INTERACT = 0x32E3EBB80583BA39ull;  // (ped, bool, bool, bool) -> handle

constexpr uint64_t N_DISABLE_CONTROL_ACTION = 0xF863094301664992ull;  // (group, control hash, bool disable)
constexpr uint64_t N_SET_PLAYER_CONTROL   = 0xD9EE36D7A7D55161ull;  // (player, bool hasControl, int flags)
constexpr uint64_t N_IS_PLAYER_CONTROL_ON = 0xBF3072E0CFFAE89Eull;  // (player) -> bool

bool g_muted = false;  // we switched the player's control off (menu open + Mute Game Input): so we switch it back
bool g_infiniteBoost = false;
double g_nextBoost = 0;

// ---------------------------------------------------------------------------------------------
//  vehicle: boost (nitro)
// ---------------------------------------------------------------------------------------------
void fillBoost(const Vehicle& v) { vh::invoke<void>(N_SET_NITROUS_LEVEL, v, 1.0f); }

void restoreBoost() {
    Vehicle v = game::vehicle();
    if (!v.valid()) { util::notify("Get in a vehicle first"); return; }
    fillBoost(v);
    util::notify("Boost restored");
}

// ---------------------------------------------------------------------------------------------
//  player: clean, buffs, full restore
// ---------------------------------------------------------------------------------------------
void cleanCharacter() {
    Ped p = game::me();
    if (!p.valid()) return;
    PED::CLEAR_PED_BLOOD_DAMAGE(p);
    PED::CLEAR_PED_ENV_DIRT(p);
    PED::CLEAR_PED_WETNESS(p);
    util::notify("Character cleaned");
}

void fullRestore(const Ped& p) {
    ENTITY::SET_ENTITY_HEALTH(p, ENTITY::GET_ENTITY_MAX_HEALTH(p, FALSE), Entity{}, FALSE, FALSE);
    for (int i = 0; i < 6; ++i) {  // the six per-ped vitals {current, max}
        float mx = PED::VI_GET_PED_VITAL_MAX(p, i);
        if (mx > 0) PED::VI_SET_PED_VITAL(p, mx, i);
    }
    const float ms = PED::_GET_PED_MAX_STAMINA(p);
    if (ms > 0) PED::_RESTORE_PED_STAMINA(p, ms);
    vh::invoke<void>(N_SET_SPECIAL_METER, p, 0, 100000.0f);  // Focus: the game clamps this to the real maximum
}

void buffsAndRestore() {
    Ped p = game::me();
    if (!p.valid()) return;
    vh::invoke<void>(N_HEALTH_BOOST, p, true, true);
    vh::invoke<void>(N_STAMINA_BOOST, p, true, true);
    vh::invoke<void>(N_SPECIAL_BOOST, p, true, true);
    fullRestore(p);
    util::notify("Buffs on, health, stamina and focus restored");
}

void restoreOnly() {
    Ped p = game::me();
    if (!p.valid()) return;
    fullRestore(p);
    util::notify("Health, stamina and focus restored");
}

// ---------------------------------------------------------------------------------------------
//  item spawner (from the VISE item_spawner.luau; same record, same keys)
// ---------------------------------------------------------------------------------------------
const char* kCapturedHex =
    "ad6fa25400000000ffffffff66ae00bf0000000000000000293aa40e1bd207800000000000000000000080bf000080bf000000000000000000000001010101000101000000000000000000000000000000000000000000000000000000000000293aa40e1bd20780f00f5c8402000000050000000000000066ae00bf7dc06bc7ad6fa25400000000ffffffff66ae00bf000000000000000000000000000000000000000000000000000080bf000080bf0000000000000000000000010101010001010000000000000000000000000000000000000000000000000000000000000100000000000000040000000000000002000000000000001000000000000000080000000000000020000000000000004000000000000000ad6fa25436a6c152a332930100000000293aa40e1bd20780b6a7eefd000000000000000000000000ad6fa25436a6c152a332930100000000293aa40e1bd20780b6a7eefd000000000000000000000000293aa40e1bd20780000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000";
constexpr uint32_t kCapturedItem = 0x54A26FAD;

struct Item {
    const char* name;
    uint32_t item;       // item hash: identity, name, effects
    uint32_t key;        // interaction key: the whole model / animation sequence
    uint32_t propLo, propHi;  // model override (0,0: the key's own model)
    uint32_t holdKey;    // 0: none; otherwise the state it returns to when the sequence ends (then the leftover is thrown away)
    const char* desc;
};
const Item kItems[] = {
    {"Apple",         0x4406FED0, 0x17B188B6, 0, 0,                    0x7DACC751, "An apple in your hand, eaten at once with its buff. The core is thrown away."},
    {"Protein Bar",   0x918F1678, 0xAA60221A, 0x931F8C1C, 0x19974147,  0,          "A protein bar that unwraps and eats itself, with its buff."},
    {"Protein Shake", 0x559C7B9F, 0xB2FAAC4A, 0x6FC946FF, 0x2B38A951,  0xA74F8640, "A protein shake, drunk at once with its buff. The empty bottle is thrown away."},
    {"Raine Water",   0xB71C4296, 0xB2FAAC4A, 0x0EA43A29, 0x8007D21B,  0xA74F8640, "A bottle of Raine water, drunk at once with its buff. The empty bottle is thrown away."},
};

int hexNib(char c) { return c <= '9' ? c - '0' : c - 'a' + 10; }

void makeRecord(const Item& it, uint8_t rec[512]) {
    for (int i = 0; i < 512; ++i) rec[i] = uint8_t(hexNib(kCapturedHex[i * 2]) * 16 + hexNib(kCapturedHex[i * 2 + 1]));
    uint32_t* w = reinterpret_cast<uint32_t*>(rec);
    for (int i = 0; i < 128; ++i) if (w[i] == kCapturedItem) w[i] = it.item;
    for (int i = 0; i < 127; ++i) {
        if (w[i] == 0x0EA43A29u && w[i + 1] == 0x8007D21Bu) { w[i] = it.propLo; w[i + 1] = it.propHi; }
        else if (w[i] == 0x52C1A636u && w[i + 1] == 0x019332A3u) { w[i] = 0; w[i + 1] = 0; }
    }
    w[1] = it.key;   // +0x04
    w[3] = 0;        // +0x0C
}

void spawnItem(const Item& it) {
    Ped p = game::me();
    if (!p.valid()) return;
    if (game::vehicle().valid()) { util::notify("Get out of the vehicle first"); return; }
    static uint8_t rec[512];  // outlives the call (the game may keep reading it)
    makeRecord(it, rec);
    const bool ok = vh::invoke<bool>(N_START_ITEM_INTERACT, p, static_cast<void*>(rec));
    util::log("items: %s item=%08X key=%08X ok=%d", it.name, it.item, it.key, ok ? 1 : 0);
    if (!it.holdKey) return;
    // wait until the sequence has ended (state back at the hold key and stable), then clear it: that throws the leftover away
    int t = 0, stable = 0;
    bool seenOther = false;
    while (t < 25000) {
        WAIT(100); t += 100;
        Ped now = game::me();
        if (!now.valid() || now != p) return;  // switched character
        const uint32_t st = TASK::GET_ITEM_INTERACTION_STATE(p);
        if (st != it.holdKey) { seenOther = true; stable = 0; }
        else if (seenOther || t > 4000) { stable += 100; if (stable >= 600) break; }
    }
    vh::invoke<Entity>(N_CLEAR_ITEM_INTERACT, p, false, false, false);
    util::log("items: %s cleanup after %d ms", it.name, t);
}

}  // namespace

void playerRows(ui::Menu& m) {
    m.action("Clean Character", "Clears all dirt, blood, bruises and wetness from your character.", [] { cleanCharacter(); })
     .action("Buffs & Full Restore", "Switches on the Health, Stamina and Focus buffs that food and drink give, and refills health, stamina and focus.", [] { buffsAndRestore(); })
     .action("Full Restore Only", "Refills health, stamina and focus without the buffs.", [] { restoreOnly(); });
}

void vehicleRows(ui::Menu& m) {
    m.toggle("Infinite Boost", &g_infiniteBoost, "Keeps the nitro boost of the vehicle you're in full.")
     .action("Restore Boost", "Refills the nitro boost of the vehicle you're in.", [] { restoreBoost(); });
}

int buildItems() {
    int id = ui::create("Item Spawner");
    for (const Item& it : kItems) {
        const Item* ip = &it;
        ui::get(id).action(it.name, it.desc, [ip] { jobs::post("Spawning an item", [ip] { spawnItem(*ip); }); });
    }
    return id;
}

// Mute Game Input While Open: the player's control is off while the menu is open, so no key or pad button reaches the game.
void releaseInput() {
    if (!g_muted) return;
    g_muted = false;
    vh::invoke<void>(N_SET_PLAYER_CONTROL, game::player(), true, 0);
}

// Hash of a control name the way the game does it (Jenkins one-at-a-time, lower case).
constexpr uint32_t joaat(const char* s) {
    uint32_t h = 0;
    for (; *s; ++s) { h += uint32_t((*s >= 'A' && *s <= 'Z') ? *s + 32 : *s); h += h << 10; h ^= h >> 6; }
    h += h << 3; h ^= h >> 11; h += h << 15;
    return h;
}

// Controls switched off every frame while muted. SET_PLAYER_CONTROL alone leaves the camera, the sticks and Start working,
// so these are named one by one (the names are the RAGE ones; a name this game doesn't know is simply ignored).
constexpr uint32_t kMuteControls[] = {
    joaat("INPUT_MOVE_LR"), joaat("INPUT_MOVE_UD"), joaat("INPUT_MOVE_UP_ONLY"), joaat("INPUT_MOVE_DOWN_ONLY"),
    joaat("INPUT_MOVE_LEFT_ONLY"), joaat("INPUT_MOVE_RIGHT_ONLY"), joaat("INPUT_LOOK_LR"), joaat("INPUT_LOOK_UD"),
    joaat("INPUT_LOOK_UP_ONLY"), joaat("INPUT_LOOK_DOWN_ONLY"), joaat("INPUT_LOOK_LEFT_ONLY"), joaat("INPUT_LOOK_RIGHT_ONLY"),
    joaat("INPUT_LOOK_BEHIND"), joaat("INPUT_JUMP"), joaat("INPUT_SPRINT"), joaat("INPUT_DUCK"), joaat("INPUT_COVER"),
    joaat("INPUT_ATTACK"), joaat("INPUT_ATTACK2"), joaat("INPUT_AIM"), joaat("INPUT_RELOAD"), joaat("INPUT_ENTER"),
    joaat("INPUT_CONTEXT"), joaat("INPUT_CONTEXT_SECONDARY"), joaat("INPUT_MELEE_ATTACK"), joaat("INPUT_MELEE_BLOCK"),
    joaat("INPUT_SELECT_WEAPON"), joaat("INPUT_OPEN_WHEEL_MENU"), joaat("INPUT_NEXT_WEAPON"), joaat("INPUT_PREV_WEAPON"),
    joaat("INPUT_FRONTEND_PAUSE"), joaat("INPUT_FRONTEND_PAUSE_ALTERNATE"), joaat("INPUT_FRONTEND_ACCEPT"),
    joaat("INPUT_FRONTEND_CANCEL"), joaat("INPUT_FRONTEND_UP"), joaat("INPUT_FRONTEND_DOWN"), joaat("INPUT_FRONTEND_LEFT"),
    joaat("INPUT_FRONTEND_RIGHT"), joaat("INPUT_FRONTEND_LB"), joaat("INPUT_FRONTEND_RB"), joaat("INPUT_FRONTEND_SELECT"),
    joaat("INPUT_FRONTEND_X"), joaat("INPUT_FRONTEND_Y"), joaat("INPUT_GAME_MENU_ACCEPT"), joaat("INPUT_GAME_MENU_CANCEL"),
    joaat("INPUT_QUIT"), joaat("INPUT_PHONE"), joaat("INPUT_CELLPHONE_UP"), joaat("INPUT_CELLPHONE_DOWN"),
    joaat("INPUT_CELLPHONE_SELECT"), joaat("INPUT_CELLPHONE_CANCEL"), joaat("INPUT_INTERACTION_MENU"),
    joaat("INPUT_VEH_MOVE_LR"), joaat("INPUT_VEH_MOVE_UD"), joaat("INPUT_VEH_ACCELERATE"), joaat("INPUT_VEH_BRAKE"),
    joaat("INPUT_VEH_HANDBRAKE"), joaat("INPUT_VEH_HORN"), joaat("INPUT_VEH_EXIT"), joaat("INPUT_VEH_LOOK_LR"),
    joaat("INPUT_VEH_LOOK_BEHIND"), joaat("INPUT_VEH_CIN_CAM"), joaat("INPUT_VEH_NEXT_RADIO"), joaat("INPUT_VEH_PREV_RADIO"),
    joaat("INPUT_VEH_ATTACK"), joaat("INPUT_VEH_AIM"), joaat("INPUT_VEH_DUCK"), joaat("INPUT_VEH_HEADLIGHT"),
    joaat("INPUT_VEH_ROOF"), joaat("INPUT_VEH_CAR_JUMP"), joaat("INPUT_VEH_FLY_THROTTLE_UP"), joaat("INPUT_VEH_FLY_YAW_LEFT"),
    joaat("INPUT_VEH_FLY_YAW_RIGHT"), joaat("INPUT_NEXT_CAMERA"), joaat("INPUT_CINEMATIC_CAM"), joaat("INPUT_CHARACTER_WHEEL"),
};

void muteControlsFrame() {
    for (int group = 0; group < 3; ++group)
        for (uint32_t c : kMuteControls) vh::invoke<void>(N_DISABLE_CONTROL_ACTION, group, c, true);
}

void tick(double now) {
    const bool wantMute = ui::isOpen() && ui::settings.muteInput;
    if (wantMute) muteControlsFrame();
    if (wantMute && !g_muted) {
        const int pl = game::player();
        if (vh::invoke<bool>(N_IS_PLAYER_CONTROL_ON, pl)) {
            vh::invoke<void>(N_SET_PLAYER_CONTROL, pl, false, 0);
            g_muted = true;
        }
    } else if (!wantMute && g_muted) {
        releaseInput();
    }
    if (!g_infiniteBoost || now < g_nextBoost) return;
    g_nextBoost = now + 0.25;
    Vehicle v = game::vehicle();
    if (v.valid()) fillBoost(v);
}

}  // namespace extras
