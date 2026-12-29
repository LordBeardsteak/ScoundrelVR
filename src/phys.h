// Vehicles and other things moved by physics. The physics world starts its step in the background and shows the result at its NEXT update, so with a long tick before the left eye and a 1 ms tick
// before the right eye, people moved before the left eye and vehicles between the eyes. Here the physics gets the long time in the short tick, so its result is there for the next left eye.
// Same steps, same total time, half a pair later. The game's own per-frame callbacks around the step keep the time they had. Nothing is written into game objects.
#pragma once
static std::atomic<bool> g_physFix{false}, g_physOk{false}; static void (*o_Phys)(void *, float), (*o_PhysPre)(void *, float), (*o_PhysPost)(void *, float); static std::atomic<int64_t> g_physLive{0}; static thread_local bool t_in = false;      // g_physLive: last time the world really moved on. In the pause menu the game gives it 0 ms (log of 14:46:14)
static bool worldStopped() { return g_physOk && g_physLive && qpc() - g_physLive > g_qf.QuadPart * 6 / 10; } static thread_local float t_dt = 0;
static std::atomic<bool> &physFlag() { return g_physFix; }
static std::atomic<uint32_t> g_nPhys[2], g_nShift{0}; static std::atomic<float> g_physIn[2], g_physOut[2];
static void h_PhysPre(void *w, float dt) { o_PhysPre(w, t_in ? t_dt : dt); } static void h_PhysPost(void *w, float dt) { o_PhysPost(w, t_in ? t_dt : dt); }
static void h_Phys(void *w, float dt) {
    if (dt > 0.0001f) g_physLive = qpc();
    struct Keep { void *w; float dt; uint32_t tick; }; static Keep kp[8]; uint32_t n = g_tick; bool longT = n & 1; float use = dt; Keep *k = nullptr; for (auto &q : kp) if (q.w == w) k = &q; if (!k) for (auto &q : kp) if (!q.w || n - q.tick > 600) { q = {w, 0, 0}; k = &q; break; }
    if (k && pairing() && !g_clockStop) { if (longT) { if (g_physFix && dt > 0.004f && dt < 0.5f) { k->dt = dt; k->tick = n; use = 0.001f; } else k->dt = 0; } else { if (k->dt > 0 && k->tick + 1 == n) { use = k->dt + std::max(0.f, dt - 0.001f); g_nShift++; } k->dt = 0; } } else if (k && k->dt > 0) { use = dt + k->dt; k->dt = 0; }
    int i = longT ? 0 : 1; g_nPhys[i]++; g_physIn[i] = g_physIn[i] * 0.95f + 0.05f * dt; g_physOut[i] = g_physOut[i] * 0.95f + 0.05f * use; bool was = t_in; float wd = t_dt; t_in = true; t_dt = dt; o_Phys(w, use); t_in = was; t_dt = wd;
}
static void hookPhys() {
    auto put = [](int f, void *h, void **o) { if (!g_fn[f].p) return false; MH_STATUS s = MH_CreateHook(g_fn[f].p, h, o); if (s == MH_OK) s = MH_EnableHook(g_fn[f].p); return s == MH_OK; };
    bool ok = g_fn[F_PHYS].p && g_fn[F_PHYSPRE].p && g_fn[F_PHYSPOST].p; ok = ok && put(F_PHYSPRE, (void *)h_PhysPre, (void **)&o_PhysPre) && put(F_PHYSPOST, (void *)h_PhysPost, (void **)&o_PhysPost) && put(F_PHYS, (void *)h_Phys, (void **)&o_Phys); g_physOk = ok; logf_("Depth fix for all moving vehicles: %s, %s", ok ? "ready" : "not available", g_physFix ? "on" : "off");
}
static void physLog() { if (!g_physOk) return; static uint32_t a, b, s; uint32_t A = g_nPhys[0], B = g_nPhys[1], S = g_nShift; logf_("  physics: %u updates in long ticks, %u in short ones, game gave %.1f and %.1f ms, physics got %.1f and %.1f ms, moved %u times | vehicle fix %s", A - a, B - b, g_physIn[0] * 1000, g_physIn[1] * 1000, g_physOut[0] * 1000, g_physOut[1] * 1000, S - s, g_physFix ? "on" : "off"); a = A; b = B; s = S; }
