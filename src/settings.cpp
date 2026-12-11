// Kerosene - Menu settings, diagnostics, about. Settings live in Kerosene\settings.ini.
//
// Translations (0.10.0): Menu Settings > Language, by xuanwoa (github.com/xuanwoa, pull request #15).
#include "kerosene.h"

extern bool g_unloaded;  // main.cpp

namespace settingsm {
namespace {
std::wstring path() { return util::dataDir() + L"settings.ini"; }
int g_waiting = -1;  // the hotkey waiting for a key press (Menu Settings > Hotkeys), or -1
int g_languageChoice = 0;

struct NativeCheck { const char* feature; const char* name; uint64_t id; };
// The natives each feature group stands on, checked with nativeExists in the running game.
const NativeCheck kChecks[] = {
    {"Spawner", "spawnVehicle (ViceHook)", 0},
    {"Spawner", "IS_MODEL_A_VEHICLE", 0xD21824F5CAB09D98ull},
    {"Spawner", "SET_PED_INTO_VEHICLE", 0x61E3F9C208A4F29Dull},
    {"Spawner", "DELETE_VEHICLE", 0x73B58F071DF56F62ull},
    {"Vehicle", "SET_VEHICLE_FIXED", 0x562E51A9867EED7Dull},
    {"Vehicle", "SET_VEHICLE_CHEAT_POWER_INCREASE", 0xAD41E5E73182066Bull},
    {"Vehicle", "MODIFY_VEHICLE_TOP_SPEED", 0x8B353295CA526C73ull},
    {"Vehicle", "GET_ENTITY_SPEED (speedometer)", 0x5ACC207E04945AEFull},
    {"Model", "SET_PLAYER_MODEL", 0x895CEAF912BFC7FFull},
    {"Model", "IS_MODEL_A_PED", 0x292E82253C0F6216ull},
    {"Story", "_CREATE_PERSISTENT_CHARACTER", 0x9A7C26AEB0891C98ull},
    {"NPC", "GET_PED_NEARBY_PEDS", 0x8173B594DC070A03ull},
    {"NPC", "GET_CLOSEST_PED", 0x58807E9B3CC54789ull},
    {"NPC", "GET_SCREEN_COORD_FROM_WORLD_COORD", 0x3374F13934AF2850ull},
    {"NPC", "TASK_COMBAT_PED", 0xF8453B7B0E991B7Bull},
    {"NPC", "TASK_FLEE_PED", 0x9202831602BAE8A5ull},
    {"NPC", "_GIVE_WEAPON_COLLECTION_TO_PED", 0x338DA2FB7665FB50ull},
    {"Weapons", "VI_GIVE_ITEM_TO_PED_ASYNC", 0xF6B90B9A3B4F8493ull},
    {"Weapons", "IS_PED_CARRYING_WEAPON (loadouts)", 0x2BD74AAD0D65E791ull},
    {"Weapons", "_REMOVE_PED_WEAPONS_OF_TYPE (loadouts)", 0xEA2BB98924C11E6Cull},
    {"Freecam", "CREATE_CAMERA", 0x15B993B9A8320786ull},
    {"Freecam", "RENDER_SCRIPT_CAMS", 0x1B6BD1B0CCD7EE98ull},
    {"World", "SET_TIME_SCALE", 0xAF7AB7A9697D509Full},
    {"World", "SET_WEATHER_TYPE", 0x01F6A4A5A6E8B0E5ull},
    {"World", "_SET_WEATHER_TYPE_FROZEN (Keep This Weather)", 0x247EEB5028B53208ull},
    {"World", "_GET_FORCED_WEATHER", 0x0A2C87B322A9F541ull},
    {"World", "CLEAR_AREA", 0x15882A4EC477D569ull},
};
}  // namespace

void load() {
    util::Ini ini;
    ini.load(path());
    i18n::setLanguage(ini.get("language", "en-US"));
    ui::Settings& s = ui::settings;
    s.language = i18n::language();
    s.x = std::max(0.f, std::min(0.75f, ini.getf("menu_x", s.x)));
    s.y = std::max(0.f, std::min(0.40f, ini.getf("menu_y", s.y)));
    s.width = std::max(0.20f, std::min(0.34f, ini.getf("menu_width", s.width)));
    ui::reloadThemes();
    s.accent = std::max(0, std::min(ui::themeCount() - 1, ini.geti("accent", s.accent)));
    if (int t = ui::themeByFile(ini.get("theme_file")); t >= 0) s.accent = t;  // custom themes are kept by file name
    // The 2026 holiday edition starts in the Christmas theme once; a theme picked after that is kept.
    if (!ini.geti("holiday_2026", 0)) s.accent = ui::kChristmasAccent;
    s.showHints = ini.geti("show_hints", s.showHints) != 0;
    s.textNudge = std::max(-0.3f, std::min(0.3f, ini.getf("text_nudge", s.textNudge)));
    s.experimental = ini.geti("experimental", s.experimental) != 0;
    for (int i = 0; i < int(ui::Hotkey::Count); ++i) {
        const ui::Hotkey h = ui::Hotkey(i);
        const std::string v = util::lower(util::trim(ini.get(ui::hotkeyIniKey(h), "auto")));
        s.keys[i] = (v.empty() || v == "auto") ? 0 : v == "none" ? (i == 0 ? 0 : -1) : ui::keyFromName(v);
        if (!s.keys[i] && !v.empty() && v != "auto")
            util::log("settings: %s = %s is not a key Kerosene can use; using %s", ui::hotkeyIniKey(h), v.c_str(),
                      ui::keyName(ui::autoHotkey(h)).c_str());
    }
    // A key the emulator uses would do both (F7 is larp's first-person view since larp 4.3: issue #5): back to
    // automatic, said once. After every key is read, so the key named is the one in effect.
    for (int i = 0; i < int(ui::Hotkey::Count); ++i) {
        const ui::Hotkey h = ui::Hotkey(i);
        std::string who;
        if (s.keys[i] <= 0 || !ui::reservedKey(s.keys[i], &who)) continue;
        const std::string was = ui::keyName(s.keys[i]);
        s.keys[i] = 0;
        util::log("settings: %s = %s is %s; using %s instead", ui::hotkeyIniKey(h), was.c_str(), who.c_str(),
                  ui::keyName(ui::hotkey(h)).c_str());
        util::toast("%s: %s is %s, so it's %s now", ui::hotkeyLabel(h), was.c_str(), who.c_str(), ui::keyName(ui::hotkey(h)).c_str());
    }
    s.toastOn = ini.geti("toast_on", s.toastOn) != 0;
    // toast_text_size: 0 Micro .. 4 Huge. Older settings have toast_size, 0 Small .. 3 Huge.
    if (!ini.get("toast_text_size").empty()) s.toastSize = std::max(0, std::min(4, ini.geti("toast_text_size", s.toastSize)));
    else if (!ini.get("toast_size").empty()) s.toastSize = std::max(0, std::min(3, ini.geti("toast_size", 1))) + 1;
    s.toastColor = std::max(0, std::min(5, ini.geti("toast_color", s.toastColor)));
    s.toastSeconds = std::max(1, std::min(10, ini.geti("toast_seconds", s.toastSeconds)));
    s.toastX = std::max(0.f, std::min(0.90f, ini.getf("toast_x", s.toastX)));
    s.toastY = std::max(0.f, std::min(0.90f, ini.getf("toast_y", s.toastY)));
    s.muteInput = ini.geti("mute_input", s.muteInput) != 0;
    s.pauseMenu = ini.geti("pause_menu", s.pauseMenu) != 0;
    s.dx12Menu = ini.geti("dx12_menu", s.dx12Menu) != 0;
    s.smoothMenu = ini.geti("smooth_menu", s.smoothMenu) != 0;
    s.clock12 = ini.geti("clock_12h", s.clock12) != 0;
    s.font = util::trim(ini.get("menu_font", s.font));
    s.textScale = std::max(70, std::min(150, ini.geti("text_scale", s.textScale)));
    s.showExp = ini.geti("show_exp", s.showExp) != 0;
    s.textShadow = ini.geti("text_shadow", s.textShadow) != 0;
    s.padCombo = std::max(0, std::min(int(ui::padComboNames().size()) - 1, ini.geti("pad_menu_combo", s.padCombo)));
    {
        const std::string bk = util::lower(util::trim(ini.get("bind_key", "delete")));
        const int vk = ui::keyFromName(bk);
        if (vk) s.bindKey = vk;
        else if (bk == "none") s.bindKey = 0;  // cleared (Clear All Hotkeys)
        const std::string sk = util::lower(util::trim(ini.get("search_key", "home")));
        const int svk = ui::keyFromName(sk);
        if (svk) s.searchKey = svk;
        else if (sk == "none") s.searchKey = 0;
    }
    addons::readSettings(ini);
    // Clean recording mode always starts off, so a fresh game never hides the menu's notifications.
}

void save() {
    util::Ini ini;
    ini.load(path());  // keep keys other modules store here (freecam_cam_hash)
    const ui::Settings& s = ui::settings;
    ini.setf("menu_x", s.x);
    ini.setf("menu_y", s.y);
    ini.setf("menu_width", s.width);
    ini.seti("accent", s.accent);
    ini.set("theme_file", ui::themeFile(s.accent));
    ini.seti("holiday_2026", 1);
    ini.seti("show_hints", s.showHints);
    ini.set("language", s.language.empty() ? "en-US" : s.language);
    ini.setf("text_nudge", s.textNudge);
    ini.seti("experimental", s.experimental);
    for (int i = 0; i < int(ui::Hotkey::Count); ++i)
        ini.set(ui::hotkeyIniKey(ui::Hotkey(i)), s.keys[i] > 0 ? ui::keyName(s.keys[i]) : s.keys[i] < 0 ? std::string("none") : std::string("auto"));
    ini.seti("toast_on", s.toastOn);
    ini.seti("toast_text_size", s.toastSize);
    ini.seti("toast_color", s.toastColor);
    ini.seti("toast_seconds", s.toastSeconds);
    ini.setf("toast_x", s.toastX);
    ini.setf("toast_y", s.toastY);
    ini.seti("mute_input", s.muteInput);
    ini.seti("pause_menu", s.pauseMenu);
    ini.seti("dx12_menu", s.dx12Menu);
    ini.seti("smooth_menu", s.smoothMenu);
    ini.seti("clock_12h", s.clock12);
    ini.set("menu_font", s.font);
    ini.seti("text_scale", s.textScale);
    ini.seti("show_exp", s.showExp);
    ini.seti("text_shadow", s.textShadow);
    ini.seti("pad_menu_combo", s.padCombo);
    ini.set("bind_key", s.bindKey ? ui::keyName(s.bindKey) : std::string("none"));
    ini.set("search_key", s.searchKey ? ui::keyName(s.searchKey) : std::string("none"));
    addons::writeSettings(ini);
    ini.save(path(), "# Kerosene settings (written by the menu; safe to edit while the game is closed)\n"
                     "# Hotkeys (menu_key, clean_key, ghost_key, noclip_key, first_person_key): F1-F12, Home, End, Page Up, Page Down, Delete,\n"
                     "# Num *, Num /, Num -, Num +, Scroll Lock, Pause, none (unassigned, not for menu_key) or auto (F7/F8/F9/F11/F5; F6/F10/F9/F11/F5 under darner;\n"
                     "# F5/F8/F4/F11/F12 under larp; F4/F3/F2/F11/F12 under Vodka).\n"
                     "# Not the emulator's own keys: darner F1-F3/F7/F8, larp F6/F7/F9/F10 (and F2), Vodka F5-F10.\n");
}

int buildMenu() {
    int id = ui::create("Menu Settings", "menu_settings");
    int diag = ui::create("Diagnostics", "diagnostics");
    int about = ui::create("About", "about");
    int keysM = ui::create("Hotkeys", "hotkeys");
    int notifM = ui::create("Notifications", "notifications");
    int textM = ui::create("Text & Font", "text_font");
    std::vector<std::string> accents = ui::themeNames();
    ui::Settings& s = ui::settings;
    g_languageChoice = s.language == "zh-CN" ? 1 : 0;
    auto persist = [] { save(); };

    int layoutM = ui::create("Themes & Menu Layout", "themes_layout");
    int renderM = ui::create("Render, Recording & Experimental", "render_experimental");
    int maintM = ui::create("Maintenance", "maintenance");
    // Text & Font works in the in-game renderer only (font, sizes and measuring come from it)
    const bool dx12 = gfx::active();

    ui::get(id)
        .list("Language", &g_languageChoice, i18n::languages(), "Saved to settings.ini; reload the plugin for the new language to take effect.", [] {
            ui::settings.language = g_languageChoice == 1 ? "zh-CN" : "en-US";
            save();
            util::notify("Language saved: %s. Reload Kerosene to apply it.", ui::settings.language.c_str());
        })
        .link("Themes & Menu Layout", layoutM, "Where the menu sits, how wide it is, its colours and themes, the footer key hints, "
              "game input while it's open, and Text & Font.")
        .link("Render, Recording & Experimental", renderM, "Experimental options, clean recording, the menu on the pause screen and the in-game (DX12) renderer.")
        .link("Notifications", notifM, "The messages Kerosene shows when you use an option: on or off, text size, bar colour, how long, where.")
        .link("Hotkeys", keysM, "The keys that open the menu, toggle clean recording, Ghost Observer, Noclip and First Person. Press one, then the new key.")
        .link("Diagnostics", diag, "What this game build supports, checked live.")
        .link("Maintenance", maintM, "Reload the data files, turn every effect off, reset the menu's look, unload " PUREKEROSENE_NAME " or reload the plugins.")
        .link("About", about, "Version, credits and licences.");

    ui::get(layoutM)
        .link("Text & Font", textM, dx12 ? "Font, text size, text shadow and the EXP badges."
                                          : "Needs Render In DX12 (Render, Recording & Experimental), then a restart of the game.");
    if (!dx12) ui::get(layoutM).na();
    ui::get(layoutM)
        .real("Position X", &s.x, 0.0f, 0.75f, 0.005f, "%.3f", "Horizontal position (0 = left edge). Saved automatically.", persist)
        .real("Position Y", &s.y, 0.0f, 0.40f, 0.005f, "%.3f", "Vertical position (0 = top edge).", persist)
        .real("Menu Width", &s.width, 0.20f, 0.34f, 0.005f, "%.3f", "Width as a fraction of the screen.", persist)
        .list("Accent Color", &s.accent, accents, "Neon accent for the selection bar, sliders and gradients. Christmas (Limited) adds a red and green banner and a candy-cane title bar. "
              "Custom themes: drop a .ini file in PureKerosene\\themes and it's listed here (see themes\\README.txt). "
              "A theme file you're editing is re-read as soon as you save it.", persist)
        .toggle("Footer Key Hints", &s.showHints, "Show the controls under the menu.", persist)
        .toggle("Mute Game Input While Menu Is Open", &s.muteInput,
                "While the menu is open the game gets no keyboard or controller input (your character stands still, no buttons reach the game), like Menyoo. "
                "The keyboard is always blocked while the menu is open; this adds the controller.", persist)
        .action("Reload Themes", "Re-scan PureKerosene\\themes for theme files (also done every time the menu opens).", [] {
            int n = ui::reloadThemes();
            util::notify("%d custom theme%s found", n, n == 1 ? "" : "s");
        });

    ui::get(renderM)
        .toggle("Experimental Options", &s.experimental,
                "EXP options are built on natives whose GTA VI arguments aren't confirmed in game yet. Off: they're locked.", persist)
        .toggle("Clean Recording Mode", &s.cleanMode,
                "For OBS: while the menu is closed, " PUREKEROSENE_NAME " draws nothing (no marker, freecam bar or notifications). Works with both "
                "ViceHook's overlay and Render In DX12. Hotkey: see Hotkeys.")
        .toggle("Menu On Pause Screen", &s.pauseMenu,
                "Lets the menu open and work while GTA's pause menu is open. Actions you pick there run when you resume. "
                "Switching it on starts a small helper thread; if the game misbehaves, switch it off.", persist)
        .exp()
        .toggle("Render In DX12", &s.dx12Menu,
                "Draws the menu inside the game's own picture (DX12) instead of ViceHook's overlay window: the same look on the pause "
                "screen, visible with another window in front, images everywhere, and the Text & Font settings. "
                "Takes effect the next time the game starts.",
                [] {
                    save();
                    util::notify(ui::settings.dx12Menu == gfx::active() ? "Drawing unchanged" : "Restart the game for this to take effect");
                })
        .exp()
        .toggle("Smooth Menu", &s.smoothMenu,
                "With Render In DX12: while the menu is open it runs at the game's frame rate (input, scrolling and the highlight on "
                "the render thread) instead of the script's 30-45 ticks a second. Actions still run on the script thread, a moment "
                "later; live values refresh at script speed. Off: the menu runs on the script thread as before.", persist)
        .exp();

    ui::get(maintM)
        .action("Reload Data Files", "Re-read vehicles.txt, peds.txt, bookmarks.txt and locations.txt from the PureKerosene folder.", [] {
            models::load();
            bookmarks::load();
            locations::load();
            util::notify("Data files reloaded");
            addons::event(KEROSENE_EVENT_DATA_RELOADED);
        })
        .action("Turn Everything Off", "Switch off every Kerosene effect: player, world, visuals, NPC, freecam, noclip.", [] {
            freecam::ghost(false);
            freecam::setActive(false);
            noclip::off();
            firstperson::off();
            player::reset();
            world::reset();
            visuals::reset();
            npc::reset();
            util::notify("All Kerosene effects off");
            addons::event(KEROSENE_EVENT_EFFECTS_OFF);
        })
        .action("Reset UI", "Default position, size, colours and text settings.", [] {
            ui::Settings keep = ui::settings;
            ui::settings = ui::Settings{};
            ui::settings.experimental = keep.experimental;
            for (int i = 0; i < int(ui::Hotkey::Count); ++i) ui::settings.keys[i] = keep.keys[i];  // Hotkeys has its own reset
            ui::settings.bindKey = keep.bindKey;
            ui::settings.muteInput = keep.muteInput;
            ui::settings.pauseMenu = keep.pauseMenu;
            ui::settings.dx12Menu = keep.dx12Menu;
            ui::settings.smoothMenu = keep.smoothMenu;
            ui::settings.language = keep.language;
            save();
            ui::applyFont();
            util::notify("Menu UI reset");
        })
        .action("Unload PureKerosene", "Turns everything off and ignores the menu key until the game restarts (or ViceHook's Insert reload).", [] {
            freecam::ghost(false);
            freecam::setActive(false);
            noclip::off();
            firstperson::off();
            player::reset();
            world::reset();
            visuals::reset();
            npc::reset();
            bodyshape::off();
            addons::shutdown();
            ui::close();
            extras::releaseInput();
            g_unloaded = true;
            util::notify(PUREKEROSENE_NAME " unloaded");
        });
    ui::get(maintM).toggle("Model Swap Watch (log)", swapwatch::flag(),
            "Research, read only, off at every start: while on, each time the ped you control changes (a model swap or a restore by "
            "any menu), ViceHook.log gets that ped, its model and inventory ID, Jason's and Lucia's, the balances, the weapons, "
            "and where the inventory IDs sit in the ped's data (then what changed there 1 s and 5 s later). Nothing in the game "
            "is changed.",
            [] { swapwatch::toggled(); });
    ui::get(maintM).action("Reload Plugins",
            "Unloads every plugin in the mods folder and loads it again (what ViceHook's Insert key did; this ViceHook build has "
            "no Insert key). PureKerosene restarts with it: if Render In DX12 is on and can't carry over, the menu goes back to "
            "ViceHook's overlay until you restart the game.",
            [] {
                typedef void(__cdecl * ReloadFn)();
                HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
                const auto reload = vh ? reinterpret_cast<ReloadFn>(GetProcAddress(vh, "reloadPlugins")) : nullptr;
                if (!reload) return util::notify("Needs the PureKerosene build of ViceHook (open ViceHook's console with ` and type reload)");
                util::notify("Reloading the plugins...");
                reload();
            });

    // Hotkeys: press a row, then the new key (Esc cancels). Two hotkeys can't share a key.
    ui::get(keysM).rebuild = [](ui::Menu& m) {
        for (int i = 0; i < int(ui::Hotkey::Count); ++i) {
            const ui::Hotkey h = ui::Hotkey(i);
            m.action(ui::hotkeyLabel(h),
                     "Press this, then the key you want: F1-F12, Home, End, Page Up/Down, Delete, numpad * / - +, Scroll Lock "
                     "or Pause. Esc cancels.",
                     [h] {
                         g_waiting = int(h);
                         ui::refresh();
                         ui::captureKey([h](int vk) {
                             g_waiting = -1;
                             if (!vk) {
                                 util::notify("%s unchanged", ui::hotkeyLabel(h));
                                 return ui::refresh();
                             }
                             std::string who;
                             if (ui::reservedKey(vk, &who)) {
                                 util::notify("%s is %s: pick another key", ui::keyName(vk).c_str(), who.c_str());
                                 return ui::refresh();
                             }
                             // A key you picked for another hotkey: change that one first. One an automatic hotkey has:
                             // that one moves to a spare key.
                             int moved = -1;
                             for (int j = 0; j < int(ui::Hotkey::Count); ++j) {
                                 if (j == int(h) || ui::hotkey(ui::Hotkey(j)) != vk) continue;
                                 if (ui::settings.keys[j]) {
                                     util::notify("%s is already %s: change that one first", ui::keyName(vk).c_str(),
                                                  ui::hotkeyLabel(ui::Hotkey(j)));
                                     return ui::refresh();
                                 }
                                 moved = j;
                             }
                             ui::settings.keys[int(h)] = vk;
                             save();
                             if (moved >= 0)
                                 util::notify("%s: %s (%s moves to %s)", ui::hotkeyLabel(h), ui::keyName(vk).c_str(),
                                              ui::hotkeyLabel(ui::Hotkey(moved)), ui::keyName(ui::hotkey(ui::Hotkey(moved))).c_str());
                             else
                                 util::notify("%s: %s", ui::hotkeyLabel(h), ui::keyName(vk).c_str());
                             ui::refresh();
                         });
                     })
                .val([h] {
                    if (g_waiting == int(h) && ui::capturingKey()) return std::string("Press a key...");
                    if (ui::settings.keys[int(h)] < 0) return std::string("None");
                    const std::string name = ui::keyName(ui::hotkey(h));
                    return ui::settings.keys[int(h)] ? name : name + " (auto)";
                });
        }
        m.action("Assign Key To Option", "The key you press on a highlighted action in the menu to bind a key to it. Press this, then the key.", [] {
                ui::captureKey([](int vk) {
                    if (!vk) return ui::refresh();
                    std::string who;
                    if (ui::reservedKey(vk, &who)) { util::notify("%s is %s: pick another key", ui::keyName(vk).c_str(), who.c_str()); return ui::refresh(); }
                    ui::settings.bindKey = vk;
                    save();
                    util::notify("Assign Key To Option: %s", ui::keyName(vk).c_str());
                    ui::refresh();
                });
            })
            .val([] { return ui::capturingKey() ? std::string("Press a key...") : ui::settings.bindKey ? ui::keyName(ui::settings.bindKey) : std::string("None"); });
        m.action("Search Key", "Opens Search from anywhere in the menu, and opens the menu straight into Search when it's closed. "
                 "Press this, then the key.", [] {
                ui::captureKey([](int vk) {
                    if (!vk) return ui::refresh();
                    std::string who;
                    if (ui::reservedKey(vk, &who)) { util::notify("%s is %s: pick another key", ui::keyName(vk).c_str(), who.c_str()); return ui::refresh(); }
                    if (vk == ui::settings.bindKey) { util::notify("%s is the Assign Key To Option key: pick another", ui::keyName(vk).c_str()); return ui::refresh(); }
                    ui::settings.searchKey = vk;
                    save();
                    util::notify("Search Key: %s", ui::keyName(vk).c_str());
                    ui::refresh();
                });
            })
            .val([] { return ui::capturingKey() ? std::string("Press a key...") : ui::settings.searchKey ? ui::keyName(ui::settings.searchKey) : std::string("None"); });
        m.action("Reset Hotkeys", "Back to automatic: F7 / F8 / F9 / F11 / F5 under VIctory, F6 / F10 / F9 / F11 / F5 under darner (it uses F7 and F8), "
                 "F5 / F8 / F4 / F11 / F12 under larp, and F4 / F3 / F2 / F11 / F12 under Vodka.", [] {
                for (int& k : ui::settings.keys) k = 0;
                ui::settings.padCombo = 0;
                ui::settings.bindKey = VK_DELETE;
                ui::settings.searchKey = VK_HOME;
                save();
                util::notify("Hotkeys reset: %s / %s / %s / %s / %s", ui::keyName(ui::hotkey(ui::Hotkey::Menu)).c_str(),
                             ui::keyName(ui::hotkey(ui::Hotkey::CleanMode)).c_str(), ui::keyName(ui::hotkey(ui::Hotkey::Ghost)).c_str(),
                             ui::keyName(ui::hotkey(ui::Hotkey::Noclip)).c_str(), ui::keyName(ui::hotkey(ui::Hotkey::FirstPerson)).c_str());
                ui::refresh();
            })
            .action("Clear All Hotkeys", "Leaves every hotkey except Open / Close Menu unassigned, Assign Key To Option too (no key does anything). "
                    "Pick a key again to assign one.", [] {
                for (int i = 1; i < int(ui::Hotkey::Count); ++i) ui::settings.keys[i] = -1;
                ui::settings.bindKey = 0;
                ui::settings.searchKey = 0;
                save();
                util::notify("All hotkeys cleared (the menu key stays)");
                ui::refresh();
            })
            .list("Pad: Open / Close Menu", &ui::settings.padCombo, ui::padComboNames(),
                  "The pad buttons that open and close the menu: hold the first, press the second (RB = R1, LB = L1, A = Cross, "
                  "X = Square on PlayStation). Left / Right picks another.", [] {
                      save();
                      util::notify("Pad: %s opens the menu", ui::padComboName().c_str());
                  })
            .info("Emulator", "The automatic keys depend on it: darner uses F1-F3, F7 and F8 for its own menus; larp F6 (mouse), "
                  "F7 (first person), F9 and F10 (GIMZZY's build F2 too); Vodka F5 to F10 (on foot, cursor, first person, camera, HUD, "
                  "menu). Those keys can't be hotkeys.",
                  [] { return std::string(ui::layerName()); });
    };

    // Notifications
    {
        static const std::vector<std::string> kSizes = {"Micro", "Small", "Medium", "Large", "Huge"};
        static const std::vector<std::string> kColors = {"Menu Theme", "Dark", "Black", "Midnight Blue", "Wine", "Forest"};
        ui::get(notifM)
            .toggle("Show Notifications", &s.toastOn, "Switch the messages off completely (they are still written to ViceHook.log).", persist)
            .list("Text Size", &s.toastSize, kSizes, "Size of the message text. The bar always fits the text.", persist)
            .list("Bar Colour", &s.toastColor, kColors, "Menu Theme follows the colour you picked in Accent Color.", persist)
            .integer("Show For", &s.toastSeconds, 1, 10, 1, "%d s", "How long each message stays on screen.", persist)
            .real("Position X", &s.toastX, 0.0f, 0.90f, 0.005f, "%.3f", "Horizontal position (0 = left edge).", persist)
            .real("Position Y", &s.toastY, 0.0f, 0.90f, 0.005f, "%.3f", "Vertical position (0 = top edge). Messages stack downwards from here.", persist)
            .action("Test Notification", "Shows a sample message with the current settings.", [] {
                const bool was = ui::settings.toastOn;
                ui::settings.toastOn = true;
                toasts::push("This is a test notification");
                ui::settings.toastOn = was;
            })
            .action("Reset Notifications", "Back to the defaults: on, medium text, menu colour, 3 seconds, top left.", [] {
                const ui::Settings d;
                ui::settings.toastOn = d.toastOn; ui::settings.toastSize = d.toastSize; ui::settings.toastColor = d.toastColor;
                ui::settings.toastSeconds = d.toastSeconds; ui::settings.toastX = d.toastX; ui::settings.toastY = d.toastY;
                save();
                util::notify("Notifications reset");
            });
    }

    ui::get(diag).rebuild = [](ui::Menu& m) {
        m.info(PUREKEROSENE_NAME, "Plugin version.", [] { return std::string("v" PUREKEROSENE_VERSION); })
            .info("Game Build", "Kerosene was built and checked against " KEROSENE_GAME_BUILD_STR ".", [] {
                uint32_t v = getGameVersion();
                return v == KEROSENE_GAME_BUILD ? std::string(KEROSENE_GAME_BUILD_STR " (OK)") : util::fmt("%u (untested)", v);
            })
            .info("ViceHook", "Hook version.", [] {
                uint32_t v = getHookVersion();
                return util::fmt("%u.%u.%u", (v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF);
            })
            .info("One Copy Check", "Only one copy of Kerosene runs a game: any other copy in the mods folder waits (or, if it's older "
                  "than 0.9.1, is stopped and named in a notification), so nothing happens twice.", [] { return instance::status(); })
            .info("Vehicle Models", "Accepted by the game / checked / listed.", [] {
                return util::fmt("%d / %d / %zu", models::accepted(models::VEHICLES), models::checked(models::VEHICLES), models::list(models::VEHICLES).size());
            })
            .info("Ped Models", "Accepted by the game / checked / listed.", [] {
                return util::fmt("%d / %d / %zu", models::accepted(models::PEDS), models::checked(models::PEDS), models::list(models::PEDS).size());
            })
            .info("Camera Rotation Units", "Learned in game from the gameplay camera.", [] { return i18n::tr(game::rotIsDegrees() ? "degrees" : "radians"); })
            .info("Background Job", "", [] { return jobs::busy() ? i18n::tr(jobs::current()) : i18n::tr("idle"); })
            .info("Weapon Carry Classes", "Loadouts sort weapons into long guns, handguns and melee by the class the game itself reads "
                  "(game build 1.0.2.1). Without it they go by weapon group.", [] {
                std::string why;
                return carry::supported(&why) ? std::string("read from the game") : "by weapon group (" + why + ")";
            });
        for (const NativeCheck& c : kChecks) {
            bool ok = c.id == 0 || game::nativeOk(c.id);
            m.info(util::fmt("%s: %s", c.feature, c.name), ok ? "Bound in this game build." : "NOT found in this game build: the feature can't work.",
                   [ok] { return i18n::tr(ok ? "bound" : "MISSING"); });
            if (!ok) m.na();
        }
    };

    ui::get(about)
        .info(PUREKEROSENE_NAME, "Kerosene, customized by " PUREKEROSENE_AUTHOR ": a story-mode menu for GTA VI under VIctory, built on the ViceHook SDK.", [] { return std::string("v" PUREKEROSENE_VERSION); })
        .info("Target", "", [] { return std::string(KEROSENE_GAME_BUILD_STR); })
        .info("ViceHook", "Script hook, overlay and spawn calls: github.com/0x000NULL/vicehook (MIT).")
        .info("GTA VI NativeDB", "Native names and signatures: ScriptHook VI's NativeDB (CC BY 4.0), github.com/modpapi/scripthook-vi.")
        .info("Model Names", "Public GTA VI name list (ViceViewerVI, MIT; OpenVI-CE file list). Keys are MurmurHash3 of the names.")
        .info("Translation", "Simplified Chinese and the translation system: xuanwoa (github.com/xuanwoa), pull request #15.")
        .info("Wardrobe for Any Ped", "The CMetaPed load-and-equip path behind it: nvianin (github.com/nvianin), issue #1.")
        .info("Character Looks", "A ped in one of its model's own looks: dschmidt10 (github.com/dschmidt10), pull request #26, after the Protagonist Swap Mod (github.com/Sweet-Victory).")
        .info("No Ragdoll", "Holding against explosions, and the high-fall recovery: lemonteaau (github.com/lemonteaau), pull request #16.")
        .info("Take Off Everything", "The game's MetaPed removal routine behind it: arcalone (github.com/arcalone), issue #13.")
        .info("Addons", "The addon API, other plugins' pages under Addons: NaVAWU (github.com/NaVAWU), pull request #30.")
        .info("Vodka and NPCs", "The Vodka port, Play as Nearest NPC, Saved Character Looks, Select Nearest Ped, Unlimited Focus and the "
              "idea of Saved NPCs: woxa99 (github.com/woxa99), pull request #20.")
        .info("Focus", "Refill Focus and the special-ability natives behind Unlimited Focus, checked in game: Gamen0ut (github.com/Gamen0ut), "
              "pull request #56.")
        .info("Fuel and No Key", "No Key Needed, Unlock (No Key), Refuel and Infinite Fuel: Gamen0ut, pull request #54, after "
              "oakboat/gta6master and VISE (both MIT).")
        .info("Wanted Level", "The Wanted Level page, 6 stars and Lock Wanted Level: Gamen0ut, pull request #58.")
        .info("Criminal Profile", "The temperament score and its setter: lixiangwuxian (github.com/lixiangwuxian), pull request #35. "
              "Irredeemable and the lock: Gamen0ut, pull request #55.")
        .info("Relationship", "Set past the story's range, with a lock: Gamen0ut, pull request #57, after oakboat/gta6master (MIT).")
        .info("Reveal Map", "The game's one fog map, found in the running game: Kyuhl (github.com/Kyuhl), pull request #48.")
        .info("Body Shape", "Body sliders, size, face, fit and bounce: the Modmee Character Editor by Modmee (github.com/Modmee), built on the research of KLVS and Z-ROX; body control names from SixNG by holdmysocks.")
        .info("Offline Only", "Story mode only. Kerosene never touches online play.")
        .info("Customization", "Customized by " PUREKEROSENE_AUTHOR ".", [] { return std::string(PUREKEROSENE_AUTHOR); });
    // ---- Text & Font ----
    static int s_fontChoice = 0;
    ui::get(textM).rebuild = [](ui::Menu& m) {
        ui::Settings& st = ui::settings;
        static std::vector<std::string> names;
        names = ui::fontNames();
        s_fontChoice = 0;
        for (size_t i = 0; i < names.size(); ++i)
            if (names[i] == st.font) s_fontChoice = int(i);
        m.list("Font", &s_fontChoice, names,
               "The menu's font. "
               "Segoe UI Semibold looks like the overlay. Add your own: put a .ttf or .otf file in PureKerosene\\fonts.",
               [] {
                   if (s_fontChoice >= 0 && s_fontChoice < int(names.size())) ui::settings.font = names[size_t(s_fontChoice)];
                   save();
                   ui::applyFont();
               });
        m.integer("Text Size", &st.textScale, 70, 150, 5, "%d%%",
                  "Every text in the menu, as a percentage of the theme's size. Rows keep their height. Notifications have their own size (Notifications).", [] { save(); });
        m.toggle("Text Shadow", &st.textShadow, "A soft shadow under all menu text: easier to read over bright scenes.", [] { save(); });
        m.toggle("Show EXP Badges", &st.showExp,
                 "The EXP tags on experimental options. Off hides the tags only: those options still work (or stay locked) as before.",
                 [] { save(); });
        m.real("Text Vertical Nudge", &st.textNudge, -0.30f, 0.30f, 0.02f, "%+.2f",
               "Raise or lower text inside its rows if it sits off-centre on your setup.", [] { save(); });
    };
    return id;
}

}  // namespace settingsm
