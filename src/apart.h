// The HUD on its own, for "one eye per picture". The game's last step (Gfx_PostEffect::ToneMapAndComposit) can fill two more pictures beside the finished one: the same picture without the
// interface, and the interface alone with how much it covers. The game asks for them only for its own frame generation. We hand it two textures there, made with the game's own texture function.
// So the other eye is rebuilt from the world alone, and the interface goes on top afterwards, exactly as the game drew it.
#pragma once
static std::atomic<bool> g_apProven{false}, g_apart{true}, g_apartBad{false}, g_apPause{false}, g_apAgain{false}; static std::atomic<uint32_t> g_nTone{0}, g_nApart{0}, g_nApSkip{0}; static std::atomic<int> g_apFresh{0}; static std::atomic<ID3D12Resource *> g_apRes[2]{}; static std::atomic<uintptr_t> g_resVt{0}; static std::atomic<int> g_picW{0}, g_picH{0}; static std::atomic<int64_t> g_apSince{0};
alignas(16) static uint8_t g_apHold[2][0x80];      // the game's own texture holder: settings in the first 16 bytes, then the texture and its three views
static void apartOff(const char *why) { if (!g_apartBad.exchange(true)) logf_("HUD apart: %s, switched off for this session", why); }
static bool (*o_Hold)(void *, const char *, const int *, int, uint8_t);
typedef uintptr_t AU; static AU (*o_Tone)(AU, AU, AU, AU, AU, AU, AU, AU, AU, AU, AU, AU, AU, AU, AU, AU, AU);
static bool apTex(int i, const int *sz, uint8_t fmt, uintptr_t *v) {      // i: 0 the picture without the interface, 1 the interface alone. The same settings as the game's own "dlss/hudless" and "dlss/separated ui"
    uint8_t *h = g_apHold[i]; uint8_t *t = at<uint8_t *>(h, 0x18); if (!t || at<int>(t, 0x60) != sz[0] || at<int>(t, 0x64) != sz[1] || h[1] != fmt) {
        if (!h[0]) { h[0] = 1; h[5] = 1; h[6] = 1; h[8] = h[9] = h[10] = 1; h[11] = i ? 0xC : 0; h[12] = 0x7F; h[13] = 1; } h[1] = fmt; int s[3] = {sz[0], sz[1], 1}; o_Hold(h, i ? "outlawsvr/ui" : "outlawsvr/hudless", s, 0, 1); t = at<uint8_t *>(h, 0x18);
        logf_("HUD apart: %s, %dx%d, kind %d, %s", i ? "the interface alone" : "the picture without the interface", s[0], s[1], fmt, t ? "made" : "NOT made"); }
    v[0] = v[1] = 0; v[2] = at<uintptr_t>(h, 0x30); v[3] = at<uintptr_t>(h, 0x20); v[4] = at<uintptr_t>(h, 0x28); v[5] = (uintptr_t)t; if (!v[2] || !v[3] || !v[4] || !v[5]) return false;
    ID3D12Resource *r = nullptr; uintptr_t vt = 0; if (!peek(t + 0x18, &r, 8) || !r || !peek(r, &vt, 8) || vt != g_resVt) return false; g_apRes[i] = r; return true;      // really a Direct3D texture, of the same make as the game's depth
}
static AU h_Tone(AU a, AU b, AU c, AU d, AU e, AU f, AU g, AU ui, AU hl, AU j, AU k, AU l, AU m, AU n, AU o, AU p, AU q) {
    g_nTone++; { static bool was; const bool on = g_apart; if (on && !was && g_nApart) { g_apartBad = false; g_apAgain = true; } was = on; }      // switched on in the menu: a fresh start, whatever happened before
    if (g_apart && !g_apartBad && altLive() && g_apPause) return o_Tone(a, b, c, d, e, f, g, ui, hl, j, k, l, m, n, o, p, q);
    if (g_apart && !g_apartBad && altLive() && g_resVt) {
        uintptr_t A[6]{}, B[6]{}, M[6]{}, v[2][6]; int sz[3]{}; uint8_t fmt = 0; bool ok = ui && hl && peek((void *)ui, A, 48) && peek((void *)hl, B, 48) && peek((void *)b, M, 48) && M[5] && peek((uint8_t *)M[5] + 0x60, sz, 12) && peek((uint8_t *)M[5] + 0x76, &fmt, 1);
        for (int i = 0; ok && i < 6; i++) ok = !A[i] && !B[i];      // already in use: the game's own frame generation is on
        if (ok && sz[0] == g_picW && sz[1] == g_picH && sz[2] == 1) {
            if (!apTex(0, sz, fmt, v[0]) || !apTex(1, sz, 0xE, v[1])) apartOff("the game's textures are not as expected");
            else { for (auto &x : v) for (int i = 2; i < 6; i++) InterlockedIncrement((volatile LONG *)(x[i] + 8)); memcpy((void *)hl, v[0], 48); memcpy((void *)ui, v[1], 48); g_apFresh = 1; g_nApart++; if (!g_apSince) g_apSince = qpc(); }      // the game's function lets go of them itself
        } else { g_nApSkip++; static int64_t next; int64_t t = qpc(); static int n; if (g_picW && t > next && n < 12) { next = t + 5 * g_qf.QuadPart; n++; logf_("HUD apart: passed over a picture of %dx%d (the window is %dx%d), %s", sz[0], sz[1], g_picW.load(), g_picH.load(), ok ? "another size" : "its extra places are taken or unreadable"); logf_("HUD apart: picture %llx, places %llx %llx, texture %llx, kind %d", (unsigned long long)b, (unsigned long long)ui, (unsigned long long)hl, (unsigned long long)M[5], fmt); } }
    } else g_apSince = 0;
    return o_Tone(a, b, c, d, e, f, g, ui, hl, j, k, l, m, n, o, p, q);
}
// Is the picture black because of us (the game would have no shader for it)? The picture watch tells how bright each drawn picture is. The game is black by itself for up to a minute after loading
// (seen in testing: switched off by mistake), so black alone proves nothing. Once the picture was seen to be fine with it, that is kept in the ini and nothing is ever checked again:
// stepping aside made the logo of the loading menu flicker every few seconds (seen in testing). Step aside for a moment: only if the picture then comes back, and goes black again when we return, is it us.
static void apartMean(double mean) {
    static int st = 0, n = 0, black = 0, bright = 0, good = 0, wait = 25; auto go = [&](int s) { st = s; n = black = bright = 0; g_apPause = s == 1; };
    if (g_apAgain.exchange(false)) { good = 0; wait = 25; go(0); } if (!g_apSince || g_apartBad || g_apProven || st == 3) { if (st == 1 || st == 2) go(0); return; }
    if (++n <= 10) return; const bool b = mean < 1.5; black = b ? black + 1 : st ? black : 0; bright += !b;      // the first few are still from before the change
    if (st == 0) { good += !b; if (good >= 40) { logf_("HUD apart: the picture is fine with it"); go(3); g_apProven = true; WritePrivateProfileStringA("vr", "hud_apart_ok", "1", g_ini); } else if (black >= wait) go(1); return; }
    if (n < 28) return;
    if (st == 1) { static int said; const bool us = bright >= 9; if (said++ < 6) logf_("HUD apart: black picture, stepped aside for a moment: %s", us ? "it came back, looking once more" : "still black, so it is the game's own"); wait = std::min(wait * 5, 4000); go(us ? 2 : 0); }
    else if (black >= 15) { go(0); WritePrivateProfileStringA("vr", "hud_apart_ok", nullptr, g_ini); apartOff("the picture is black with it and not without it"); } else go(0);
}
static void hookApart() {
    bool ok = g_fn[F_HOLD].p && g_fn[F_TONE].p; o_Hold = (decltype(o_Hold))g_fn[F_HOLD].p; if (ok) ok = MH_CreateHook(g_fn[F_TONE].p, (void *)h_Tone, (void **)&o_Tone) == MH_OK && MH_EnableHook(g_fn[F_TONE].p) == MH_OK; if (!ok) g_apartBad = true; logf_("HUD apart: %s", ok ? "ready" : "not available in this version of the game");
}
