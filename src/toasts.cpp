// Kerosene - notifications. Drawn by Kerosene itself (not ViceHook's corner bar) so they can be switched off, sized,
// coloured and moved (Menu Settings > Notifications), and the bar is never wider than its text.
#include "kerosene.h"
#include <mutex>
#include "pausedraw.h"
#define drawRect pausedraw::rect
#define drawText pausedraw::text
#define drawImage pausedraw::image

namespace toasts {
namespace {
struct Toast { std::string text; double born; };
std::vector<Toast> g_toasts;  // oldest first
std::mutex g_toastMx;           // notifications come from the script, pause and render threads
constexpr size_t kMax = 5;

const float kSizes[] = {0.014f, 0.018f, 0.022f, 0.028f, 0.036f};  // Micro, Small, Medium, Large, Huge

float units(const std::string& s) {  // text width in "average characters"; wide (non-ASCII) glyphs count double
    float u = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        const unsigned char c = (unsigned char)s[i];
        if ((c & 0xC0) == 0x80) continue;
        u += c >= 0x80 ? 1.8f : 1.f;
    }
    return u;
}
uint32_t mix(uint32_t c, float k, uint32_t a) {  // c darkened towards black by k, with alpha a
    const auto ch = [&](int sh) { return uint32_t(float((c >> sh) & 0xFF) * k); };
    return (ch(24) << 24) | (ch(16) << 16) | (ch(8) << 8) | (a & 0xFF);
}
}  // namespace

void push(const char* text) {
    if (!ui::settings.toastOn || !text || !*text) return;
    std::lock_guard<std::mutex> lk(g_toastMx);
    if (g_toasts.size() >= kMax) g_toasts.erase(g_toasts.begin());
    g_toasts.push_back({text, util::now()});
}

void draw() {
    std::lock_guard<std::mutex> lk(g_toastMx);
    if (g_toasts.empty()) return;
    const double now = util::now();
    const double life = double(std::max(1, ui::settings.toastSeconds));
    g_toasts.erase(std::remove_if(g_toasts.begin(), g_toasts.end(), [&](const Toast& t) { return now - t.born > life; }), g_toasts.end());
    if (ui::hidden()) return;  // clean recording mode
    const ui::Settings& s = ui::settings;
    const float size = kSizes[std::max(0, std::min(4, s.toastSize))];
    const float aspect = std::max(0.5f, ui::winAspect());
    const float em = size / aspect;                 // one text height, as a fraction of the window width
    const float h = size * 1.75f, gap = size * 0.35f, padX = em * 0.75f, stripe = ui::PX(4);
    uint32_t bg, bar;
    const uint32_t acc = ui::accent();
    switch (s.toastColor) {
    case 1: bg = 0x181A20E8; bar = acc; break;            // Dark
    case 2: bg = 0x000000D0; bar = acc; break;            // Black
    case 3: bg = 0x0F1A33E8; bar = 0x4C8DFFFF; break;     // Midnight blue
    case 4: bg = 0x2A0F1BE8; bar = 0xFF4D7DFF; break;     // Wine
    case 5: bg = 0x0F2A1AE8; bar = 0x3DDC84FF; break;     // Forest
    default: bg = mix(acc, 0.30f, 0xE8); bar = acc; break;  // follows the menu theme
    }
    float y = s.toastY;
    for (const Toast& t : g_toasts) {
        const double age = now - t.born;
        const float fade = float(std::max(0.0, std::min(1.0, std::min(age / 0.15, (life - age) / 0.35))));
        if (fade <= 0.f) continue;
        const float measured = gfx::drawing() ? gfx::emWidth(t.text) : -1.f;  // the in-game renderer measures the real text
        const float w = (measured >= 0.f ? measured : units(t.text) * 0.58f) * em + padX * 2.f + stripe;
        const auto fa = [&](uint32_t c) { return (c & 0xFFFFFF00u) | uint32_t(float(c & 0xFFu) * fade + 0.5f); };
        drawRect(s.toastX, y, w, h, fa(bg));
        drawRect(s.toastX, y, stripe, h, fa(bar));
        drawText(t.text.c_str(), s.toastX + stripe + padX, y + h * 0.5f - size * (0.74f - s.textNudge), size, fa(0xFFFFFFFF), 0);
        y += h + gap;
    }
}
}  // namespace toasts
