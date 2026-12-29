// OutlawsVR: first VR build. Alternate-eye 3D with head tracking, plus full session logging.
// It works through public Windows, Direct3D, NVIDIA and OpenXR calls. It places three hooks on the
// engine's camera functions in memory, only if every byte is as expected. Nothing on disk is changed and the copy protection is left alone.
// Once per start it searches
// the running game for a few names and short code patterns, read-only, and logs where they are. Nothing is saved or copied out.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define INITGUID
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <tlhelp32.h>
#include <psapi.h>
#include <shlobj.h>
#include <knownfolders.h>
#include <stdint.h>
#include <stdio.h>
#include <math.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <atomic>
#include <map>
#include <string>
#include <vector>
#include "MinHook.h"
enum VkResult : int;
#include "sl.h"
#define XR_USE_GRAPHICS_API_D3D12
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <d3dcompiler.h>
#include "log.h"
#ifndef BUILD_NAME
#define BUILD_NAME "OutlawsVR dev"
#endif

static HMODULE g_self; static char g_dir[MAX_PATH], g_logs[MAX_PATH], g_stamp[64]; static std::atomic<bool> g_ended{false};

// ---------------------------------------------------------------- shared state, written by game threads
struct Frame { int64_t t; float ms, present; };
constexpr uint32_t RN = 1 << 14; static Frame g_ring[RN]; static std::atomic<uint32_t> g_head{0};
static std::atomic<void *> g_mainChain{nullptr}; static std::atomic<uint32_t> g_sync{99}, g_pflags{0}, g_otherChains{0};
struct Dlss { uint32_t rw = 0, rh = 0, ow = 0, oh = 0; int q = -1; };
static CRITICAL_SECTION g_cs; static Dlss g_dlss; static std::map<uint32_t, std::pair<int, int>> g_handles;    // id -> feature, quality
static std::atomic<int64_t> g_lastSR{0}, g_lastRR{0}, g_lastFG{0}; static std::atomic<uint32_t> g_nSR{0}, g_nRR{0}, g_nFG{0}, g_nConst{0}, g_nTag{0};
static sl::Constants g_const; static std::atomic<bool> g_haveConst{false}; static uint32_t g_constView;
static std::atomic<ID3D12Device *> g_slDev{nullptr};

static std::string narrow(const wchar_t *w) { char b[1200]; int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, b, sizeof b, nullptr, nullptr); return n > 0 ? b : ""; }
static const char *fmtName(int f) {
    static const std::map<int, const char *> m{{0,"UNKNOWN"},{2,"RGBA32F"},{10,"RGBA16F"},{11,"RGBA16"},{16,"RG32F"},{19,"R32G8X24_TYPELESS"},{20,"D32F_S8"},{21,"R32F_X8X24"},{24,"RGB10A2"},{26,"R11G11B10F"},
        {27,"RGBA8_TYPELESS"},{28,"RGBA8"},{29,"RGBA8_SRGB"},{33,"RG16_TYPELESS"},{34,"RG16F"},{35,"RG16"},{37,"RG16_SNORM"},{39,"R32_TYPELESS"},{40,"D32F"},{41,"R32F"},{42,"R32_UINT"},{44,"R24G8_TYPELESS"},{45,"D24S8"},
        {49,"RG8"},{53,"R16_TYPELESS"},{54,"R16F"},{55,"D16"},{56,"R16"},{61,"R8"},{62,"R8_UINT"},{87,"BGRA8"},{91,"BGRA8_SRGB"},{23,"RGB10A2_TYPELESS"},{67,"RGB9E5"}};
    auto i = m.find(f); return i == m.end() ? "?" : i->second;
}
static const char *bufName(uint32_t t) {
    static const char *n[] = {"Depth","MotionVectors","HUDLessColor","ScalingInputColor","ScalingOutputColor","Normals","Roughness","Albedo","SpecularAlbedo","IndirectAlbedo","SpecularMotionVectors","DisocclusionMask","Emissive",
        "Exposure","NormalRoughness","DiffuseHitNoisy","DiffuseHitDenoised","SpecularHitNoisy","SpecularHitDenoised","ShadowNoisy","ShadowDenoised","AONoisy","AODenoised","UIColorAndAlpha","ShadowHint","ReflectionHint","ParticleHint",
        "TransparencyHint","AnimatedTextureHint","BiasCurrentColorHint","RaytracingDistance","ReflectionMotionVectors","Position","InvalidDepthMotionHint","Alpha","OpaqueColor","ReactiveMaskHint","TransparencyMaskHint","ReflectedAlbedo",
        "ColorBeforeParticles","ColorBeforeTransparency","ColorBeforeFog","SpecularHitDistance"};
    return t < sizeof n / sizeof *n ? n[t] : t == 49 ? "LinearDepth" : t == 53 ? "Backbuffer" : "other";
}
static const char *slName(uint32_t f) { return f == 0 ? "DLSS" : f == 2 ? "NIS" : f == 3 ? "Reflex" : f == 4 ? "PCL" : f == 1000 ? "Frame Generation" : f == 1001 ? "Ray Reconstruction" : "other"; }
static const char *ngxName(int f) { return f == 1 ? "DLSS Super Resolution" : f == 11 ? "Frame Generation" : f == 13 ? "Ray Reconstruction" : "other"; }
static const char *qName(int q) { static const char *n[] = {"Performance", "Balanced", "Quality", "Ultra Performance", "Ultra Quality", "DLAA"}; return q >= 0 && q < 6 ? n[q] : "?"; }

#include "cam.h"
#include "xr.h"
#include "probe.h"
static bool patch(void **slot, void *fn, void **orig);
// ---------------------------------------------------------------- frame hook
static thread_local int t_depth;
static HRESULT (STDMETHODCALLTYPE *o_Present)(IDXGISwapChain *, UINT, UINT);
static HRESULT (STDMETHODCALLTYPE *o_Present1)(IDXGISwapChain1 *, UINT, UINT, const DXGI_PRESENT_PARAMETERS *);
static DXGI_SWAP_CHAIN_DESC1 g_desc; static LUID g_luid; static BOOL g_fs; static std::atomic<bool> g_haveDesc{false};
static void chainFacts(IDXGISwapChain1 *s) {             // runs on the thread that is presenting, so the swapchain cannot vanish
    DXGI_SWAP_CHAIN_DESC1 d; if (FAILED(s->GetDesc1(&d))) return; BOOL fs = FALSE; s->GetFullscreenState(&fs, nullptr); static bool haveL; LUID l{};
    if (!haveL) { ID3D12Resource *b = nullptr; ID3D12Device *v = nullptr; if (SUCCEEDED(s->GetBuffer(0, IID_PPV_ARGS(&b)))) { b->GetDevice(IID_PPV_ARGS(&v)); b->Release(); } if (v) { l = v->GetAdapterLuid(); v->Release(); haveL = true; } }
    EnterCriticalSection(&g_cs); g_desc = d; g_fs = fs; if (l.LowPart || l.HighPart) g_luid = l; LeaveCriticalSection(&g_cs); g_haveDesc = true;
}
static void onFrame(void *sc, UINT sync, UINT flags, int64_t a, int64_t b) {
    static std::atomic<int64_t> last{0}, mainAt{0}; void *m = g_mainChain;
    if (m != sc) {                                       // follow a new swapchain only if the old one went quiet
        if (m && b - mainAt < g_qf.QuadPart) { g_otherChains++; return; }
        g_mainChain = sc; last = 0;
    }
    static uint32_t k; if (k++ % 120 == 0) chainFacts((IDXGISwapChain1 *)sc);
    mainAt = b; int64_t p = last.exchange(b); g_sync = sync; g_pflags = flags; if (!p) return;
    uint32_t i = g_head.load(); g_ring[i % RN] = {b, float((b - p) * 1000.0 / g_qf.QuadPart), float((b - a) * 1000.0 / g_qf.QuadPart)}; g_head.store(i + 1);
}
static HRESULT STDMETHODCALLTYPE h_Present(IDXGISwapChain *s, UINT sync, UINT fl) {
    if (t_depth || (fl & DXGI_PRESENT_TEST)) return o_Present(s, sync, fl);
    t_depth++; vrPresent(s); int64_t a = qpc(); HRESULT r = o_Present(s, sync, fl); onFrame(s, sync, fl, a, qpc()); t_depth--; return r;
}
static HRESULT STDMETHODCALLTYPE h_Present1(IDXGISwapChain1 *s, UINT sync, UINT fl, const DXGI_PRESENT_PARAMETERS *p) {
    if (t_depth || (fl & DXGI_PRESENT_TEST)) return o_Present1(s, sync, fl, p);
    t_depth++; vrPresent(s); int64_t a = qpc(); HRESULT r = o_Present1(s, sync, fl, p); onFrame(s, sync, fl, a, qpc()); t_depth--; return r;
}
static bool patch(void **slot, void *fn, void **orig) {
    DWORD old; if (*slot == fn) return true; *orig = *slot;
    if (!VirtualProtect(slot, 8, PAGE_EXECUTE_READWRITE, &old)) return false;
    InterlockedExchangePointer(slot, fn); VirtualProtect(slot, 8, old, &old); return true;
}
// Our own DXGI factory shares its function table with the game's. Creating a swapchain through it leads us to the real Present.
static IDXGIFactory4 *g_fac;
static HRESULT (STDMETHODCALLTYPE *o_Make)(IDXGIFactory *, IUnknown *, DXGI_SWAP_CHAIN_DESC *, IDXGISwapChain **);
static HRESULT (STDMETHODCALLTYPE *o_MakeH)(IDXGIFactory2 *, IUnknown *, HWND, const DXGI_SWAP_CHAIN_DESC1 *, const DXGI_SWAP_CHAIN_FULLSCREEN_DESC *, IDXGIOutput *, IDXGISwapChain1 **);
static void onChain(IUnknown *u, IUnknown *dev, const char *how) {
    if (dev) { ID3D12CommandQueue *q = nullptr; if (SUCCEEDED(dev->QueryInterface(IID_PPV_ARGS(&q)))) { ID3D12Device *d = nullptr; q->GetDevice(IID_PPV_ARGS(&d)); if (d) d->Release(); vrQueue(q); q->Release(); } }
    IDXGISwapChain1 *s = nullptr; if (!u || FAILED(u->QueryInterface(IID_PPV_ARGS(&s)))) return; void **vt = *(void ***)s; HMODULE own = nullptr; char p[MAX_PATH] = "?"; GetModuleHandleExW(6, (LPCWSTR)vt, &own); if (own) GetModuleFileNameA(own, p, MAX_PATH);
    static std::atomic<void *> done{nullptr}; void *none = nullptr;
    if (done.compare_exchange_strong(none, vt)) { bool ok = patch(vt + 8, (void *)h_Present, (void **)&o_Present) && patch(vt + 22, (void *)h_Present1, (void **)&o_Present1); if (!ok) check(C_PRESENT, false, "could not place the frame hook"); }
    logf_("Swapchain made through %s, code in %s%s", how, p, done == vt ? "" : "  (a second kind, not followed)"); s->Release();
}
static HRESULT STDMETHODCALLTYPE h_Make(IDXGIFactory *f, IUnknown *d, DXGI_SWAP_CHAIN_DESC *e, IDXGISwapChain **o) { HRESULT r = o_Make(f, d, e, o); if (SUCCEEDED(r) && o) onChain(*o, d, "CreateSwapChain"); else logf_("CreateSwapChain failed 0x%lx", r); return r; }
static HRESULT STDMETHODCALLTYPE h_MakeH(IDXGIFactory2 *f, IUnknown *d, HWND w, const DXGI_SWAP_CHAIN_DESC1 *e, const DXGI_SWAP_CHAIN_FULLSCREEN_DESC *g, IDXGIOutput *u, IDXGISwapChain1 **o) {
    HRESULT r = o_MakeH(f, d, w, e, g, u, o); if (SUCCEEDED(r) && o) onChain(*o, d, "CreateSwapChainForHwnd"); else logf_("CreateSwapChainForHwnd failed 0x%lx", r); return r; }
static void hookFactory() {
    static bool done; HMODULE x; if (done || !(x = GetModuleHandleW(L"dxgi.dll"))) return; done = true;
    auto mk = (HRESULT (WINAPI *)(REFIID, void **))(void *)GetProcAddress(x, "CreateDXGIFactory1"); if (!mk || FAILED(mk(IID_PPV_ARGS(&g_fac)))) { check(C_PRESENT, false, "no DXGI factory"); return; }
    void **vt = *(void ***)g_fac; bool ok = patch(vt + 10, (void *)h_Make, (void **)&o_Make) && patch(vt + 15, (void *)h_MakeH, (void **)&o_MakeH); logf_("Swapchain watch: %s", ok ? "ready" : "FAILED");
}

// ---------------------------------------------------------------- Streamline hooks
static PFun_slSetConstants *o_Const; static PFun_slSetTag *o_Tag; static PFun_slEvaluateFeature *o_Eval; static PFun_slSetD3DDevice *o_Dev;
struct Buf { uint32_t fmt = 0, w = 0, h = 0, ew = 0, eh = 0, n = 0; }; static std::map<uint64_t, Buf> g_bufs; static std::map<uint32_t, uint32_t> g_evals;
static sl::Result h_Const(const sl::Constants &c, const sl::FrameToken &f, const sl::ViewportHandle &v) {
    g_nConst++; EnterCriticalSection(&g_cs); size_t n = c.structVersion >= 2 ? sizeof(sl::Constants) : sizeof(sl::Constants) - 8;
    memcpy((void *)&g_const, (const void *)&c, n); g_constView = (uint32_t)v; LeaveCriticalSection(&g_cs); g_haveConst = true; matchConst(c); if (g_hist == 1 && (uint32_t)v == 13) { alignas(16) uint8_t b[sizeof(sl::Constants)]; memcpy(b, (const void *)&c, n); auto &k = *(sl::Constants *)b; k.reset = sl::Boolean::eTrue; return o_Const(k, f, v); } return o_Const(c, f, v);
}
static bool describe(void *res, D3D12_RESOURCE_DESC &d) { if (!res) return false; ((ID3D12Resource *)res)->GetDesc(&d); return true; }
static sl::Result h_Tag(const sl::ViewportHandle &v, const sl::ResourceTag *t, uint32_t n, sl::CommandBuffer *cb) {
    g_nTag++;
    for (uint32_t i = 0; t && i < n && i < 64; i++) {
        if (altLive() && t[i].type == 0 && (uint32_t)v == 13 && cb && t[i].resource && t[i].resource->native) altDepth((ID3D12Resource *)t[i].resource->native, t[i].resource->state, (ID3D12GraphicsCommandList *)cb);
        if (g_pbWant && t[i].resource && t[i].resource->native) probeTag((uint32_t)v, t[i].type, (ID3D12Resource *)t[i].resource->native, t[i].resource->state, (ID3D12GraphicsCommandList *)cb);
        D3D12_RESOURCE_DESC d{}; if (!t[i].resource || t[i].resource->type != sl::ResourceType::eTex2d || !describe(t[i].resource->native, d)) continue;
        Buf b{(uint32_t)d.Format, (uint32_t)d.Width, d.Height, t[i].extent.width, t[i].extent.height, 0}; bool fresh;
        EnterCriticalSection(&g_cs); Buf &o = g_bufs[(uint64_t)(uint32_t)v << 32 | t[i].type]; fresh = o.fmt != b.fmt || o.w != b.w || o.h != b.h || o.ew != b.ew || o.eh != b.eh; b.n = o.n + (fresh ? 1 : 0); o = b; LeaveCriticalSection(&g_cs);
        if (fresh && b.n <= 40) logf_("Buffer %s (view %u): %ux%u %s (%u), used area %ux%u, state 0x%x", bufName(t[i].type), (uint32_t)v, b.w, b.h, fmtName(b.fmt), b.fmt, b.ew, b.eh, t[i].resource->state);
    }
    return o_Tag(v, t, n, cb);
}
static sl::Result h_Eval(sl::Feature f, const sl::FrameToken &k, const sl::BaseStructure **in, uint32_t n, sl::CommandBuffer *cb) {
    EnterCriticalSection(&g_cs); bool first = !g_evals[f]++; LeaveCriticalSection(&g_cs); sl::Result r = o_Eval(f, k, in, n, cb);
    if (first) logf_("Streamline runs %s (%u) for the first time, result %d", slName(f), f, (int)r);
    return r;
}
static sl::Result h_Dev(void *d) { g_slDev = (ID3D12Device *)d; logf_("The game gave its Direct3D 12 device to Streamline"); return o_Dev(d); }

// ---------------------------------------------------------------- NVIDIA NGX hooks (the calls that really run DLSS)
// The parameter object is a C++ class built by Microsoft's compiler, which stores overloads in reverse order: checked with clang.
struct NgxP { void **vt;
    template <class T> bool get(int slot, const char *n, T *o) { return ((uint32_t (*)(NgxP *, const char *, T *))vt[slot])(this, n, o) == 1; }
    bool u(const char *n, uint32_t *o) { return get(12, n, o); } bool i(const char *n, int *o) { return get(11, n, o); } bool f(const char *n, float *o) { return get(14, n, o); }
    void *r(const char *n) { void *p = nullptr; if (get(9, n, &p) && p) return p; p = nullptr; get(8, n, &p); return p; } };
struct NgxH { uint32_t id; };
typedef uint32_t (*NgxCreate)(void *, int, NgxP *, NgxH **); typedef uint32_t (*NgxEval)(void *, const NgxH *, NgxP *, void *); typedef uint32_t (*NgxRel)(NgxH *);
static NgxCreate o_NCreate; static NgxEval o_NEval, o_NEvalC; static NgxRel o_NRel; static thread_local int t_ngx;
static uint32_t h_NCreate(void *cl, int feat, NgxP *p, NgxH **h) {
    uint32_t r = o_NCreate(cl, feat, p, h), w = 0, ht = 0, ow = 0, oh = 0; int q = -1, fl = 0; if (!p) return r;
    p->u("Width", &w); p->u("Height", &ht); p->u("OutWidth", &ow); p->u("OutHeight", &oh); p->i("PerfQualityValue", &q); p->i("DLSS.Feature.Create.Flags", &fl);
    logf_("DLSS create: %s (%d), render %ux%u, output %ux%u, mode %s (%d), flags 0x%x, result 0x%x", ngxName(feat), feat, w, ht, ow, oh, qName(q), q, fl, r);
    if (r == 1 && h && *h) { EnterCriticalSection(&g_cs); g_handles[(*h)->id] = {feat, q}; LeaveCriticalSection(&g_cs); }
    return r;
}
static uint32_t h_NRel(NgxH *h) { if (h) { EnterCriticalSection(&g_cs); auto i = g_handles.find(h->id); int f = i == g_handles.end() ? 0 : i->second.first; if (f) g_handles.erase(i); LeaveCriticalSection(&g_cs); logf_("DLSS release: %s", ngxName(f)); } return o_NRel(h); }
static std::map<uint64_t, int64_t> g_fovAt; static std::atomic<uint32_t> g_nFov{0};
static std::string fovName() { std::string s; int64_t now = qpc(); EnterCriticalSection(&g_cs); for (auto &f : g_fovAt) if (now - f.second < g_qf.QuadPart) { char b[48]; snprintf(b, sizeof b, " %ux%u", (uint32_t)(f.first >> 32), (uint32_t)f.first); s += b; } LeaveCriticalSection(&g_cs); return s.empty() ? s : " + foveated" + s; }
static void onNgx(const NgxH *h, NgxP *p) {
    if (!h || !p) return;
    int feat = 0, q = -1; EnterCriticalSection(&g_cs); auto it = g_handles.find(h->id); if (it != g_handles.end()) { feat = it->second.first; q = it->second.second; } LeaveCriticalSection(&g_cs);
    int64_t now = qpc();
    if (feat == 11) { g_nFG++; g_lastFG = now; return; }
    if (feat != 1 && feat != 13 && feat != 0) return;
    (feat == 13 ? g_lastRR : g_lastSR) = now; g_evalSeq = g_constSeq.load(); g_evals_n++; uint32_t c = (feat == 13 ? g_nRR : g_nSR)++;
    Dlss d; d.q = q; p->u("DLSS.Render.Subrect.Dimensions.Width", &d.rw); p->u("DLSS.Render.Subrect.Dimensions.Height", &d.rh);
    D3D12_RESOURCE_DESC o{}; if (describe(p->r("Output"), o)) { d.ow = (uint32_t)o.Width; d.oh = o.Height; }
    // OFXR's foveated DLSS runs DLSS on a small centre and a coarse edge instead of once on the whole picture
    if (g_ofxr && g_sw && d.ow && (d.ow != g_sw || d.oh != g_sh)) { uint64_t key = (uint64_t)d.ow << 32 | d.oh; EnterCriticalSection(&g_cs); bool fresh = !g_fovAt.count(key); g_fovAt[key] = now; LeaveCriticalSection(&g_cs); g_nFov++; static std::atomic<int> sf{0}; if (fresh && sf++ < 40) logf_("Foveated DLSS part: render %ux%u, output %ux%u, mode %s", d.rw, d.rh, d.ow, d.oh, qName(q)); return; }
    EnterCriticalSection(&g_cs); bool ch = g_dlss.rw != d.rw || g_dlss.rh != d.rh || g_dlss.ow != d.ow || g_dlss.oh != d.oh || g_dlss.q != d.q; g_dlss = d; LeaveCriticalSection(&g_cs);
    static std::atomic<int> said{0};
    if ((ch && said++ < 60) || c == 0) {
        float mx = 0, my = 0, jx = 0, jy = 0; p->f("MV.Scale.X", &mx); p->f("MV.Scale.Y", &my); p->f("Jitter.Offset.X", &jx); p->f("Jitter.Offset.Y", &jy);
        logf_("DLSS runs: %s, render %ux%u, output %ux%u, mode %s, motion scale %.3f %.3f, jitter %.3f %.3f", ngxName(feat), d.rw, d.rh, d.ow, d.oh, qName(q), mx, my, jx, jy);
        for (const char *n : {"Color", "Depth", "MotionVectors", "Output", "ExposureTexture"}) { D3D12_RESOURCE_DESC e{}; if (describe(p->r(n), e)) logf_("  %s: %ux%u %s (%d)", n, (unsigned)e.Width, e.Height, fmtName(e.Format), e.Format); }
    }
}
static uint32_t h_NEval(void *cl, const NgxH *h, NgxP *p, void *cb) { if (!t_ngx) onNgx(h, p); if (!t_ngx && p && g_hist == 1) ((void (*)(NgxP *, const char *, int))p->vt[3])(p, "Reset", 1); t_ngx++; uint32_t r = o_NEval(cl, h, p, cb); t_ngx--; return r; }
static uint32_t h_NEvalC(void *cl, const NgxH *h, NgxP *p, void *cb) { if (!t_ngx) onNgx(h, p); t_ngx++; uint32_t r = o_NEvalC(cl, h, p, cb); t_ngx--; return r; }

static bool hookFn(HMODULE m, const char *n, void *fn, void **orig, Check c) {
    void *t = (void *)GetProcAddress(m, n); if (!t) { check(c, false, "%s is not in the library", n); return false; }
    MH_STATUS s = MH_CreateHook(t, fn, orig); if (s == MH_OK) s = MH_EnableHook(t);
    if (s != MH_OK) check(c, false, "%s: %s", n, MH_StatusToString(s)); else logf_("Hook placed: %s", n);
    return s == MH_OK;
}
static void hookLibs() {
    static bool sl_, ngx, xi; HMODULE m;
    if (!xi && (m = GetModuleHandleW(L"xinput1_4.dll"))) { xi = true; hookFn(m, "XInputGetState", (void *)h_XGet, (void **)&o_XGet, C_PAD); hookFn(m, "XInputSetState", (void *)h_XSet, (void **)&o_XSet, C_PAD); hookFn(m, "XInputGetCapabilities", (void *)h_XCaps, (void **)&o_XCaps, C_PAD); }
    if (!sl_ && (m = GetModuleHandleW(L"sl.interposer.dll"))) { sl_ = true;
        hookFn(m, "slSetConstants", (void *)h_Const, (void **)&o_Const, C_CONST); hookFn(m, "slSetTag", (void *)h_Tag, (void **)&o_Tag, C_TAG);
        hookFn(m, "slEvaluateFeature", (void *)h_Eval, (void **)&o_Eval, C_EVAL); hookFn(m, "slSetD3DDevice", (void *)h_Dev, (void **)&o_Dev, C_CONST); }
    if (!ngx && (m = GetModuleHandleW(L"_nvngx.dll"))) { ngx = true;
        hookFn(m, "NVSDK_NGX_D3D12_CreateFeature", (void *)h_NCreate, (void **)&o_NCreate, C_NGX); hookFn(m, "NVSDK_NGX_D3D12_ReleaseFeature", (void *)h_NRel, (void **)&o_NRel, C_NGX);
        hookFn(m, "NVSDK_NGX_D3D12_EvaluateFeature", (void *)h_NEval, (void **)&o_NEval, C_NGXEVAL); hookFn(m, "NVSDK_NGX_D3D12_EvaluateFeature_C", (void *)h_NEvalC, (void **)&o_NEvalC, C_NGXEVAL); }
}

// ---------------------------------------------------------------- crash record
static LPTOP_LEVEL_EXCEPTION_FILTER g_prevUef;
static std::string where(void *a) { HMODULE m = nullptr; char p[MAX_PATH]; if (!GetModuleHandleExA(6, (LPCSTR)a, &m) || !m || !GetModuleFileNameA(m, p, MAX_PATH)) { snprintf(p, sizeof p, "%p", a); return p; }
    char *s = strrchr(p, '\\'), b[MAX_PATH + 32]; snprintf(b, sizeof b, "%s+0x%llx", s ? s + 1 : p, (unsigned long long)((char *)a - (char *)m)); return b; }
static bool fatalCode(DWORD c) { return c == 0xC0000005 || c == 0xC0000094 || c == 0xC000001D || c == 0xC00000FD || c == 0xC0000374 || c == 0xC0000409 || c == 0x887A0005; }
static LONG CALLBACK onEx(EXCEPTION_POINTERS *e) {       // only notes it. Many games raise and handle these on purpose
    static std::atomic<int> n{0}; static void *seen[24]; DWORD c = e->ExceptionRecord->ExceptionCode; void *a = e->ExceptionRecord->ExceptionAddress;
    if (!fatalCode(c) || c == 0xC00000FD || n >= 24) return EXCEPTION_CONTINUE_SEARCH;
    for (void *s : seen) if (s == a) return EXCEPTION_CONTINUE_SEARCH;
    int i = n++; if (i < 24) { seen[i] = a; logf_("Note: exception 0x%lx at %s (may be harmless)", c, where(a).c_str()); logFlush(true); }
    return EXCEPTION_CONTINUE_SEARCH;
}
static LONG WINAPI onCrash(EXCEPTION_POINTERS *e) {
    logf_("CRASH: exception 0x%lx at %s, thread %lu", e->ExceptionRecord->ExceptionCode, where(e->ExceptionRecord->ExceptionAddress).c_str(), GetCurrentThreadId());
    void *st[24]; USHORT k = RtlCaptureStackBackTrace(0, 24, st, nullptr); for (USHORT i = 0; i < k; i++) logf_("  stack %2u: %s", i, where(st[i]).c_str());
    logf_("SESSION END: crash"); logFlush(true); g_ended = true; return g_prevUef ? g_prevUef(e) : EXCEPTION_CONTINUE_SEARCH;
}

// ---------------------------------------------------------------- facts about the PC
static std::string regStr(HKEY r, const char *k, const char *v) { char b[600]; DWORD n = sizeof b; return RegGetValueA(r, k, v, RRF_RT_REG_SZ, nullptr, b, &n) ? "" : b; }
static std::string fileVer(const wchar_t *p) {
    static HMODULE v; if (!v) { wchar_t s[MAX_PATH + 16]; UINT n = GetSystemDirectoryW(s, MAX_PATH); wcscpy(s + n, L"\\version.dll"); v = LoadLibraryW(s); if (!v) return "?"; }
    static auto sz = (DWORD (WINAPI *)(LPCWSTR, LPDWORD))(void *)GetProcAddress(v, "GetFileVersionInfoSizeW"); static auto gi = (BOOL (WINAPI *)(LPCWSTR, DWORD, DWORD, LPVOID))(void *)GetProcAddress(v, "GetFileVersionInfoW");
    static auto qv = (BOOL (WINAPI *)(LPCVOID, LPCWSTR, LPVOID *, PUINT))(void *)GetProcAddress(v, "VerQueryValueW"); DWORD h, n = sz(p, &h); if (!n) return "-";
    std::vector<char> d(n); VS_FIXEDFILEINFO *f; UINT l; if (!gi(p, 0, n, d.data()) || !qv(d.data(), L"\\", (void **)&f, &l)) return "-";
    char b[64]; snprintf(b, sizeof b, "%u.%u.%u.%u", HIWORD(f->dwFileVersionMS), LOWORD(f->dwFileVersionMS), HIWORD(f->dwFileVersionLS), LOWORD(f->dwFileVersionLS)); return b;
}
static void logPc() {
    typedef LONG (WINAPI *RV)(OSVERSIONINFOW *); OSVERSIONINFOW o{}; o.dwOSVersionInfoSize = sizeof o; if (auto f = (RV)(void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion")) f(&o);
    MEMORYSTATUSEX ms{}; ms.dwLength = sizeof ms; GlobalMemoryStatusEx(&ms); SYSTEM_INFO si; GetSystemInfo(&si); int cores = 0; DWORD n = 0; GetLogicalProcessorInformation(nullptr, &n);
    std::vector<SYSTEM_LOGICAL_PROCESSOR_INFORMATION> pi(n / sizeof(SYSTEM_LOGICAL_PROCESSOR_INFORMATION) + 1); if (GetLogicalProcessorInformation(pi.data(), &n)) for (size_t i = 0; i < n / sizeof pi[0]; i++) cores += pi[i].Relationship == RelationProcessorCore;
    logf_("PC: Windows build %lu, %s, %d cores, %lu threads, %.0f GB RAM (%.1f GB free)", o.dwBuildNumber, regStr(HKEY_LOCAL_MACHINE, "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", "ProcessorNameString").c_str(), cores, si.dwNumberOfProcessors,
          ms.ullTotalPhys / 1073741824.0, ms.ullAvailPhys / 1073741824.0);
    DWORD h = 0, l = sizeof h; RegGetValueA(HKEY_LOCAL_MACHINE, "SYSTEM\\CurrentControlSet\\Control\\GraphicsDrivers", "HwSchMode", RRF_RT_REG_DWORD, nullptr, &h, &l); logf_("Hardware GPU scheduling: %s", h == 2 ? "on" : h == 1 ? "off" : "not set");
    logf_("OpenXR runtime: %s", regStr(HKEY_LOCAL_MACHINE, "SOFTWARE\\Khronos\\OpenXR\\1", "ActiveRuntime").c_str());
    DISPLAY_DEVICEA dd{}; dd.cb = sizeof dd; for (DWORD i = 0; EnumDisplayDevicesA(nullptr, i, &dd, 0); i++) { DEVMODEA m{}; m.dmSize = sizeof m; if ((dd.StateFlags & 1) && EnumDisplaySettingsA(dd.DeviceName, ENUM_CURRENT_SETTINGS, &m))
        logf_("Monitor on %s: %lux%lu at %lu Hz%s", dd.DeviceString, m.dmPelsWidth, m.dmPelsHeight, m.dmDisplayFrequency, dd.StateFlags & 4 ? ", main" : ""); }
}
static void logModules() {
    static std::map<std::wstring, int> seen; std::vector<HMODULE> m(1024); DWORD n; if (!EnumProcessModules(GetCurrentProcess(), m.data(), (DWORD)(m.size() * sizeof(HMODULE)), &n)) return;
    wchar_t win[MAX_PATH]; size_t wl = GetWindowsDirectoryW(win, MAX_PATH);
    for (size_t i = 0; i < std::min((size_t)n / sizeof(HMODULE), m.size()); i++) { wchar_t p[MAX_PATH]; if (!GetModuleFileNameW(m[i], p, MAX_PATH) || seen[p]++) continue;
        std::string s = narrow(p), low = s; for (auto &c : low) c = (char)tolower(c); bool sys = !_wcsnicmp(p, win, wl) && low.find("nv") == std::string::npos && low.find("d3d12") == std::string::npos && low.find("dxgi") == std::string::npos;
        if (!sys) logf_("Loaded: %s  %s", s.c_str(), fileVer(p).c_str()); }
}
// ---------------------------------------------------------------- the game's own settings file: whole text once, then only what changed
static void logSettings() {
    static std::wstring dir; static FILETIME last{}; static std::vector<std::string> old; static bool said;
    if (dir.empty()) { PWSTR p = nullptr; if (FAILED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &p))) return; dir = std::wstring(p) + L"\\My Games\\Outlaws\\"; CoTaskMemFree(p); }
    HANDLE f = CreateFileW((dir + L"graphic settings.cfg").c_str(), GENERIC_READ, 7, nullptr, OPEN_EXISTING, 0, nullptr); if (f == INVALID_HANDLE_VALUE) { if (!said) logf_("Game settings file not found"); said = true; return; }
    FILETIME t{}; GetFileTime(f, nullptr, nullptr, &t); if (!CompareFileTime(&t, &last)) { CloseHandle(f); return; } last = t;
    std::string s(65536, 0); DWORD n = 0; ReadFile(f, s.data(), (DWORD)s.size(), &n, nullptr); CloseHandle(f); s.resize(n);
    std::vector<std::string> v; size_t a = 0; while (a < s.size()) { size_t b = s.find('\n', a); if (b == std::string::npos) b = s.size(); std::string l = s.substr(a, b - a); while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back(); v.push_back(l); a = b + 1; }
    bool first = old.empty(); logf_(first ? "Game settings file:" : "Game settings changed:");
    for (size_t i = 0; i < v.size(); i++) if (first || i >= old.size() || v[i] != old[i]) logf_("  | %s", v[i].c_str());
    old = v;
}
// ---------------------------------------------------------------- NVIDIA counters
struct Nv { bool ok = false; void *dev = nullptr; HMODULE m; int (*util)(void *, unsigned *) = nullptr; int (*clk)(void *, int, unsigned *) = nullptr; int (*pow)(void *, unsigned *) = nullptr; int (*temp)(void *, int, unsigned *) = nullptr;
    double su = 0, sc = 0, sp = 0; int n = 0; unsigned t = 0; } nv;
static void nvInit() {
    nv.m = LoadLibraryExW(L"nvml.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32); if (!nv.m) { check(C_GPU, false, "nvml.dll not found"); return; }
    #define NV(n) (void *)GetProcAddress(nv.m, n)
    auto init = (int (*)())NV("nvmlInit_v2"); auto get = (int (*)(unsigned, void **))NV("nvmlDeviceGetHandleByIndex_v2"); auto drv = (int (*)(char *, unsigned))NV("nvmlSystemGetDriverVersion"); auto nm = (int (*)(void *, char *, unsigned))NV("nvmlDeviceGetName");
    nv.util = (int (*)(void *, unsigned *))NV("nvmlDeviceGetUtilizationRates"); nv.clk = (int (*)(void *, int, unsigned *))NV("nvmlDeviceGetClockInfo"); nv.pow = (int (*)(void *, unsigned *))NV("nvmlDeviceGetPowerUsage"); nv.temp = (int (*)(void *, int, unsigned *))NV("nvmlDeviceGetTemperature");
    if (!init || !get || !nv.util || init() || get(0, &nv.dev)) { check(C_GPU, false, "NVIDIA counters did not start"); return; }
    char d[96] = "?", n[96] = "?"; if (drv) drv(d, 96); if (nm) nm(nv.dev, n, 96); nv.ok = true; check(C_GPU, true, "%s, driver %s", n, d);
}
static void nvSample() { if (!nv.ok) return; unsigned u[2]{}, c = 0, p = 0; if (nv.util(nv.dev, u)) return; if (nv.clk) nv.clk(nv.dev, 0, &c); if (nv.pow) nv.pow(nv.dev, &p); if (nv.temp) nv.temp(nv.dev, 0, &nv.t); nv.su += u[0]; nv.sc += c; nv.sp += p / 1000.0; nv.n++; }

// ---------------------------------------------------------------- processor: whole game and its busiest threads
static uint64_t ft(FILETIME f) { return (uint64_t)f.dwHighDateTime << 32 | f.dwLowDateTime; }
static std::string cpuLine(double &busiest) {
    static uint64_t pT = 0; static int64_t pQ = 0; static std::map<DWORD, uint64_t> pt; static DWORD cores = 0; if (!cores) { SYSTEM_INFO s; GetSystemInfo(&s); cores = s.dwNumberOfProcessors; }
    FILETIME a, b, k, u; GetProcessTimes(GetCurrentProcess(), &a, &b, &k, &u); uint64_t T = ft(k) + ft(u); int64_t q = qpc(); double el = double(q - pQ) / g_qf.QuadPart * 1e7;
    std::vector<std::pair<double, DWORD>> v; std::map<DWORD, uint64_t> now; HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0); THREADENTRY32 e; e.dwSize = sizeof e; DWORD me = GetCurrentProcessId();
    if (s != INVALID_HANDLE_VALUE) { if (Thread32First(s, &e)) do if (e.th32OwnerProcessID == me) if (HANDLE h = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, e.th32ThreadID)) {
        if (GetThreadTimes(h, &a, &b, &k, &u)) { uint64_t t = ft(k) + ft(u); now[e.th32ThreadID] = t; auto i = pt.find(e.th32ThreadID); if (i != pt.end() && t >= i->second) v.push_back({(t - i->second) * 100.0 / el, e.th32ThreadID}); } CloseHandle(h); } while (Thread32Next(s, &e)); CloseHandle(s); }
    std::sort(v.rbegin(), v.rend()); busiest = v.empty() ? 0 : v[0].first; char o[400]; int n = snprintf(o, sizeof o, "game uses %.0f%% of the processor, busiest threads", pT ? (T - pT) * 100.0 / el / cores : 0.0);
    typedef HRESULT (WINAPI *GTD)(HANDLE, PWSTR *); static auto gd = (GTD)(void *)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetThreadDescription");
    for (size_t i = 0; i < v.size() && i < 4; i++) { std::string nm; PWSTR w = nullptr; if (gd) if (HANDLE h = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, v[i].second)) { if (SUCCEEDED(gd(h, &w)) && w) { nm = narrow(w); LocalFree(w); } CloseHandle(h); }
        if (nm.empty()) nm = "thread " + std::to_string(v[i].second); n += snprintf(o + n, sizeof o - n, " %s %.0f%%", nm.substr(0, 40).c_str(), v[i].first); }
    pT = T; pQ = q; pt.swap(now); return o;
}

// ---------------------------------------------------------------- does Outlaws have the engine parts known from Avatar?
// The andyalpa/AvatarVR project found that Snowdrop has its own stereo path. These patterns are loosened versions of what it documents.
struct Pat { const char *name, *hex; };
static const Pat PATS[] = {
    {"Gfx_View::Render (tests the stereo mode field)", "40 56 57 48 81 EC ?? ?? 00 00 33 FF 48 8B F1 89 BC 24 ?? ?? 00 00 40 38 79 ?? 0F 84 ?? ?? ?? ?? 39 B9 ?? ?? 00 00"},
    {"Stereo render path", "41 57 48 8D AC 24 ?? ?? FF FF 48 81 EC ?? ?? 00 00 C7 81 ?? ?? 00 00 01 00 00 00"},
    {"Eye capture task", "8B 81 ?? ?? 00 00 48 8B F1 83 E8 02 83 F8 02 0F 87"},
    {"View task wait", "48 83 EC 20 0F B6 EA 48 8B F9 44 0F B6 CA 48 81 C1 ?? ?? 00 00"},
    {"View add task", "48 8B C4 55 41 56 48 8D 68 A1 48 81 EC ?? 00 00 00 48 89 58 10 4C 8B F2 48 89 78 20 49 8B D1 48 8B F9"},
    {"Frame gate", "48 83 EC 20 48 8D 8A ?? 00 00 00 45 0F B6 F0 48 8B FA"},
    {"Eye camera build", "48 89 54 24 10 48 89 4C 24 08 55 57 48 8D AC 24 ?? ?? FF FF B8 ?? ?? 00 00"},
    {"Output size getter", "48 89 74 24 18 57 48 83 EC 20 83 B9 ?? ?? ?? 00 FF"}};
static const char *STRS[] = {"EyeLeft", "EyeRight", "Gfx_View", "myMidComposite", "GlobalGameSpeed", "tereoscop", "StereoMode", "stereoMode", "redgreen", "leftright", "topdown", "Gfx_ViewManager", "MuzzlePosition", "GetAgentAimAtPosition", "GetCrosshairViewportPosition", "EntityNodeWeaponBoneTransform"};
static DWORD WINAPI scanner(void *) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST); int64_t t0 = qpc();
    struct K { const char *name; std::vector<int> b; bool str; int hits = 0; }; std::vector<K> ks; std::vector<std::vector<int>> first(65536);
    for (auto &p : PATS) { K k{p.name, {}, false}; for (const char *c = p.hex; *c; c += 2) { while (*c == ' ') c++; if (!*c) break; if (*c == '?') k.b.push_back(-1); else { char h[3] = {c[0], c[1], 0}; k.b.push_back((int)strtol(h, nullptr, 16)); } } ks.push_back(k); }
    for (auto *s : STRS) { K k{s, {}, true}; for (const char *c = s; *c; c++) k.b.push_back((uint8_t)*c); ks.push_back(k); }
    for (size_t i = 0; i < ks.size(); i++) first[ks[i].b[0] | ks[i].b[1] << 8].push_back((int)i);
    std::vector<uint8_t> any(65536); for (size_t i = 0; i < 65536; i++) any[i] = !first[i].empty();
    auto *base = (uint8_t *)GetModuleHandleW(nullptr); auto *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew); auto *sec = IMAGE_FIRST_SECTION(nt); uint64_t seen = 0, skipped = 0;
    logf_("Engine search: started, game image %.0f MB", nt->OptionalHeader.SizeOfImage / 1048576.0);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++) logf_("  section %.8s at 0x%lx, %.1f MB, flags 0x%lx", sec[i].Name, sec[i].VirtualAddress, sec[i].Misc.VirtualSize / 1048576.0, sec[i].Characteristics);
    constexpr size_t CH = 1 << 20, OV = 256; std::vector<uint8_t> buf(CH + OV); uint8_t *end = base + nt->OptionalHeader.SizeOfImage;
    for (uint8_t *a = base; a < end;) {
        MEMORY_BASIC_INFORMATION mi; if (!VirtualQuery(a, &mi, sizeof mi)) break; uint8_t *re = std::min((uint8_t *)mi.BaseAddress + mi.RegionSize, end); bool ok = mi.State == MEM_COMMIT && !(mi.Protect & (PAGE_NOACCESS | PAGE_GUARD | PAGE_EXECUTE));
        if (!ok) { skipped += re - a; a = re; continue; }
        for (; a < re; a += CH) { size_t want = std::min(CH + OV, (size_t)(re - a)); SIZE_T got = 0; ReadProcessMemory(GetCurrentProcess(), a, buf.data(), want, &got); if (got < 16) { skipped += std::min(CH, want); continue; } size_t lim = std::min(got - 1, CH); seen += lim;
            for (size_t x = 0; x < lim; x++) { uint16_t w; memcpy(&w, &buf[x], 2); if (!any[w]) continue;
                for (int id : first[w]) { K &k = ks[id]; if (x + k.b.size() > got) continue; bool m = true; for (size_t j = 2; j < k.b.size() && m; j++) m = k.b[j] < 0 || k.b[j] == buf[x + j]; if (!m || ++k.hits > (k.str ? 6 : 4)) continue;
                    char o[300]; int n = 0;
                    if (k.str) { size_t s0 = x; while (s0 && x - s0 < 60 && buf[s0 - 1] >= 32 && buf[s0 - 1] < 127) s0--; for (size_t j = s0; j < got && j < s0 + 130 && buf[j] >= 32 && buf[j] < 127; j++) o[n++] = (char)buf[j]; o[n] = 0; }
                    else for (size_t j = 0; j < 48 && x + j < got; j++) n += snprintf(o + n, sizeof o - n, "%02X ", buf[x + j]);
                    logf_("  found %s at 0x%llx: %s", k.name, (unsigned long long)(a - base + x), o); } }
            Sleep(0); }
        a = re;
    }
    int np = 0; for (auto &k : ks) { logf_("  total %-48s %d", k.name, k.hits); np += !k.str && k.hits; }
    logf_("Engine search: finished in %.1f s, %.0f MB read, %.0f MB not readable, %d of %d code patterns found", double(qpc() - t0) / g_qf.QuadPart, seen / 1048576.0, skipped / 1048576.0, np, (int)(sizeof PATS / sizeof *PATS)); return 0;
}

// ---------------------------------------------------------------- statistics per DLSS setting
struct Seg { std::string name; std::vector<uint32_t> hist = std::vector<uint32_t>(3001); double sum = 0, pres = 0, gpu = 0, thr = 0; uint32_t n = 0, over22 = 0; int gn = 0;
    void add(const Frame &f) { hist[std::min(3000, (int)(f.ms * 10))]++; sum += f.ms; pres += f.present; n++; over22 += f.ms > 22.2f; }
    double pct(double p) const { uint64_t want = (uint64_t)(n * p), c = 0; for (int i = 0; i <= 3000; i++) if ((c += hist[i]) > want) return i / 10.0 + 0.05; return 300; } };
static std::vector<Seg> g_segs;
static void summary(const char *title) {
    logf_("=== %s (foreground play only, by DLSS setting) ===", title);
    for (auto &s : g_segs) if (s.n > 60) { double a = s.sum / s.n; logf_("  %s: %.1f fps average, %.1f typical, %.1f in the worst 1%%, %.0f s, waiting in Present %.1f ms, GPU busy %.0f%%, busiest thread %.0f%%, frames over 22 ms: %.1f%%",
        s.name.c_str(), 1000 / a, 1000 / s.pct(0.5), 1000 / s.pct(0.99), s.sum / 1000, s.pres / s.n, s.gn ? s.gpu / s.gn : 0, s.gn ? s.thr / s.gn : 0, s.over22 * 100.0 / s.n); }
}
static HWND g_wnd; static BOOL CALLBACK findW(HWND h, LPARAM) { DWORD p; GetWindowThreadProcessId(h, &p); RECT r; if (p == GetCurrentProcessId() && IsWindowVisible(h) && !GetWindow(h, GW_OWNER) && GetClientRect(h, &r) && r.right > 500 && r.bottom > 300) { g_wnd = h; return FALSE; } return TRUE; }

static void prevSession() {
    WIN32_FIND_DATAA f; std::string best, pat = std::string(g_logs) + "\\OutlawsVR_*.log"; HANDLE h = FindFirstFileA(pat.c_str(), &f); if (h == INVALID_HANDLE_VALUE) return;
    do if (!strstr(f.cFileName, g_stamp) && best < f.cFileName) best = f.cFileName; while (FindNextFileA(h, &f)); FindClose(h); if (best.empty()) return;
    HANDLE l = CreateFileA((std::string(g_logs) + "\\" + best).c_str(), GENERIC_READ, 7, nullptr, OPEN_EXISTING, 0, nullptr); if (l == INVALID_HANDLE_VALUE) return;
    DWORD z = GetFileSize(l, nullptr), n = 0; SetFilePointer(l, z > 6000 ? z - 6000 : 0, nullptr, FILE_BEGIN); std::string s(6000, 0); ReadFile(l, s.data(), 6000, &n, nullptr); CloseHandle(l); s.resize(n);
    size_t e = s.rfind("  SESSION END"); if (e != std::string::npos) { e += 2; logf_("Previous session %s: %s", best.c_str(), s.substr(e, s.find('\r', e) - e).c_str()); return; }
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back(); size_t c = s.rfind('\n'); logf_("Previous session %s stopped WITHOUT a normal end. Its last line: %s", best.c_str(), s.substr(c == std::string::npos ? 0 : c + 1).c_str());
}
static void logConstants(bool full) {
    sl::Constants c; EnterCriticalSection(&g_cs); memcpy((void *)&c, (void *)&g_const, sizeof c); uint32_t v = g_constView; LeaveCriticalSection(&g_cs); auto bad = [](float f) { return f == sl::INVALID_FLOAT ? NAN : f; };
    logf_("Camera (view %u): pos %.2f %.2f %.2f | forward %.3f %.3f %.3f | up %.3f %.3f %.3f | fov %.4f aspect %.3f near %.4g far %.4g", v, bad(c.cameraPos.x), bad(c.cameraPos.y), bad(c.cameraPos.z), bad(c.cameraFwd.x), bad(c.cameraFwd.y), bad(c.cameraFwd.z),
          bad(c.cameraUp.x), bad(c.cameraUp.y), bad(c.cameraUp.z), bad(c.cameraFOV), bad(c.cameraAspectRatio), bad(c.cameraNear), bad(c.cameraFar));
    if (!full) return;
    logf_("  jitter %.4f %.4f, motion scale %.4f %.4f, pinhole %.3g %.3g, right %.3f %.3f %.3f, depth inverted %d, camera motion included %d, 3D motion %d, dilated %d, jittered %d, orthographic %d, struct v%u", bad(c.jitterOffset.x), bad(c.jitterOffset.y), bad(c.mvecScale.x), bad(c.mvecScale.y),
          bad(c.cameraPinholeOffset.x), bad(c.cameraPinholeOffset.y), bad(c.cameraRight.x), bad(c.cameraRight.y), bad(c.cameraRight.z), c.depthInverted, c.cameraMotionIncluded, c.motionVectors3D, c.motionVectorsDilated, c.motionVectorsJittered, c.orthographicProjection, (unsigned)c.structVersion);
    const char *mn[] = {"viewToClip", "clipToPrevClip"}; const sl::float4x4 *mm[] = {&c.cameraViewToClip, &c.clipToPrevClip};
    for (int k = 0; k < 2; k++) for (int r = 0; r < 4; r++) { auto &q = mm[k]->row[r]; logf_("  %s[%d] %12.6g %12.6g %12.6g %12.6g", mn[k], r, bad(q.x), bad(q.y), bad(q.z), bad(q.w)); }
}
static void logChain() {
    static DXGI_SWAP_CHAIN_DESC1 old{}; static bool cards; if (!g_haveDesc) return; EnterCriticalSection(&g_cs); auto d = g_desc; LUID l = g_luid; BOOL fs = g_fs; LeaveCriticalSection(&g_cs);
    if (memcmp(&d, &old, sizeof d)) { old = d; logf_("Picture: %ux%u %s (%d), %u buffers, swap effect %d, flags 0x%x, exclusive fullscreen %d", d.Width, d.Height, fmtName(d.Format), d.Format, d.BufferCount, d.SwapEffect, d.Flags, fs); }
    IDXGIAdapter1 *a; if (!cards && g_fac) for (UINT i = 0; cards = true, g_fac->EnumAdapters1(i, &a) == S_OK; i++) { DXGI_ADAPTER_DESC1 ad; a->GetDesc1(&ad); logf_("Graphics card %u: %s, %llu MB, id %lx-%lx%s", i, narrow(ad.Description).c_str(), (unsigned long long)ad.DedicatedVideoMemory >> 20,
        ad.AdapterLuid.HighPart, ad.AdapterLuid.LowPart, !memcmp(&ad.AdapterLuid, &l, sizeof l) ? "  <- the game uses this one" : ""); a->Release(); }
}
static std::string vram() {
    static IDXGIAdapter3 *a; if (!a && g_haveDesc && g_fac) { EnterCriticalSection(&g_cs); LUID l = g_luid; LeaveCriticalSection(&g_cs); g_fac->EnumAdapterByLuid(l, IID_PPV_ARGS(&a)); }
    DXGI_QUERY_VIDEO_MEMORY_INFO i{}; if (!a || FAILED(a->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &i))) return "?"; char b[80]; snprintf(b, sizeof b, "%.1f of %.1f GB", i.CurrentUsage / 1073741824.0, i.Budget / 1073741824.0); return b;
}

static DWORD WINAPI worker(void *) {
    logf_("%s, session %s, process %lu", BUILD_NAME, g_stamp, GetCurrentProcessId());
    wchar_t ex[MAX_PATH]; GetModuleFileNameW(nullptr, ex, MAX_PATH); auto *nt = (IMAGE_NT_HEADERS *)((char *)GetModuleHandleW(nullptr) + ((IMAGE_DOS_HEADER *)GetModuleHandleW(nullptr))->e_lfanew);
    logf_("Game: %s, version %s, build stamp 0x%lx", narrow(ex).c_str(), fileVer(ex).c_str(), nt->FileHeader.TimeDateStamp); check(C_LOAD, true, "loaded"); MH_STATUS ms = MH_Initialize(); if (ms != MH_OK) logf_("Hook library: %s", MH_StatusToString(ms)); vrStart(); hookPadEarly(); hookLibs(); prevSession(); logPc(); logFlush();
    hookFactory(); hookLibs(); AddVectoredExceptionHandler(0, onEx); g_prevUef = SetUnhandledExceptionFilter(onCrash); logSettings(); logModules();
    HANDLE csv = CreateFileA((std::string(g_logs) + "\\frames_" + g_stamp + ".csv").c_str(), GENERIC_WRITE, 7, nullptr, CREATE_ALWAYS, 0, nullptr); std::string cb = "seconds,frame_ms,present_ms,setting\n";
    bool frames = false, constSaid = false, wasFg = false, stalled = false, tagSaid = false, evalSaid = false; int tries = 0, seg = -1; int64_t segAt = 0, lastFrame = 0, next5 = qpc() + 5 * g_qf.QuadPart, next60 = qpc() + 60 * g_qf.QuadPart; bool noFr = false; uint32_t tail = 0; double busiest = 0, lastGpu = 0;
    std::vector<Frame> win; std::string curName; uint32_t lC = 0, lT = 0, lSR = 0, lRR = 0, lFG = 0; { double x; cpuLine(x); }
    for (int tick = 0;; tick++) {
        Sleep(frames ? 50 : 5); hookFactory(); hookLibs(); int64_t now = qpc();
        if (!nv.m && tries < 1 && g_nConst + g_nSR + g_head > 0) { tries++; nvInit(); }
        if (!frames && !noFr && now - g_q0.QuadPart > 60 * g_qf.QuadPart) { noFr = true; check(C_PRESENT, false, "no frames seen in the first minute"); }
        // window: found, focus, closed
        if (tick % 10 == 0) { if (g_wnd && !IsWindow(g_wnd)) { g_wnd = nullptr; logf_("Game window closed"); if (frames) { summary("Session summary"); logf_("SESSION END: game window closed after %.0f s", secs(now)); g_ended = true; } }
            if (!g_wnd) { EnumWindows(findW, 0); if (g_wnd) { char t[100] = ""; GetWindowTextA(g_wnd, t, 100); RECT r; GetClientRect(g_wnd, &r); logf_("Game window: \"%s\", %ldx%ld", t, r.right, r.bottom); if (g_ended) { logf_("Session goes on in a new window"); g_ended = false; } } } }
        bool fg = g_wnd && GetForegroundWindow() == g_wnd; vrTick(); probeTick(); if (frames && tick % 10 == 0) sizeWindow(g_wnd); if (fg != wasFg) { logf_(fg ? "Game is in front" : "Game is in the background"); wasFg = fg; }
        // which setting is running now
        Dlss d; EnterCriticalSection(&g_cs); d = g_dlss; LeaveCriticalSection(&g_cs); auto recent = [&](std::atomic<int64_t> &t) { return t && now - t < g_qf.QuadPart; }; bool sr = recent(g_lastSR), rr = recent(g_lastRR), fgn = recent(g_lastFG); char nm[300];
        if (sr || rr) snprintf(nm, sizeof nm, "%s %ux%u to %ux%u%s%s", qName(d.q), d.rw, d.rh, d.ow, d.oh, rr ? " + Ray Reconstruction" : "", fgn ? " + frame generation" : ""); else snprintf(nm, sizeof nm, "No DLSS (menu, loading, video or other scaler)");
        if (g_ofxr) { static std::string gen; static int64_t at; if (now > at) { at = now + g_qf.QuadPart; std::string st = ofxStatus(); gen = jval(st, "generating") == "true" ? " + OFXR " + jval(st, "multiplier") + "X" : ""; } std::string x = fovName() + gen; strncat(nm, x.c_str(), sizeof nm - strlen(nm) - 1); }
        strncat(nm, vrMode(), sizeof nm - strlen(nm) - 1);
        { static int was = -1; const int sw = (g_altOn ? 1 : 0) + (g_apart ? 2 : 0); if (sw != was && was >= 0) logf_("Switch now: one eye per picture %s, HUD on its own %s", sw & 1 ? "on" : "off", sw & 2 ? "on" : "off"); was = sw; }     // at once, also when it is switched back before the menu closes
        if (nm != curName) { curName = nm; segAt = now; seg = -1; for (size_t i = 0; i < g_segs.size(); i++) if (g_segs[i].name == nm) seg = (int)i; if (seg < 0 && g_segs.size() < 200) { g_segs.push_back({}); g_segs.back().name = nm; seg = (int)g_segs.size() - 1; } if (frames) logf_("Setting now: %s", nm); }
        // frames
        uint32_t head = g_head; if (head - tail > RN - 64) tail = head - (RN - 64);
        if (head != tail) { if (!frames) { frames = true; check(C_PRESENT, true, "first frame seen after %.1f s", secs(now)); hookEngine(); if (HANDLE h = CreateThread(nullptr, 0, scanner, nullptr, 0, nullptr)) CloseHandle(h); } if (stalled) { logf_("Frames are moving again"); stalled = false; } lastFrame = now; }
        for (; tail != head; tail++) { Frame f = g_ring[tail % RN]; win.push_back(f); if (fg && seg >= 0 && f.t - segAt > 2 * g_qf.QuadPart && f.ms < 1000) g_segs[seg].add(f);
            if (cb.size() < 1 << 20) { char l[64]; cb.append(l, snprintf(l, sizeof l, "%.4f,%.2f,%.2f,%d\n", secs(f.t), f.ms, f.present, seg)); } if (f.ms > 100 && f.ms < 60000) logf_("Stutter: one frame took %.0f ms", f.ms); }
        if (frames && !stalled && now - lastFrame > 3 * g_qf.QuadPart && !g_ended) { stalled = true; logf_("No new frames for 3 seconds"); if (g_native) { g_native = false; for (int i = 0; i < g_nPriv; i++) if (g_priv[i].view) at<uint32_t>(g_priv[i].view, MODE) = 0; logf_("RESCUE: engine two-eye rendering switched off"); } }
        if (g_haveConst && !constSaid) { constSaid = true; check(C_CONST, true, "the game reports its camera"); logConstants(true); }
        if (g_nTag && !tagSaid) { tagSaid = true; check(C_TAG, true, "buffers are listed below or above"); } if (!evalSaid) { EnterCriticalSection(&g_cs); evalSaid = !g_evals.empty(); LeaveCriticalSection(&g_cs); if (evalSaid) check(C_EVAL, true, "called"); }
        if (g_nSR || g_nRR) { check(C_NGXEVAL, true, "DLSS is running"); check(C_NGX, true, "ready"); }
        if (tick % 10 == 0) nvSample();
        if (now > next5) {
            next5 = now + 5 * g_qf.QuadPart; logModules(); logSettings(); logChain(); std::string cpu = cpuLine(busiest);
            if (win.size() > 5) {
                std::vector<float> v; double s = 0, p = 0; for (auto &f : win) { v.push_back(f.ms); s += f.ms; p += f.present; } std::sort(v.begin(), v.end()); size_t n = v.size(); double el = s / 1000; lastGpu = nv.n ? nv.su / nv.n : 0;
                logf_("%.1f fps | frame typical %.1f, worst 1%% %.1f, longest %.1f ms | in Present %.1f ms | GPU %.0f%% busy %.0f MHz %.0f W %u C, video memory %s | vsync %u flags 0x%x%s", 1000 * n / s, v[n / 2], v[std::min(n - 1, n * 99 / 100)], v[n - 1], p / n, lastGpu,
                      nv.n ? nv.sc / nv.n : 0, nv.n ? nv.sp / nv.n : 0, nv.t, vram().c_str(), g_sync.load(), g_pflags.load(), fg ? "" : " | in background");
                uint32_t c = g_nConst, t = g_nTag, a = g_nSR, b = g_nRR, g = g_nFG; logf_("  %s | per frame: camera %.2f, tags %.2f, DLSS %.2f, RR %.2f, FG %.2f | %s", cpu.c_str(), (c - lC) / (double)n, (t - lT) / (double)n, (a - lSR) / (double)n, (b - lRR) / (double)n, (g - lFG) / (double)n, curName.c_str()); lC = c; lT = t; lSR = a; lRR = b; lFG = g;
                if (seg >= 0 && fg && now - segAt > (int64_t)(el + 2) * g_qf.QuadPart) { g_segs[seg].gpu += lastGpu; g_segs[seg].thr += busiest; g_segs[seg].gn++; } if (constSaid) logConstants(false); vrLog(n);
            } else { logf_("Waiting: %u frames so far | %s", head, cpu.c_str()); vrLog(0); }
            win.clear(); nv.su = nv.sc = nv.sp = 0; nv.n = 0; if (g_otherChains) { logf_("Frames on other swapchains: %u", g_otherChains.exchange(0)); }
        }
        if (now > next60) { next60 = now + 60 * g_qf.QuadPart; if (frames && !g_ended) summary("Running totals"); }
        logFlush(); if (tick % 20 == 0 && !cb.empty() && csv != INVALID_HANDLE_VALUE) { DWORD w; WriteFile(csv, cb.data(), (DWORD)cb.size(), &w, nullptr); cb.clear(); }
    }
}
BOOL WINAPI DllMain(HINSTANCE self, DWORD why, LPVOID dying) {
    if (why == DLL_PROCESS_ATTACH) {
        g_self = self; DisableThreadLibraryCalls(self); InitializeCriticalSection(&g_logcs); InitializeCriticalSection(&g_cs); QueryPerformanceFrequency(&g_qf); QueryPerformanceCounter(&g_q0);
        GetModuleFileNameA(self, g_dir, MAX_PATH); if (char *s = strrchr(g_dir, '\\')) *s = 0; snprintf(g_logs, sizeof g_logs, "%.230s\\logs", g_dir); CreateDirectoryA(g_logs, nullptr);
        SYSTEMTIME t; GetLocalTime(&t); snprintf(g_stamp, sizeof g_stamp, "%04d%02d%02d_%02d%02d%02d_%lu", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, GetCurrentProcessId());
        g_log = CreateFileA((std::string(g_logs) + "\\OutlawsVR_" + g_stamp + ".log").c_str(), GENERIC_WRITE, 7, nullptr, CREATE_ALWAYS, 0, nullptr); if (HANDLE h = CreateThread(nullptr, 0, worker, nullptr, 0, nullptr)) CloseHandle(h);
    } else if (why == DLL_PROCESS_DETACH && dying && !g_ended) { logf_("SESSION END: the game process closed after %.0f s", secs(qpc())); logFlush(true); }
    return TRUE;
}
