#include "kerosene.h"
#include "pausedraw.h"
#include "gfx.h"
#include <windows.h>
#include <algorithm>
using std::min;
using std::max;
#include <objidl.h>
#include <propidl.h>
#include <gdiplus.h>
#include <atomic>
#include <string>
#include <vector>

namespace pausedraw {
namespace {
std::atomic<DWORD> g_tid{0};  // the thread whose drawing goes to our window (0 = none)
bool g_inFrame = false;

struct Cmd { int kind; float x, y, w, h, size; uint32_t rgba; int align; std::wstring s; };  // kind 0 rect, 1 text
std::vector<Cmd> g_cmds;

ULONG_PTR g_gdipToken = 0;
bool g_gdipOk = false;
HWND g_wnd = nullptr;
HDC g_mem = nullptr;
HBITMAP g_dib = nullptr, g_oldBmp = nullptr;
void* g_bits = nullptr;
int g_dibW = 0, g_dibH = 0;
bool g_shown = false;

std::wstring widen(const char* s) {
    if (!s) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, nullptr, 0);
    if (n <= 1) return L"";
    std::wstring w(size_t(n - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s, -1, &w[0], n);
    return w;
}

LRESULT CALLBACK wndProc(HWND h, UINT m, WPARAM w, LPARAM l) { return DefWindowProcW(h, m, w, l); }

bool ensureWindow() {
    if (g_wnd) return true;
    if (!g_gdipOk) {
        Gdiplus::GdiplusStartupInput in;
        g_gdipOk = Gdiplus::GdiplusStartup(&g_gdipToken, &in, nullptr) == Gdiplus::Ok;
        if (!g_gdipOk) { util::log("pause menu: GDI+ did not start"); return false; }
    }
    WNDCLASSW wc{};
    wc.lpfnWndProc = wndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"KerosenePauseOverlay";
    RegisterClassW(&wc);
    g_wnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
                            wc.lpszClassName, L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, wc.hInstance, nullptr);
    if (!g_wnd) util::log("pause menu: could not create the overlay window (error %lu)", GetLastError());
    return g_wnd != nullptr;
}

bool gameRect(RECT* out) {  // the client area of the game window in screen pixels
    HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    if (fg) GetWindowThreadProcessId(fg, &pid);
    if (!fg || fg == g_wnd || pid != GetCurrentProcessId()) return false;
    RECT cr{};
    if (!GetClientRect(fg, &cr)) return false;
    POINT p{0, 0};
    ClientToScreen(fg, &p);
    *out = RECT{p.x, p.y, p.x + cr.right, p.y + cr.bottom};
    return cr.right > 0 && cr.bottom > 0;
}

void ensureDib(int w, int h) {
    if (g_dib && w == g_dibW && h == g_dibH) return;
    if (g_dib) { SelectObject(g_mem, g_oldBmp); DeleteObject(g_dib); g_dib = nullptr; }
    if (!g_mem) g_mem = CreateCompatibleDC(nullptr);
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;  // top-down
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    g_dib = CreateDIBSection(g_mem, &bi, DIB_RGB_COLORS, &g_bits, nullptr, 0);
    g_oldBmp = (HBITMAP)SelectObject(g_mem, g_dib);
    g_dibW = w;
    g_dibH = h;
}

Gdiplus::Color col(uint32_t rgba) { return Gdiplus::Color(BYTE(rgba & 0xFF), BYTE(rgba >> 24), BYTE(rgba >> 16), BYTE(rgba >> 8)); }

Gdiplus::StringFormat* fmtFor(int align) {
    static Gdiplus::StringFormat* f[3] = {};
    if (align < 0 || align > 2) align = 0;
    if (!f[align]) {
        f[align] = new Gdiplus::StringFormat(Gdiplus::StringFormat::GenericTypographic());
        f[align]->SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap | Gdiplus::StringFormatFlagsMeasureTrailingSpaces);
        f[align]->SetAlignment(align == 1 ? Gdiplus::StringAlignmentCenter : align == 2 ? Gdiplus::StringAlignmentFar : Gdiplus::StringAlignmentNear);
    }
    return f[align];
}

}  // namespace

bool mine() { return g_inFrame && g_tid.load() == GetCurrentThreadId(); }

void rect(float x, float y, float w, float h, uint32_t rgba) {
    if (gfx::recording()) { gfx::rect(x, y, w, h, rgba); return; }
    if (mine()) { g_cmds.push_back({0, x, y, w, h, 0, rgba, 0, L""}); return; }
    ::drawRect(x, y, w, h, rgba);
}
void text(const char* utf8, float x, float y, float size, uint32_t rgba, int align) {
    if (gfx::recording()) { gfx::text(utf8, x, y, size, rgba, align); return; }
    if (mine()) { g_cmds.push_back({1, x, y, 0, 0, size, rgba, align, widen(utf8)}); return; }
    ::drawText(utf8, x, y, size, rgba, align);
}
void image(int texture, float x, float y, float w, float h, float opacity) {
    if (gfx::recording()) { gfx::image(texture, x, y, w, h, opacity); return; }
    if (mine()) return;
    ::drawImage(texture, x, y, w, h, opacity);
}

int texture(const char* utf8Path) {
    const int id = ::createTexture(utf8Path);
    if (id >= 0 && utf8Path) gfx::noteTexture(id, utf8Path);
    return id;
}

void begin() {
    if (gfx::drawing()) { gfx::begin(); return; }  // the menu is drawn inside the game's frame: no window of our own
    g_tid = GetCurrentThreadId();
    g_inFrame = true;
    g_cmds.clear();
}

void end() {
    if (gfx::recording()) { gfx::end(); hide(); return; }
    g_inFrame = false;
    RECT gr;
    if (g_cmds.empty() || !gameRect(&gr) || !ensureWindow()) { hide(); return; }
    const int W = gr.right - gr.left, H = gr.bottom - gr.top;

    // bounding box of everything drawn, in pixels (text is measured)
    static Gdiplus::Bitmap* meas = new Gdiplus::Bitmap(1, 1, PixelFormat32bppPARGB);
    static Gdiplus::Graphics* mg = new Gdiplus::Graphics(meas);
    float minx = 1e9f, miny = 1e9f, maxx = -1e9f, maxy = -1e9f;
    for (const Cmd& c : g_cmds) {
        float x0, y0, x1, y1;
        if (c.kind == 0) { x0 = c.x * W; y0 = c.y * H; x1 = (c.x + c.w) * W; y1 = (c.y + c.h) * H; }
        else {
            Gdiplus::Font font(L"Segoe UI", c.size * H, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            Gdiplus::RectF box;
            mg->MeasureString(c.s.c_str(), -1, &font, Gdiplus::PointF(0, 0), fmtFor(0), &box);
            const float px = c.x * W, py = c.y * H;
            x0 = c.align == 1 ? px - box.Width * 0.5f : c.align == 2 ? px - box.Width : px;
            x1 = x0 + box.Width;
            y0 = py; y1 = py + box.Height;
        }
        minx = std::min(minx, x0); miny = std::min(miny, y0); maxx = std::max(maxx, x1); maxy = std::max(maxy, y1);
    }
    const int bx = std::max(0, int(minx) - 2), by = std::max(0, int(miny) - 2);
    const int bw = std::min(W, int(maxx) + 3) - bx, bh = std::min(H, int(maxy) + 3) - by;
    if (bw <= 0 || bh <= 0) { hide(); return; }

    ensureDib(bw, bh);
    memset(g_bits, 0, size_t(bw) * size_t(bh) * 4);
    {
        Gdiplus::Bitmap bmp(bw, bh, bw * 4, PixelFormat32bppPARGB, (BYTE*)g_bits);
        Gdiplus::Graphics g(&bmp);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias);
        g.SetSmoothingMode(Gdiplus::SmoothingModeNone);
        g.TranslateTransform(-float(bx), -float(by));
        for (const Cmd& c : g_cmds) {
            Gdiplus::SolidBrush br(col(c.rgba));
            if (c.kind == 0) {
                g.FillRectangle(&br, Gdiplus::RectF(c.x * W, c.y * H, c.w * W, c.h * H));
            } else {
                Gdiplus::Font font(L"Segoe UI", c.size * H, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
                const float px = c.x * W, py = c.y * H, big = 4000.f;
                Gdiplus::RectF lay(c.align == 0 ? px : c.align == 1 ? px - big * 0.5f : px - big, py, big, c.size * H * 2.f);
                g.DrawString(c.s.c_str(), -1, &font, lay, fmtFor(c.align), &br);
            }
        }
    }
    POINT dst{gr.left + bx, gr.top + by}, src{0, 0};
    SIZE sz{bw, bh};
    BLENDFUNCTION bf{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(g_wnd, nullptr, &dst, &sz, g_mem, &src, 0, &bf, ULW_ALPHA);
    if (!g_shown) { ShowWindow(g_wnd, SW_SHOWNOACTIVATE); g_shown = true; }
    SetWindowPos(g_wnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

void hide() {
    g_inFrame = false;
    if (g_wnd && g_shown) { ShowWindow(g_wnd, SW_HIDE); g_shown = false; }
}

void destroy() {
    hide();
    g_tid = 0;
    if (g_wnd) { DestroyWindow(g_wnd); g_wnd = nullptr; }
    if (g_dib) { SelectObject(g_mem, g_oldBmp); DeleteObject(g_dib); g_dib = nullptr; }
    if (g_mem) { DeleteDC(g_mem); g_mem = nullptr; }
}

}  // namespace pausedraw
