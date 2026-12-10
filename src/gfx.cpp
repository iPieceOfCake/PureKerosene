// Kerosene - drawing inside the game's DX12 frame (see gfx.h). Built from the dx12-proto prototype, tested in game
// (2026-12-09: normal play, pause screen, frame generation on/off, alt-tab, resolution change).
//
// Hooks (MinHook): IDXGIFactory::CreateSwapChain / IDXGIFactory2::CreateSwapChainForHwnd (to learn the queue each swap chain
// presents on: drawing on another queue made the GPU reset the device), IDXGISwapChain::Present / Present1 (draw) and
// ResizeBuffers. Drawing uses Dear ImGui's DX12 backend on the foreground draw list only (no ImGui windows or input).
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <wincodec.h>
#include <algorithm>
#include <atomic>
#include <map>
#include <mutex>
#include <vector>
#include "MinHook.h"
#include "imgui.h"
#include "imgui_impl_dx12.h"
#include "kerosene.h"
#include "gfx.h"

namespace gfx {
namespace {
// ---- recorded frames ----
struct Cmd {
    uint8_t kind;  // 0 rect, 1 text, 2 image
    int8_t align;
    int tex;
    float x, y, w, h, size;
    uint32_t rgba;
    std::string s;
};
thread_local std::vector<Cmd> tl_build;
thread_local bool tl_in = false;
std::mutex g_frameMx;
std::vector<Cmd> g_ready;
std::atomic<double> g_readyAt{0};
std::atomic<bool> g_active{false}, g_drawing{false};

std::mutex g_texMx;
std::map<int, std::string> g_texPaths;  // ViceHook texture id -> file

// ---- hooks ----
typedef HRESULT(STDMETHODCALLTYPE* PresentFn)(IDXGISwapChain*, UINT, UINT);
typedef HRESULT(STDMETHODCALLTYPE* Present1Fn)(IDXGISwapChain1*, UINT, UINT, const DXGI_PRESENT_PARAMETERS*);
typedef HRESULT(STDMETHODCALLTYPE* ResizeFn)(IDXGISwapChain*, UINT, UINT, UINT, DXGI_FORMAT, UINT);
typedef HRESULT(STDMETHODCALLTYPE* CreateSCFn)(IDXGIFactory*, IUnknown*, DXGI_SWAP_CHAIN_DESC*, IDXGISwapChain**);
typedef HRESULT(STDMETHODCALLTYPE* CreateSCHwndFn)(IDXGIFactory2*, IUnknown*, HWND, const DXGI_SWAP_CHAIN_DESC1*,
                                                  const DXGI_SWAP_CHAIN_FULLSCREEN_DESC*, IDXGIOutput*, IDXGISwapChain1**);
PresentFn oPresent = nullptr;
Present1Fn oPresent1 = nullptr;
ResizeFn oResize = nullptr;
CreateSCFn oCreateSC = nullptr;
CreateSCHwndFn oCreateSCHwnd = nullptr;

struct ChainQueue { void* chain; ID3D12CommandQueue* queue; };
ChainQueue g_chains[8] = {};
std::atomic<int> g_nChains{0};
ID3D12CommandQueue* queueFor(void* chain) {
    const int n = g_nChains.load();
    for (int i = 0; i < n; ++i)
        if (g_chains[i].chain == chain) return g_chains[i].queue;
    return nullptr;
}
void remember(void* chain, IUnknown* dev, const char* how) {
    ID3D12CommandQueue* q = nullptr;
    if (!chain || !dev || FAILED(dev->QueryInterface(IID_PPV_ARGS(&q)))) return;
    q->Release();  // the swap chain keeps it alive
    const int i = g_nChains.load();
    if (i < 8) { g_chains[i] = {chain, q}; g_nChains.store(i + 1); }
    util::log("gfx: %s: swap chain %p presents on queue %p", how, chain, (void*)q);
}

// ---- renderer state (render thread only) ----
constexpr UINT kSrvSlots = 128;  // 0: ImGui's font, 1..: images
ID3D12Device* g_dev = nullptr;
ID3D12DescriptorHeap* g_rtvHeap = nullptr;
ID3D12DescriptorHeap* g_srvHeap = nullptr;
UINT g_srvInc = 0;
ID3D12GraphicsCommandList* g_list = nullptr;
ID3D12Fence* g_fence = nullptr;
UINT64 g_fenceNext = 0;
HANDLE g_fenceEvent = nullptr;
struct Frame { ID3D12CommandAllocator* alloc = nullptr; ID3D12Resource* buf = nullptr; D3D12_CPU_DESCRIPTOR_HANDLE rtv{}; UINT64 fence = 0; };
std::vector<Frame> g_frames;
DXGI_FORMAT g_fmt = DXGI_FORMAT_R8G8B8A8_UNORM;
UINT g_w = 0, g_h = 0;
bool g_ready0 = false, g_failed = false;
IDXGISwapChain* g_chain = nullptr;
ImFont* g_fonts[3] = {};
float g_fontPx[3] = {};
std::vector<Cmd> g_draw;

struct Tex { ID3D12Resource* res = nullptr; UINT slot = 0; int w = 0, h = 0; bool tried = false; };
std::map<int, Tex> g_tex;
UINT g_nextSlot = 1;

DXGI_FORMAT viewFormat(DXGI_FORMAT f) {
    switch (f) {
    case DXGI_FORMAT_R8G8B8A8_TYPELESS: return DXGI_FORMAT_R8G8B8A8_UNORM;
    case DXGI_FORMAT_B8G8R8A8_TYPELESS: return DXGI_FORMAT_B8G8R8A8_UNORM;
    case DXGI_FORMAT_R10G10B10A2_TYPELESS: return DXGI_FORMAT_R10G10B10A2_UNORM;
    case DXGI_FORMAT_R16G16B16A16_TYPELESS: return DXGI_FORMAT_R16G16B16A16_FLOAT;
    default: return f;
    }
}

void releaseBuffers() {
    for (Frame& f : g_frames)
        if (f.buf) { f.buf->Release(); f.buf = nullptr; }
}

bool createBuffers(IDXGISwapChain* sc) {
    DXGI_SWAP_CHAIN_DESC d{};
    sc->GetDesc(&d);
    g_w = d.BufferDesc.Width;
    g_h = d.BufferDesc.Height;
    const UINT inc = g_dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    D3D12_CPU_DESCRIPTOR_HANDLE h = g_rtvHeap->GetCPUDescriptorHandleForHeapStart();
    for (UINT i = 0; i < g_frames.size(); ++i) {
        if (FAILED(sc->GetBuffer(i, IID_PPV_ARGS(&g_frames[i].buf)))) return false;
        D3D12_RENDER_TARGET_VIEW_DESC rd{};
        rd.Format = g_fmt;
        rd.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
        g_dev->CreateRenderTargetView(g_frames[i].buf, &rd, h);
        g_frames[i].rtv = h;
        h.ptr += inc;
    }
    return true;
}

void waitFence(UINT64 v) {
    if (v && g_fence->GetCompletedValue() < v) {
        g_fence->SetEventOnCompletion(v, g_fenceEvent);
        WaitForSingleObject(g_fenceEvent, 500);
    }
}

bool init(IDXGISwapChain* sc) {
    if (FAILED(sc->GetDevice(IID_PPV_ARGS(&g_dev)))) return false;
    DXGI_SWAP_CHAIN_DESC d{};
    sc->GetDesc(&d);
    g_fmt = viewFormat(d.BufferDesc.Format);
    g_frames.resize(d.BufferCount);
    D3D12_DESCRIPTOR_HEAP_DESC hd{};
    hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    hd.NumDescriptors = d.BufferCount;
    if (FAILED(g_dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&g_rtvHeap)))) return false;
    hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    hd.NumDescriptors = kSrvSlots;
    hd.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (FAILED(g_dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&g_srvHeap)))) return false;
    g_srvInc = g_dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    for (Frame& f : g_frames)
        if (FAILED(g_dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&f.alloc)))) return false;
    if (FAILED(g_dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, g_frames[0].alloc, nullptr, IID_PPV_ARGS(&g_list)))) return false;
    g_list->Close();
    if (FAILED(g_dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&g_fence)))) return false;
    g_fenceEvent = CreateEventA(nullptr, FALSE, FALSE, nullptr);
    if (!createBuffers(sc)) return false;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    // three sizes of the menu font, so text is scaled down from the nearest one (never far up)
    const float H = float(g_h);
    const float sizes[3] = {0.020f * H, 0.032f * H, 0.052f * H};
    ImFontConfig cfg;
    cfg.OversampleH = 2;
    cfg.OversampleV = 2;
    const char* face = "C:\\Windows\\Fonts\\segoeui.ttf";
    const bool haveFace = GetFileAttributesA(face) != INVALID_FILE_ATTRIBUTES;
    for (int i = 0; i < 3; ++i) {
        g_fontPx[i] = sizes[i];
        g_fonts[i] = haveFace ? io.Fonts->AddFontFromFileTTF(face, sizes[i], &cfg, io.Fonts->GetGlyphRangesDefault()) : nullptr;
        if (!g_fonts[i]) {
            ImFontConfig c2;
            c2.SizePixels = sizes[i];
            g_fonts[i] = io.Fonts->AddFontDefault(&c2);
        }
    }
    D3D12_CPU_DESCRIPTOR_HANDLE cpu = g_srvHeap->GetCPUDescriptorHandleForHeapStart();
    D3D12_GPU_DESCRIPTOR_HANDLE gpu = g_srvHeap->GetGPUDescriptorHandleForHeapStart();
    if (!ImGui_ImplDX12_Init(g_dev, int(g_frames.size()), g_fmt, g_srvHeap, cpu, gpu)) return false;
    util::log("gfx: renderer ready: %ux%u, %u buffers, format %d", g_w, g_h, d.BufferCount, int(g_fmt));
    return true;
}

// ---- images: decoded with WIC, uploaded once on the swap chain's queue ----
bool loadTexture(int id, Tex& t, ID3D12CommandQueue* q) {
    t.tried = true;
    std::string path;
    {
        std::lock_guard<std::mutex> lk(g_texMx);
        auto it = g_texPaths.find(id);
        if (it == g_texPaths.end()) return false;
        path = it->second;
    }
    if (g_nextSlot >= kSrvSlots) return false;
    IWICImagingFactory* wic = nullptr;
    IWICBitmapDecoder* dec = nullptr;
    IWICBitmapFrameDecode* frm = nullptr;
    IWICFormatConverter* conv = nullptr;
    std::vector<uint8_t> px;
    UINT w = 0, h = 0;
    bool ok = false;
    const HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) &&
        SUCCEEDED(wic->CreateDecoderFromFilename(util::toWide(path).c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec)) &&
        SUCCEEDED(dec->GetFrame(0, &frm)) && SUCCEEDED(wic->CreateFormatConverter(&conv)) &&
        SUCCEEDED(conv->Initialize(frm, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) &&
        SUCCEEDED(conv->GetSize(&w, &h)) && w && h && w <= 8192 && h <= 8192) {
        px.resize(size_t(w) * h * 4);
        ok = SUCCEEDED(conv->CopyPixels(nullptr, w * 4, UINT(px.size()), px.data()));
    }
    if (conv) conv->Release();
    if (frm) frm->Release();
    if (dec) dec->Release();
    if (wic) wic->Release();
    if (SUCCEEDED(co)) CoUninitialize();
    if (!ok) { util::log("gfx: image %s could not be read", path.c_str()); return false; }

    D3D12_HEAP_PROPERTIES hp{};
    hp.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC rd{};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    rd.Width = w;
    rd.Height = h;
    rd.DepthOrArraySize = 1;
    rd.MipLevels = 1;
    rd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    rd.SampleDesc.Count = 1;
    if (FAILED(g_dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&t.res))))
        return false;
    const UINT pitch = (w * 4 + D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1) & ~(D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1);
    hp.Type = D3D12_HEAP_TYPE_UPLOAD;
    D3D12_RESOURCE_DESC bd{};
    bd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    bd.Width = UINT64(pitch) * h;
    bd.Height = 1;
    bd.DepthOrArraySize = 1;
    bd.MipLevels = 1;
    bd.SampleDesc.Count = 1;
    bd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ID3D12Resource* up = nullptr;
    if (FAILED(g_dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&up)))) {
        t.res->Release(); t.res = nullptr;
        return false;
    }
    uint8_t* map = nullptr;
    D3D12_RANGE none{0, 0};
    up->Map(0, &none, reinterpret_cast<void**>(&map));
    for (UINT y = 0; y < h; ++y) memcpy(map + size_t(y) * pitch, px.data() + size_t(y) * w * 4, size_t(w) * 4);
    up->Unmap(0, nullptr);

    ID3D12CommandAllocator* alloc = nullptr;
    ID3D12GraphicsCommandList* list = nullptr;
    g_dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&alloc));
    g_dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, alloc, nullptr, IID_PPV_ARGS(&list));
    D3D12_TEXTURE_COPY_LOCATION src{}, dst{};
    src.pResource = up;
    src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    src.PlacedFootprint.Footprint.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    src.PlacedFootprint.Footprint.Width = w;
    src.PlacedFootprint.Footprint.Height = h;
    src.PlacedFootprint.Footprint.Depth = 1;
    src.PlacedFootprint.Footprint.RowPitch = pitch;
    dst.pResource = t.res;
    dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    list->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition.pResource = t.res;
    b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
    b.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    list->ResourceBarrier(1, &b);
    list->Close();
    ID3D12CommandList* lists[] = {list};
    q->ExecuteCommandLists(1, lists);
    const UINT64 v = ++g_fenceNext;
    q->Signal(g_fence, v);
    waitFence(v);  // once per image, the first time it is drawn
    list->Release();
    alloc->Release();
    up->Release();

    t.slot = g_nextSlot++;
    t.w = int(w);
    t.h = int(h);
    D3D12_SHADER_RESOURCE_VIEW_DESC sd{};
    sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    sd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    sd.Texture2D.MipLevels = 1;
    D3D12_CPU_DESCRIPTOR_HANDLE cpu = g_srvHeap->GetCPUDescriptorHandleForHeapStart();
    cpu.ptr += SIZE_T(t.slot) * g_srvInc;
    g_dev->CreateShaderResourceView(t.res, &sd, cpu);
    util::log("gfx: image %d loaded (%ux%u)", id, w, h);
    return true;
}

ImU32 col(uint32_t rgba) { return IM_COL32(rgba >> 24, (rgba >> 16) & 0xFF, (rgba >> 8) & 0xFF, rgba & 0xFF); }

ImFont* fontFor(float px, float* scaleOut) {
    int i = 0;
    while (i < 2 && g_fontPx[i] < px * 0.98f) ++i;
    *scaleOut = px;
    return g_fonts[i];
}

void drawFrame(ID3D12CommandQueue* q) {
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const float W = float(g_w), H = float(g_h);
    for (const Cmd& c : g_draw) {
        if (c.kind == 0) {
            dl->AddRectFilled(ImVec2(c.x * W, c.y * H), ImVec2((c.x + c.w) * W, (c.y + c.h) * H), col(c.rgba));
        } else if (c.kind == 1) {
            float px = 0;
            ImFont* f = fontFor(c.size * H, &px);
            float x = c.x * W;
            if (c.align) {
                const float tw = f->CalcTextSizeA(px, FLT_MAX, 0.f, c.s.c_str()).x;
                x -= c.align == 1 ? tw * 0.5f : tw;
            }
            dl->AddText(f, px, ImVec2(x, c.y * H), col(c.rgba), c.s.c_str());
        } else {
            Tex& t = g_tex[c.tex];
            if (!t.res && !t.tried) loadTexture(c.tex, t, q);
            if (!t.res) continue;
            float w = c.w * W, h = c.h * H;
            if (c.h <= 0) h = w * float(t.h) / float(t.w);
            D3D12_GPU_DESCRIPTOR_HANDLE gpu = g_srvHeap->GetGPUDescriptorHandleForHeapStart();
            gpu.ptr += UINT64(t.slot) * g_srvInc;
            const int a = std::max(0, std::min(255, int(c.size * 255.f + 0.5f)));
            dl->AddImage((ImTextureID)gpu.ptr, ImVec2(c.x * W, c.y * H), ImVec2(c.x * W + w, c.y * H + h), ImVec2(0, 0), ImVec2(1, 1),
                         IM_COL32(255, 255, 255, a));
        }
    }
}

double nowSec() {
    static LARGE_INTEGER f{};
    if (!f.QuadPart) QueryPerformanceFrequency(&f);
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return double(c.QuadPart) / double(f.QuadPart);
}

void render(IDXGISwapChain* sc) {
    if (g_failed) return;
    ID3D12CommandQueue* q = queueFor(sc);
    if (!q) return;
    if (!g_ready0) {
        g_chain = sc;
        if (!init(sc)) { g_failed = true; util::log("gfx: renderer could not start: the menu stays on ViceHook's overlay"); return; }
        g_ready0 = true;
        g_drawing = true;
    }
    if (sc != g_chain) return;

    // the latest frame from the menu; a frame older than half a second is not drawn (nothing is running the menu)
    {
        std::lock_guard<std::mutex> lk(g_frameMx);
        if (nowSec() - g_readyAt.load() > 0.5) g_draw.clear();
        else g_draw = g_ready;
    }
    if (g_draw.empty()) return;

    IDXGISwapChain3* sc3 = nullptr;
    if (FAILED(sc->QueryInterface(IID_PPV_ARGS(&sc3)))) return;
    const UINT idx = sc3->GetCurrentBackBufferIndex();
    sc3->Release();
    if (idx >= g_frames.size() || !g_frames[idx].buf) return;
    Frame& f = g_frames[idx];

    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(float(g_w), float(g_h));
    io.DeltaTime = 1.f / 60.f;
    ImGui_ImplDX12_NewFrame();
    ImGui::NewFrame();
    drawFrame(q);
    ImGui::Render();

    if (f.fence && g_fence->GetCompletedValue() < f.fence) {
        g_fence->SetEventOnCompletion(f.fence, g_fenceEvent);
        if (WaitForSingleObject(g_fenceEvent, 100) != WAIT_OBJECT_0) return;  // never stall the game for long
    }
    f.alloc->Reset();
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition.pResource = f.buf;
    b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
    b.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
    g_list->Reset(f.alloc, nullptr);
    g_list->ResourceBarrier(1, &b);
    g_list->OMSetRenderTargets(1, &f.rtv, FALSE, nullptr);
    g_list->SetDescriptorHeaps(1, &g_srvHeap);
    ImGui_ImplDX12_RenderDrawData(ImGui::GetDrawData(), g_list);
    b.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
    b.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
    g_list->ResourceBarrier(1, &b);
    g_list->Close();
    ID3D12CommandList* lists[] = {g_list};
    q->ExecuteCommandLists(1, lists);
    f.fence = ++g_fenceNext;
    q->Signal(g_fence, f.fence);
}

void safeRender(IDXGISwapChain* sc) {
    __try {
        render(sc);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_failed = true;
        g_drawing = false;
        util::log("gfx: drawing faulted (%08lX): stopped, the menu goes back to ViceHook's overlay", GetExceptionCode());
    }
}

HRESULT STDMETHODCALLTYPE hkPresent(IDXGISwapChain* sc, UINT sync, UINT flags) {
    if (!(flags & DXGI_PRESENT_TEST)) safeRender(sc);
    return oPresent(sc, sync, flags);
}
HRESULT STDMETHODCALLTYPE hkPresent1(IDXGISwapChain1* sc, UINT sync, UINT flags, const DXGI_PRESENT_PARAMETERS* p) {
    if (!(flags & DXGI_PRESENT_TEST)) safeRender(sc);
    return oPresent1(sc, sync, flags, p);
}
HRESULT STDMETHODCALLTYPE hkResize(IDXGISwapChain* sc, UINT n, UINT w, UINT h, DXGI_FORMAT fmt, UINT fl) {
    const bool ours = g_ready0 && !g_failed && sc == g_chain;
    if (ours) {
        for (Frame& f : g_frames) waitFence(f.fence);
        releaseBuffers();
    }
    const HRESULT r = oResize(sc, n, w, h, fmt, fl);
    if (ours && SUCCEEDED(r)) {
        DXGI_SWAP_CHAIN_DESC d{};
        sc->GetDesc(&d);
        if (d.BufferCount != g_frames.size() || !createBuffers(sc)) {
            g_failed = true;
            g_drawing = false;
            util::log("gfx: the swap chain changed shape (%u buffers): drawing stopped, ViceHook's overlay used", d.BufferCount);
        } else {
            util::log("gfx: resized to %ux%u", g_w, g_h);
        }
    }
    return r;
}
HRESULT STDMETHODCALLTYPE hkCreateSC(IDXGIFactory* f, IUnknown* dev, DXGI_SWAP_CHAIN_DESC* d, IDXGISwapChain** out) {
    const HRESULT r = oCreateSC(f, dev, d, out);
    if (SUCCEEDED(r) && out) remember(*out, dev, "CreateSwapChain");
    return r;
}
HRESULT STDMETHODCALLTYPE hkCreateSCHwnd(IDXGIFactory2* f, IUnknown* dev, HWND w, const DXGI_SWAP_CHAIN_DESC1* d,
                                         const DXGI_SWAP_CHAIN_FULLSCREEN_DESC* fs, IDXGIOutput* o, IDXGISwapChain1** out) {
    const HRESULT r = oCreateSCHwnd(f, dev, w, d, fs, o, out);
    if (SUCCEEDED(r) && out) remember(*out, dev, "CreateSwapChainForHwnd");
    return r;
}

LRESULT CALLBACK dummyProc(HWND h, UINT m, WPARAM w, LPARAM l) { return DefWindowProcA(h, m, w, l); }

// The vtable slots come from a throwaway device, queue and swap chain of our own (the hooks patch the functions, so the
// game's objects go through them too).
DWORD WINAPI setup(LPVOID) {
    WNDCLASSEXA wc{sizeof wc};
    wc.lpfnWndProc = dummyProc;
    wc.hInstance = GetModuleHandleA(nullptr);
    wc.lpszClassName = "KeroseneGfxDummy";
    RegisterClassExA(&wc);
    HWND hwnd = CreateWindowExA(0, wc.lpszClassName, "", WS_OVERLAPPEDWINDOW, 0, 0, 64, 64, nullptr, nullptr, wc.hInstance, nullptr);
    ID3D12Device* dev = nullptr;
    ID3D12CommandQueue* q = nullptr;
    IDXGIFactory4* fac = nullptr;
    IDXGISwapChain1* sc = nullptr;
    HRESULT hr = D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&dev));
    if (SUCCEEDED(hr)) {
        D3D12_COMMAND_QUEUE_DESC qd{};
        hr = dev->CreateCommandQueue(&qd, IID_PPV_ARGS(&q));
    }
    if (SUCCEEDED(hr)) hr = CreateDXGIFactory1(IID_PPV_ARGS(&fac));
    if (SUCCEEDED(hr)) {
        DXGI_SWAP_CHAIN_DESC1 sd{};
        sd.Width = 64;
        sd.Height = 64;
        sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        sd.SampleDesc.Count = 1;
        sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sd.BufferCount = 2;
        sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        hr = fac->CreateSwapChainForHwnd(q, hwnd, &sd, nullptr, nullptr, &sc);
    }
    if (FAILED(hr)) {
        util::log("gfx: could not make the DX12 objects to find the hooks (%08lX): the menu stays on ViceHook's overlay", (unsigned long)hr);
    } else {
        void** scVt = *reinterpret_cast<void***>(sc);
        void** fVt = *reinterpret_cast<void***>(fac);
        MH_Initialize();
        const bool ok = MH_CreateHook(scVt[8], (void*)&hkPresent, (void**)&oPresent) == MH_OK &&
                        MH_CreateHook(scVt[22], (void*)&hkPresent1, (void**)&oPresent1) == MH_OK &&
                        MH_CreateHook(scVt[13], (void*)&hkResize, (void**)&oResize) == MH_OK &&
                        MH_CreateHook(fVt[10], (void*)&hkCreateSC, (void**)&oCreateSC) == MH_OK &&
                        MH_CreateHook(fVt[15], (void*)&hkCreateSCHwnd, (void**)&oCreateSCHwnd) == MH_OK && MH_EnableHook(MH_ALL_HOOKS) == MH_OK;
        g_active = ok;
        util::log("gfx: hooks %s", ok ? "on: the menu is drawn inside the game's frame" : "FAILED: the menu stays on ViceHook's overlay");
    }
    if (sc) sc->Release();
    if (fac) fac->Release();
    if (q) q->Release();
    if (dev) dev->Release();
    if (hwnd) DestroyWindow(hwnd);
    return 0;
}

bool settingOn() {
    util::Ini ini;
    ini.load(util::dataDir() + L"settings.ini");
    return util::trim(ini.get("dx12_menu")) == "1";
}
}  // namespace

void start() {
    if (!settingOn()) return;
    // a thread of its own: the hooks must be on before the game makes its swap chain, and DllMain can't make D3D objects
    HANDLE t = CreateThread(nullptr, 0, setup, nullptr, 0, nullptr);
    if (t) CloseHandle(t);
}

void stop() {
    if (g_active) MH_DisableHook(MH_ALL_HOOKS);
    g_active = false;
    g_drawing = false;
}

bool active() { return g_active.load(); }
bool drawing() { return g_active.load() && g_drawing.load(); }
bool recording() { return tl_in; }

void begin() {
    if (!drawing()) return;
    tl_build.clear();
    tl_in = true;
}
void end() {
    if (!tl_in) return;
    tl_in = false;
    std::lock_guard<std::mutex> lk(g_frameMx);
    g_ready.swap(tl_build);
    g_readyAt = nowSec();
}

void rect(float x, float y, float w, float h, uint32_t rgba) {
    if (tl_in && (rgba & 0xFF)) tl_build.push_back({0, 0, 0, x, y, w, h, 0, rgba, std::string()});
}
void text(const char* utf8, float x, float y, float size, uint32_t rgba, int align) {
    if (tl_in && utf8 && *utf8 && (rgba & 0xFF)) tl_build.push_back({1, int8_t(align), 0, x, y, 0, 0, size, rgba, std::string(utf8)});
}
void image(int texture, float x, float y, float w, float h, float opacity) {
    if (tl_in && texture >= 0 && opacity > 0) tl_build.push_back({2, 0, texture, x, y, w, h, opacity, 0xFFFFFFFF, std::string()});
}
void noteTexture(int id, const std::string& path) {
    if (id < 0) return;
    std::lock_guard<std::mutex> lk(g_texMx);
    g_texPaths[id] = path;
}
}  // namespace gfx
