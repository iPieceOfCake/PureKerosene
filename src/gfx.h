// Drawing inside the game's own DX12 frame (gfx.cpp), instead of ViceHook's overlay window: the menu looks the same on the
// pause screen as in play, stays visible with another window in front, and images draw everywhere. Experimental, behind the
// setting "Draw Menu Inside The Game" (settings.ini dx12_menu = 1, read at startup; off = nothing hooked, nothing changes).
//
// Frames are recorded by whichever thread runs the menu (the script fiber in play, the pause thread while paused) between
// begin() and end(), and drawn by the game's render thread on its next present.
#pragma once
#include <cstdint>
#include <string>
namespace gfx {
void start();       // DLL attach: installs the hooks if the setting is on
void stop();        // DLL detach
bool active();      // the hooks are on (the setting was on at startup)
bool drawing();     // and frames are being drawn (the game has presented since)
void begin(int layer = 0);  // a frame from this thread starts (layer 1: the render thread's own, drawn on top)
void end();         // ... and is handed to the renderer
void setProducer(void (*fn)());  // called on the render thread before each frame (the smooth menu)
bool recording();   // this thread is inside begin()/end()
void rect(float x, float y, float w, float h, uint32_t rgba);
void text(const char* utf8, float x, float y, float size, uint32_t rgba, int align);
void image(int texture, float x, float y, float w, float h, float opacity);
void noteTexture(int id, const std::string& utf8Path);  // ViceHook's texture id -> the file, so the renderer can load it too
bool setFont(const std::string& ttfPath);    // the menu font (in-game renderer), re-baked on the next frame
float emWidth(const std::string& utf8);       // a line's width in em in that font (-1: no font loaded)
}
