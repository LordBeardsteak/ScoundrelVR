// What the engine leaves out of the picture, and depth of field.
// 1. Culling jobs ask the view for its camera after the frame has started, when the game's own camera is back in place. They then drop
//    everything outside the GAME camera's narrow, tilted view. We answer with the camera of the eye being drawn.
// 2. "Hidden behind something" is judged from depth of earlier frames, which belong to the other eye. Off for our eyes.
#pragma once
static std::atomic<bool> g_cullEye{true}, g_occl{false}, g_dof{false}, g_derOk{false}, g_dofOk{false}; static std::atomic<uint8_t *> g_rdGame{nullptr}, g_rdEye{nullptr}; static std::atomic<uint32_t> g_nRd{0}, g_nDof{0}, g_nOcc{0}; static std::atomic<float> g_focG{0}, g_focE{0}, g_fovG{0};
// Late questions: jobs of the previous picture that still ask while the next one is being set up. They used to get the game's own camera, behind Kay. With "steady geometry" they get
// an eye's camera, every picture has a camera record of its own, and it is worked out before anyone can ask.
static std::atomic<bool> g_steadyCam{false}; static std::atomic<uint8_t *> g_gcKnown{nullptr}; static std::atomic<uint32_t> g_nLate{0}; static struct { std::atomic<uint32_t> rva{0}, n{0}; } g_lateBy[12];
static uintptr_t g_rlo = 0, g_rhi = ~(uintptr_t)0, g_exe = 0; static struct { std::atomic<uint32_t> rva{0}, n{0}; } g_rdBy[16]; constexpr int FOCAL = 0x40C;   // FOCAL: size of a metre at one metre in pixels, drives detail levels
static uint8_t *(*o_Der)(uint8_t *);
// Three ways to make the jobs agree, chosen live in the menu while looking at the clouds:
//   1  everybody gets the game's value, written into the eye's camera (Test23: steady, but the clouds stopped half way up the picture)
//   2  everybody gets the eye's own value (true to the picture, details change a little closer)
//   3  the eye's camera is left true, and only the jobs that choose a detail level or load textures get a copy with the game's value
static std::atomic<float> g_detWay{3}; static int detWay() { int w = (int)(g_detWay + 0.5f); return w < 1 ? 1 : w > 3 ? 3 : w; } constexpr int DERSZ = 0x700;
struct Mir { uint8_t *cam; alignas(32) uint8_t d[DERSZ]; }; static Mir g_mir[64]; static std::atomic<Mir *> g_rdMir{nullptr}; static std::atomic<uint32_t> g_nWay{0};
static void mirror(uint8_t *cam, uint8_t *d, float fg) { static uint32_t n = 0; Mir *m = &g_mir[n++ & 63]; m->cam = cam; memcpy(m->d, d, DERSZ); at<float>(m->d, FOCAL) = fg; g_rdMir.store(m, std::memory_order_release); }
static const uint32_t DETAIL_FN[][2] = {{0x1608a00, 0x1608d75}, {0x167480b, 0x16770c8}, {0x1688750, 0x16887cb}, {0x16b6f4e, 0x16b7694}, {0x16df3f5, 0x16df8a1}, {0x16f9674, 0x16f98ea}, {0x17b85b4, 0x17b8611}, {0x17c9243, 0x17c9670}, {0x1af5409, 0x1af5ec7}, {0x1cae120, 0x1cae5de}, {0x1caf1da, 0x1caf63f}};   // size on screen = this value / distance, nothing else
static bool picksDetail(uintptr_t ra) { if (!g_rlo) return true; uint32_t q = (uint32_t)(ra - g_exe); for (auto &f : DETAIL_FN) if (q >= f[0] && q < f[1]) return true; return false; }
// "How many pixels is a metre at one metre": it decides which detail level is near enough to be drawn. Jobs that came through the view got the game's value (1200 in flight), jobs that used a copy
// of the eye's camera got the wider eye lens's value (866). Around each limit the two disagreed, so whole things, like a planet's clouds, came and went. Now everyone gets the game's value.
static std::atomic<uint32_t> g_nSame{0}; static struct { std::atomic<uint32_t> rva{0}, n{0}; } g_sameBy[40];
static uint8_t *sameDetail(uint8_t *d, uintptr_t ra) {
    if (!d || !g_steadyCam || !g_want3D || !g_xrLive) return d; int way = detWay(); if (way == 2) return d; float fe = g_focE.load(std::memory_order_relaxed), fg = g_focG.load(std::memory_order_relaxed); if (!(fe > 0 && fg > fe && fabsf(at<float>(d, FOCAL) - fe) < 0.01f)) return d;
    { uint32_t q = (uint32_t)(ra - g_exe); for (auto &b : g_sameBy) { uint32_t was = b.rva; if (!was && b.rva.compare_exchange_strong(was, q)) was = q; if (was == q) { b.n++; break; } } }
    if (way == 1) { at<float>(d, FOCAL) = fg; g_nSame++; return d; } if (!picksDetail(ra)) return d;
    static thread_local struct { alignas(32) uint8_t b[16][DERSZ]; uint32_t n; } t; uint8_t *c = t.b[t.n++ & 15]; memcpy(c, d, DERSZ); at<float>(c, FOCAL) = fg; g_nSame++; return c;
}
static uint8_t *h_Der(uint8_t *cam) {
    if (!cam) return o_Der(cam); uintptr_t ra = (uintptr_t)__builtin_return_address(0); if (cam != g_rdGame.load(std::memory_order_acquire)) { if (cam != g_gcKnown.load(std::memory_order_relaxed) || ra < g_rlo || ra >= g_rhi || !g_cullEye) return sameDetail(o_Der(cam), ra); g_nLate++; uint32_t r = (uint32_t)(ra - g_exe); for (auto &b : g_lateBy) { uint32_t was = b.rva; if (!was && b.rva.compare_exchange_strong(was, r)) was = r; if (was == r) { b.n++; break; } } if (!g_steadyCam) return sameDetail(o_Der(cam), ra); } uint8_t *e = g_rdEye.load(std::memory_order_relaxed); if (!e || ra < g_rlo || ra >= g_rhi) return sameDetail(o_Der(cam), ra);
    int way = g_steadyCam ? detWay() : 1; if (way == 3) { Mir *m = g_rdMir.load(std::memory_order_acquire); if (m && m->cam == e) { g_nRd++; g_nWay++; uint32_t q = (uint32_t)(ra - g_exe); for (auto &b : g_rdBy) { uint32_t was = b.rva; if (!was && b.rva.compare_exchange_strong(was, q)) was = q; if (was == q) { b.n++; break; } } return m->d; } }
    uint8_t *g = o_Der(cam), *d = o_Der(e); float fg = at<float>(g, FOCAL), fe = at<float>(d, FOCAL); if (way == 1 && std::isfinite(fg) && fg > fe) { g_focG = fg; g_focE = fe; at<float>(d, FOCAL) = fg; }       // keep the detail level these jobs had
    g_nRd++; uint32_t r = (uint32_t)(ra - g_exe); for (auto &b : g_rdBy) { uint32_t was = b.rva; if (!was && b.rva.compare_exchange_strong(was, r)) was = r; if (was == r) { b.n++; break; } } return d;
}
static uintptr_t (*o_Dof)(void *); static uintptr_t h_Dof(void *t) { if (!g_dof && g_want3D && g_xrLive) { g_nDof++; return 0; } return o_Dof(t); }
static void hookSee() {
    g_exe = (uintptr_t)GetModuleHandleW(nullptr); if (!GetProcAddress((HMODULE)g_exe, "ovrtest_CameraDerived")) { g_rlo = g_exe + 0x1600000; g_rhi = g_exe + 0x1D80000; }      // the renderer only, not game code
    auto put = [](int f, void *h, void **o) { if (!g_fn[f].p) return false; MH_STATUS s = MH_CreateHook(g_fn[f].p, h, o); if (s == MH_OK) s = MH_EnableHook(g_fn[f].p); if (s != MH_OK) logf_("%s: %s", g_fn[f].name, MH_StatusToString(s)); return s == MH_OK; };
    g_derOk = put(F_DERIVED, (void *)h_Der, (void **)&o_Der); g_dofOk = put(F_DOF, (void *)h_Dof, (void **)&o_Dof);
    logf_("Culling by the eye camera: %s, %s. Occlusion culling in 3D: %s. Depth of field in 3D: %s", g_derOk ? "ready" : "not available", g_cullEye ? "on" : "off", g_occl ? "left on" : "off", !g_dofOk ? "can't be switched off" : g_dof ? "left on" : "off");
}
static void seeLog() {
    static uint32_t r, d, o; uint32_t a = g_nRd, b = g_nDof, c = g_nOcc; logf_("  culling: eye camera handed out %u times, occlusion off for %u pictures | game lens %.1f degrees, detail size game %.0f eye %.0f | depth of field skipped %u times", a - r, c - o, g_fovG * 57.2958f, g_focG.load(), g_focE.load(), b - d); r = a; d = b; o = c;
    static uint32_t sm; uint32_t S = g_nSame; if (S != sm) logf_("  culling: %u times a job would have used the eye's smaller detail size", S - sm); sm = S; static uint32_t lt; uint32_t l = g_nLate; if (l != lt) { char t[300]; int k = 0; for (auto &q : g_lateBy) if (q.rva && k < 270) k += snprintf(t + k, sizeof t - k, " +0x%x:%u", q.rva.load(), q.n.load()); logf_("  culling: %u late questions, by%s", l - lt, t); } lt = l;
    static int sb; if (++sb % 6 == 1 && g_nSame) { std::string q; char t[40]; for (auto &x : g_sameBy) if (x.rva) { snprintf(t, sizeof t, " +0x%x:%u", x.rva.load(), x.n.load()); q += t; } logf_("  culling: detail way %d, jobs that used the eye's value by themselves:%s", detWay(), q.c_str()); }
    static int n; if (++n % 12 == 1 && a) { char t[400]; int k = 0; for (auto &q : g_rdBy) if (q.rva && k < 360) k += snprintf(t + k, sizeof t - k, " +0x%x:%u", q.rva.load(), q.n.load()); logf_("  culling callers:%s", k ? t : " none"); }
}
