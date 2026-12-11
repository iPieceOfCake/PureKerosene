// Kerosene - entry point. Two script fibers: the UI fiber (input, menu, per-frame features, HUD) never
// waits; the worker fiber (jobs.cpp) runs anything that has to wait for the game. Only one copy of Kerosene runs a
// game (instance.cpp): any other copy's UI fiber waits in instance::waitForTurn and does nothing.
#include "kerosene.h"

HMODULE g_module = nullptr;
bool g_unloaded = false;

namespace {
void buildMenus() {
    const int home = ui::create("Main Menu", "main_menu");  // id 0: where the menu opens
    const int playerM = player::buildMenu();
    const int spawner = vehicles::buildSpawner();
    const int vopts = vehicles::buildOptions();
    const int weaponsM = weapons::buildMenu();
    const int pedM = peds::buildMenu();
    const int wardrobeM = wardrobe::buildMenu();
    const int animsM = anims::buildMenu();
    const int npcM = npc::buildMenu();
    const int guardsM = bodyguards::buildMenu();
    const int creator = freecam::buildMenu();
    const int locs = locations::buildMenu();
    const int marks = bookmarks::buildMenu();
    const int worldM = world::buildWorld();
    const int visualsM = visuals::buildMenu();
    const int timeM = world::buildTime();
    const int weatherM = world::buildWeather();
    const int mission = world::buildMission();
    const int itemsM = extras::buildItems();
    const int addonsM = addons::buildMenu();
    const int settingsM = settingsm::buildMenu();

    {   // Peds > NPC Inspector, first row
        ui::Menu& pm = ui::get(pedM);
        pm.link("NPC Inspector", npcM, "Director mode: scan, select, marker, and command nearby peds.");
        std::rotate(pm.items.begin(), pm.items.end() - 1, pm.items.end());
    }
    ui::get(pedM).link("Animations", animsM, "Every scenario animation in the game, on the ped selected in NPC Inspector, the nearest ped "
                       "or everyone nearby.", [] { anims::targetSelectedPed(); });
    npc::addScenarioRow(pedM);  // Scenario, under Animations
    {   // Peds > Current Model, first row
        ui::Menu& pm = ui::get(pedM);
        pm.info("Current Model", "The model you're playing as.", [] { return peds::pedName(game::me()); });
        std::rotate(pm.items.begin(), pm.items.end() - 1, pm.items.end());
    }
    ui::get(home)
        .link("Player", playerM, "God mode, invisibility, noclip, first person, wanted level, cash, vitals.")
        .link("Weapons", weaponsM, "Every weapon by name, loadouts, infinite ammo, explosive rounds and gun modes.")
        .link("Vehicle Spawner", spawner, "Every vehicle in the game by category, spawn inside, despawn previous.")
        .link("Vehicle Options", vopts, "Speedometer, repair, performance, indestructible, paint.")
        .link("Wardrobe", wardrobeM, "Your clothes, hair, tattoos and accessories from the game's whole catalog (Jason's and Lucia's wardrobe, or the model you became in Peds), and Jason's and Lucia's Body Shape.")
        .link("Model Changer", peds::changerMenu(), "Become any ped the game accepts: Play as or Copy the nearest NPC, story characters, "
              "police, gangs, animals and more. Restore Original Character brings you back.")
        .link("Animations", animsM, "Every scenario animation in the game (dance, smoke, sit, lean, phone, workout...), on you. Other peds: Peds > Animations.", [] { anims::targetYou(); })
        .link("Peds", pedM, "Spawn any ped beside you, or become one. Story, police, gangs, animals and the rest.")
        .link("Bodyguards", guardsM, "Armed guards that follow you, ride with you and fight anyone who comes for you.")
        .link("Creator & Freecam", creator, "Ghost Observer, detached freecam, saved freecam locations.")
        .link("Teleport & Bookmarks", marks, "Waypoint, coordinates and your saved spots.")
        .link("World", worldM, "Freeze traffic and peds, riot mode, clear area, density.")
        .link("Visuals", visualsM, "ESP for peds and vehicles, waypoint marker, crosshair, radar, info panel, recording.")
        .link("Time", timeM, "Slow motion, game speed, time-of-day scrubber, freeze the clock.")
        .link("Weather", weatherM, "The weather and everything about it.")
        .link("Mission", mission, "Force a mission fail.")
        .link("Item Spawner", itemsM, "Put an Apple, Protein Bar, Protein Shake or Raine water in your hand, used at once with its buff.")
        .link("Addons", addonsM, "Pages added by other plugins that use Kerosene's addon API.")
        .link("Menu Settings", settingsM, "Position, colours, hotkeys, clean recording mode, diagnostics.");
}

void uiMain() {
    // One UI per copy: a host that starts this script twice gets one menu, not two that both act on every key.
    static bool started = false;
    if (started) {
        util::log("UI script started a second time in this copy: the second one stops");
        return;
    }
    started = true;
    instance::waitForTurn();  // another copy of Kerosene may already run this game: then nothing below runs
    srand(GetTickCount());
    settingsm::load();
    ui::applyFont();  // the in-game renderer's font (when it is on)
    speedometer::load();
    visuals::load();
    models::load();
    bookmarks::load();
    locations::load();
    buildMenus();

    // One log line for the start (the notification says the same, so it isn't logged a second time).
    const uint32_t ver = getGameVersion();
    const std::string key = ui::keyName(ui::hotkey(ui::Hotkey::Menu));
    util::log(PUREKEROSENE_NAME " v%s ready (game %u, ViceHook %06X, %s): %s opens the menu", PUREKEROSENE_VERSION, ver, getHookVersion(),
              ui::layerName(), key.c_str());
    if (ver != KEROSENE_GAME_BUILD)
        util::toast(PUREKEROSENE_NAME " v%s: untested game build %u (made for " KEROSENE_GAME_BUILD_STR ")", PUREKEROSENE_VERSION, ver);
    else
        util::toast(PUREKEROSENE_NAME " v%s ready: %s opens the menu (pad: %s)", PUREKEROSENE_VERSION, key.c_str(), ui::padComboName().c_str());

    bool recovered = false;
    double last = util::now();
    for (;;) {
        pausemenu::beat();
        ui::drainDeferred();
        gfx::begin();  // this tick's drawing goes to the in-game renderer when it's on
        const double now = util::now();
        const float dt = float(std::min(0.1, std::max(0.0, now - last)));
        last = now;
        if (!instance::heartbeat(now)) {  // another copy took this game over: stand by until it's ours again
            instance::waitForTurn();
            last = util::now();
            continue;
        }
        if (!g_unloaded) {
            if (!recovered && game::me().valid()) {
                freecam::recoverAfterReload();
                noclip::recoverAfterReload();
                recovered = true;
            }
            ui::tick(now, dt);  // input first: features below read this frame's keys
            if (ui::keyPressed(ui::hotkey(ui::Hotkey::CleanMode)) && !ui::textInputActive() && !ui::capturingKey()) {
                ui::settings.cleanMode = !ui::settings.cleanMode;
                if (!ui::settings.cleanMode) util::notify("Clean recording mode off");
            }
            models::validateSome(40);
            game::learnRotationUnits();
            game::trackAim(now);
            player::tick(now);
            criminal::tick(now);
            relation::tick(now);
            weapons::tick(now);
            vehicles::tick(now);
            wardrobe::tick(now);
            teleport::tick(now);
            speedometer::tick(now);
            visuals::tick(now);
            peds::tick();
            game::transformTick(now);
            npc::tick(now);
            bodyguards::tick(now);
            world::tick(now);
            noclip::tick(now, dt);
            animals::tick(now);
            freecam::tick(now, dt);
            firstperson::tick(now);
            selftest::tick(now);
            lab::tick(now);
            bodyshape::tick(now);
            addons::tick(now, dt);
            extras::tick(now);
            swapwatch::tick(now);
            npc::drawHud();
            freecam::drawHud();
            noclip::drawHud();
            visuals::draw();
            speedometer::draw();
        }
        toasts::draw();
        gfx::end();
        WAIT(0);
    }
}
}  // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID reserved) {
    switch (reason) {
    case DLL_PROCESS_ATTACH:
        g_module = module;
        DisableThreadLibraryCalls(module);
        scriptRegister(module, uiMain);
        scriptRegister(module, jobs::workerMain);
        keyboardHandlerRegister(ui::onKeyboard);
        gfx::start();  // only with "Draw Menu Inside The Game" on (settings.ini, read now)
        break;
    case DLL_PROCESS_DETACH:
        if (!reserved) game::unlinkInventory();  // a model you are: its own inventory owner back (no natives)
        bodyshape::shutdown(reserved != nullptr);  // our pose callbacks off, once no game thread is inside them (no natives)
        moneytrace::set(false);
        swapwatch::shutdown();    // the ammo setter watch off (no natives)
        gfx::stop();
        pausemenu::shutdown();    // the pause thread off (a short wait)
        padmute::restore();       // the game's pad functions back in its import table (no natives)
        firstperson::shutdown();  // puts the game's camera call and view request back (no natives)
        keyboardHandlerUnregister(ui::onKeyboard);
        scriptUnregister(module);
        instance::release();      // a copy that waits can take the game over (no natives)
        break;
    }
    return TRUE;
}
