// Quest controllers -> Xbox pad. The game asks Windows for an Xbox pad as usual; we answer with the Quest controllers, mixed with any real pad.
#pragma once
static std::atomic<int64_t> g_menuPress{0};      // when we last pressed the game's Start or Back
#include <xinput.h>
static SRWLOCK g_padl = SRWLOCK_INIT; static XINPUT_GAMEPAD g_pad{}; static std::atomic<int64_t> g_padAt{0}; static std::atomic<uint32_t> g_padN{0}, g_padAsk{0}; static std::atomic<uint32_t> g_rumble{0}; static std::atomic<bool> g_padOn{true}, g_swapBump{false};
static DWORD (WINAPI *o_XGet)(DWORD, XINPUT_STATE *); static DWORD (WINAPI *o_XSet)(DWORD, XINPUT_VIBRATION *); static DWORD (WINAPI *o_XCaps)(DWORD, DWORD, XINPUT_CAPABILITIES *);
static bool padLive() { return g_padOn && g_padAt && qpc() - g_padAt < g_qf.QuadPart / 2; }
static DWORD WINAPI h_XGet(DWORD i, XINPUT_STATE *s) {
    if (!i) g_padAsk++; DWORD r = o_XGet(i, s); if (i || !s || !padLive()) { if (!i && r && s && g_padOn) { memset(s, 0, sizeof *s); s->dwPacketNumber = g_padN; return ERROR_SUCCESS; } return r; } if (r) memset(s, 0, sizeof *s); AcquireSRWLockShared(&g_padl); XINPUT_GAMEPAD p = g_pad; ReleaseSRWLockShared(&g_padl); auto &g = s->Gamepad;
    g.wButtons |= p.wButtons; g.bLeftTrigger = std::max(g.bLeftTrigger, p.bLeftTrigger); g.bRightTrigger = std::max(g.bRightTrigger, p.bRightTrigger); auto big = [](SHORT &a, SHORT &b, SHORT c, SHORT d) { if ((int)c * c + (int)d * d > (int)a * a + (int)b * b) { a = c; b = d; } }; big(g.sThumbLX, g.sThumbLY, p.sThumbLX, p.sThumbLY); big(g.sThumbRX, g.sThumbRY, p.sThumbRX, p.sThumbRY); s->dwPacketNumber += g_padN; if (abs(g.sThumbRX) > 4500) g_stickAt = qpc(); return ERROR_SUCCESS;
}
static DWORD WINAPI h_XSet(DWORD i, XINPUT_VIBRATION *v) { if (!i && v) g_rumble = (uint32_t)v->wLeftMotorSpeed << 16 | v->wRightMotorSpeed; DWORD r = o_XSet(i, v); return !i && g_padOn ? ERROR_SUCCESS : r; }
static DWORD WINAPI h_XCaps(DWORD i, DWORD f, XINPUT_CAPABILITIES *c) { DWORD r = o_XCaps(i, f, c); if (i || !r || !c || !g_padOn) return r; memset(c, 0, sizeof *c); c->Type = XINPUT_DEVTYPE_GAMEPAD; c->SubType = XINPUT_DEVSUBTYPE_GAMEPAD; c->Gamepad = {0xF3FF, 255, 255, -1, -1, -1, -1}; c->Vibration = {0xFFFF, 0xFFFF}; return ERROR_SUCCESS; }

struct Quest { float lt = 0, rt = 0, lg = 0, rg = 0, lx = 0, ly = 0, rx = 0, ry = 0; bool a = false, b = false, x = false, y = false, l3 = false, r3 = false, menu = false; };

// Menu button + right stick click opens our menu, so the menu button reaches the game when it is let go. Left grip keeps the pad's missing buttons: right stick = D-pad, right trigger = right bumper, menu = View.
static bool padBuild(const Quest &q, bool menu, bool fly) {      // true: the menu was asked for
    static bool shift, chord, drain, r3Block; static int rtWas, menuWas; static int64_t pulse; static WORD pulseB; XINPUT_GAMEPAD p{}; bool ask = false; int64_t now = qpc(); auto s16 = [](float v) { return (SHORT)(std::clamp(v, -1.f, 1.f) * 32767); };
    if (q.menu && q.r3 && !chord) { ask = chord = true; } if (!q.menu && !q.r3) chord = false;
    bool any = q.a || q.b || q.x || q.y || q.l3 || q.r3 || q.menu || q.lt > 0.15f || q.rt > 0.15f || q.lg > 0.35f || q.rg > 0.35f || hypotf(q.lx, q.ly) > 0.25f || hypotf(q.rx, q.ry) > 0.25f;
    if (menu || ask) { drain = true; menuWas = 0; rtWas = 1; pulse = 0; } else if (drain && !any) drain = false;                       // after closing, the game hears nothing until every control is let go
    if (!menu && !ask && !drain) {
        shift = q.lg > (shift ? 0.35f : 0.6f); if (q.a) p.wButtons |= XINPUT_GAMEPAD_A; if (q.b) p.wButtons |= XINPUT_GAMEPAD_B; if (q.x) p.wButtons |= XINPUT_GAMEPAD_X; if (q.y) p.wButtons |= XINPUT_GAMEPAD_Y; if (q.l3) p.wButtons |= XINPUT_GAMEPAD_LEFT_THUMB;
        if (!q.r3) r3Block = false; else if (q.menu) r3Block = true; if (q.r3 && !r3Block) p.wButtons |= XINPUT_GAMEPAD_RIGHT_THUMB;
        if (q.rt < 0.15f) rtWas = 0; else if (!rtWas) rtWas = shift ? 2 : 1; WORD rgb = g_swapBump ? XINPUT_GAMEPAD_RIGHT_SHOULDER : XINPUT_GAMEPAD_LEFT_SHOULDER, alt = g_swapBump ? XINPUT_GAMEPAD_LEFT_SHOULDER : XINPUT_GAMEPAD_RIGHT_SHOULDER;
        if (rtWas == 2) { if (q.rt > 0.4f) p.wButtons |= alt; } else p.bRightTrigger = (BYTE)(q.rt * 255); p.bLeftTrigger = (BYTE)(q.lt * 255); if (q.rg > 0.5f) p.wButtons |= rgb;
        if (q.menu) { if (!menuWas) menuWas = shift ? 2 : 1; } else if (menuWas) { pulseB = menuWas == 2 ? XINPUT_GAMEPAD_BACK : XINPUT_GAMEPAD_START; g_menuPress = now; pulse = now + g_qf.QuadPart * 12 / 100; menuWas = 0; } if (now < pulse) p.wButtons |= pulseB;
        float lx = q.lx, ly = q.ly, rx = q.rx, ry = q.ry; static int dp; if (shift) { if (hypotf(rx, ry) > (dp ? 0.35f : 0.6f)) dp = dp ? dp : fabsf(rx) > fabsf(ry) ? (rx > 0 ? XINPUT_GAMEPAD_DPAD_RIGHT : XINPUT_GAMEPAD_DPAD_LEFT) : (ry > 0 ? XINPUT_GAMEPAD_DPAD_UP : XINPUT_GAMEPAD_DPAD_DOWN); else dp = 0; rx = ry = 0; } else dp = 0; p.wButtons |= dp;
        if (fly && g_flyMap) std::swap(lx, rx);                                                                                      // the game has speed and roll on the left stick, yaw and pitch on the right
        if (fly && g_flyInv) ry = -ry; if (fly) { g_sent3[0] = ry; g_sent3[1] = rx; g_sent3[2] = lx; } p.sThumbLX = s16(lx); p.sThumbLY = s16(ly); p.sThumbRX = s16(rx); p.sThumbRY = s16(ry); }
    AcquireSRWLockExclusive(&g_padl); if (memcmp(&p, &g_pad, sizeof p)) { g_pad = p; g_padN++; } ReleaseSRWLockExclusive(&g_padl); g_padAt = now; return ask;
}

// Outlaws asks the newer Windows.Gaming.Input for pads first and falls back to XInput only when that is missing (AvatarVR found the same in Avatar).
// We say "not here" to that one request, so the game uses XInput, which we answer. Real Xbox pads work through XInput too.
static long (WINAPI *o_Ro)(void *, REFIID, void **); static const wchar_t *(WINAPI *p_Raw)(void *, UINT32 *); static std::atomic<int> g_wgi{0};
static long WINAPI h_Ro(void *cls, REFIID iid, void **out) {
    const wchar_t *n = cls && p_Raw ? p_Raw(cls, nullptr) : nullptr;
    if (g_padOn && n && !wcscmp(n, L"Windows.Gaming.Input.Gamepad")) { if (out) *out = nullptr; if (g_wgi++ < 3) logf_("Controller request: Windows.Gaming.Input turned down, the game should use XInput now"); return (long)0x80040154; }
    return o_Ro(cls, iid, out);
}
static void hookPadEarly() {      // before the game looks for controllers
    if (!g_padOn) return; HMODULE c = LoadLibraryW(L"combase.dll"); void *t = c ? (void *)GetProcAddress(c, "RoGetActivationFactory") : nullptr; p_Raw = c ? (decltype(p_Raw))(void *)GetProcAddress(c, "WindowsGetStringRawBuffer") : nullptr;
    MH_STATUS s = t && p_Raw ? MH_CreateHook(t, (void *)h_Ro, (void **)&o_Ro) : MH_ERROR_FUNCTION_NOT_FOUND; if (s == MH_OK) s = MH_EnableHook(t); logf_("Hook on Windows controller lookup: %s", MH_StatusToString(s)); if (!LoadLibraryW(L"xinput1_4.dll")) logf_("xinput1_4.dll did not load");
}
