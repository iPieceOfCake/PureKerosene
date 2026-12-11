// Kerosene - Peds: spawn any ped beside you, or become one. Story characters. Outfits.
//
// The spawner and the model changer share the ped list (peds.txt, every category). Spawning uses the same
// creation path as bodyguards (game::createPed). Clothing for Jason and Lucia is the Wardrobe.
//
// * Model changer: creates a ped with the model where you stand and moves your control into it
//   (CHANGE_PLAYER_PED, confirmed in game 2026-12-02); your story character is hidden and kept (game.cpp).
// * Story characters: the game's persistent characters (_CREATE_PERSISTENT_CHARACTER, _FORCE_SPAWN_PERSCHAR,
//   _GET_PERSCHAR_PED_INDEX). ScriptHook VI confirmed that path in game for player_jason (run 39).
// Clothing, hair and cosmetics for Jason and Lucia are the Wardrobe (wardrobe.cpp). Numbered outfit
// variants of any other ped (a_m_..._00 -> _01) are outfitVariant(), used by the NPC Inspector. A model's own looks
// (cs_mandy's looks 0 to N) are Wardrobe > Character Looks (looks.cpp, 0.10.0, pull request #26): the model changer
// says how many there are when you become a model with more than one.
//
// Translations (0.10.0): ped, character and category names in the selected language, by xuanwoa (github.com/xuanwoa,
// pull request #15).
#include "kerosene.h"

#include <algorithm>
#include <map>

namespace peds {
namespace {
int g_changerMenu = -1;  // Model Changer (on Home since batch 2)
int g_catMenu = -1, g_searchMenu = -1, g_spawnMenu = -1, g_animalMenu = -1, g_animalCtlMenu = -1;
int g_cat = 0;
// Animals (0.10.0): their categories in peds.txt are "Animals/<class>/<habitat>"; the Animals page groups them by class
// (Mammals, Birds, Reptiles, Fish, Amphibians, Crustaceans & Insects) and by habitat (Land, Water, Sky). A page of
// several categories at once is g_pick (g_cat = -1).
std::vector<int> g_pick;
std::string g_pickTitle;
bool isAnimalCategory(const std::string& c) { return c.rfind("Animals/", 0) == 0 || c == "Animals"; }
std::string part(const std::string& c, int i) {
    const std::vector<std::string> v = util::split(c, '/');
    return size_t(i) < v.size() ? v[size_t(i)] : std::string();
}
bool g_showRejected = false, g_spawnHere = false, g_despawnPrev = false;
std::vector<Ped> g_spawned;
Ped g_last;
std::string g_lastName;

struct Character { uint32_t hash; const char* name; };
// joaat hashes the shipped scripts pass to the persistent-character natives (ScriptHook VI's
// trainer_data.inc); names recovered by hashing the public GTA VI name list. Unnamed ones keep their hash.
const Character kCharacters[] = {
    {0x072B3FF4u, "Jason"}, {0xD058819Fu, "Lucia"}, {0x89F3B0F2u, "Chester"}, {0xBF1039AFu, "Shanese"},
    {0xE71C90BBu, "Vicki"}, {0x48AF935Au, "Vinny"}, {0x0862229Au, "dj_bd"}, {0x7793429Du, "dj_tipdollaz"},
    {0x262B0CC1u, nullptr}, {0x30758620u, nullptr}, {0x3C9CB639u, nullptr}, {0x02E1BBB1u, nullptr},
    {0x0DAA44C8u, nullptr}, {0x3B767561u, nullptr}, {0x5DB8F15Eu, nullptr}, {0x7E6527FFu, nullptr},
    {0xD22B5422u, nullptr}, {0x032E1164u, nullptr}, {0x187E483Au, nullptr}, {0x275465E6u, nullptr},
    {0x507456D5u, nullptr}, {0x72516FA9u, nullptr},
};
// Who they are, learned in game (2026-12-10): the hashes above that no public name matches (tried every name in the ped
// list and every string in the game's code) are named from the model the game spawns for them,
// the first time the game has them loaded (when you spawn them, or open Story Characters while they're around).
// Kept in PureKerosene\story_characters.ini (HASH=Name|M/F).
struct Learned { std::string name; bool user = false; };  // user: named by you (Rename), never replaced
// The name without the list's "(Woman)" / "(Young Man, Casual)" part: Restaurant Staff Ice Cream.
std::string plainName(std::string n) {
    n = util::trim(n);
    const size_t at = n.find(" (");
    if (at != std::string::npos && n.back() == ')') n = util::trim(n.substr(0, at));
    return n;
}
std::map<uint32_t, Learned> g_learned;
bool g_learnedRead = false;
std::wstring learnedPath() { return util::dataDir() + L"story_characters.ini"; }
void readLearned() {
    if (g_learnedRead) return;
    g_learnedRead = true;
    for (const std::string& raw : util::readLines(learnedPath())) {
        const std::string l = util::trim(raw);
        if (l.empty() || l[0] == '#' || l.find('=') == std::string::npos) continue;
        const uint32_t h = uint32_t(strtoul(l.substr(0, l.find('=')).c_str(), nullptr, 16));
        const std::vector<std::string> v = util::split(l.substr(l.find('=') + 1), '|');
        if (!h || v.empty()) continue;
        g_learned[h] = Learned{plainName(v[0]), v.size() > 1 && util::trim(v[1]) == "user"};
    }
}
void saveLearned() {
    std::string out = "# " PUREKEROSENE_NAME ": story characters named in game (hash = name; |user: a name you gave). Written by the menu.\n";
    for (const auto& kv : g_learned) out += util::fmt("%08X=%s%s\n", kv.first, kv.second.name.c_str(), kv.second.user ? "|user" : "");
    util::writeFile(learnedPath(), out);
}
// dj_bd -> DJ BD, dj_tipdollaz -> DJ Tip Dollaz
std::string tidyName(const std::string& raw) {
    std::string out;
    for (const std::string& w : util::split(raw, '_')) {
        if (w.empty()) continue;
        std::string t = w == "dj" ? "DJ" : w == "tipdollaz" ? "Tip Dollaz" : w.size() <= 2 ? util::upper(w) : std::string(1, char(toupper(w[0]))) + w.substr(1);
        out += (out.empty() ? "" : " ") + t;
    }
    return out;
}
std::string charName(const Character& c) {
    readLearned();
    if (c.name) return i18n::name("category", c.name, tidyName(c.name));
    auto it = g_learned.find(c.hash);
    if (it != g_learned.end() && !it->second.name.empty()) return it->second.name;
    return util::fmt("Unknown Character (0x%08X)", c.hash);
}
// Rename (Right on a story character in Player & Protagonists): your name for them, kept for good.
void renameCharacter(const Character& c) {
    const Character cc = c;
    ui::textInput("Name this character:", charName(c).rfind("Unknown Character", 0) == 0 ? std::string() : charName(c),
                  [cc](const std::string& typed) {
                      const std::string n = util::trim(typed);
                      readLearned();
                      if (n.empty()) g_learned.erase(cc.hash);  // empty: back to the game's name
                      else g_learned[cc.hash] = Learned{n, true};
                      saveLearned();
                      ui::refresh();
                  });
}
// Learn a character's name from the ped the game has for them.
void learn(const Character& c, const Ped& p) {
    if (!game::exists(p)) return;
    readLearned();
    Learned l;
    const models::Model* m = models::find(models::PEDS, game::modelOf(p));
    if (!c.name && !m) {  // a model that isn't in the list: nothing to name them by (they stay Unknown Character)
        static std::map<uint32_t, uint64_t> s_logged;
        const uint64_t key = game::modelOf(p);
        if (s_logged[c.hash] != key) {
            s_logged[c.hash] = key;
            util::log("story character %08X: model 0x%016llX isn't in peds.txt (%s), so it can't be named yet", c.hash,
                      (unsigned long long)key, PED::IS_PED_MALE(p) ? "male" : "female");
        }
        return;
    }
    l.name = c.name ? tidyName(c.name) : plainName(models::label(*m));
    Learned& cur = g_learned[c.hash];
    if (cur.user || cur.name == l.name) return;  // a name you gave stays
    cur = l;
    saveLearned();
    util::log("story character %08X: %s", c.hash, l.name.c_str());
}

bool shown(const models::Model& m) { return m.state >= 0 || g_showRejected; }

// After a model change (worker fiber): says who you are, and where to find the model's own looks when it has several
// (Wardrobe > Character Looks, looks.cpp; 0.10.0, pull request #26).
void becameNote(const std::string& label) {
    const int n = looks::count(game::me());
    if (n > 1) util::notify("You are now %s: %d looks in Wardrobe > Character Looks", label.c_str(), n);
    else util::notify("You are now %s", label.c_str());
}

void become(uint64_t key, const std::string& label) {
    jobs::post(("Changing model to " + label).c_str(), [key, label] {
        if (!game::modelIsPed(key)) return util::notify("%s is not a ped model in this game build", label.c_str());
        if (!game::setPlayerModel(key)) return util::notify("The game didn't switch to %s (ViceHook.log)", label.c_str());
        becameNote(label);
        if (animals::controlling()) animals::becameAnimal(game::me());
    });
}

}  // namespace

// Play as an NPC (0.10.1, from woxa99's pull request #20): control moves into a ped that's already in the world, and
// Restore Original Character brings you back (game::playAsNpc). The NPC stays in the world afterwards.
void playAs(const Ped& target) {
    jobs::post("Switching to an NPC", [target] {
        if (const char* blocked = game::npcSwitchBlocked()) return util::notify("%s", blocked);
        if (const char* refused = game::npcRefused(target)) return util::notify("%s", refused);
        const std::string name = pedName(target);
        if (!game::playAsNpc(target)) return util::notify("Couldn't switch to %s (ViceHook.log)", name.c_str());
        becameNote(name);
        util::notify("Peds > Restore Original Character brings you back");
    });
}

namespace {
// People within 10 m, the ones in front of you first: those within 35 degrees of where you face, nearest first, then
// the rest, nearest first. Nearest alone took the guard beside you over the one you walked up to (2026-12-09).
std::vector<Ped> nearbyFacingFirst(float radius = 10.f) {
    std::vector<Ped> all = game::nearbyPeds(radius, 64);
    const Ped me = game::me();
    if (!game::exists(me) || all.size() < 2) return all;
    const Vector3 c = game::coords(me), f = game::offset(me, 0.f, 1.f, 0.f);
    const float fx = f.x - c.x, fy = f.y - c.y, fl = std::sqrt(fx * fx + fy * fy);
    if (fl < 1e-3f) return all;
    std::stable_partition(all.begin(), all.end(), [&](const Ped& p) {
        const Vector3 q = game::coords(p);
        const float dx = q.x - c.x, dy = q.y - c.y, d = std::sqrt(dx * dx + dy * dy);
        return d < 0.5f || (dx * fx + dy * fy) / (d * fl) > 0.82f;  // cos 35 degrees
    });
    return all;
}

// The person you face (else the nearest) living within 10 m who isn't you, your hidden story character or a bodyguard (Saved NPCs, Copy
// Nearest NPC): anyone else, a story mission's own cast too, since only their look is read.
Ped nearestPerson() {
    const Ped original = game::basePed();
    for (const Ped& p : nearbyFacingFirst())
        if (p != original && !bodyguards::isBodyguard(p) && !PED::IS_PED_DEAD_OR_DYING(p, TRUE) && PED::IS_PED_HUMAN(p)) return p;
    return Ped{};
}

// The ped you face (else the nearest) within 10 m that can be played as (game::npcRefused), or none. *mission: someone was skipped only
// because a story mission owns them (the prison prologue's cast), so the message can say why nobody was taken.
Ped nearestPlayable(bool* mission = nullptr) {
    if (mission) *mission = false;
    for (const Ped& p : nearbyFacingFirst()) {
        const char* why = game::npcRefused(p);
        if (!why) return p;
        // By text, not by address: each file can hold its own copy of the string (0.10.1-PK: the address test never matched,
        // so "Nobody on foot" showed while people stood right there)
        if (mission && strcmp(why, game::kNpcInScene) == 0) *mission = true;
    }
    return Ped{};
}

void pruneSpawned() {
    g_spawned.erase(std::remove_if(g_spawned.begin(), g_spawned.end(), [](const Ped& p) { return !game::exists(p); }), g_spawned.end());
}

// A ped of this model, on the ground in front of you, kept as a mission entity so it doesn't stream out.
// then (optional): runs on the worker once the ped stands there (Saved NPCs dress it). Saved NPCs don't take the place of
// the last ped (Despawn Previous is the Ped Spawner's), so several can stand around together.
void spawnBeside(uint64_t key, const std::string& label, std::function<void(const Ped&)> then = nullptr) {
    const bool dropPrev = g_despawnPrev && !then;
    jobs::post(("Spawning " + label).c_str(), [key, label, dropPrev, then] {
        const bool loaded = game::loadModel(key, 6000);
        util::log("ped spawn \"%s\": key 0x%016llX loaded %d ped %d", label.c_str(), (unsigned long long)key, loaded, game::modelIsPed(key));
        if (!game::modelIsPed(key)) {
            game::releaseModel(key);
            return util::notify("%s is not a ped model in this game build", label.c_str());
        }
        Ped me = game::me();
        if (!game::exists(me)) { game::releaseModel(key); return; }
        Vector3 pos = game::offset(me, 0.f, 3.0f, 0.f);
        float z = 0;
        if (game::groundZ(pos, &z) && std::fabs(z - pos.z) < 4.f) pos.z = z;
        const float heading = game::heading(me) + 3.14159265f;  // facing you
        Ped old = g_last;
        Ped p;
        bool ok = game::createPed(key, pos, heading, &p);
        if (!ok) {
            util::log("ped spawn \"%s\": first attempt failed, retrying once", label.c_str());
            WAIT(250);
            game::loadModel(key, 2000);
            ok = game::createPed(key, pos, heading, &p);
        }
        game::releaseModel(key);
        if (!ok || !game::exists(p)) return util::notify("Couldn't spawn %s (ViceHook.log)", label.c_str());
        ENTITY::SET_ENTITY_AS_MISSION_ENTITY(p, TRUE, TRUE);
        ENTITY::SET_ENTITY_HEADING(p, heading);
        if (dropPrev && game::exists(old) && old != p && old != game::me() && !bodyguards::isBodyguard(old)) {
            game::deleteEntity(old);
            g_spawned.erase(std::remove(g_spawned.begin(), g_spawned.end(), old), g_spawned.end());
        }
        pruneSpawned();
        g_spawned.push_back(p);
        g_last = p;
        g_lastName = label;
        npc::select(p);  // 0.10.0: the NPC Inspector (and its Clothing page) works on the ped you just made
        util::notify("Spawned %s", label.c_str());
        if (then) then(p);
    });
}

// ---- Saved NPCs (0.10.1; woxa99's idea, pull request #20): twenty people saved with their model and outfit ------------
// The outfit is saved and put back by the Wardrobe (wardrobe::saveNpc / dressSavedNpc / becomeSavedNpc): every piece by
// its key, as Wardrobe > Outfits does. The page: two saves at the top (into the first free slot), then the saved people;
// each opens its own page with everything that can be done with them. Right on a saved person spawns them at once.
int g_savedNpcsMenu = -1;
int g_npcPage = -1;  // the page of one saved person
int g_npcOpen = 0;   // its slot

// The two people a save can take: the person you face (else the nearest) within 10 m, or the NPC Inspector's ped.
Ped saveCandidate(bool inspector, std::string* why) {
    if (inspector) {
        const Ped p = npc::selected();
        if (!p.valid() || p == game::me()) { *why = "Select a ped in the NPC Inspector first"; return Ped{}; }
        if (PED::IS_PED_DEAD_OR_DYING(p, TRUE)) { *why = "The NPC Inspector's ped is dead"; return Ped{}; }
        return p;
    }
    const Ped p = nearestPerson();
    if (!p.valid()) *why = "Nobody within 10 m to save";
    return p;
}

// A job: the first save of a model with looks learns them (a few seconds). One save at a time: presses while one runs
// are ignored instead of queued. slot 0: the first free one.
bool g_saving = false;
bool g_copying = false;  // Copy Nearest NPC is running (one at a time)
// How many slots hold someone: read from saved_npcs.ini at most once a second (the Peds page shows it every frame).
int savedNpcCount(bool fresh = false) {
    static double at = -1;
    static int n = 0;
    if (fresh || at < 0 || util::now() - at > 1.0) {
        at = util::now();
        n = 0;
        for (int i = 1; i <= wardrobe::kSavedNpcs; ++i) n += wardrobe::savedNpcModel(i) ? 1 : 0;
    }
    return n;
}
void saveNpcTo(int slot, bool inspector) {
    if (g_saving) return util::notify("Still saving the last NPC: a moment");
    if (!slot)
        for (int i = 1; i <= wardrobe::kSavedNpcs && !slot; ++i)
            if (!wardrobe::savedNpcModel(i)) slot = i;
    if (!slot) return util::notify("All %d slots are full: open one and replace it, or delete one", wardrobe::kSavedNpcs);
    std::string why;
    const Ped p = saveCandidate(inspector, &why);
    if (!p.valid()) return util::notify("%s", why.c_str());
    g_saving = true;
    if (!jobs::post("Saving an NPC", [p, slot] {
            std::string what;
            const bool ok = wardrobe::saveNpc(p, slot, &what);
            g_saving = false;
            if (!ok) return util::notify("%s", what.c_str());
            util::notify("Saved NPC %d: %s", slot, what.c_str());
            ui::refresh();
        }))
        g_saving = false;
}
void spawnSavedNpc(int slot) {
    const uint64_t model = wardrobe::savedNpcModel(slot);
    if (!model) return util::notify("Saved NPC %d is empty", slot);
    spawnBeside(model, models::prettyName(nameOf(model)), [slot](const Ped& p) { wardrobe::dressSavedNpc(p, slot); });
}
void becomeSavedNpc(int slot) {
    const uint64_t model = wardrobe::savedNpcModel(slot);
    if (!model) return util::notify("Saved NPC %d is empty", slot);
    jobs::post(("Changing model to " + models::prettyName(nameOf(model))).c_str(), [slot] { wardrobe::becomeSavedNpc(slot); });
}

void buildSavedNpcs() {
    g_savedNpcsMenu = ui::create("Saved NPCs", "saved_npcs");
    g_npcPage = ui::create("Saved NPC", "saved_npc");
    ui::get(g_savedNpcsMenu).rebuild = [](ui::Menu& m) {
        m.action("Save Person You're Facing", util::fmt("Save the person in front of you within 10 m (else the nearest) with their "
                 "model and exact outfit, into the first free slot of %d.", wardrobe::kSavedNpcs), [] { saveNpcTo(0, false); });
        m.action("Save NPC Inspector's Ped", "Save the ped selected in the NPC Inspector, with their model and exact outfit, into the "
                 "first free slot.", [] { saveNpcTo(0, true); });
        const int used = savedNpcCount(true);
        if (!used) {
            m.info("No Saved NPCs", "Save someone with one of the two rows above. They're kept between game sessions.",
                   [] { return util::fmt("0 / %d", wardrobe::kSavedNpcs); });
            return;
        }
        for (int i = 1; i <= wardrobe::kSavedNpcs; ++i) {
            if (!wardrobe::savedNpcModel(i)) continue;
            m.link(wardrobe::savedNpcLabel(i), g_npcPage, wardrobe::savedNpcSummary(i) +
                   ". Select: spawn them, become them, replace or delete. Right: spawn them now.", [i] { g_npcOpen = i; })
                .right([i] { spawnSavedNpc(i); }, "Spawn")
                .val([i] { return util::fmt("Slot %d", i); });
        }
        m.info("Slots Used", "Saved NPCs are kept between game sessions (PureKerosene\\saved_npcs.ini).",
               [used] { return util::fmt("%d / %d", used, wardrobe::kSavedNpcs); });
    };
    ui::get(g_npcPage).rebuild = [](ui::Menu& m) {
        const int slot = g_npcOpen;
        if (!wardrobe::savedNpcModel(slot)) {
            m.info("Slot", "This slot is empty now.", [slot] { return util::fmt("%d, empty", slot); });
            return;
        }
        const std::string who = wardrobe::savedNpcLabel(slot);  // read once per rebuild, not per frame
        m.info("Who", wardrobe::savedNpcSummary(slot) + ".", [who] { return who; });
        m.action("Spawn Them", "Spawn them 3 m in front of you, dressed as they were saved.", [slot] { spawnSavedNpc(slot); });
        m.action("Become Them", "Become them yourself, in their outfit. Peds > Restore Original Character brings you back.",
                 [slot] { becomeSavedNpc(slot); });
        m.action("Replace With Person You're Facing", "Save the person in front of you (else the nearest) in this slot instead.",
                 [slot] { saveNpcTo(slot, false); });
        m.action("Replace With NPC Inspector's Ped", "Save the ped selected in the NPC Inspector in this slot instead.",
                 [slot] { saveNpcTo(slot, true); });
        m.action("Delete", "Empty this slot.", [slot] {
            const std::string who = wardrobe::savedNpcLabel(slot);
            if (!wardrobe::clearSavedNpc(slot)) return util::notify("Couldn't write saved_npcs.ini");
            util::notify("Deleted saved NPC %d (%s)", slot, who.c_str());
            ui::pop();
        });
    };
}

// ---- Saved Character Looks (0.10.1, from woxa99's pull request #20): starred looks of any model ---------------------
// Right on a look in Character Looks (the Clothing pages and the Wardrobe while you're a model) stars it: its model and
// look number, in Kerosene\saved_character_looks.ini (150 at most). Each one opens its own page: spawn it, become it, unstar.
constexpr int kMaxSavedLooks = 150;
struct SavedLook {
    uint64_t model = 0;
    int index = -1;
    bool operator==(const SavedLook& o) const { return model == o.model && index == o.index; }
};
std::vector<SavedLook> g_savedLooks;
bool g_looksRead = false;
int g_savedLooksMenu = -1;
int g_lookPage = -1;  // the page of one saved look
SavedLook g_lookOpen;  // the look that page is for

std::wstring savedLooksPath() { return util::dataDir() + L"saved_character_looks.ini"; }
void readSavedLooks() {
    if (g_looksRead) return;
    g_looksRead = true;
    util::Ini ini;
    ini.load(savedLooksPath());
    for (const auto& [key, value] : ini.kv) {  // "<model key hex>.<look> = 1"
        if (g_savedLooks.size() >= size_t(kMaxSavedLooks)) break;
        const size_t dot = key.find('.');
        if (util::trim(value) != "1" || dot == std::string::npos || dot == 0 || dot + 1 >= key.size()) continue;
        char* end = nullptr;
        SavedLook l;
        l.model = strtoull(key.substr(0, dot).c_str(), &end, 16);
        if (!end || *end) continue;
        l.index = int(strtol(key.substr(dot + 1).c_str(), &end, 10));
        if (!end || *end || !l.model || l.index < 0) continue;
        if (std::find(g_savedLooks.begin(), g_savedLooks.end(), l) == g_savedLooks.end()) g_savedLooks.push_back(l);
    }
}
bool writeSavedLooks(const std::vector<SavedLook>& looks) {
    util::Ini ini;
    for (const SavedLook& l : looks) ini.set(util::fmt("%016llX.%d", (unsigned long long)l.model, l.index), "1");
    return ini.save(savedLooksPath(), "# Kerosene saved character looks (Peds > Saved Character Looks): <model key>.<look> = 1\n");
}

void spawnInLook(const SavedLook l) {
    spawnBeside(l.model, models::prettyName(nameOf(l.model)), [l](const Ped& p) { wardrobe::wearCharacterLook(p, l.index); });
}
void buildSavedLooks() {
    g_savedLooksMenu = ui::create("Saved Character Looks", "saved_character_looks");
    g_lookPage = ui::create("Saved Look", "saved_look");
    ui::get(g_savedLooksMenu).rebuild = [](ui::Menu& m) {
        readSavedLooks();
        if (g_savedLooks.empty()) {
            m.info("No Saved Looks", "Star a look to keep it here: open Character Looks (on any Clothing page, or the Wardrobe while "
                   "you're a model) and press Right on a look.", [] { return util::fmt("0 / %d", kMaxSavedLooks); });
            return;
        }
        for (const SavedLook& l : g_savedLooks) {
            const std::string name = models::prettyName(nameOf(l.model));
            m.link(util::fmt("%s, Look %d", name.c_str(), l.index), g_lookPage,
                   "Select: spawn it, become it or take the star off. Right: spawn it now.", [l] { g_lookOpen = l; })
                .right([l] { spawnInLook(l); }, "Spawn")
                .exp();
        }
        m.info("Saved", "Starred looks are kept between game sessions (PureKerosene\\saved_character_looks.ini).",
               [] { return util::fmt("%zu / %d", g_savedLooks.size(), kMaxSavedLooks); });
    };
    ui::get(g_lookPage).rebuild = [](ui::Menu& m) {
        const SavedLook l = g_lookOpen;
        if (!isLookSaved(l.model, l.index)) {
            m.info("Look", "The star was taken off this look.", [] { return i18n::tr("none"); });
            return;
        }
        const std::string name = models::prettyName(nameOf(l.model));
        m.info("Look", "The model and its look.", [name, l] { return util::fmt("%s, Look %d", name.c_str(), l.index); });
        m.action("Spawn in This Look", "Spawn this model 3 m in front of you, in this look.", [l] { spawnInLook(l); }).exp();
        m.action("Become This Look", "Become this model yourself, in this look. Peds > Restore Original Character brings you back.", [l, name] {
            jobs::post(("Changing model to " + name).c_str(), [l] { wardrobe::becomeInLook(l.model, l.index); });
        }).exp();
        m.action("Remove Star", "Take this look out of Saved Character Looks.", [l] {
            toggleSavedLook(l.model, l.index);
            ui::pop();
        });
    };
}

void deleteSpawned(Ped p) {
    if (!game::exists(p) || p == game::me() || bodyguards::isBodyguard(p)) return;
    for (uint32_t h : {0x072B3FF4u, 0xD058819Fu})  // Jason's and Lucia's own bodies stay: the story swaps between them
        if (PERSCHAR::_GET_PERSCHAR_PED_INDEX(PERSCHAR::VI_GET_PERSISTENT_CHARACTER(h)) == p) return;
    game::deleteEntity(p);
}

// Story character: spawn (or find) the persistent character, return its ped.
Ped characterPed(const Character& c) {
    Entity pc = PERSCHAR::_CREATE_PERSISTENT_CHARACTER(c.hash);
    if (!pc.valid() || !PERSCHAR::_IS_PERSISTENT_CHARACTER_VALID(pc)) return Ped{};
    Ped ped = PERSCHAR::_GET_PERSCHAR_PED_INDEX(pc);
    if (game::exists(ped)) return ped;
    PERSCHAR::_FORCE_SPAWN_PERSCHAR(pc);
    for (int i = 0; i < 60; ++i) {  // up to ~3 s
        ped = PERSCHAR::_GET_PERSCHAR_PED_INDEX(pc);
        if (game::exists(ped)) return ped;
        WAIT(50);
    }
    return Ped{};
}

// A model's English name: peds.txt's name= (the animals have one), else the model name made readable.
void addModelItems(ui::Menu& menu, const std::vector<int>& idx, const std::string& filter) {
    auto& all = models::list(models::PEDS);
    std::string f = util::lower(filter);
    std::vector<uint64_t> seen;
    for (int i : idx) {
        const models::Model& m = all[size_t(i)];
        if (!shown(m)) continue;
        if (!f.empty() && util::lower(m.name).find(f) == std::string::npos && util::lower(models::label(m)).find(f) == std::string::npos &&
            util::lower(i18n::name("ped", m.name, models::label(m))).find(f) == std::string::npos)
            continue;
        if (std::find(seen.begin(), seen.end(), m.key) != seen.end()) continue;
        seen.push_back(m.key);
        uint64_t key = m.key;
        std::string pretty = i18n::name("ped", m.name, models::label(m));
        const char* st = m.state > 0 ? "accepted by the game" : m.state < 0 ? "REJECTED by this game build" : "not checked yet";
        const bool spawn = g_spawnHere;
        const std::string verb = i18n::tr(spawn ? "Spawn" : "Become");
        const std::string status = i18n::tr(st);
        menu.action(pretty, util::fmt("%s this ped. Model \"%s\", key 0x%016llX, %s.", verb.c_str(), m.name.c_str(), (unsigned long long)key, status.c_str()),
                    [key, pretty, spawn] { if (spawn) spawnBeside(key, pretty); else become(key, pretty); });
        if (m.state < 0) menu.na();
    }
}

void search(int menuId) {
    ui::textInput("Search peds (part of a model name):", ui::get(menuId).filter, [menuId](const std::string& s) {
        ui::get(menuId).filter = s;
        ui::refresh();
    });
}

}  // namespace

bool isLookSaved(uint64_t model, int index) {
    readSavedLooks();
    return std::find(g_savedLooks.begin(), g_savedLooks.end(), SavedLook{model, index}) != g_savedLooks.end();
}
void toggleSavedLook(uint64_t model, int index) {
    if (!model || index < 0) return;
    readSavedLooks();
    std::vector<SavedLook> next = g_savedLooks;
    const auto it = std::find(next.begin(), next.end(), SavedLook{model, index});
    const bool removing = it != next.end();
    if (removing) next.erase(it);
    else if (next.size() >= size_t(kMaxSavedLooks)) return util::notify("Saved Character Looks is full (%d): take a star off first", kMaxSavedLooks);
    else next.push_back(SavedLook{model, index});
    if (!writeSavedLooks(next)) return util::notify("Couldn't write saved_character_looks.ini");
    g_savedLooks.swap(next);
    util::notify(removing ? "Look %d taken out of Saved Character Looks" : "Look %d starred in Peds > Saved Character Looks", index);
    ui::refresh();
}

// The ped the Clothing page should dress (Select Nearest Ped, from woxa99's pull request #20): the person you face within
// 10 m, else the nearest living person within 40 m; not you or your hidden story character.
Ped clothingCandidate() {
    const Ped original = game::basePed();
    auto ok = [&](const Ped& p) { return p != original && !PED::IS_PED_DEAD_OR_DYING(p, TRUE) && PED::IS_PED_HUMAN(p); };
    for (const Ped& p : nearbyFacingFirst(10.f))
        if (ok(p)) return p;
    for (const Ped& p : game::nearbyPeds(40.f, 64))
        if (ok(p)) return p;
    return Ped{};
}

// A ped as the menu names it: Jason or Lucia, its model's friendly name, or (a model that isn't in the lists) Unknown Man,
// Unknown Woman or Unknown Animal, never a bare hash.
std::string pedName(const Ped& p) {
    if (!game::exists(p)) return "None";
    for (uint32_t h : {0x072B3FF4u, 0xD058819Fu})  // Jason, Lucia
        if (PERSCHAR::_GET_PERSCHAR_PED_INDEX(PERSCHAR::VI_GET_PERSISTENT_CHARACTER(h)) == p) return h == 0x072B3FF4u ? "Jason" : "Lucia";
    const uint64_t key = game::modelOf(p);
    if (const models::Model* m = models::find(models::PEDS, key)) return i18n::name("ped", m->name, models::label(*m));
    if (!PED::IS_PED_HUMAN(p)) return "Unknown Animal";
    return PED::IS_PED_MALE(p) ? "Unknown Man" : "Unknown Woman";
}

std::string nameOf(uint64_t key) {
    const models::Model* m = models::find(models::PEDS, key);
    return m ? i18n::name("ped", m->name, models::label(*m)) : util::fmt("0x%016llX", (unsigned long long)key);
}

// Outfits of the same ped: first the numbered siblings (x_00, x_01...), else the same character family
// (the first five name parts: a_m_m_aa_bigshot_* holds every "bigshot" outfit). Only accepted models.
bool outfitVariant(uint64_t key, int dir, uint64_t* out, std::string* outName) {
    const models::Model* cur = models::find(models::PEDS, key);
    if (!cur) return false;
    const std::string& n = cur->name;
    auto collect = [&](auto match) {
        std::vector<const models::Model*> v;
        for (const models::Model& m : models::list(models::PEDS))
            if (m.state >= 0 && match(m.name) && std::find_if(v.begin(), v.end(), [&](const models::Model* o) { return o->key == m.key; }) == v.end())
                v.push_back(&m);
        std::sort(v.begin(), v.end(), [](const models::Model* x, const models::Model* y) { return x->name < y->name; });
        return v;
    };
    size_t d = n.size();
    while (d > 0 && n[d - 1] >= '0' && n[d - 1] <= '9') --d;
    std::vector<const models::Model*> fam;
    if (d < n.size() && d > 0) {
        const std::string base = n.substr(0, d);
        fam = collect([&](const std::string& m) {
            if (m.size() <= base.size() || m.compare(0, base.size(), base) != 0) return false;
            for (size_t i = base.size(); i < m.size(); ++i) if (m[i] < '0' || m[i] > '9') return false;
            return true;
        });
    }
    if (fam.size() < 2) {
        size_t cut = 0;
        int parts = 0;
        for (size_t i = 0; i < n.size() && parts < 5; ++i) if (n[i] == '_') { ++parts; cut = i + 1; }
        if (parts == 5) {
            const std::string prefix = n.substr(0, cut);
            fam = collect([&](const std::string& m) { return m.compare(0, prefix.size(), prefix) == 0; });
        }
    }
    if (fam.size() < 2) return false;
    size_t i = 0;
    while (i < fam.size() && fam[i]->key != key) ++i;
    if (i == fam.size()) i = 0;
    const models::Model* pick = fam[(i + fam.size() + size_t(dir > 0 ? 1 : fam.size() - 1)) % fam.size()];
    *out = pick->key;
    if (outName) *outName = pick->name;
    return true;
}

int buildMenu() {
    int id = ui::create("Peds", "ped_clothing");
    int changer = ui::create("Model Changer", "model_changer");
    g_changerMenu = changer;
    g_spawnMenu = ui::create("Ped Spawner", "ped_spawner");
    g_catMenu = ui::create("Category", "ped_category");
    g_searchMenu = ui::create("Search Peds", "ped_search");
    g_animalMenu = ui::create("Animals", "ped_animals");
    g_animalCtlMenu = ui::create("Animal Controls", "animal_controls");
    buildSavedNpcs();
    buildSavedLooks();

    ui::get(id)
        .link("Ped Spawner", g_spawnMenu, "Spawn any ped in front of you: every category in the list, from story characters to animals.")
        .link("Saved NPCs", g_savedNpcsMenu, util::fmt("Save the person you face with their exact outfit, then spawn them again or "
              "become them whenever you like. %d slots, kept between game sessions.", wardrobe::kSavedNpcs))
        .val([] { return util::fmt("%d / %d", savedNpcCount(), wardrobe::kSavedNpcs); })
        .link("Saved Character Looks", g_savedLooksMenu, util::fmt("Looks you starred (Right on a look in Character Looks): spawn "
              "that model in that look, or become it. Up to %d, kept between game sessions.", kMaxSavedLooks))
        .val([] { readSavedLooks(); return util::fmt("%zu", g_savedLooks.size()); })
        .exp()
        .action("Restore Original Character", "Back to your own story character, where you're standing now (beside the NPC, "
                "when you were playing as one).", [] {
            jobs::post("Restoring your character", [] {
                if (!game::transformed()) return util::notify("You're already your own character");
                util::notify(game::restoreOriginal() ? "You're yourself again" : "Couldn't switch back (ViceHook.log)");
            });
        });
    // Current Model is added in main.cpp, as the first row of Peds.

    // Search All Peds and the categories (Ped Spawner and Model Changer); the Show Rejected / Model Check rows are
    // modelRows, which each page puts where it wants them.
    auto modelRows = [](ui::Menu& m, bool modelCheck) {
        m.toggle("Show Rejected Models", &g_showRejected, "Also list names the game rejected (they can't be used).", [] { ui::refresh(); });
        if (!modelCheck) return;  // Model Changer: Model Check hidden (2026-12-10, kept: pk-queue.md "Hidden")
        m.info("Model Check", "Every name is checked against the running game in the background; rejected ones are hidden.",
                  [] { return util::fmt("%d accepted / %d checked / %zu listed", models::accepted(models::PEDS), models::checked(models::PEDS),
                                        models::list(models::PEDS).size()); });
    };
    auto fillCategories = [](ui::Menu& m, bool spawn) {
        m.link("Search All Peds", g_searchMenu, spawn ? "Find a ped by name and spawn it." : "Find a ped model by name.", [spawn] {
             g_spawnHere = spawn;
         });
        auto& cats = models::categories(models::PEDS);
        auto& all = models::list(models::PEDS);
        bool animalsListed = false;
        for (size_t c = 0; c < cats.size(); ++c) {
            int n = 0;
            for (int i : cats[c].items) n += shown(all[size_t(i)]) ? 1 : 0;
            if (n == 0) continue;
            if (isAnimalCategory(cats[c].name)) {  // one Animals row: by class and habitat on its own page
                if (animalsListed) continue;
                animalsListed = true;
                int total = 0;
                for (size_t d = 0; d < cats.size(); ++d)
                    if (isAnimalCategory(cats[d].name))
                        for (int i : cats[d].items) total += shown(all[size_t(i)]) ? 1 : 0;
                m.link("Animals", g_animalMenu, util::fmt(i18n::tr(spawn ? "%d animals by class (mammals, birds, reptiles, fish...) and habitat (land, water, sky). Select one to spawn it."
                                                                         : "%d animals by class (mammals, birds, reptiles, fish...) and habitat (land, water, sky). Select one to become it.").c_str(), total),
                       [spawn] { g_spawnHere = spawn; });
                continue;
            }
            int ci = int(c);
            m.link(cats[c].name, g_catMenu, util::fmt(spawn ? "%d peds. Select one to spawn it in front of you." : "%d models.", n), [ci, spawn] {
                 g_cat = ci;
                 g_spawnHere = spawn;
                 ui::get(g_catMenu).filter.clear();
             });
        }
    };

    ui::get(g_spawnMenu).rebuild = [fillCategories, modelRows](ui::Menu& m) {
        fillCategories(m, true);  // Search All Peds, then the categories
        m.action("Spawn by Model Name",
                    "Type an internal model name (e.g. a_c_shark), or a 64-bit key (0x...).", [] {
                        ui::textInput("Model name or 0x key:", "", [](const std::string& typed) {
                            std::string s = util::trim(typed);
                            if (s.empty()) return;
                            bool hex = s.size() > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X');
                            spawnBeside(hex ? strtoull(s.c_str() + 2, nullptr, 16) : util::modelKey(s), s);
                        });
                    });
        // after Search All Peds
        std::rotate(m.items.begin() + 1, m.items.end() - 1, m.items.end());
        m.link("Clothing", wardrobe::pedClothingMenu(),
                  "Dress the ped you spawned last: any piece from the catalog, what it wears, Take Off Everything, Put Clothes Back, outfits.",
                  [] { pruneSpawned(); if (game::exists(g_last)) { npc::select(g_last); wardrobe::pedClothingFor(g_last, ""); } })
            .exp()
            .action("Delete Last Spawned", "Remove the last ped this spawner made.", [] {
                pruneSpawned();
                if (!game::exists(g_last)) return util::notify("Nothing to delete");
                const std::string name = g_lastName;
                deleteSpawned(g_last);
                pruneSpawned();
                util::notify("Deleted %s", name.c_str());
            })
            .val([] {
                pruneSpawned();
                return game::exists(g_last) ? g_lastName : std::string();
            })
            .action("Delete All Spawned", "Remove every ped this spawner made that is still in the world.", [] {
                pruneSpawned();
                const int n = int(g_spawned.size());
                for (Ped p : g_spawned) deleteSpawned(p);
                g_spawned.clear();
                g_last = Ped{};
                util::notify(n ? "Deleted %d spawned peds" : "No spawned peds to delete", n);
            })
            .val([] {
                pruneSpawned();
                return g_spawned.empty() ? std::string() : util::fmt("%d", int(g_spawned.size()));
            });
        m.toggle("Despawn Previous", &g_despawnPrev, "Delete the last ped this spawner made when you spawn the next one.");
        modelRows(m, true);
    };

    ui::get(changer).rebuild = [fillCategories, modelRows](ui::Menu& m) {
        fillCategories(m, false);
        // under Search All Peds: Play as Nearest NPC, Copy Nearest NPC, Restore Original Character (also in Peds)
        const size_t before = m.items.size();
        m.action("Play as Nearest NPC", "Take over the person you face within 10 m (else the nearest), on foot (only the street's own people: not "
                "story characters or a story scene's cast, your bodyguards or animals): they come to where you stand and you play as them, with their own clothes. Restore "
                "Original Character brings you back, and they stay in the world. Also in NPC Inspector: Play As Selected Ped.", [] {
            bool mission = false;
            const Ped p = nearestPlayable(&mission);
            if (!p.valid()) return util::notify(mission ? "The people near you are a special type the game controls (part of a scene), so they "
                                                          "can't be taken over: Copy Nearest NPC can copy them instead"
                                                        : "Nobody on foot within 10 m to play as");
            playAs(p);
        })
        .action("Copy Nearest NPC", "Become a copy of the person you face within 10 m (else the nearest): their model, in the clothes they wear. "
                "It works on anyone, the people of a story scene too (who can't be taken over); the person stays where they "
                "are. Restore Original Character brings you back.", [] {
            if (g_copying) return util::notify("Still copying: a moment");
            const Ped p = nearestPerson();
            if (!p.valid()) return util::notify("Nobody within 10 m to copy");
            g_copying = true;
            if (!jobs::post("Copying an NPC", [p] { wardrobe::becomeCopyOf(p); g_copying = false; ui::refresh(); }))
                g_copying = false;
        })
        .action("Restore Original Character", "Back to your own story character, where you're standing now (beside the NPC, "
                "when you were playing as one).", [] {
            jobs::post("Restoring your character", [] {
                if (!game::transformed()) return util::notify("You're already your own character");
                util::notify(game::restoreOriginal() ? "You're yourself again" : "Couldn't switch back (ViceHook.log)");
            });
        })
        .toggle("Keep My Money & Weapons", game::keepInventoryFlag(),
                "A model you become uses your story character's inventory, like a skin: the same money, weapons and items, "
                "and anything you buy or pick up goes to Jason or Lucia. You start with bare hands: pick a gun from the wheel. "
                "Ammo is shared and counted right, but after a swap the HUD shows the reserve one clip too high until you "
                "restart the game. Don't save while you're a model (the save would load as Lucia): Restore first. Off: the "
                "model has its own, empty inventory. Applies to the next model change (not to Play as Nearest NPC).")
        .exp();
        std::rotate(m.items.begin() + 1, m.items.begin() + long(before), m.items.end());
        modelRows(m, false);
        // first row: Current Model (as in Peds)
        m.info("Current Model", "The model you're playing as.", [] { return pedName(game::me()); });
        std::rotate(m.items.begin(), m.items.end() - 1, m.items.end());
    };
    ui::get(g_catMenu).rebuild = [](ui::Menu& m) {
        auto& cats = models::categories(models::PEDS);
        if (g_cat == -1) {  // several categories at once (an animal class or habitat)
            m.title = g_pickTitle;
            m.action("Search in " + m.title, "Filter this category by name.", [] { search(ui::currentMenu()); });
            if (!m.filter.empty()) m.action("Clear Search", "Show the whole category.", [] { ui::get(ui::currentMenu()).filter.clear(); ui::refresh(); });
            addModelItems(m, g_pick, m.filter);
            return;
        }
        if (g_cat < 0 || g_cat >= int(cats.size())) return;
        m.title = i18n::name("category", cats[size_t(g_cat)].name, cats[size_t(g_cat)].name);
        m.action("Search in " + m.title, "Filter this category by name.", [] { search(ui::currentMenu()); });
        if (!m.filter.empty()) m.action("Clear Search", "Show the whole category.", [] { ui::get(ui::currentMenu()).filter.clear(); ui::refresh(); });
        // Player & Protagonists: the story characters first (moved from Story Characters): Spawn them in Ped Spawner,
        // Become them in Model Changer. Unknown ones are named from their model the first time the game has them loaded.
        if (cats[size_t(g_cat)].name == "Player & Protagonists" && m.filter.empty()) {
            for (const Character& c : kCharacters) {  // the ones the game has around now
                const Ped p = PERSCHAR::_GET_PERSCHAR_PED_INDEX(PERSCHAR::VI_GET_PERSISTENT_CHARACTER(c.hash));
                if (game::exists(p)) learn(c, p);
            }
            for (const Character& c : kCharacters) {
                const Character cc = c;
                // Jason and Lucia: spawned in their saved look (Right saves it, from the selected ped of their model, the
                // character, or the last ped spawned). Unsaved: Jason is a copy of the loaded Jason (his own body can't be
                // lent out: the story needs it), Lucia her model in its own look.
                if (g_spawnHere && (c.hash == 0x072B3FF4u || c.hash == 0xD058819Fu)) {
                    const bool jason = c.hash == 0x072B3FF4u;
                    const std::string who = jason ? "Jason" : "Lucia";
                    const uint32_t hash = c.hash;
                    const uint64_t baseModel = jason ? 0xFBF1DAE41545B75Dull : 0x6B13B6B43F959856ull;
                    const bool saved = wardrobe::storyLookModel(who) != 0;
                    const std::string pron = jason ? "him" : "her";
                    m.action(who, saved
                                 ? "Spawns " + who + " next to you in the saved look (Right saves it again). Delete Last / Delete All "
                                   "Spawned remove " + pron + "."
                                 : jason ? std::string("Spawns a copy of Jason next to you, in everything he wears. Jason has to be loaded. "
                                                       "Right: Save Look, from the selected ped (a Jason copy) or Jason himself: after "
                                                       "that this row spawns him in it any time.")
                                         : std::string("Spawns Lucia next to you in her model's own look. Right: Save Look, from the "
                                                       "selected ped (a Lucia you spawned and dressed) or Lucia herself: after that "
                                                       "this row spawns her in it."),
                             [who, hash, baseModel, jason] {
                          if (const uint64_t model = wardrobe::storyLookModel(who))
                              return spawnBeside(model, who, [who](const Ped& p) { wardrobe::dressStoryLook(p, who); });
                          if (!jason) return spawnBeside(baseModel, who);
                          const Ped src = PERSCHAR::_GET_PERSCHAR_PED_INDEX(PERSCHAR::VI_GET_PERSISTENT_CHARACTER(hash));
                          if (!game::exists(src)) return util::notify("Jason isn't loaded right now: play as him, or go where he is");
                          spawnBeside(game::modelOf(src), who, [src](const Ped& p) { wardrobe::dressLikePed(p, src, "Jason"); });
                      })
                        .right([who, hash, baseModel] {
                            jobs::post(("Saving " + who + "'s look").c_str(), [who, hash, baseModel] {
                                const Ped real = PERSCHAR::_GET_PERSCHAR_PED_INDEX(PERSCHAR::VI_GET_PERSISTENT_CHARACTER(hash));
                                auto fits = [&](const Ped& q) {
                                    if (!game::exists(q)) return false;
                                    const uint64_t k = game::modelOf(q);
                                    return k == baseModel || (game::exists(real) && k == game::modelOf(real));
                                };
                                Ped src = npc::selected();  // the copy you spawned (spawning selects it)
                                if (!fits(src)) src = real;
                                if (!fits(src)) src = g_last;
                                if (!fits(src))
                                    return util::notify("No %s to save from: select one in NPC Inspector, or be near %s", who.c_str(), who.c_str());
                                std::string what;
                                wardrobe::saveStoryLook(src, who, &what);
                                util::notify("%s", what.c_str());
                                ui::refresh();
                            });
                        }, "Save Look")
                        .exp();
                    continue;
                }
                if (g_spawnHere)
                    m.action(charName(c), "Spawn this story character next to you (only while the game has the character "
                             "loaded). An Unknown Character gets its name the first time the game has them loaded. Delete Last "
                             "Spawned and Delete All Spawned remove them like any ped from here.", [cc] {
                          const std::string nm = charName(cc);
                          jobs::post(("Spawning " + nm).c_str(), [cc, nm] {
                              pruneSpawned();
                              const Ped old = g_last;
                              Ped p = characterPed(cc);
                              if (!game::exists(p)) return util::notify("%s isn't available at this point of the story", nm.c_str());
                              learn(cc, p);
                              game::teleport(p, game::offset(game::me(), 0.f, 2.5f, 0.f));
                              if (g_despawnPrev && game::exists(old) && old != p) {  // Despawn Previous, as for any spawn
                                  deleteSpawned(old);
                                  g_spawned.erase(std::remove(g_spawned.begin(), g_spawned.end(), old), g_spawned.end());
                              }
                              if (std::find(g_spawned.begin(), g_spawned.end(), p) == g_spawned.end()) g_spawned.push_back(p);
                              g_last = p;
                              g_lastName = charName(cc);
                              npc::select(p);
                              util::notify("%s is here", g_lastName.c_str());
                              ui::refresh();
                          });
                      })
                        .right([cc] { renameCharacter(cc); }, "Rename")
                        .exp();
                else
                    m.action("Become " + charName(c), "Switch your model to this story character's model (while the game has the "
                             "character loaded). An Unknown Character gets its name the first time the game has them loaded.", [cc] {
                          const std::string nm = charName(cc);
                          jobs::post(("Becoming " + nm).c_str(), [cc, nm] {
                              Ped p = characterPed(cc);
                              uint64_t key = game::exists(p) ? game::modelOf(p) : 0;
                              if (!key) return util::notify("%s isn't available at this point of the story", nm.c_str());
                              learn(cc, p);
                              const std::string now = charName(cc);
                              if (game::setPlayerModel(key)) becameNote(now);
                              else util::notify("The game didn't switch to %s", now.c_str());
                              ui::refresh();
                          });
                      })
                        .right([cc] { renameCharacter(cc); }, "Rename")
                        .exp();
            }
        }
        addModelItems(m, cats[size_t(g_cat)].items, m.filter);
        // Model Changer > Player & Protagonists: the two Lucia models aren't listed (Become Lucia is), nor Jason's model
        // (Become Jason is). Ped Spawner: Jason's model row neither (the Jason row above spawns him dressed)
        if (cats[size_t(g_cat)].name == "Player & Protagonists" && m.filter.empty()) {
            bool jasonRowSeen = false, luciaRowSeen = false;  // the Jason row made above comes first: keep it, drop the model row after it
            m.items.erase(std::remove_if(m.items.begin(), m.items.end(), [&](const ui::Item& it) {
                              if (it.label == "Jason" && g_spawnHere && !jasonRowSeen) { jasonRowSeen = true; return false; }
                              if (it.label == "Lucia" && g_spawnHere && !luciaRowSeen) { luciaRowSeen = true; return false; }
                              if (it.label == "Jason" || it.label == "Lucia") return true;
                              return !g_spawnHere && it.label == "Lucia with Armored Outfit";
                          }), m.items.end());
        }
        // Ped Spawner > Player & Protagonists: Jason, Lucia and Lucia with Armored Outfit first, under the search row
        if (g_spawnHere && cats[size_t(g_cat)].name == "Player & Protagonists" && m.filter.empty()) {
            int at = 1;
            for (const char* want : {"Jason", "Lucia", "Lucia with Armored Outfit"})
                for (size_t k = size_t(at); k < m.items.size(); ++k)
                    if (m.items[k].label == want) {
                        std::rotate(m.items.begin() + at, m.items.begin() + long(k), m.items.begin() + long(k) + 1);
                        ++at;
                        break;
                    }
        }
    };
    // Animals: by class, by habitat, all of them, and the controls for playing as one.
    ui::get(g_animalMenu).rebuild = [](ui::Menu& m) {
        auto& cats = models::categories(models::PEDS);
        auto& all = models::list(models::PEDS);
        auto collect = [&](int field, const std::string& want) {  // field 1 class, 2 habitat; "" every animal
            std::vector<int> v;
            for (const models::Category& c : cats)
                if (isAnimalCategory(c.name) && (want.empty() || part(c.name, field) == want))
                    for (int i : c.items) v.push_back(i);
            std::sort(v.begin(), v.end(), [&](int a, int b) { return models::label(all[size_t(a)]) < models::label(all[size_t(b)]); });
            return v;
        };
        auto row = [&](const std::string& title, int field, const std::string& want, const char* desc) {
            const std::vector<int> v = collect(field, want);
            int n = 0;
            for (int i : v) n += shown(all[size_t(i)]) ? 1 : 0;
            if (!n) return;
            const std::string shownTitle = i18n::name("category", title.c_str(), title);
            m.link(shownTitle, g_catMenu, util::fmt(i18n::tr(desc).c_str(), n), [v, shownTitle] {
                 g_cat = -1;
                 g_pick = v;
                 g_pickTitle = shownTitle;
                 ui::get(g_catMenu).filter.clear();
             })
                .val([n] { return util::fmt("%d", n); });
        };
        static const char* const kClasses[] = {"Mammals", "Birds", "Reptiles", "Fish", "Amphibians", "Crustaceans & Insects"};
        for (const char* c : kClasses) row(c, 1, c, "%d animals.");
        row("Land", 2, "Land", "%d animals that live on land.");
        row("Water", 2, "Water", "%d animals that live in the water: become one in the water.");
        row("Sky", 2, "Sky", "%d birds and bats that fly.");
        row("All Animals", 0, "", "%d animals, A to Z.");
        m.link("Animal Controls", g_animalCtlMenu, i18n::tr("Attack, jump, call and fly when you're an animal: keys, pad and buttons."));
    };
    ui::get(g_animalCtlMenu).rebuild = [](ui::Menu& m) { animals::rows(m); };
    ui::get(g_searchMenu).rebuild = [](ui::Menu& m) {
        m.action("Search...", "Type part of a model name, e.g. \"police\" or \"shark\".", [] { search(g_searchMenu); })
            .val([] { return ui::get(g_searchMenu).filter.empty() ? std::string("(type)") : "\"" + ui::get(g_searchMenu).filter + "\""; });
        if (ui::get(g_searchMenu).filter.empty()) return;
        std::vector<int> all(models::list(models::PEDS).size());
        for (size_t i = 0; i < all.size(); ++i) all[i] = int(i);
        addModelItems(m, all, m.filter);
    };

    return id;
}

void tick() {}

void spawnNamed(const std::string& nameOrKey) {
    std::string s = util::trim(nameOrKey);
    if (s.empty()) return;
    const bool hex = s.size() > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X');
    spawnBeside(hex ? strtoull(s.c_str() + 2, nullptr, 16) : util::modelKey(s), s);
}

int changerMenu() { return g_changerMenu; }

}  // namespace peds
