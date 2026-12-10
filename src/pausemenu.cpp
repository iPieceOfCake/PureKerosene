// EXPERIMENTAL: the menu on the game's pause screen. While GTA's pause menu is open the game stops running scripts, so the
// UI fiber (which reads keys, draws and navigates) stops too. This thread notices that (no UI tick for a quarter of a second)
// and runs the menu's input, navigation and drawing itself until the fiber is back. It never calls a game function: anything
// an action would do is queued and runs on the UI fiber after the pause (so are page rebuilds, typed amounts and the values
// rows show: the pause thread shows them as of the last script tick). Off unless Menu Settings > Menu On Pause Screen is on.
// Keys come from a low-level keyboard hook of this thread's own (ViceHook's GetAsyncKeyState answers "nothing pressed" while
// the game's input is blocked, and its keyboard handler runs on the stalled script thread).
#include "kerosene.h"
#include "pausedraw.h"
#include <windows.h>
#include <atomic>

namespace pausemenu {
namespace {
std::atomic<unsigned long long> g_beat{0};
std::atomic<bool> g_stop{false};
HANDLE g_thread = nullptr;
HHOOK g_hook = nullptr;
volatile LONG g_llDown[256];
volatile LONG g_llPress[256];

LRESULT CALLBACK llKeys(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION) {
        const KBDLLHOOKSTRUCT* k = (const KBDLLHOOKSTRUCT*)lp;
        if (k->vkCode < 256) {
            const bool up = wp == WM_KEYUP || wp == WM_SYSKEYUP;
            if (!up && !g_llDown[k->vkCode]) InterlockedIncrement(&g_llPress[k->vkCode]);
            g_llDown[k->vkCode] = up ? 0 : 1;
        }
    }
    return CallNextHookEx(nullptr, code, wp, lp);
}

DWORD WINAPI run(LPVOID) {
    g_hook = SetWindowsHookExW(WH_KEYBOARD_LL, llKeys, GetModuleHandleW(nullptr), 0);
    util::log("pause menu: thread started (key hook %s)", g_hook ? "on" : "FAILED");
    double last = util::now();
    bool wasPaused = false;
    while (!g_stop) {
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {}  // keeps the low-level hook delivering
        const unsigned long long nowMs = GetTickCount64();
        const bool stalled = ui::settings.pauseMenu && g_beat.load() && nowMs - g_beat.load() > 250;
        const double now = util::now();
        if (stalled) {
            if (!wasPaused) { util::log("pause menu: game paused, taking over"); wasPaused = true; }
            ui::pauseFrame(now, float(std::min(0.1, std::max(0.0, now - last))));
        } else {
            clearKeys();  // presses from normal play must not fire when a pause starts
            if (wasPaused) {
                wasPaused = false;
                pausedraw::hide();
                util::log("pause menu: game running again");
            }
        }
        last = now;
        Sleep(8);
    }
    pausedraw::destroy();
    if (g_hook) UnhookWindowsHookEx(g_hook);
    g_hook = nullptr;
    return 0;
}
}  // namespace

bool keyDown(int vk) { return vk >= 0 && vk < 256 && g_llDown[vk]; }
int takePresses(int vk) { return (vk >= 0 && vk < 256) ? int(InterlockedExchange(&g_llPress[vk], 0)) : 0; }
void clearKeys() { for (int i = 0; i < 256; ++i) g_llPress[i] = 0; }

// UI fiber, once per loop: the heartbeat, and the thread starts the first time the option is on.
void beat() {
    g_beat = GetTickCount64();
    if (!g_thread && ui::settings.pauseMenu) {
        g_stop = false;
        g_thread = CreateThread(nullptr, 0, run, nullptr, 0, nullptr);
    }
}

// Process detach: stop the thread (a short wait: the loader lock is held, so it must not be waited on for long).
void shutdown() {
    g_stop = true;
    if (g_thread) { WaitForSingleObject(g_thread, 150); CloseHandle(g_thread); g_thread = nullptr; }
}

}  // namespace pausemenu
