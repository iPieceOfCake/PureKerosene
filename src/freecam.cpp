// Kerosene - Detached freecam and Ghost Observer.
//
// Script camera mode (EXP): CREATE_CAMERA + RENDER_SCRIPT_CAMS. The camera-type hash GTA VI scripts pass
// is not public, so Kerosene tries a few (DEFAULT_SCRIPTED_CAMERA first, as in GTA V) and checks that the
// camera really renders (IS_CAM_RENDERING, or the rendered camera sitting where we put it). The hash that
// works is saved in settings.ini (freecam_cam_hash); you can also set one you captured with the ViceHook
// console ("trace CREATE_CAMERA" during a cutscene).
// Fallback mode: when no script camera renders, the freecam flies an invisible, frozen, collision-free
// player (ViceMenu's no-clip natives, tested in game) and puts you back where you started on exit.
// Mouse look: the keyboard is blocked from the game while flying but the mouse isn't, so the gameplay
// camera keeps turning with the mouse; the freecam follows its rotation changes. Pad sticks and triggers
// are read through util::padState (ViceHook only blocks the d-pad, A and B).
#include "kerosene.h"

namespace freecam {
namespace {
enum Mode { OFF, SCRIPTCAM, NOCLIP };
Mode g_mode = OFF;
bool g_wantOn = false, g_ghost = false, g_verified = false;
int g_cam = -1;
size_t g_candidate = 0;
std::vector<uint32_t> g_hashes;
double g_verifyAt = 0;
Vector3 g_pos, g_start;
float g_yaw = 0, g_pitch = 0;  // degrees
float g_speed = 1.0f, g_fov = 60.f;
Vector3 g_lastGpRot;
bool g_haveGpRot = false;
player::State g_preGhost;
const wchar_t* kStateFile = L"state.ini";

// Saved Freecam Locations (Creator & Freecam): named camera spots with where the camera looks, in
// PureKerosene\freecam_locations.txt (name|x|y|z|yaw|pitch, degrees). Picking one moves the freecam there (switching it on).
struct CamSpot { std::string name; Vector3 pos; float yaw = 0, pitch = 0; };
std::vector<CamSpot> g_spots;
int g_spotMenu = -1, g_spotSel = -1, g_pendingSpot = -1;
double g_spotDeleteArmed = 0;
std::wstring spotsPath() { return util::dataDir() + L"freecam_locations.txt"; }
void saveSpots() {
    std::string out = "# " PUREKEROSENE_NAME " freecam locations: name|x|y|z|yaw|pitch (degrees). Edit freely while the game is closed.\n";
    for (const CamSpot& c : g_spots)
        out += util::fmt("%s|%.3f|%.3f|%.3f|%.2f|%.2f\n", c.name.c_str(), c.pos.x, c.pos.y, c.pos.z, c.yaw, c.pitch);
    if (!util::writeFile(spotsPath(), out)) util::notify("Couldn't save freecam_locations.txt");
}
void loadSpots() {
    g_spots.clear();
    for (const std::string& raw : util::readLines(spotsPath())) {
        const std::string l = util::trim(raw);
        if (l.empty() || l[0] == '#') continue;
        const std::vector<std::string> p = util::split(l, '|');
        if (p.size() < 4) continue;
        CamSpot c;
        c.name = util::trim(p[0]);
        c.pos = game::vec(strtof(p[1].c_str(), nullptr), strtof(p[2].c_str(), nullptr), strtof(p[3].c_str(), nullptr));
        c.yaw = p.size() > 4 ? strtof(p[4].c_str(), nullptr) : 0.f;
        c.pitch = p.size() > 5 ? strtof(p[5].c_str(), nullptr) : 0.f;
        g_spots.push_back(c);
    }
}
std::string spotName(std::string s) {
    for (char& c : s) if (c == '|' || c == '\r' || c == '\n') c = ' ';
    s = util::trim(s);
    return s.empty() ? util::fmt("Shot %zu", g_spots.size() + 1) : s;
}

float stick(SHORT v) {
    float f = float(v) / 32767.f;
    return std::fabs(f) < 0.18f ? 0.f : f;
}

void saveState(bool on) {
    util::Ini ini;
    ini.load(util::dataDir() + kStateFile);
    ini.seti("freecam_active", on ? 1 : 0);
    ini.seti("freecam_mode", int(g_mode));
    ini.save(util::dataDir() + kStateFile, "# Kerosene runtime state (used to recover after a hot reload)\n");
}

float toGame(float deg) { return game::rotIsDegrees() ? deg : deg * 0.01745329252f; }
float toDeg(float v) { return game::rotIsDegrees() ? v : v * 57.2957795f; }
float wrap180(float a) {
    while (a > 180.f) a -= 360.f;
    while (a < -180.f) a += 360.f;
    return a;
}

void applyCam() {
    if (g_mode != SCRIPTCAM || g_cam < 0) return;
    CAM::SET_CAM_COORD(g_cam, g_pos, FALSE);
    CAM::SET_CAM_ROT(g_cam, game::vec(toGame(g_pitch), 0.f, toGame(g_yaw)), 2, FALSE);
    CAM::SET_CAM_FOV(g_cam, g_fov);
}

void destroyCam() {
    if (g_cam >= 0) {
        CAM::SET_CAM_ACTIVE(g_cam, FALSE);
        CAM::DESTROY_CAM(g_cam, FALSE);
    }
    g_cam = -1;
    CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0);
}

bool tryCandidate() {
    while (g_candidate < g_hashes.size()) {
        uint32_t h = g_hashes[g_candidate++];
        int cam = CAM::CREATE_CAMERA(h, FALSE);
        if (cam < 0) continue;
        g_cam = cam;
        CAM::SET_CAM_ACTIVE(g_cam, TRUE);
        applyCam();
        CAM::RENDER_SCRIPT_CAMS(TRUE, FALSE, 0, TRUE, FALSE, 0);
        g_verifyAt = util::now() + 0.4;
        g_verified = false;
        util::log("freecam: trying camera type 0x%08X (handle %d)", h, cam);
        return true;
    }
    return false;
}

void enterNoclip() {
    g_mode = NOCLIP;
    Ped p = game::me();
    g_pos = game::coords(p);
    ENTITY::SET_ENTITY_COLLISION(p, FALSE, FALSE, FALSE);
    util::notify("Freecam: using no-clip mode (the script camera didn't render). Your character returns on exit.");
}

void start() {
    Ped p = game::me();
    if (!p.valid()) return;
    g_start = game::coords(p);
    Vector3 gp = CAM::GET_GAMEPLAY_CAM_COORD(), gr = CAM::GET_GAMEPLAY_CAM_ROT(2);
    g_pos = gp;
    g_yaw = toDeg(gr.z);
    g_pitch = toDeg(gr.x);
    g_haveGpRot = false;
    g_hashes.clear();
    util::Ini ini;
    ini.load(util::dataDir() + L"settings.ini");
    uint32_t saved = uint32_t(strtoul(ini.get("freecam_cam_hash", "0").c_str(), nullptr, 0));
    if (saved) g_hashes.push_back(saved);
    for (const char* n : {"DEFAULT_SCRIPTED_CAMERA", "DEFAULT_SCRIPTED_FLY_CAMERA"}) {
        uint32_t h = util::joaat(n);
        if (std::find(g_hashes.begin(), g_hashes.end(), h) == g_hashes.end()) g_hashes.push_back(h);
    }
    g_candidate = 0;
    g_mode = SCRIPTCAM;
    if (!ui::settings.experimental || !game::nativeOk(0x15B993B9A8320786ull) || !tryCandidate()) enterNoclip();
    saveState(true);
}

void stop() {
    Ped p = game::me();
    if (g_mode == SCRIPTCAM) {
        destroyCam();
        STREAMING::CLEAR_FOCUS();
    } else if (g_mode == NOCLIP && p.valid()) {
        ENTITY::SET_ENTITY_COLLISION(p, TRUE, TRUE, FALSE);
        game::teleport(p, g_start);
    }
    if (p.valid()) {
        if (!player::state().freeze) ENTITY::FREEZE_ENTITY_POSITION(p, FALSE);
        if (!player::state().invisible) ENTITY::SET_ENTITY_VISIBLE(p, TRUE);
    }
    g_mode = OFF;
    saveState(false);
}

void move(float dt) {
    // Look: follow the gameplay camera's rotation changes (mouse / right stick), plus arrow keys.
    Vector3 gr = CAM::GET_GAMEPLAY_CAM_ROT(2);
    if (g_haveGpRot) {
        g_yaw += wrap180(toDeg(gr.z) - toDeg(g_lastGpRot.z));
        g_pitch += toDeg(gr.x) - toDeg(g_lastGpRot.x);
    }
    g_lastGpRot = gr;
    g_haveGpRot = true;
    if (!ui::isOpen()) {
        float turn = 90.f * dt;
        if (ui::keyDown(VK_LEFT)) g_yaw += turn;
        if (ui::keyDown(VK_RIGHT)) g_yaw -= turn;
        if (ui::keyDown(VK_UP)) g_pitch += turn;
        if (ui::keyDown(VK_DOWN)) g_pitch -= turn;
    }
    g_yaw = wrap180(g_yaw);
    g_pitch = std::max(-89.f, std::min(89.f, g_pitch));

    // Move
    float fwd = 0, side = 0, up = 0;
    bool typing = ui::textInputActive();
    if (!typing) {
        fwd += (ui::keyDown('W') ? 1.f : 0.f) - (ui::keyDown('S') ? 1.f : 0.f);
        side += (ui::keyDown('D') ? 1.f : 0.f) - (ui::keyDown('A') ? 1.f : 0.f);
        up += ((ui::keyDown(VK_SPACE) || ui::keyDown('E')) ? 1.f : 0.f) - ((ui::keyDown(VK_CONTROL) || ui::keyDown('Q')) ? 1.f : 0.f);
        if (ui::keyDown('Z')) g_fov = std::max(10.f, g_fov - 40.f * dt);
        if (ui::keyDown('X')) g_fov = std::min(120.f, g_fov + 40.f * dt);
    }
    util::Pad pad;
    if (util::padState(&pad)) {
        fwd += stick(pad.ly);
        side += stick(pad.lx);
        up += float(pad.rightTrigger) / 255.f - float(pad.leftTrigger) / 255.f;
    }
    float mult = (ui::keyDown(VK_SHIFT) ? 4.f : 1.f) * (ui::keyDown(VK_MENU) ? 0.25f : 1.f);
    float v = 10.f * g_speed * mult * dt;
    const float k = 0.01745329252f;
    Vector3 f = game::vec(-std::sin(g_yaw * k) * std::cos(g_pitch * k), std::cos(g_yaw * k) * std::cos(g_pitch * k), std::sin(g_pitch * k));
    Vector3 r = game::vec(std::cos(g_yaw * k), std::sin(g_yaw * k), 0.f);
    g_pos.x += (f.x * fwd + r.x * side) * v;
    g_pos.y += (f.y * fwd + r.y * side) * v;
    g_pos.z += (f.z * fwd + up) * v;
}
}  // namespace

bool active() { return g_mode != OFF; }
bool ghostOn() { return g_ghost; }
bool position(Vector3* out) {
    if (g_mode == OFF) return false;
    *out = g_mode == NOCLIP ? game::coords(game::me()) : g_pos;
    return true;
}

void setActive(bool on) { g_wantOn = on; }

void ghost(bool on) {
    if (on == g_ghost) return;
    player::State& s = player::state();
    if (on) {
        g_preGhost = s;
        s.freeze = s.invisible = s.everyoneIgnore = s.policeIgnore = true;
        g_ghost = true;
        g_wantOn = true;
        util::notify("Ghost Observer on: frozen, invisible, ignored, freecam");
    } else {
        player::State ghostState = s;
        s.freeze = g_preGhost.freeze;
        s.invisible = g_preGhost.invisible;
        s.everyoneIgnore = g_preGhost.everyoneIgnore;
        s.policeIgnore = g_preGhost.policeIgnore;
        player::applyOffs(ghostState);
        g_ghost = false;
        g_wantOn = false;
        util::notify("Ghost Observer off");
    }
}

void recoverAfterReload() {
    util::Ini ini;
    if (!ini.load(util::dataDir() + kStateFile) || ini.geti("freecam_active", 0) == 0) return;
    // The plugin was unloaded (hot reload or crash) while flying: give the player back a normal camera.
    CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0);
    STREAMING::CLEAR_FOCUS();
    Ped p = game::me();
    if (p.valid()) {
        ENTITY::SET_ENTITY_COLLISION(p, TRUE, TRUE, FALSE);
        ENTITY::FREEZE_ENTITY_POSITION(p, FALSE);
        ENTITY::SET_ENTITY_VISIBLE(p, TRUE);
    }
    saveState(false);
    util::log("recovered the camera after an unload during freecam");
}

int buildMenu() {
    loadSpots();
    g_spotMenu = ui::create("Freecam Location", "freecam_location");
    int id = ui::create("Creator & Freecam", "creator_freecam");
    ui::get(id).rebuild = [](ui::Menu& m) {
    m.info("Camera Mode", "Script camera (detached) or no-clip fallback.", [] {
            return std::string(g_mode == OFF ? "OFF" : g_mode == SCRIPTCAM ? (g_verified ? "Script Camera" : "Checking...") : "No-Clip");
        })
        .toggle("Ghost Observer Mode", &g_ghost,
                "One click: freeze + invisible + everyone and police ignore you + detached freecam. Hotkey: Menu Settings > Hotkeys (F9 unless changed).",
                [] { bool want = g_ghost; g_ghost = !want; ghost(want); })
        .toggle("Detached Freecam", &g_wantOn,
                "Fly the camera while your character stays put. WASD move, Space/E up, Ctrl/Q down, Shift fast, Alt slow, "
                "mouse or arrows look, Z/X zoom. Pad: left stick, triggers. Uses a script camera when one renders (EXP), "
                "otherwise no-clip.")
        .real("Flight Speed", &g_speed, 0.1f, 10.0f, 0.1f, "%.1fx", "Base speed 10 m/s times this. Hold to scroll fast.")
        .real("FOV", &g_fov, 10.f, 120.f, 1.f, "%.0f\xC2\xB0", "Freecam field of view (Z / X while flying).")
        .action("Move Player to Camera", "Teleport your character to where the camera is.", [] {
            Vector3 p;
            if (!position(&p)) return util::notify("Freecam is off");
            bool was = g_mode == NOCLIP;
            if (!was) bookmarks::rememberSpot();  // in no-clip your own spot is already the camera
            game::teleport(game::me(), p);
            if (was) g_start = p;  // no-clip returns you to the start on exit: make that here
            util::notify("Moved to the camera");
        })
        .action("Save Freecam Location...", "Name it, and the camera's spot and where it looks are saved to freecam_locations.txt, "
                "listed below. The freecam must be on.", [] {
            if (g_mode == OFF) return util::notify("Turn the freecam on first");
            const CamSpot c{std::string(), g_pos, g_yaw, g_pitch};
            ui::textInput("Name this freecam location:", util::fmt("Shot %zu", g_spots.size() + 1), [c](const std::string& s) {
                CamSpot n = c;
                n.name = spotName(s);
                g_spots.push_back(n);
                saveSpots();
                util::notify("Saved \"%s\"", n.name.c_str());
                ui::refresh();
            });
        });
        const Vector3 here = g_mode != OFF ? g_pos : game::coords(game::mover());
        for (size_t i = 0; i < g_spots.size(); ++i) {
            const int idx = int(i);
            const CamSpot& c = g_spots[i];
            const float d = game::dist(here, c.pos);
            m.link(c.name, g_spotMenu, util::fmt("%.1f, %.1f, %.1f", c.pos.x, c.pos.y, c.pos.z), [idx] { g_spotSel = idx; })
                .val([d] { return d < 1000.f ? util::fmt("%.0f m", d) : util::fmt("%.1f km", d / 1000.f); });
        }
    };

    ui::get(g_spotMenu).rebuild = [](ui::Menu& m) {
        if (g_spotSel < 0 || g_spotSel >= int(g_spots.size())) return;
        m.title = g_spots[size_t(g_spotSel)].name;
        m.action("Move Freecam Here", "Puts the freecam at this spot, looking the way it was saved (switches the freecam on if it's off).", [] {
             g_pendingSpot = g_spotSel;
             g_wantOn = true;
             util::notify("Freecam at \"%s\"", g_spots[size_t(g_spotSel)].name.c_str());
         })
            .action("Teleport Player Here", "Puts your character at this spot (on the ground below it if it's in the air).", [] {
                const CamSpot& c = g_spots[size_t(g_spotSel)];
                teleport::Request r;
                r.to = c.pos;
                r.mode = teleport::Mode::Ground;
                r.label = c.name;
                teleport::go(r);
            })
            .action("Rename...", "Give it a new name.", [] {
                ui::textInput("New name:", g_spots[size_t(g_spotSel)].name, [](const std::string& s) {
                    g_spots[size_t(g_spotSel)].name = spotName(s);
                    saveSpots();
                    ui::refresh();
                });
            })
            .action("Overwrite With Freecam Position", "Replace it with where the freecam is now and where it looks.", [] {
                if (g_mode == OFF) return util::notify("Turn the freecam on first");
                CamSpot& c = g_spots[size_t(g_spotSel)];
                c.pos = g_pos, c.yaw = g_yaw, c.pitch = g_pitch;
                saveSpots();
                util::notify("Updated \"%s\"", c.name.c_str());
            })
            .action("Delete", "Press twice to delete this freecam location.", [] {
                const double t = util::now();
                if (t > g_spotDeleteArmed) { g_spotDeleteArmed = t + 3.0; return util::notify("Press Delete again to confirm"); }
                g_spotDeleteArmed = 0;
                const std::string n = g_spots[size_t(g_spotSel)].name;
                g_spots.erase(g_spots.begin() + g_spotSel);
                g_spotSel = -1;
                saveSpots();
                util::notify("Deleted \"%s\"", n.c_str());
                ui::pop();
            })
            .info("Coordinates", "", [] {
                if (g_spotSel < 0 || g_spotSel >= int(g_spots.size())) return std::string();
                const CamSpot& c = g_spots[size_t(g_spotSel)];
                return util::fmt("%.2f  %.2f  %.2f", c.pos.x, c.pos.y, c.pos.z);
            });
    };
    return id;
}

void tick(double now, float dt) {
    // Hotkey (Menu Settings > Hotkeys; F9 unless changed) toggles Ghost Observer.
    if (ui::keyPressed(ui::hotkey(ui::Hotkey::Ghost)) && !ui::textInputActive() && !ui::capturingKey()) ghost(!g_ghost);

    if (g_wantOn && g_mode == OFF) start();
    if (!g_wantOn && g_mode != OFF) stop();
    if (g_mode == OFF) return;
    if (g_pendingSpot >= 0 && g_pendingSpot < int(g_spots.size())) {  // Move Freecam Here: the camera goes to the saved spot
        const CamSpot& c = g_spots[size_t(g_pendingSpot)];
        g_pos = c.pos, g_yaw = c.yaw, g_pitch = c.pitch;
        g_haveGpRot = false;
    }
    g_pendingSpot = -1;

    Ped p = game::me();
    if (!p.valid()) return;
    blockGameInput(VH_BLOCK_KEYBOARD);  // WASD must not walk the character
    ENTITY::FREEZE_ENTITY_POSITION(p, TRUE);
    move(dt);

    if (g_mode == SCRIPTCAM) {
        applyCam();
        STREAMING::SET_FOCUS_POS_AND_VEL(g_pos, game::vec(0, 0, 0));  // stream the world around the camera
        if (!g_verified && now >= g_verifyAt) {
            Vector3 rc = CAM::GET_FINAL_RENDERED_CAM_COORD();
            if (CAM::IS_CAM_RENDERING(g_cam) || game::dist(rc, g_pos) < 2.0f) {
                g_verified = true;
                util::Ini ini;
                ini.load(util::dataDir() + L"settings.ini");
                ini.set("freecam_cam_hash", util::fmt("0x%08X", g_hashes[g_candidate - 1]));
                ini.save(util::dataDir() + L"settings.ini", nullptr);
                util::log("freecam: camera type 0x%08X renders", g_hashes[g_candidate - 1]);
            } else {
                CAM::SET_CAM_ACTIVE(g_cam, FALSE);
                CAM::DESTROY_CAM(g_cam, FALSE);
                g_cam = -1;
                if (!tryCandidate()) {
                    CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0);
                    STREAMING::CLEAR_FOCUS();
                    enterNoclip();
                    saveState(true);
                }
            }
        }
    } else {  // NOCLIP
        ENTITY::SET_ENTITY_VISIBLE(p, FALSE);
        ENTITY::SET_ENTITY_COLLISION(p, FALSE, FALSE, FALSE);
        game::teleport(p, g_pos);
    }
}

void drawHud() {
    if (g_mode == OFF || ui::hidden() || ui::isOpen()) return;
    std::string s = util::fmt("FREECAM %s   speed %.1fx   FOV %.0f   |   WASD move  Space/Ctrl up/down  Shift fast  Z/X zoom  %s exit ghost",
                              g_mode == NOCLIP ? "(no-clip)" : "", g_speed, g_fov, ui::keyName(ui::hotkey(ui::Hotkey::Ghost)).c_str());
    float w = float(util::utf8Len(s)) * 0.0125f * 0.56f / ui::winAspect() + ui::PX(24);
    ui::rect(0.5f - w * 0.5f, 0.955f, w, ui::PY(24), 0x0A0713B0);
    ui::rect(0.5f - w * 0.5f, 0.955f, w, ui::PY(2), ui::accent());
    ui::text(s, 0.5f, 0.955f + ui::PY(13), 0.0125f, 0xE9E4F5FF, 1);
}

}  // namespace freecam
