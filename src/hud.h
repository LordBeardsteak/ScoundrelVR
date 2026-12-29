// The game's own HUD: how much of the view it covers, the crosshair, and the weapon that vanished together with Kay's body.
#pragma once
static std::atomic<float> g_hudW{0.75f}, g_hudH{0.75f}, g_hudX{0}, g_hudY{0}; static std::atomic<int> g_hudHow{0}, g_cross{1}; static std::atomic<uint32_t> g_nRect{0}, g_nSafe{0}, g_nMarg{0}, g_nCross{0}, g_nUi{0}, g_nWalk{0}, g_nHidGun{0};
static bool hudOn() { return g_want3D && g_xrLive; }
static void shrink(int *r) { double w = r[2] - r[0], h = r[3] - r[1]; if (w < 200 || h < 200 || w > 20000 || w < g_mainW * 0.9) return; double cx = r[0] + w * (0.5 + g_hudX), cy = r[1] + h * (0.5 - g_hudY), hw = w * g_hudW / 2, hh = h * g_hudH / 2; r[0] = (int)(cx - hw); r[2] = (int)(cx + hw); r[1] = (int)(cy - hh); r[3] = (int)(cy + hh); }
// 1. Each movable HUD piece is placed inside a rectangle that this function may narrow (the game uses it for its own fixed-size option)
static bool (*o_Rect)(void *, int *); static bool h_Rect(void *t, int *r) { bool b = o_Rect(t, r); g_nRect++; if (r && hudOn() && g_hudHow != 1) { shrink(r); return true; } return b; }
// 2. The safe area of a UI layer, taken from the camera's picture
static int *(*o_Safe)(void *, int *, void *); static int *h_Safe(void *t, int *r, void *c) { int *q = o_Safe(t, r, c); g_nSafe++; if (q && hudOn() && g_hudHow == 0) shrink(q); return q; }
// 3. Margins around the whole interface, which the game uses for its 21:9 mode. Called when the window or that option changes, so we make it think the option changed
static uintptr_t (*o_Marg)(uint8_t *); static std::atomic<int> g_margAsk{0}; static bool g_margSet = false;
static uintptr_t h_Marg(uint8_t *s) {
    uintptr_t q = o_Marg(s); g_nMarg++; uint8_t *root = at<uint8_t *>(s, 0x180); int rc[4]{}; ((void (*)(void *, int *))(*(void ***)s)[4])(s, rc); bool want = hudOn() && g_hudHow == 1; if (!root || (!want && !g_margSet)) return q; int f[4] = {rc[0], rc[1], rc[2], rc[3]}; if (want) shrink(f); int m[4] = {f[0] - rc[0], f[1] - rc[1], rc[2] - f[2], rc[3] - f[3]}, dpi = at<int>(root, 0xC8); if (dpi != 96 && dpi > 0) for (int &v : m) v = v * dpi / 96;
    if (memcmp(root + 0xB8, m, 16)) { memcpy(root + 0xB8, m, 16); ((void (*)(void *))(*(void ***)root)[0x120 / 8])(root); static int n; if (n++ < 20) logf_("Interface margins: %d %d %d %d of %d x %d, dpi %d", m[0], m[1], m[2], m[3], rc[2] - rc[0], rc[3] - rc[1], dpi); } g_margSet = want; return q; }
static void hudTick() { static float w, h, x, y; static int how; static bool on; bool o = hudOn(); if (w == g_hudW && h == g_hudH && x == g_hudX && y == g_hudY && how == g_hudHow && on == o) return; bool need = g_hudHow == 1 || how == 1; w = g_hudW; h = g_hudH; x = g_hudX; y = g_hudY; how = g_hudHow; on = o; if (need && g_barsNow && g_fn[F_MARG].p) *g_barsNow = *g_barsNow ? 1 : 2; }
// ---- the crosshair. Every shape of the game's 2D interface passes one function (0x1C60F70) just before it is drawn, with its rectangle and place.
// The crosshair is whatever small thing has its middle exactly in the middle of the picture. Those shapes are left out; prompts and markers sit elsewhere.
struct Box { double x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9; bool any() const { return x1 >= x0; } void add(double x, double y) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); } void add(const Box &b) { if (b.any()) { add(b.x0, b.y0); add(b.x1, b.y1); } } };
static uintptr_t (*o_UiWalk)(void *, uint8_t *, void *, void *); static uintptr_t (*o_UiFlush)(void *, uint8_t *, void *, void *, void *);
struct UiList { uint8_t *p; void *pad; uint32_t n, m; };
static std::atomic<float> g_uiUs{0}, g_uiMax{0}; static thread_local int t_uiDepth = 0; static thread_local std::vector<void *> *t_uiHide = nullptr; struct UiMid { double cx[2], cy[2], w, h, tol; }; static thread_local UiMid t_uiC;
static bool uiPut(const float *m, double x, double y, double z, double &X, double &Y) { double w = x * m[3] + y * m[7] + z * m[11] + m[15]; if (!(fabs(w) > 1e-6)) return false; X = (x * m[0] + y * m[4] + z * m[8] + m[12]) / w; Y = (x * m[1] + y * m[5] + z * m[9] + m[13]) / w; return std::isfinite(X) && std::isfinite(Y); }
static bool uiMid(const Box &b, double tol) { double x = (b.x0 + b.x1) / 2, y = (b.y0 + b.y1) / 2; for (int i = 0; i < 2; i++) if (fabs(x - t_uiC.cx[i]) < tol && fabs(y - t_uiC.cy[i]) < tol) return true; return false; }
static bool uiSmall(const Box &b) { return b.any() && b.x1 - b.x0 < 0.3 * t_uiC.h && b.y1 - b.y0 < 0.3 * t_uiC.h; }
static bool uiSeen(uint8_t *c) { uint8_t f = at<uint8_t>(c, 0x180); return f == 1 || f == 2; }
static void uiAll(uint8_t *c, std::vector<void *> &o, int d) { if (d > 40 || !uiSeen(c)) return; auto &l = at<UiList>(c, 0x118); for (uint32_t i = 0; i < l.n; i++) o.push_back(l.p + i * 32); uint8_t **k = at<uint8_t **>(c, 0xF0); uint32_t n = at<uint32_t>(c, 0xF8); for (uint32_t i = 0; i < n; i++) uiAll(k[i], o, d + 1); }
static void uiNote(const Box &b, int type, bool hid) {      // for the log: what is there, once per kind
    double dx = (b.x0 + b.x1) / 2 - t_uiC.cx[0], dy = (b.y0 + b.y1) / 2 - t_uiC.cy[0], w = b.x1 - b.x0, h = b.y1 - b.y0; if (hypot(dx, dy) > 0.12 * t_uiC.h || w > 0.5 * t_uiC.h) return; uint32_t k = type * 7919u + (uint32_t)(w / 6 + .5) * 104729u + (uint32_t)(h / 6 + .5) * 1299709u + (uint32_t)(int)floor(dx / 6 + .5) * 15485863u + (uint32_t)(int)floor(dy / 6 + .5) * 32452843u; static std::map<uint32_t, int> seen; static SRWLOCK lk = SRWLOCK_INIT; AcquireSRWLockExclusive(&lk); bool nw = seen.size() < 20 && !seen[k]++; ReleaseSRWLockExclusive(&lk);
    if (nw) logf_("HUD near the middle: shape %d, %.1f x %.1f at %+.1f %+.1f of a %.0f x %.0f canvas: %s", type, w, h, dx, dy, t_uiC.w, t_uiC.h, hid ? "hidden" : "left"); }
static Box uiScan(uint8_t *c, int d) {
    Box b; if (d > 40 || !uiSeen(c)) return b; auto *m = ((float *(*)(void *))g_fn[F_UIPLACE].p)(c); auto &l = at<UiList>(c, 0x118); auto &hide = *t_uiHide;
    for (uint32_t i = 0; i < l.n; i++) { uint8_t *en = l.p + i * 32, *it = at<uint8_t *>(en, 0x18); g_nUi++; if (!it) continue; int ty = at<int>(it, 0xC); if (ty < 0 || ty >= 6) continue; double ox = 0, oy = 0; if (ty == 4) { ox = at<float>(it, 0xE8); oy = at<float>(it, 0xEC); } float *r = &at<float>(it, 0x60); Box q; double x, y; if (uiPut(m, r[0] + ox, r[1] + oy, r[4], x, y)) q.add(x, y); if (uiPut(m, r[2] + ox, r[3] + oy, r[4], x, y)) q.add(x, y); if (!q.any()) continue; b.add(q); bool h = uiSmall(q) && uiMid(q, t_uiC.tol); if (h) hide.push_back(en); if (h) uiNote(q, ty, h); }
    uint8_t **k = at<uint8_t **>(c, 0xF0); uint32_t n = at<uint32_t>(c, 0xF8); int parts = 0; for (uint32_t i = 0; i < n; i++) { Box q = uiScan(k[i], d + 1); parts += q.any(); b.add(q); }
    if (l.n + parts > 1 && uiSmall(b) && uiMid(b, t_uiC.tol)) uiAll(c, hide, d);      // separate lines around the middle: the group is centred even if its parts are not
    return b;
}
static float *uiPlace(uint8_t *c) { return ((float *(*)(void *))g_fn[F_UIPLACE].p)(c); }
// The outermost containers have no size of their own (0 x 0 in Outlaws). The canvas is the first one inside that does
static int uiCanvas(uint8_t *c, int d) {
    if (d > 8 || !uiSeen(c)) return 0; double w = at<float>(c, 0xC), h = at<float>(c, 0x10), x, y;
    if (w > 500 && h > 200 && w < 30000) { if (!uiPut(uiPlace(c), w / 2, h / 2, 0, x, y)) return 0; g_nWalk++; t_uiC = {{x, x + w * g_hudX}, {y, y - h * g_hudY}, w, h, 0.0016 * w + 0.6}; uiScan(c, 0); return 1; }
    int n = 0; uint8_t **k = at<uint8_t **>(c, 0xF0); for (uint32_t i = 0, m = at<uint32_t>(c, 0xF8); i < m; i++) n += uiCanvas(k[i], d + 1); return n; }
static uintptr_t h_UiWalk(void *r, uint8_t *c, void *a, void *ctx) {
    bool top = t_uiDepth == 0; if (top) { if (!t_uiHide) t_uiHide = new std::vector<void *>; t_uiHide->clear(); if (g_cross && g_fn[F_UIPLACE].p && hudOn() && g_kay && !shipLive() && c) { int64_t t0 = qpc();
        if (!uiCanvas(c, 0)) { double w = g_mainW, h = g_mainH; t_uiC = {{w / 2, w / 2 + w * g_hudX}, {h / 2, h / 2 - h * g_hudY}, w, h, 0.0016 * w + 0.6}; if (w > 500) uiScan(c, 0); } g_nCross += (uint32_t)t_uiHide->size(); float us = (float)((qpc() - t0) * 1e6 / g_qf.QuadPart); g_uiUs = g_uiUs * 0.99f + us * 0.01f; if (us > g_uiMax) g_uiMax = us; } }      // nothing has a size: then the numbers are taken as picture points
    t_uiDepth++; uintptr_t q = o_UiWalk(r, c, a, ctx); t_uiDepth--; return q;
}
static uintptr_t h_UiFlush(void *r, uint8_t *c, void *list, void *m, void *ctx) {
    auto *l = (UiList *)list; if (!t_uiHide || t_uiHide->empty() || !l) return o_UiFlush(r, c, list, m, ctx); auto &h = *t_uiHide; auto hid = [&](uint32_t i) { return std::find(h.begin(), h.end(), (void *)(l->p + i * 32)) != h.end(); }; bool any = false; for (uint32_t i = 0; i < l->n && !any; i++) any = hid(i); if (!any) return o_UiFlush(r, c, list, m, ctx);
    uintptr_t q = 0; for (uint32_t i = 0; i < l->n;) { if (hid(i)) { i++; continue; } uint32_t j = i + 1; while (j < l->n && !hid(j)) j++; UiList p{l->p + i * 32, l->pad, j - i, j - i}; q = o_UiFlush(r, c, &p, m, ctx); i = j; } return q;
}
// 4. The weapon update asks "is the player hidden" and then leaves the weapon out, muzzle and all. For that one question the answer is no while we hide her body
static bool (*o_Hid)(uint8_t *); static uintptr_t g_hidRa = 0;
static bool h_Hid(uint8_t *p) { bool b = o_Hid(p); if (b && (uintptr_t)__builtin_return_address(0) == g_hidRa && g_fpMode && hudOn()) { g_nHidGun++; return false; } return b; }
static void hookHud() {
    auto *b = (uint8_t *)GetModuleHandleW(nullptr); g_hidRa = (uintptr_t)b + 0x27CD837; if (auto *t = (uintptr_t *)(void *)GetProcAddress((HMODULE)b, "ovrtest_HidRa")) g_hidRa = *t; struct { int f; void *h; void **o; const char *n; } k[] = {{F_HIDDEN, (void *)h_Hid, (void **)&o_Hid, "weapon without body"}, {F_UIFLUSH, (void *)h_UiFlush, (void **)&o_UiFlush, "crosshair (1)"}, {F_UIWALK, (void *)h_UiWalk, (void **)&o_UiWalk, "crosshair (2)"}, {F_HUDRECT, (void *)h_Rect, (void **)&o_Rect, "HUD pieces area"}, {F_SAFE, (void *)h_Safe, (void **)&o_Safe, "HUD safe area"}, {F_MARG, (void *)h_Marg, (void **)&o_Marg, "interface margins"}};
    std::string ok, bad; for (auto &x : k) { MH_STATUS s = g_fn[x.f].p ? MH_CreateHook(g_fn[x.f].p, x.h, x.o) : MH_ERROR_FUNCTION_NOT_FOUND; if (s == MH_OK) s = MH_EnableHook(g_fn[x.f].p); (s == MH_OK ? ok : bad) += std::string(" ") + x.n + ","; } logf_("HUD control ready:%s%s%s", ok.empty() ? " nothing" : ok.c_str(), bad.empty() ? "" : " not available:", bad.c_str());
}
static void hudLog() { static uint32_t a, b, c, d, e, f; uint32_t A = g_nRect, B = g_nSafe, C = g_nWalk, D = g_nMarg, E = g_nCross, F = g_nHidGun; logf_("  hud: %.0f x %.0f %% at %+.0f %+.0f, way %d | pieces placed %u, safe area %u, canvases looked at %u, margins %u, crosshair shapes left out %u (setting %d, look takes %.0f us, longest %.0f) | weapon kept without body %u", g_hudW * 100, g_hudH * 100, g_hudX * 100, g_hudY * 100, g_hudHow + 1, A - a, B - b, C - c, D - d, E - e, (int)g_cross, g_uiUs.load(), g_uiMax.load(), F - f); g_uiMax = 0; a = A; b = B; c = C; d = D; e = E; f = F; }
