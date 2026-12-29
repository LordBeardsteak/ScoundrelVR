// The held weapon follows the right controller. No arms, no body changes: only the weapon's own scene object is moved,
// so its muzzle, flash and lights, which the game reads from that object, move with it.
#pragma once
static std::atomic<bool> g_gunOn{false}, g_gunOk{false}, g_ctlOk{false}; static Pose g_ctlAim, g_ctlGrip; static std::atomic<uint32_t> g_nGun{0}, g_nVis{0}, g_nDrawn{0}, g_nGraph{0}; static std::atomic<float> g_gunPitch{0}, g_gunYaw{0}, g_gunRoll{0}, g_gunPos[3];
static std::atomic<uint8_t *> g_gunEnt{nullptr}, g_gunWep{nullptr}; static std::atomic<int64_t> g_gunAt{0}; static SRWLOCK g_gunl = SRWLOCK_INIT; static M4 g_gunM; static bool g_gunHave = false; static M4 g_baseCam; static std::atomic<bool> g_haveBase{false};
static struct { int ax = 2, sgn = 1; bool known = false; void *vis = nullptr; int good = 0; Vec off{}; } g_brl;           // which of the weapon's own axes is the barrel
constexpr int EWORLD = 0x170;
typedef uintptr_t (*Vis13)(uint8_t *, uint8_t *, void *, void *, void *, float *, uint8_t, uint8_t, uint8_t, uint8_t, uint8_t, uint32_t, uint8_t); static Vis13 o_Vis; static uintptr_t (*o_Graph)(void *, uint32_t, uint8_t, uint8_t); static uintptr_t (*o_Muz)(uint8_t *, uint8_t *);
static uint8_t *entOf(uint8_t *vis) { uint8_t *a = at<uint8_t *>(vis, 8); return a ? at<uint8_t *>(a, 0x10) : nullptr; }
static bool gunLive(); static std::atomic<bool> g_aimGun{true}, g_aimOk{false}; static std::atomic<uint32_t> g_nAim{0};
static bool gunRay(Vec &from, Vec &far_) {     // from the middle of the weapon along its barrel, 100 m out
    if (!g_aimGun || !g_brl.known || !gunLive()) return false; M4 m; AcquireSRWLockShared(&g_gunl); m = g_gunM; ReleaseSRWLockShared(&g_gunl); int b = g_brl.ax * 4; Vec d = Vec{m.m[b], m.m[b + 1], m.m[b + 2]} * g_brl.sgn; Vec o = g_brl.off; from = posOf(m) + Vec{m.m[0], m.m[1], m.m[2]} * o.x + Vec{m.m[4], m.m[5], m.m[6]} * o.y + Vec{m.m[8], m.m[9], m.m[10]} * o.z; far_ = from + d * 100; return true; }
// The game keeps one record of where the player aims: a ray, what it hit, and where shots should go. While the weapon follows the hand, that ray is the barrel.
static uintptr_t (*o_Wup)(uint8_t *, uint8_t *, void *, void *);
static uintptr_t h_Wup(uint8_t *w, uint8_t *ctx, void *c, void *d) {
    uint8_t *own = w ? at<uint8_t *>(w, 0x28) : nullptr, *ai = ctx ? at<uint8_t *>(ctx, 0x6F0) : nullptr; Vec a, b; if (!own || !ai || w != g_gunWep.load() || !((bool (*)(void *))g_fn[F_ISPLAYER].p)(own) || !gunRay(a, b)) return o_Wup(w, ctx, c, d);
    constexpr int R0 = 0x28, RN = 0x9C; uint8_t was[RN], ours[RN]; memcpy(was, ai + R0, RN); auto put = [&](int o, Vec v) { at<float>(ai, o) = (float)v.x; at<float>(ai, o + 4) = (float)v.y; at<float>(ai, o + 8) = (float)v.z; }; Vec gs = v3(ai, 0x34), ge = v3(ai, 0x40), gt = v3(ai, 0xB8); bool hit = at<uint8_t>(ai, 0x64);
    put(0x34, a); for (int o : {0x28, 0x40, 0x58, 0xB8}) put(o, b); at<uint8_t>(ai, 0x64) = 0; memcpy(ours, ai + R0, RN); g_nAim++;
    uintptr_t r = o_Wup(w, ctx, c, d); for (int i = 0; i < RN; i += 4) if (!memcmp(ai + R0 + i, ours + i, 4)) memcpy(ai + R0 + i, was + i, 4);      // unless the game wrote something new
    static int64_t next; static int n; int64_t now = qpc(); if (now > next && n < 200) { next = now + 5 * g_qf.QuadPart; n++; Vec gd = ge - gs, bd = b - a; double k = len(gd) * len(bd), g = k > 0 ? acos(std::clamp(dot(gd, bd) / k, -1.0, 1.0)) * 57.2958 : -1; int mz = at<int>(w, 0x1A8); float *mp = at<float *>(w, 0x1A0); Vec mw = mz > 0 && mz < 17 && mp ? Vec{mp[12], mp[13], mp[14]} : Vec{};
        logf_("  aim: barrel at %.2f %.2f %.2f pointing %.2f %.2f %.2f, %.1f degrees from the game's aim, game muzzle %.3f m away | game ray from %.2f %.2f %.2f, hit %d, its target %.1f %.1f %.1f", a.x, a.y, a.z, bd.x / 100, bd.y / 100, bd.z / 100, g, len(mw - a), gs.x, gs.y, gs.z, hit, gt.x, gt.y, gt.z); }
    return r;
}
// The held weapon has a timer (+0xD0) that puts it away after a few quiet seconds. While "keep the gun out" is on we keep topping it up. Putting it away by hand is a different path and still works.
static std::atomic<bool> g_keepOut{true}, g_heldOk{false}; static std::atomic<int64_t> g_heldAt{0}; static std::atomic<uint32_t> g_nHeldTick{0};
struct GTimer { int state; uint32_t dur, end, left; uint32_t (*now)(); };
typedef uintptr_t (*Held12)(uint8_t *, void *, void *, void *, void *, void *, void *, void *, void *, void *, void *, void *); static Held12 o_Held;
static uintptr_t h_Held(uint8_t *s, void *b, void *c, void *d, void *e, void *f, void *g, void *h, void *i, void *j, void *k, void *l) {
    g_heldAt = qpc(); g_nHeldTick++; auto *t = (GTimer *)(s + 0xD0); static uint8_t *ours; bool keep = g_keepOut && g_want3D && g_xrLive; uint32_t ms = keep ? 3600000 : 5000;
    if (t->now && (keep || ours == s)) { if (t->state == 1) t->left = ms; else t->end = t->now() + ms; t->dur = ms; ours = keep ? s : nullptr; } return o_Held(s, b, c, d, e, f, g, h, i, j, k, l);
}
static void heldLog() { static bool was; static int64_t since; static int n; int64_t t = qpc(), a = g_heldAt; bool is = a && t - a < g_qf.QuadPart / 2; if (is == was) return; was = is; if (n++ < 150) { if (is) logf_("Weapon out"); else logf_("Weapon put away after %.1f s, keep the gun out: %s", (double)(a - since) / g_qf.QuadPart, g_keepOut ? "on" : "off"); } since = t; }
static uintptr_t h_Vis(uint8_t *vis, uint8_t *wep, void *c, void *d, void *m5, float *aim, uint8_t aiming, uint8_t drawn, uint8_t a9, uint8_t a10, uint8_t a11, uint32_t a12, uint8_t a13) {
    void *ra = __builtin_return_address(0); uint8_t *owner = wep ? at<uint8_t *>(wep, 0x28) : nullptr; bool mine = owner && ((bool (*)(void *))g_fn[F_ISPLAYER].p)(owner); g_nVis++;
    if (mine) { uint8_t *e = entOf(vis); g_nDrawn += drawn != 0; if (drawn && e) { g_gunEnt = e; g_gunWep = wep; g_gunAt = qpc(); if (g_brl.vis != vis) { g_brl = {}; g_brl.vis = vis; logf_("Weapon in hand: object %p, weapon %p", (void *)e, (void *)wep); } } else if (e && g_gunEnt == e) g_gunEnt = nullptr;
        static int64_t next; int64_t now = qpc(); static int n; if (now > next && n < 200) { next = now + 5 * g_qf.QuadPart; n++; float *w = e ? &at<float>(e, EWORLD) : nullptr; uint8_t *ex = (uint8_t *)GetModuleHandleW(nullptr); uintptr_t off = (uint8_t *)ra - ex; Vec cp = g_haveBase ? posOf(g_baseCam) : Vec{};
            logf_("  weapon: drawn %d, aiming %d, called from +0x%llx, aim point %.2f %.2f %.2f (kept at weapon%+lld, owner%+lld), eyes %.2f %.2f %.2f, matrix given %d", drawn, aiming, (unsigned long long)off, aim ? aim[0] : 0, aim ? aim[1] : 0, aim ? aim[2] : 0, (long long)((uint8_t *)aim - wep), (long long)((uint8_t *)aim - owner), cp.x, cp.y, cp.z, m5 != nullptr);
            if (w) logf_("  weapon object: right %.2f %.2f %.2f up %.2f %.2f %.2f forward %.2f %.2f %.2f at %.2f %.2f %.2f", w[0], w[1], w[2], w[4], w[5], w[6], w[8], w[9], w[10], w[12], w[13], w[14]); } }
    Vec ra0, rb0; float ap[4]; if (mine && drawn && aim && gunRay(ra0, rb0)) { ap[0] = (float)rb0.x; ap[1] = (float)rb0.y; ap[2] = (float)rb0.z; ap[3] = 0; aim = ap; }
    return o_Vis(vis, wep, c, d, m5, aim, aiming, drawn, a9, a10, a11, a12, a13);
}
static uintptr_t h_Muz(uint8_t *vis, uint8_t *data) {              // the game asks where the muzzle is
    uintptr_t r = o_Muz(vis, data); if (vis != g_brl.vis || g_brl.known) return r; float *arr = at<float *>(data, 0); uint32_t n = at<uint32_t>(data, 8); if (!arr || !n || n > 16) return r;
    M4 m, w; memcpy(m.m, arr + (n - 1) * 16, 64); memcpy(w.m, data + 0x440, 64); if (!rigid(w) || !rigid(m)) return r; M4 l = mul(m, inv(w)); Vec o = posOf(l); if (len(o) < 0.05 || len(o) > 2) return r;
    if (len(o - g_brl.off) < 0.02) g_brl.good++; else { g_brl.good = 0; g_brl.off = o; } if (g_brl.good < 5) return r;
    double v[3] = {o.x, o.y, o.z}; int b = 0; for (int i = 1; i < 3; i++) if (fabs(v[i]) > fabs(v[b])) b = i; g_brl.ax = b; g_brl.sgn = v[b] < 0 ? -1 : 1; g_brl.known = true;
    logf_("Weapon barrel: muzzle at %.3f %.3f %.3f in the weapon's own axes, so barrel is %c%c. Muzzle axes: right %.2f %.2f %.2f up %.2f %.2f %.2f forward %.2f %.2f %.2f", o.x, o.y, o.z, g_brl.sgn < 0 ? '-' : '+', "xyz"[b], l.m[0], l.m[1], l.m[2], l.m[4], l.m[5], l.m[6], l.m[8], l.m[9], l.m[10]); return r;
}
static bool gunLive() { return g_gunOn && g_gunOk && g_fpMode && g_want3D && g_xrLive && g_gunHave && g_gunEnt.load() && qpc() - g_gunAt < g_qf.QuadPart / 4; }
static bool gunWrite(uint8_t *e) { M4 m; AcquireSRWLockShared(&g_gunl); m = g_gunM; ReleaseSRWLockShared(&g_gunl); float *w = &at<float>(e, EWORLD); if (!memcmp(w, m.m, 64)) return false; memcpy(w, m.m, 64); ((void (*)(void *))g_fn[F_ENTDIRTY].p)(e); g_nGun++; return true; }
static void objSeen(void *e); static void pinStep(uint8_t *e);
static uintptr_t h_Graph(void *e, uint32_t a, uint8_t b, uint8_t c) { objSeen(e); if (e) pinStep((uint8_t *)e); if (e == g_gunEnt.load(std::memory_order_relaxed) && e) { g_nGraph++; if (gunLive()) gunWrite((uint8_t *)e); } return o_Graph(e, a, b, c); }
// Once per game step, right after the camera moved: where does the controller put the weapon?
static void gunStep(Vec eyes, bool second) {
    if (!g_gunOn || !g_haveBase || !g_ctlOk) { g_gunHave = false; return; } if (second && g_gunHave) return;
    AcquireSRWLockShared(&g_cam); Pose p{g_ctlAim.q, g_ctlGrip.p}; p = recentred(p); M4 base = g_baseCam; ReleaseSRWLockShared(&g_cam); setPos(base, eyes); p.p = p.p + qrot(p.q, {g_gunPos[0], g_gunPos[1], -g_gunPos[2]}); double k = 1 / 57.29578 / 2, a = g_gunPitch * k, y = -g_gunYaw * k, ro = -g_gunRoll * k; p.q = qmul(qmul(qmul(p.q, {0, sin(y), 0, cos(y)}), {sin(a), 0, 0, cos(a)}), {0, 0, sin(ro), cos(ro)}); M4 h = eyeWorld(base, p);
    int b = g_brl.ax, u = b == 1 ? 2 : 1, r = 3 - b - u; M4 L{}; L.m[15] = 1; L.m[b * 4 + 2] = (float)g_brl.sgn; L.m[u * 4 + 1] = 1; L.m[r * 4 + 0] = 1; auto det = [](const M4 &m) { return m.m[0] * (m.m[5] * m.m[10] - m.m[6] * m.m[9]) - m.m[1] * (m.m[4] * m.m[10] - m.m[6] * m.m[8]) + m.m[2] * (m.m[4] * m.m[9] - m.m[5] * m.m[8]); }; if (det(L) < 0) L.m[r * 4] = -1;
    M4 o = mul(L, h); if (!rigid(o)) return; AcquireSRWLockExclusive(&g_gunl); g_gunM = o; g_gunHave = true; ReleaseSRWLockExclusive(&g_gunl);
}
static void gunPush() { uint8_t *e = g_gunEnt; if (e && gunLive() && gunWrite(e)) o_Graph(e, 0xFFFFFFFF, 1, 1); }
static void hookGun() {
    for (int f : {F_VIS, F_MUZ, F_GRAPH, F_ENTDIRTY, F_ISPLAYER}) if (!g_fn[f].p) { logf_("Weapon tracking: not available"); return; }
    struct { int f; void *h; void **o; } k[] = {{F_VIS, (void *)h_Vis, (void **)&o_Vis}, {F_MUZ, (void *)h_Muz, (void **)&o_Muz}, {F_GRAPH, (void *)h_Graph, (void **)&o_Graph}}; for (auto &h : k) { MH_STATUS s = MH_CreateHook(g_fn[h.f].p, h.h, h.o); if (s == MH_OK) s = MH_EnableHook(g_fn[h.f].p); if (s != MH_OK) { logf_("Weapon tracking: %s: %s", g_fn[h.f].name, MH_StatusToString(s)); return; } }
    if (g_fn[F_WEPUPD].p) { MH_STATUS s = MH_CreateHook(g_fn[F_WEPUPD].p, (void *)h_Wup, (void **)&o_Wup); if (s == MH_OK) s = MH_EnableHook(g_fn[F_WEPUPD].p); g_aimOk = s == MH_OK; } logf_("Shots along the barrel: %s", g_aimOk ? "ready" : "not available");
    if (g_fn[F_HELD].p) { MH_STATUS s = MH_CreateHook(g_fn[F_HELD].p, (void *)h_Held, (void **)&o_Held); if (s == MH_OK) s = MH_EnableHook(g_fn[F_HELD].p); g_heldOk = s == MH_OK; } logf_("Keeping the gun out: %s, starts %s", g_heldOk ? "ready" : "not available", g_keepOut ? "on" : "off");
    g_gunOk = true; logf_("Weapon tracking: ready, starts %s", g_gunOn ? "on" : "off");
}
