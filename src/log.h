// Session log. Any thread may call logf_; a separate thread does the writing.
#pragma once
static HANDLE g_log = INVALID_HANDLE_VALUE; static CRITICAL_SECTION g_logcs; static std::string g_logbuf; static LARGE_INTEGER g_qf, g_q0;
static bool g_devMode = false;      // ini dev=1: test options in the menu, pictures and the graphics card trace
static int64_t qpc() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart; }
static double secs(int64_t t) { return double(t - g_q0.QuadPart) / g_qf.QuadPart; }
static void logf_(const char *fmt, ...) __attribute__((format(gnu_printf, 1, 2)));
static void logf_(const char *fmt, ...) {
    char b[2000]; SYSTEMTIME t; GetLocalTime(&t); va_list a;
    int n = snprintf(b, sizeof b, "%02d:%02d:%02d.%03d  ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_start(a, fmt); int m = vsnprintf(b + n, sizeof b - n - 3, fmt, a); va_end(a); if (m < 0) return;
    n = std::min(n + m, (int)sizeof b - 4); b[n] = 0;
    for (char *p = b; (p = strstr(p, "Users")); ) { p += 5; if (*p != '\\' && *p != '/') continue; char *q = ++p; while (*q && *q != '\\' && *q != '/' && *q != '"' && *q != '\r' && *q != '\n') q++; if (q - p < 1) continue; *p = '~'; memmove(p + 1, q, strlen(q) + 1); }      // logs get posted: no Windows user names in them
    n = (int)strlen(b); b[n++] = '\r'; b[n++] = '\n';
    EnterCriticalSection(&g_logcs); if (g_logbuf.size() < 4u << 20) g_logbuf.append(b, n); LeaveCriticalSection(&g_logcs);
}
static void logFlush(bool lastChance = false) {
    std::string s; DWORD w;
    if (lastChance) { if (!TryEnterCriticalSection(&g_logcs)) return; } else EnterCriticalSection(&g_logcs);
    s.swap(g_logbuf);
    if (!s.empty() && g_log != INVALID_HANDLE_VALUE) WriteFile(g_log, s.data(), (DWORD)s.size(), &w, nullptr);
    LeaveCriticalSection(&g_logcs);
}
enum Check { C_LOAD, C_PRESENT, C_CONST, C_TAG, C_EVAL, C_NGX, C_NGXEVAL, C_GPU, C_CAM, C_XR, C_SESSION, C_3D, C_FP, C_PAD, NCHECKS };
static const char *CHECKNAME[NCHECKS] = {"Logger start", "Frame hook", "Camera data (slSetConstants)", "Buffer list (slSetTag)", "Streamline features (slEvaluateFeature)",
    "DLSS create hook", "DLSS run hook", "Graphics card counters", "Camera block", "OpenXR runtime", "Headset session", "3D picture in headset", "First person", "Quest controllers as gamepad"};
static int g_check[NCHECKS];
static void check(Check c, bool ok, const char *fmt, ...) __attribute__((format(gnu_printf, 3, 4)));
static void check(Check c, bool ok, const char *fmt, ...) {
    int s = ok ? 1 : 2; if (g_check[c] == s) return; g_check[c] = s;
    char m[300]; va_list a; va_start(a, fmt); vsnprintf(m, sizeof m, fmt, a); va_end(a); logf_("CHECK %s  %s: %s", ok ? "PASS" : "FAIL", CHECKNAME[c], m);
}
