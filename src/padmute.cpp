// Mute Game Input While Open, pad side. larp reads pads through SDL 3 (SDL_GetGamepadButton / SDL_GetGamepadAxis, polled)
// and, for Xbox pads, XInput. The game calls those through its import table, so while the menu is open we point those
// entries at stand-ins that report "nothing pressed", and put the real ones back afterwards. Kerosene's own pad reading
// (through ViceHook) opens the pads itself and never goes through the game's table, so the menu keeps working.
// No code is patched: only pointer-sized import entries, and only while muting is switched on.
#include "core.h"
#include <windows.h>
#include <cstring>
#include <strings.h>

namespace padmute {
namespace {

volatile LONG g_mute = 0;
bool g_tried = false;

struct Slot {
    void** where = nullptr;  // the game's import table entry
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

bool __cdecl myButton(void* g, int b) { auto f = (GetBtn)orig((void*)&myButton); return g_mute ? false : (f ? f(g, b) : false); }
short __cdecl myAxis(void* g, int a) { auto f = (GetAxis)orig((void*)&myAxis); return g_mute ? 0 : (f ? f(g, a) : 0); }
bool __cdecl myJoyButton(void* g, int b) { auto f = (GetBtn)orig((void*)&myJoyButton); return g_mute ? false : (f ? f(g, b) : false); }
short __cdecl myJoyAxis(void* g, int a) { auto f = (GetAxis)orig((void*)&myJoyAxis); return g_mute ? 0 : (f ? f(g, a) : 0); }
unsigned char __cdecl myJoyHat(void* g, int h) { auto f = (GetHat)orig((void*)&myJoyHat); return g_mute ? 0 : (f ? f(g, h) : 0); }
DWORD WINAPI myXState(DWORD i, void* st) {
    auto f = (XGetState)orig((void*)&myXState);
    const DWORD r = f ? f(i, st) : ERROR_DEVICE_NOT_CONNECTED;
    if (g_mute && r == ERROR_SUCCESS && st) memset((char*)st + 4, 0, 12);  // XINPUT_STATE: packet number, then the gamepad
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
                    if (patchSlot((void**)&iat->u1.Function, w.ours, w.fn)) util::log("pad mute: hooked %s!%s", w.dll, w.fn);
                }
        }
    }
}

}  // namespace

void set(bool on) {
    if (on && !g_tried) {
        g_tried = true;
        scanImports();
        if (!g_count) util::log("pad mute: found no pad functions in the game's imports");
    }
    InterlockedExchange(&g_mute, on ? 1 : 0);
}

// Put the game's own functions back (Unload, and when this module goes away: the table must never point into it).
void restore() {
    InterlockedExchange(&g_mute, 0);
    for (int i = 0; i < g_count; ++i) {
        DWORD old = 0;
        if (VirtualProtect(g_slots[i].where, sizeof(void*), PAGE_READWRITE, &old)) {
            if (*g_slots[i].where == g_slots[i].ours) *g_slots[i].where = g_slots[i].orig;
            VirtualProtect(g_slots[i].where, sizeof(void*), old, &old);
        }
    }
    g_count = 0;
    g_tried = false;
}

}  // namespace padmute
