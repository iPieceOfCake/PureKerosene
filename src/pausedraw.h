// Drawing for the pause screen. While the game's scripts are stalled ViceHook keeps its overlay hidden, so the pause thread
// (pausemenu.cpp) draws into a transparent, click-through window of Kerosene's own (GDI+). ui.cpp and toasts.cpp call these
// instead of ViceHook's drawRect / drawText / drawImage; on any other thread they pass straight through to ViceHook.
// Images (banner, logo, glyph textures) are not drawn on the pause screen: only fills and text.
#pragma once
#include <cstdint>
namespace pausedraw {
void rect(float x, float y, float w, float h, uint32_t rgba);
void text(const char* utf8, float x, float y, float size, uint32_t rgba, int align);
void image(int texture, float x, float y, float w, float h, float opacity);
int texture(const char* utf8Path);  // ViceHook's createTexture, remembered for the in-game renderer (gfx.cpp)
// pause thread only
void begin();      // starts a frame (and marks this thread as the one whose drawing goes to the window)
void end();        // draws the frame into the window
void hide();       // the pause is over: window hidden
void destroy();    // thread end
}
