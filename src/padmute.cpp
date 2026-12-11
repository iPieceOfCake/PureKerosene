// Mute Game Input While Open, pad side. larp reads pads through SDL 3 (SDL_GetGamepadButton / SDL_GetGamepadAxis, polled)
// and, for Xbox pads, XInput. The game calls those through its import table, so while the menu is open we point those
// entries at stand-ins that report "nothing pressed", and put the real ones back afterwards. Kerosene's own pad reading
// (through ViceHook) opens the pads itself and never goes through the game's table, so the menu keeps working.
// No code is patched: only pointer-sized import entries, and only while muting is switched on.
#include "core.h"
#include <windows.h>
#include "MinHook.h"
#include <cstring>
#include <strings.h>

namespace padmute {
namespace {

volatile LONG g_mute = 0;
volatile LONG g_guard = 0;

// The combo guard (2026-12-10). The menu's pad combo is hold one button, press another (RB + Left). The game saw both:
// RB alone took cover, and Left blinked the car. Now the game sees the held button only 200 ms after it goes down
// without the second one (a quick tap still reaches it); once the second one is pressed with it, the game sees neither
// until both are up again. So RB still takes cover, 0.2 s later, and RB + Left only opens the menu.
constexpr DWORD kHoldDelayMs = 200, kTapMs = 120;
int g_holdBtn = -1, g_pressBtn = -1;       // SDL gamepad button numbers of the combo (-1: none)
WORD g_holdBit = 0, g_pressBit = 0;        // the same, as XInput button bits
struct Guard { DWORD downAt = 0, tapUntil = 0; bool combo = false; };
Guard g_sdl, g_xin;
// What the game may see of the combo's two buttons, from their real state now.
void filter(Guard& g, bool hold, bool press, bool* showHold, bool* showPress) {
    const DWORD t = GetTickCount();
    *showHold = hold, *showPress = press;
    if (g.combo) {
        if (!hold && !press) g.combo = false, g.downAt = 0;
        else { *showHold = *showPress = false; return; }
    }
    if (hold && press) {  // the second button while the first is down: the combo (the menu opens), the game gets neither
        g.combo = true;
        *showHold = *showPress = false;
        return;
    }
    if (hold) {
        if (!g.downAt) g.downAt = t;
        if (t - g.downAt < kHoldDelayMs) { *showHold = false; *showPress = false; return; }
        return;  // held a while: an ordinary hold, the game has it
    }
    if (g.downAt && t - g.downAt < kHoldDelayMs) g.tapUntil = t + kTapMs;  // let go early: hand the game its tap now
    g.downAt = 0;
    if (t < g.tapUntil) *showHold = true;
}
int sdlButton(int vk) {
    switch (vk) {
    case VK_GAMEPAD_A: return 0; case VK_GAMEPAD_B: return 1; case VK_GAMEPAD_X: return 2; case VK_GAMEPAD_Y: return 3;
    case VK_GAMEPAD_VIEW: return 4; case VK_GAMEPAD_MENU: return 6;
    case VK_GAMEPAD_LEFT_THUMBSTICK_BUTTON: return 7; case VK_GAMEPAD_RIGHT_THUMBSTICK_BUTTON: return 8;
    case VK_GAMEPAD_LEFT_SHOULDER: return 9; case VK_GAMEPAD_RIGHT_SHOULDER: return 10;
    case VK_GAMEPAD_DPAD_UP: return 11; case VK_GAMEPAD_DPAD_DOWN: return 12; case VK_GAMEPAD_DPAD_LEFT: return 13;
    case VK_GAMEPAD_DPAD_RIGHT: return 14;
    default: return -1;
    }
}
WORD xinputBit(int vk) {
    switch (vk) {
    case VK_GAMEPAD_DPAD_UP: return 0x0001; case VK_GAMEPAD_DPAD_DOWN: return 0x0002; case VK_GAMEPAD_DPAD_LEFT: return 0x0004;
    case VK_GAMEPAD_DPAD_RIGHT: return 0x0008; case VK_GAMEPAD_MENU: return 0x0010; case VK_GAMEPAD_VIEW: return 0x0020;
    case VK_GAMEPAD_LEFT_THUMBSTICK_BUTTON: return 0x0040; case VK_GAMEPAD_RIGHT_THUMBSTICK_BUTTON: return 0x0080;
    case VK_GAMEPAD_LEFT_SHOULDER: return 0x0100; case VK_GAMEPAD_RIGHT_SHOULDER: return 0x0200;
    case VK_GAMEPAD_A: return 0x1000; case VK_GAMEPAD_B: return 0x2000; case VK_GAMEPAD_X: return 0x4000; case VK_GAMEPAD_Y: return 0x8000;
    default: return 0;
    }
}
bool g_tried = false;
bool g_sdlInImports = false;  // larp imports SDL3.dll: the table entries already cover it

struct Slot {
    void** where = nullptr;  // the game's import table entry (nullptr: an inline hook on SDL3.dll's export, `target`)
    void* target = nullptr;
    void* orig = nullptr;    // what it held before
    void* ours = nullptr;
    const char* name = "";
};
Slot g_slots[16];
int g_count = 0;

// SDL 3: bool SDL_GetGamepadButton(SDL_Gamepad*, int), Sint16 SDL_GetGamepadAxis(SDL_Gamepad*, int), joystick equivalents.
using GetBtn = bool(__cdecl*)(void*, int);
using GetAxis = short(__cdecl*)(void*, int);
using GetHat = unsigned char(__cdecl*)(void*, int);
using XGetState = DWORD(WINAPI*)(DWORD, void*);

void* orig(void* ours) {
    for (int i = 0; i < g_count; ++i) if (g_slots[i].ours == ours) return g_slots[i].orig;
    return nullptr;
}

// While muted the real function is still called and its answer dropped: ViceHook reads the pads from these very calls
// (its own hook under ours), so skipping them made it lose the pad after a second ("the layer stopped reading it"), and
// the menu saw the combo go up and down again (2026-12-11, Vodka: the menu closed itself when opened quickly).
bool __cdecl myButton(void* g, int b) {
    auto f = (GetBtn)orig((void*)&myButton);
    if (!f) return false;
    if (g_mute) { f(g, b); return false; }
    if (g_guard && g_holdBtn >= 0 && (b == g_holdBtn || b == g_pressBtn)) {
        bool sh, sp;
        filter(g_sdl, f(g, g_holdBtn), f(g, g_pressBtn), &sh, &sp);
        return b == g_holdBtn ? sh : sp;
    }
    return f(g, b);
}
short __cdecl myAxis(void* g, int a) { auto f = (GetAxis)orig((void*)&myAxis); const short v = f ? f(g, a) : 0; return g_mute ? 0 : v; }
bool __cdecl myJoyButton(void* g, int b) { auto f = (GetBtn)orig((void*)&myJoyButton); const bool v = f ? f(g, b) : false; return g_mute ? false : v; }
short __cdecl myJoyAxis(void* g, int a) { auto f = (GetAxis)orig((void*)&myJoyAxis); const short v = f ? f(g, a) : 0; return g_mute ? 0 : v; }
unsigned char __cdecl myJoyHat(void* g, int h) { auto f = (GetHat)orig((void*)&myJoyHat); const unsigned char v = f ? f(g, h) : 0; return g_mute ? 0 : v; }
DWORD WINAPI myXState(DWORD i, void* st) {
    auto f = (XGetState)orig((void*)&myXState);
    const DWORD r = f ? f(i, st) : ERROR_DEVICE_NOT_CONNECTED;
    if (g_mute && r == ERROR_SUCCESS && st) memset((char*)st + 4, 0, 12);  // XINPUT_STATE: packet number, then the gamepad
    else if (g_guard && g_holdBit && r == ERROR_SUCCESS && st) {
        WORD& w = *(WORD*)((char*)st + 4);  // XINPUT_GAMEPAD.wButtons
        bool sh, sp;
        filter(g_xin, (w & g_holdBit) != 0, (w & g_pressBit) != 0, &sh, &sp);
        w = WORD((w & ~(g_holdBit | g_pressBit)) | (sh ? g_holdBit : 0) | (sp ? g_pressBit : 0));
    }
    return r;
}

struct Want { const char* dll; const char* fn; void* ours; };
const Want kWant[] = {
    {"SDL3.dll", "SDL_GetGamepadButton", (void*)&myButton},
    {"SDL3.dll", "SDL_GetGamepadAxis", (void*)&myAxis},
    {"SDL3.dll", "SDL_GetJoystickButton", (void*)&myJoyButton},
    {"SDL3.dll", "SDL_GetJoystickAxis", (void*)&myJoyAxis},
    {"SDL3.dll", "SDL_GetJoystickHat", (void*)&myJoyHat},
    {"xinput1_4.dll", "XInputGetState", (void*)&myXState},
};

bool patchSlot(void** where, void* ours, const char* name) {
    if (g_count >= 16) return false;
    DWORD old = 0;
    if (!VirtualProtect(where, sizeof(void*), PAGE_READWRITE, &old)) return false;
    Slot& s = g_slots[g_count];
    s.where = where; s.orig = *where; s.ours = ours; s.name = name;
    ++g_count;                 // the stand-in finds its original through the slot table
    *where = ours;
    VirtualProtect(where, sizeof(void*), old, &old);
    return true;
}

void scanImports() {
    auto base = (BYTE*)GetModuleHandleW(nullptr);
    if (!base) return;
    auto dos = (IMAGE_DOS_HEADER*)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return;
    auto nt = (IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
    const IMAGE_DATA_DIRECTORY dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return;
    for (auto d = (IMAGE_IMPORT_DESCRIPTOR*)(base + dir.VirtualAddress); d->Name; ++d) {
        const char* dll = (const char*)(base + d->Name);
        auto names = (IMAGE_THUNK_DATA*)(base + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
        auto iat = (IMAGE_THUNK_DATA*)(base + d->FirstThunk);
        for (; names->u1.AddressOfData; ++names, ++iat) {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) continue;
            const char* fn = (const char*)((IMAGE_IMPORT_BY_NAME*)(base + names->u1.AddressOfData))->Name;
            for (const Want& w : kWant)
                if (!strcasecmp(dll, w.dll) && !strcmp(fn, w.fn)) {
                    if (patchSlot((void**)&iat->u1.Function, w.ours, w.fn)) {
                        util::log("pad mute: hooked %s!%s", w.dll, w.fn);
                        if (!strcasecmp(w.dll, "SDL3.dll")) g_sdlInImports = true;
                    }
                }
        }
    }
}

// Vodka (2026-12-11) loads SDL3.dll itself (LoadLibraryW, GetProcAddress) and calls SDL_GetGamepadButton through
// pointers it keeps, so nothing is in an import table and the guard never saw its pad: RB + Left took cover again.
// There, the guard hooks the two SDL exports themselves (MinHook), and only once ViceHook has hooked them (their first
// byte is its jump): ours then runs first, ViceHook's next, so ViceHook (and the menu's pad combo through it) still
// sees the real buttons and the game gets the guarded ones. Hooked first, ours would hide the combo from ViceHook.
bool g_sdlExports = false;
DWORD g_sdlNextLook = 0;
bool g_mhInit = false;

bool hookExport(HMODULE m, const char* fn, void* ours) {
    void* target = (void*)GetProcAddress(m, fn);
    if (!target || g_count >= 16) return false;
    if (!g_mhInit) {
        const MH_STATUS st = MH_Initialize();
        if (st != MH_OK && st != MH_ERROR_ALREADY_INITIALIZED) return false;
        g_mhInit = true;
    }
    void* tramp = nullptr;
    if (MH_CreateHook(target, ours, &tramp) != MH_OK) return false;
    Slot& sl = g_slots[g_count];
    sl.where = nullptr; sl.target = target; sl.orig = tramp; sl.ours = ours; sl.name = fn;
    ++g_count;  // the stand-in finds its trampoline before the hook goes live
    if (MH_EnableHook(target) != MH_OK) {
        --g_count;
        MH_RemoveHook(target);
        return false;
    }
    util::log("pad mute: hooked SDL3.dll!%s in the DLL (the layer loads SDL itself)", fn);
    return true;
}

void hookSdlExports() {
    if (g_sdlExports || g_sdlInImports) return;
    const DWORD now = GetTickCount();
    if (now < g_sdlNextLook) return;
    g_sdlNextLook = now + 2000;
    HMODULE m = GetModuleHandleW(L"SDL3.dll");
    if (!m) return;
    auto button = (const unsigned char*)GetProcAddress(m, "SDL_GetGamepadButton");
    if (!button) { g_sdlExports = true; return; }
    if (button[0] != 0xE9) return;  // ViceHook hasn't hooked it yet (it looks every 2 s): wait, so ours goes on top
    g_sdlExports = true;
    hookExport(m, "SDL_GetGamepadButton", (void*)&myButton);
    hookExport(m, "SDL_GetGamepadAxis", (void*)&myAxis);
}

}  // namespace

void set(bool on) {
    if (on && !g_tried) {
        g_tried = true;
        scanImports();
        if (!g_count) util::log("pad mute: found no pad functions in the game's imports");
    }
    if (on) hookSdlExports();
    InterlockedExchange(&g_mute, on ? 1 : 0);
}

void guard(bool on) {
    int hold = 0, press = 0;
    ui::padComboButtons(&hold, &press);
    g_holdBtn = sdlButton(hold), g_pressBtn = sdlButton(press);
    g_holdBit = xinputBit(hold), g_pressBit = xinputBit(press);
    if (on && !g_tried) {
        g_tried = true;
        scanImports();
        if (!g_count) util::log("pad mute: found no pad functions in the game's imports");
    }
    if (on) hookSdlExports();
    InterlockedExchange(&g_guard, on ? 1 : 0);
}

// Put the game's own functions back (Unload, and when this module goes away: the table must never point into it).
void restore() {
    InterlockedExchange(&g_mute, 0);
    InterlockedExchange(&g_guard, 0);
    for (int i = 0; i < g_count; ++i) {
        if (!g_slots[i].where) {  // an inline hook on SDL3.dll: off and gone (ViceHook's own jump is put back under it)
            MH_DisableHook(g_slots[i].target);
            MH_RemoveHook(g_slots[i].target);
            continue;
        }
        DWORD old = 0;
        if (VirtualProtect(g_slots[i].where, sizeof(void*), PAGE_READWRITE, &old)) {
            if (*g_slots[i].where == g_slots[i].ours) *g_slots[i].where = g_slots[i].orig;
            VirtualProtect(g_slots[i].where, sizeof(void*), old, &old);
        }
    }
    g_count = 0;
    g_tried = false;
    g_sdlExports = false;
    g_sdlInImports = false;
    g_sdlNextLook = 0;
}

}  // namespace padmute
