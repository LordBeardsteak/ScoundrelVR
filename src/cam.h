// Moves the engine's own camera to each eye. The game then culls, lights and draws from there itself.
// Layout knowledge: AvatarVR's notes on this engine, checked against Outlaws 1.0.7.0. Our own code.
#pragma once
struct M4 { float m[16]; }; struct Vec { double x, y, z; };
static Vec operator+(Vec a, Vec b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; } static Vec operator-(Vec a, Vec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; } static Vec operator*(Vec a, double k) { return {a.x * k, a.y * k, a.z * k}; }
static double dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; } static Vec cross(Vec a, Vec b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; } static double len(Vec a) { return sqrt(dot(a, a)); }
struct Quat { double x, y, z, w; }; static Quat qconj(Quat q) { return {-q.x, -q.y, -q.z, q.w}; }
static Quat qmul(Quat a, Quat b) { return {a.w*b.x + a.x*b.w + a.y*b.z - a.z*b.y, a.w*b.y - a.x*b.z + a.y*b.w + a.z*b.x, a.w*b.z + a.x*b.y - a.y*b.x + a.z*b.w, a.w*b.w - a.x*b.x - a.y*b.y - a.z*b.z}; }
static Vec qrot(Quat q, Vec v) { Vec u{q.x, q.y, q.z}, t = cross(u, v) * 2; return v + t * q.w + cross(u, t); }
static M4 mul(const M4 &a, const M4 &b) { M4 r; for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) { double s = 0; for (int k = 0; k < 4; k++) s += (double)a.m[i*4+k] * b.m[k*4+j]; r.m[i*4+j] = (float)s; } return r; }
static M4 inv(const M4 &a) { double s[4][8]; for (int i = 0; i < 4; i++) for (int j = 0; j < 8; j++) s[i][j] = j < 4 ? a.m[i*4+j] : i == j - 4;
    for (int c = 0; c < 4; c++) { int p = c; for (int i = c + 1; i < 4; i++) if (fabs(s[i][c]) > fabs(s[p][c])) p = i; if (fabs(s[p][c]) < 1e-30) return M4{}; for (int j = 0; j < 8; j++) std::swap(s[c][j], s[p][j]); double d = s[c][c]; for (int j = 0; j < 8; j++) s[c][j] /= d;
        for (int i = 0; i < 4; i++) if (i != c) { double f = s[i][c]; for (int j = 0; j < 8; j++) s[i][j] -= f * s[c][j]; } }
    M4 r; for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) r.m[i*4+j] = (float)s[i][j+4]; return r; }
static M4 transp(const M4 &a) { M4 r; for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) r.m[i*4+j] = a.m[j*4+i]; return r; }
static bool finite(const M4 &a) { for (float f : a.m) if (!std::isfinite(f)) return false; return true; }
static bool rigid(const M4 &a) { if (!finite(a) || fabsf(a.m[3]) > 1e-4f || fabsf(a.m[7]) > 1e-4f || fabsf(a.m[11]) > 1e-4f || fabsf(a.m[15] - 1) > 1e-4f) return false;
    for (int i = 0; i < 3; i++) for (int j = i; j < 3; j++) { float d = 0; for (int k = 0; k < 3; k++) d += a.m[i*4+k] * a.m[j*4+k]; if (fabsf(d - (i == j)) > 2e-3f) return false; } return true; }
static bool persp(const M4 &a) { return finite(a) && fabsf(fabsf(a.m[11]) - 1) < 1e-4f && fabsf(a.m[15]) < 1e-4f && a.m[0] > 0.05f && a.m[0] < 40 && fabsf(a.m[5]) > 0.05f && fabsf(a.m[1]) < 1e-4f && fabsf(a.m[4]) < 1e-4f && fabsf(a.m[3]) < 1e-4f && fabsf(a.m[7]) < 1e-4f && fabsf(a.m[12]) < 1e-3f; }
static bool same(const M4 &a, const M4 &b) { for (int i = 0; i < 4; i++) { float w = 1; for (int j = 0; j < 4; j++) w = std::max(w, fabsf(b.m[i*4+j])); for (int j = 0; j < 4; j++) if (!(fabsf(a.m[i*4+j] - b.m[i*4+j]) <= 3e-4f * w)) return false; } return true; }
static bool sameRot(const M4 &a, const M4 &b) { for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) if (fabsf(a.m[i*4+j] - b.m[i*4+j]) > 3e-4f) return false; return true; }
static M4 noT(M4 a) { a.m[12] = a.m[13] = a.m[14] = 0; return a; } static M4 noJ(M4 a) { a.m[8] = a.m[9] = 0; return a; }
static Vec posOf(const M4 &iv) { return {iv.m[12], iv.m[13], iv.m[14]}; } static void setPos(M4 &a, Vec p) { a.m[12] = (float)p.x; a.m[13] = (float)p.y; a.m[14] = (float)p.z; }


struct Pose { Quat q; Vec p; };                                    // OpenXR space, metres
struct Views { Pose eye[2], head; float tan[2][4]; bool ok = false; };   // tan: left, right, up, down, all positive outward
struct Entry { uint64_t seq = 0, pair = 0; int eye = 0; Views v; bool stereo = false, both = false; M4 iv, iv2; bool alt = false; float t[2][4]; float m[4]; uint32_t at = 0; bool confirmed = false; };
static SRWLOCK g_cam = SRWLOCK_INIT; constexpr int NE = 16; static Entry g_ent[NE]; static uint64_t g_seq = 0; static Views g_views; static Pose g_origin{{0,0,0,1},{}}; static bool g_needOrigin = true;
static std::atomic<bool> g_want3D{true}, g_kay{false}, g_level{true}, g_xrLive{false}, g_native{false}, g_engOk{false}; static std::atomic<float> g_scale{1.0f}; static std::atomic<uint32_t> g_nNew{0}, g_nBuild{0}, g_nOther{0}, g_nCut{0}, g_nPrev{0};
static Pose recentred(Pose a) { Quat i = qconj(g_origin.q); return {qmul(i, a.q), qrot(i, a.p - g_origin.p)}; }

// Game camera (rows: right, up, forward, position; Y is up in this world) -> eye camera
static M4 eyeWorld(M4 iv, Pose e, bool tied = false) {      // tied: keep every tilt, for the cockpit
    if (g_level && !tied) { Vec r{iv.m[0], iv.m[1], iv.m[2]}, u{iv.m[4], iv.m[5], iv.m[6]}, f{iv.m[8], iv.m[9], iv.m[10]}, w{0, 1, 0}; double hd = dot(cross(r, u), f) < 0 ? -1 : 1; r = r - w * dot(r, w);
        if (len(r) > 0.3) { r = r * (1 / len(r)); Vec g = cross(r, w) * hd, row[3] = {r, w, g}; for (int i = 0; i < 3; i++) { iv.m[i*4] = (float)row[i].x; iv.m[i*4+1] = (float)row[i].y; iv.m[i*4+2] = (float)row[i].z; } } }
    double k = g_scale; Quat q{-e.q.x, -e.q.y, e.q.z, e.q.w}; Vec p{e.p.x * k, e.p.y * k, -e.p.z * k}; M4 E{}; Vec ex[3] = {{1,0,0},{0,1,0},{0,0,1}};
    for (int i = 0; i < 3; i++) { Vec a = qrot(q, ex[i]); E.m[i*4] = (float)a.x; E.m[i*4+1] = (float)a.y; E.m[i*4+2] = (float)a.z; } setPos(E, p); E.m[15] = 1; return mul(E, iv);
}
// Lens that covers the headset's view at the picture's shape. t: tangents really drawn (left, right, up, down)
struct Lens { float fov, aspect, off[2], t[4]; };
// Both eyes get the same shape, so the game's flat menus, HUD and small 3D windows land in the same place in each eye.
// toe: small inward shift that puts them at the chosen distance instead of infinitely far away
static std::atomic<int> g_hist{0}; static std::atomic<bool> g_sym{true}; static std::atomic<float> g_hudDist{3.0f};
static Lens lensFor(const float *h, float aspect, int eye, double ipd) {
    double hh = (h[0] + h[1]) / 2, cx = (h[1] - h[0]) / 2; if (g_sym) { cx = g_hist == 2 ? (eye ? -1 : 1) * ipd / 2 / g_hudDist : 0; hh = std::max(h[0] + cx, h[1] - cx); } double hv = (h[2] + h[3]) / 2, cy = (h[2] - h[3]) / 2, th = std::max(hh, aspect * hv), tv = th / aspect; Lens l;
    l.fov = (float)(2 * atan(th)); l.aspect = aspect; l.off[0] = (float)(-cx / th); l.off[1] = (float)(-cy / tv); l.t[0] = (float)(th - cx); l.t[1] = (float)(th + cx); l.t[2] = (float)(tv + cy); l.t[3] = (float)(tv - cy); return l;
}
// ---- engine functions. Checked byte by byte before use; one mismatch and the camera stays untouched
struct Fn { const char *name; uintptr_t rva; const char *sig; void *p; };
enum { F_START, F_BUILD, F_COPY, F_MAT, F_FOV, F_ASPECT, F_OFFSET, F_DESC, NCORE, F_HIDE = NCORE, F_BONE, F_NEAR, F_BARS, F_BARSET, F_TIMER, F_VIS, F_MUZ, F_GRAPH, F_ENTDIRTY, F_ISPLAYER, F_WEPUPD, F_DERIVED, F_DOF, F_HELD, F_SHIP, F_REG, F_VTYPE, F_VGET, F_HIDDEN, F_UIWALK, F_UIFLUSH, F_UIPLACE, F_HUDRECT, F_SAFE, F_MARG, F_PHYS, F_PHYSPRE, F_PHYSPOST, F_FEWAIT, F_FELOAD, F_FESTAGE, F_FENEXT, F_SPAWN, F_SETMAT, F_UNREF, F_STREAM, F_ADD, F_REMOVE, F_INSERT, F_SHOW, F_HOLD, F_TONE, NF };
static Fn g_fn[NF] = {
    {"StartFrame", 0x1CDE560, "40 53 57 41 54 41 55 48 83 EC 28 48 8B D9", nullptr}, {"CameraBuild", 0x1CFCF20, "48 89 54 24 10 48 89 4C 24 08 55 57 48 8D AC 24 68 DD FF FF", nullptr},
    {"CameraCopy", 0xA34DD0, "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 20 48 8B F2", nullptr}, {"SetMatrix", 0xA53F20, "40 53 48 83 EC 40 C5 F8 10 02 C5 F8 C2 09 00", nullptr},
    {"SetFov", 0xA53E70, "C5 F8 2E 89 00 01 00 00 74 12", nullptr}, {"SetAspect", 0xA53D40, "C5 F8 2E 89 04 01 00 00 74 12", nullptr}, {"SetOffset", 0xA54000, "C5 FA 10 0A C5 F8 2E 89 08 01 00 00", nullptr},
    {"SetCameras", 0xA53D60, "48 89 5C 24 08 57 48 83 EC 20 49 8B D8 48 8B F9", nullptr},
    // optional: first person. The first one's bytes include the two addresses of the player list, so a match proves those too
    {"HideUpdate", 0x2F21310, "40 53 56 57 41 54 41 56 48 83 EC 70 48 8B 05 D5 0D 8B 06 48 8B F9 44 8B 05 13 72 B4 05", nullptr}, {"BoneMatrix", 0x3303DA0, "48 89 5C 24 08 48 89 6C 24 18 48 89 74 24 20 57 48 81 EC 20 01 00 00 49 8B F1", nullptr},
    // optional: nearest visible distance, and the game's own "keep 21:9" option. The bytes of the last two include the addresses of the option, applied and wanted
    {"SetNearFar", 0xA54330, "C5 F8 2E 89 F8 00 00 00 75 0A C5 F8 2E 91 FC 00 00 00 74 1A", nullptr}, {"BarsOption", 0x366F820, "0F B6 05 ED 82 40 05 C3", nullptr}, {"BarsSetter", 0x3822F70, "0F B6 15 5B F6 FA 05 80 3D 8B 4F 25 05 00", nullptr},
    {"FrameTimer", 0xD192E0, "48 89 5C 24 10 48 89 74 24 18 57 48 83 EC 60 C5 F8 29 74 24 50 48 8B D9 C5 F8 29 7C 24 40", nullptr},
    // optional: held weapon. Its per-frame update, its muzzle lookup, the engine's object rebuild and its "moved" mark, and "is this the player"
    {"WeaponVisual", 0x4A89AF0, "48 89 5C 24 18 48 89 6C 24 20 56 57 41 54 41 56 41 57 48 81 EC 80 00 00 00 0F B6 84 24 10 01 00", nullptr}, {"WeaponMuzzle", 0x494DFF0, "48 89 5C 24 10 56 48 83 EC 60 48 8B DA 48 8B F1", nullptr},
    {"ObjectRebuild", 0x4E3740, "48 8B C4 89 50 10 53 55 56 41 55 48 83 EC 48 48 8B D9 45 0F B6 E9", nullptr}, {"ObjectMoved", 0x460870, "40 53 48 83 EC 70 C5 FA 10 81 70 01 00 00", nullptr}, {"IsPlayer", 0x2602B20, "40 53 48 83 EC 20 33 D2 48 8B D9 E8 D0 07 00 00 84 C0", nullptr},
    // optional: the weapon's own update, which decides where a shot goes; a camera's worked-out frustum; "does depth of field run"
    {"WeaponUpdate", 0x4A97DC0, "4C 8B DC 55 49 8D AB 08 FD FF FF 48 81 EC F0 03 00 00 48 8B 05 3F 7B 05 04", nullptr}, {"CameraDerived", 0xA43A00, "40 55 56 48 8D AC 24 A8 FA FF FF 48 81 EC 58 06 00 00 8B 81 D4 03 00 00", nullptr},
    {"DepthOfField", 0x19272A0, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 48 89 7C 24 20 41 56 80 B9 B5 04 00 00 00", nullptr},
    // optional: runs while the player holds a weapon, and counts down to putting it away by itself
    {"WeaponHeld", 0x332CA10, "48 8B C4 48 89 50 10 57 41 54 48 81 EC 88 00 00 00 48 89 58 20 4D 8B E0", nullptr},
    // optional: the spaceship camera's own update, and the three steps from a game agent to its visible object
    {"ShipCamera", 0x440E010, "4C 8B DC 55 53 49 8D AB 18 FE FF FF 48 81 EC D8 02 00 00 48 8B 05 EE 18 6E 04", nullptr}, {"AgentRegistry", 0x2547FF0, "48 8B 05 01 A1 28 07 48 8B 80 E8 00 00 00 48 8B 80 D8 00 00 00 C3", nullptr},
    {"VisualType", 0x21F9190, "48 83 EC 28 65 48 8B 04 25 58 00 00 00 8B 0D FD 2D 74 07 BA E4 20 00 00", nullptr}, {"AgentPart", 0x21DC400, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 20 48 8B 41 08 49 8B F0", nullptr},
    // optional: the HUD (see hud.h)
    {"PlayerHidden", 0x366FC60, "83 B9 A4 02 00 00 00 0F 9F C0 C3", nullptr}, {"UiWalk", 0x1C60ED0, "48 89 6C 24 18 56 57 41 57 48 83 EC 30 48 8B E9 49 8B F1 48 8B CA 4D 8B F8 48 8B FA", nullptr}, {"UiFlush", 0x1C60F70, "4C 89 4C 24 20 48 89 4C 24 08 55 41 57 48 8D AC 24 C8 FE FF FF 48 81 EC 38 02 00 00", nullptr}, {"UiPlace", 0x1C86BE0, "48 8B C4 53 48 81 EC 90 00 00 00 80 B9 81 01 00 00 00 48 8B D9 0F 85 02 02 00 00 80", nullptr}, {"HudRect", 0x4ABA400, "48 89 5C 24 08 57 48 83 EC 40 48 8B 05 7F 90 E0 04 48 8B FA 48 8B D9 48 85 C0 74 19 48 8B", nullptr}, {"SafeRect", 0x4ABF430, "C4 C1 78 10 80 64 02 00 00 C5 F8 11 02 48 8B C2 C3", nullptr}, {"UiMargins", 0x2EE7340, "40 53 48 83 EC 50 48 8B 01 48 8D 54 24 38 48 89 6C 24 60 48 89 74 24 68 48 89 7C 24 70 48 8B F9 FF 50 20 8B 6C 24 40 2B 6C 24 38 8B 74", nullptr},
    // optional: physics (phys.h) and the start screens (start.h)
    {"PhysicsUpdate", 0x5E0660, "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 48 89 7C 24 20 41 56 48 83 EC 40", nullptr}, {"PhysicsBefore", 0x1074590, "48 89 5C 24 20 56 48 83 EC 30 4C 8B 89 A8 00 00 00 33 DB C5 F8 29 74 24 20 48", nullptr}, {"PhysicsAfter", 0x1074670, "48 89 5C 24 20 56 48 83 EC 30 4C 8B 89 B8 00 00 00 33 DB C5 F8 29 74 24 20 48", nullptr},
    {"StageWaiting", 0x30D4E70, "48 83 EC 28 4C 8B 42 20 4D 85 C0 74 20 41 8B 40 1C 25 FF FF 00 10 83 F8 01 74", nullptr}, {"StageCanLoad", 0x30D4A20, "40 53 48 83 EC 20 48 8B 5A 20 48 85 DB 74 1F 8B 43 1C 25 FF FF 00 10 83 F8 01", nullptr}, {"StageNow", 0x30D4AB0, "48 89 5C 24 20 55 48 83 EC 20 48 8B 5A 20 48 85 DB 74 1F 8B 43 1C 25 FF FF 00", nullptr}, {"StageNext", 0x311D0C0, "E9 2B F3 C0 14", nullptr},
    // optional: the ship's inside (room.h)
    {"SpawnProp", 0x3AFBA0, "48 89 6C 24 08 48 89 74 24 10 57 48 83 EC 50 48 8B F2 C6 44 24 30 01 48 8B E9 49 8B", nullptr}, {"SetObjMatrix", 0x4D3810, "C5 F8 10 02 C5 F8 C2 89 70 01 00 00 00 C5 F8 50 C1 83 F8 0F 75 45 C5 F8 10 81 80 01", nullptr}, {"Release", 0xC6D840, "40 53 48 83 EC 20 8B 41 08 48 8D 51 08 48 8B D9 83 F8 01 74 12 44 8D 40 FF F0 44 0F", nullptr}, {"StreamIn", 0x439A60, "44 89 4C 24 20 48 89 4C 24 08 53 55 57 41 54 41 56 41 57 48 83 EC 38 48 8B B9 18 02", nullptr}, {"SceneAdd", 0x1C57300, "48 89 5C 24 08 57 48 83 EC 20 48 8B F9 48 89 8A 90 02 00 00 48 8B 89 20 92 00 00 48", nullptr}, {"SceneRemove", 0x1CB8D30, "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 20 48 8B 99 20 92 00 00 48 8B F1 48 8B FA", nullptr}, {"GridInsert", 0x5419B0, "48 89 5C 24 10 48 89 6C 24 18 48 89 74 24 20 57 48 83 EC 20 C5 FA 10 82 F8 02 00 00", nullptr}, {"ObjectShow", 0x3C62E0, "48 89 74 24 20 57 48 83 EC 20 44 0F B6 81 84 00 00 00 0F B6 F2 48 8B F9 41 F6 C0 10", nullptr},
    // optional: the last step of a picture, and the function that makes a texture for it (apart.h)
    {"HoldTexture", 0x1A34660, "48 89 54 24 10 55 53 56 57 41 54 41 55 41 56 48 8B EC 48 83 EC 70 4C 8B 15 BB 27 AA 07 45 33 F6 44 38 71 03", nullptr}, {"ToneMap", 0x1912F40, "48 8B C4 44 89 48 20 4C 89 40 18 48 89 50 10 48 89 48 08 55 53 48 8D A8 A8 FA FF FF 48 81 EC 68 06 00 00", nullptr}};
typedef uintptr_t (*Call4)(void *, void *, void *, void *); static Call4 o_Start, o_Build; static void *(*o_Desc)(void *, const void *, const void *);
static void *eCopy(void *d, const void *s) { return ((void *(*)(void *, const void *))g_fn[F_COPY].p)(d, s); } static void eMat(void *d, const M4 &m) { alignas(16) M4 t = m; ((void (*)(void *, const void *))g_fn[F_MAT].p)(d, &t); }
static void eFov(void *d, float v) { ((void (*)(void *, float))g_fn[F_FOV].p)(d, v); } static void eAspect(void *d, float v) { ((void (*)(void *, float))g_fn[F_ASPECT].p)(d, v); } static void eOff(void *d, const float *v) { ((void (*)(void *, const float *))g_fn[F_OFFSET].p)(d, v); }
static void eNear(void *d, float n) { if (g_fn[F_NEAR].p) ((void (*)(void *, float, float))g_fn[F_NEAR].p)(d, n, *(float *)((uint8_t *)d + 0xFC)); }
static std::atomic<float> g_fpNear{0.18f}, g_nearBare{0.02f};      // nearest visible distance: with Kay's body on (it hides her hair), and without her body, where nothing needs hiding and the gun can come close
 static volatile uint8_t *g_barsNow, *g_barsWant; static std::atomic<bool> g_noBars{true};
constexpr int CAM = 0x10, ACTIVE = 0x25, MAIN = 0x27, VID = 0x20, MODE = 0x174C, PREV = 0x120, CRECT = 0x254, CRECT2 = 0x264, OUTSZ = 0x274, DIRTY = 0x3D4, EYES = 0x280, CAMSZ = 0xC00, CAMRG = 0xC00;
template <class T> static T &at(void *p, int o) { return *(T *)((uint8_t *)p + o); }
struct Priv { void *view = nullptr; uint8_t *cam = nullptr, *base = nullptr; int i = 0; void *game = nullptr; bool in = false; }; static Priv g_priv[8]; static int g_nPriv = 0;
static struct { bool on = false; int n = 0; M4 prev[2]; Lens l[2]; } g_nat;        // native two-eye build in progress (game thread)
static std::atomic<int> g_fullPic{1}; static std::atomic<uint32_t> g_mainW{0}, g_mainH{0};

static void *h_Desc(void *cam, const void *d, const void *prev) {   // during a native build, give each eye its own previous camera
    if (!g_nat.on) return o_Desc(cam, d, prev); int i = g_nat.n++; if (i < 1 || i > 2) return o_Desc(cam, d, prev); alignas(16) uint8_t p[0x120]; memcpy(p, prev, sizeof p); Lens &l = g_nat.l[i - 1]; eMat(p, g_nat.prev[i - 1]); eFov(p, l.fov); eAspect(p, l.aspect); eOff(p, l.off); g_nPrev++; return o_Desc(cam, d, p);
}
// ---- first person: where is Kay's head? Asked on the game's own thread, right after it has updated its camera
static std::atomic<int> g_fpMode{0}; static std::atomic<bool> g_fpOk{false}; static std::atomic<float> g_fpFwd{0.10f}, g_fpUp{0.08f}, g_fpRight{0}; static void **g_pMgr; static uint32_t *g_pIdx; static std::atomic<uint32_t> g_nHead{0}, g_nNoHead{0};
static struct { Vec rel{}, eyes{}; int64_t at = 0; } g_fp; static uint8_t *g_hidden;             // rel: head minus game camera
static const char *BONES[] = {"c_head", "Head", "head", "PlayerHead", "HEAD", "Head_M", "b_head", "c_neck", "Neck", "neck", "PlayerSpine3", "PlayerNeck"};
static uint8_t *playerObj() { if (!g_pMgr || !*g_pMgr) return nullptr; auto **a = at<uint8_t **>(*g_pMgr, 0xD08); return a ? a[*g_pIdx] : nullptr; }
static void hideKay(bool want) {      // the game's own "camera is too close" counter on the player
    uint8_t *p = playerObj(); if (g_hidden && g_hidden != p) { logf_("Player object changed"); g_hidden = nullptr; } if (!p) return;
    if (want && !g_hidden) { InterlockedIncrement((volatile LONG *)(p + 0x2A4)); g_hidden = p; logf_("Kay hidden for first person"); } else if (!want && g_hidden) { InterlockedDecrement((volatile LONG *)(p + 0x2A4)); g_hidden = nullptr; logf_("Kay shown again"); } }
static Vec v3(void *p, int o) { float *f = &at<float>(p, o); return {f[0], f[1], f[2]}; }
static uintptr_t (*o_Hide)(void *);
// ---- both eyes at the same moment. The engine has one clock, with its own pause switch and speed. We let the world move on by two frames' worth
// before the left eye and hold it for the right eye, so on average it runs at normal speed.
static std::atomic<bool> g_pairs{true}, g_pairOk{false}, g_frozen{false}, g_clockStop{false}; static std::atomic<uint32_t> g_tick{0}, g_off{0}, g_nPair{0}; static std::atomic<float> g_mvA{0}, g_mvB{0}; static Vec g_pv{}, g_hd{};
#include "osr.h"
static bool altLive() { return altWant() && g_pairs && g_pairOk && g_want3D && g_xrLive && !g_native; }      // one eye per picture: the game's clock runs normally, every picture is a new moment, the eyes take turns (osr.h makes the other one)
static bool pairing() { return g_pairs && g_pairOk && g_want3D && g_xrLive && !g_native && !altWant(); }
static void (*o_Timer)(void *);
// The engine also publishes the REAL time of the frame, and much of the game moves by that one, so it gets the same treatment. Test8's log showed people moving equally in both halves without this.
static double *g_realDt, *g_realSum; static int *g_realMs; static std::atomic<bool> g_holdReal{true}; static std::atomic<float> g_dtA{0}, g_dtB{0};
static void holdReal(bool first) { if (!g_realDt) return; double d = *g_realDt; if (d <= 0) return; if (g_holdReal) { double n = first ? std::max(0.001, 2 * d - 0.001) : 0.001; *g_realDt = n; *g_realSum += n - d; *g_realMs = (int)(*g_realSum * 1000 + 0.5); } auto &m = first ? g_dtA : g_dtB; m = m * 0.98f + 0.02f * (float)(*g_realDt * 1000); }
static void roomTick(); static M4 g_shipEyeM; static uint32_t g_shipEyeTick = 0;      // the left eye in the cockpit, for the test piece (room.h). Game thread only
static void h_Timer(void *t) {
    roomTick();
    uint32_t n = ++g_tick; uint8_t &stop = at<uint8_t>(t, 0x48); float &speed = at<float>(t, 0x4C); bool was = stop || at<uint8_t>(t, 0x7C); g_clockStop = was; if (was || !pairing()) { o_Timer(t); return; }
    if (n & 1) { double d = 0; for (int i = 0; i < 7; i++) d += at<double>(t, i * 8); d /= 7; float s = speed; speed = s * (float)(2 - 0.001 / std::clamp(d, 0.004, 0.1)); o_Timer(t); speed = s; holdReal(true); }      // the engine never steps by less than 1 ms, so take that off here
    else { uint8_t s = stop; stop = 1; o_Timer(t); stop = s; holdReal(false); }
}
#include "gun.h"
#include "see.h"
#include "ship.h"
#include "ride.h"
#include "phys.h"
#include "start.h"
#include "room.h"
#include "hud.h"
#include "apart.h"
// ---- where the eyes go in first person. Nothing here depends on the game's own camera: that one swings, shifts to the shoulder and changes lens
// whenever a weapon is drawn, aimed or lowered. The eyes stand on the spot Kay's feet are, at a height that only changes with her stance.
static struct { bool have = false, feet = false; Vec h{}, raw{}, eye{}; double y = 0, vy = 0, sy = 0; int64_t last = 0, off = 0, moving = 0; float hMin = 9, hMax = -9, eMin = 9, eMax = -9; int moves = 0; } g_stand;
static Vec eyeStep(Vec hd, Vec pv, uint8_t *agent, int64_t now, bool body, bool hold) {      // hold: right-eye half of a pair, the world stands still
    auto &q = g_stand; if (hold && q.have && now - q.last < g_qf.QuadPart / 4) return q.eye; double dt = double(now - q.last) / g_qf.QuadPart; q.last = now;
    M4 a; Vec ft = pv - Vec{0, 1.55, 0}; q.feet = agent && peek(agent + 0x40, a.m, 64) && unit(a) && fabs(posOf(a).x - pv.x) < 2 && fabs(posOf(a).z - pv.z) < 2 && pv.y - posOf(a).y > -0.5 && pv.y - posOf(a).y < 3; if (q.feet) ft = posOf(a); Vec raw = hd - ft; double up = pv.y - ft.y;
    if (!q.have || dt > 0.5 || len(raw - q.raw) > 1 || fabs(ft.y - q.y) > 1.5) { q.have = true; q.y = ft.y; q.vy = 0; q.h = raw; if (!body) q.h.x = q.h.z = 0; q.raw = raw; q.sy = up; q.off = q.moving = 0; } else {
        double k = 1 - exp(-dt / 0.12), p = q.y + q.vy * dt, e0 = ft.y - p; q.y = p + k * e0; q.vy = std::clamp(q.vy + k * k / (2 - k) * e0 / dt, -30.0, 30.0); if (fabs(e0) > 0.25) { q.y = ft.y; q.vy = 0; }           // stairs become a ramp, slopes and falls are followed without lag
        q.raw = q.raw + (raw - q.raw) * (1 - exp(-dt / 0.06)); double e = q.raw.y - q.h.y; bool stance = fabs(up - q.sy) > 0.2;
        if (!q.moving) { if (fabs(e) < 0.22) q.off = 0; else if (!q.off) q.off = now; if (fabs(e) > 0.12 && stance) q.moving = now; else if (q.off && now - q.off > g_qf.QuadPart / 4) q.moving = now; else if (fabs(e) > 0.12) q.h.y += std::clamp(e, -0.01, 0.01) * dt; if (q.moving) q.moves++; }
        if (q.moving) { q.h.y += e * (1 - exp(-dt / 0.13)); if (fabs(e) < 0.03 && now - q.moving > g_qf.QuadPart / 4) { q.moving = q.off = 0; q.sy = up; } }
        double room = body ? 0.12 : 0.25; Vec g{q.raw.x - q.h.x, 0, q.raw.z - q.h.z}; double gl = len(g); if (gl > room) q.h = q.h + g * ((gl - room) / gl * (1 - exp(-dt / 0.25))); }
    q.hMin = std::min(q.hMin, (float)raw.y); q.hMax = std::max(q.hMax, (float)raw.y); q.eMin = std::min(q.eMin, (float)q.h.y); q.eMax = std::max(q.eMax, (float)q.h.y);
    return q.eye = {ft.x + q.h.x, q.y + q.h.y, ft.z + q.h.z};
}
// The same switch also turns the game's camera by about a degree. Small turns that no stick asked for are taken out again, up to 3 degrees, and given back unseen while you turn.
static std::atomic<bool> g_steady{true}; static std::atomic<int64_t> g_stickAt{0}; static double g_yawFix = 0; static float g_yawTaken = 0;
static double yawFix(double yaw, int64_t now, int64_t stick) {
    static double last; static int64_t at_; double dt = double(now - at_) / g_qf.QuadPart, d = remainder(yaw - last, 6.283185307179586); last = yaw; at_ = now; if (!g_steady) return g_yawFix = 0; if (dt > 0.3 || dt < 1e-5) return g_yawFix; const double cap = 3 / 57.3;
    if (now - stick < g_qf.QuadPart * 35 / 100) { double b = 0.15 * fabs(d); g_yawFix = fabs(g_yawFix) <= b ? 0 : g_yawFix - (g_yawFix > 0 ? b : -b); } else if (fabs(d) / dt < 15 / 57.3 && fabs(g_yawFix + d) <= cap) { g_yawFix += d; g_yawTaken += (float)fabs(d); } return g_yawFix; }
static void turn(M4 &m, double a) { double c = cos(a), s = sin(a); for (int i = 0; i < 3; i++) { double x = m.m[i*4], z = m.m[i*4+2]; m.m[i*4] = (float)(x * c - z * s); m.m[i*4+2] = (float)(z * c + x * s); } }
static bool rideHead(void *cam, uint8_t *e, M4 &m) { static int bone = -1; static int64_t retry; alignas(16) char nm[16]; auto ask = [&](int i) { memset(nm, 0, 16); strcpy(nm, BONES[i]); return ((bool (*)(void *, void *, const char *, float *))g_fn[F_BONE].p)(cam, e, nm, m.m); };
    if (bone >= 0 && ask(bone)) return true; int64_t now = qpc(); if (now < retry) return false; retry = now + g_qf.QuadPart; for (int i = 0; i < (int)(sizeof BONES / sizeof *BONES); i++) if (ask(i)) { bone = i; return true; } return false; }
static uintptr_t h_Hide(void *cm) {
    uintptr_t r = o_Hide(cm); uint8_t *h = at<uint8_t *>(cm, 0x1E8), *cam = h ? at<uint8_t *>(h, 0x128) : nullptr; bool third = cam && ((bool (*)(void *))(*(void ***)cam)[6])(cam);
    if (third) { Vec cp = v3(cam, 0x70), pv = v3(cam, 0x748); uint8_t *e = at<uint8_t *>(cam, 0x8F0); e = e ? at<uint8_t *>(e, 0x28) : nullptr; static int bone = -1; static int64_t retry; static int said; M4 m{}; bool ok = false; int64_t now = qpc(); alignas(16) char nm[16];
        auto ask = [&](int i) { memset(nm, 0, 16); strcpy(nm, BONES[i]); return ((bool (*)(void *, void *, const char *, float *))g_fn[F_BONE].p)(cam, e, nm, m.m); };
        if (e && bone >= 0) ok = ask(bone); if (e && !ok && now > retry) { retry = now + g_qf.QuadPart; for (int i = 0; i < (int)(sizeof BONES / sizeof *BONES) && !ok; i++) if (ask(i)) { ok = true; if (i != bone) { bone = i; logf_("Kay's head bone is \"%s\"", BONES[i]); } } if (!ok && said++ < 5) logf_("No head bone found on this body, using the camera's pivot"); }
        Vec hd = ok ? posOf(m) : pv; if (len(hd - pv) > 3) { ok = false; hd = pv; } (ok ? g_nHead : g_nNoHead)++; g_kay = len(pv) > 5;
        static M4 lm; static int64_t moved; if (!ok || memcmp(&lm, &m, sizeof m)) { lm = m; moved = now; } g_frozen = now - moved > g_qf.QuadPart * 3 / 10; g_pv = pv;
        Vec eyes = eyeStep(hd, pv, e, now, g_fpMode != 2, pairing() && !((g_tick + g_off) & 1));
        AcquireSRWLockExclusive(&g_cam); g_fp.rel = eyes - cp; g_fp.eyes = eyes; g_fp.at = now; Vec rl = g_fp.rel; ReleaseSRWLockExclusive(&g_cam); g_hd = hd;
        if (g_haveBase) { M4 bc = g_baseCam; Vec f{bc.m[8], 0, bc.m[10]}; double fl = len(f); if (g_nPriv && g_priv[0].game && len(posOf(*(M4 *)g_priv[0].game) - cp) < 0.02 && rigid(*(M4 *)g_priv[0].game)) { M4 gm = *(M4 *)g_priv[0].game; turn(gm, g_yawFix); AcquireSRWLockExclusive(&g_cam); memcpy(g_baseCam.m, gm.m, 48); ReleaseSRWLockExclusive(&g_cam); }
            if (fl > 0.05) rl = rl + f * (g_fpFwd / fl) + Vec{f.z, 0, -f.x} * (g_fpRight / fl); rl.y += g_fpUp; gunStep(cp + rl, pairing() && !((g_tick + g_off) & 1)); gunPush(); }
        static int64_t next; static int lines; if (now > next && lines < 400) { next = now + 5 * g_qf.QuadPart; lines++; uint8_t *ps = at<uint8_t *>(cam, 0xE0); logf_("  Kay: head %.2f %.2f %.2f, pivot %.2f %.2f %.2f, game camera %.2f %.2f %.2f, preset distance %.2f, pivot offset %.2f %.2f %.2f", hd.x, hd.y, hd.z, pv.x, pv.y, pv.z, cp.x, cp.y, cp.z, ps ? at<float>(ps, 0xF4) : -1, ps ? at<float>(ps, 0x488) : 0, ps ? at<float>(ps, 0x48C) : 0, ps ? at<float>(ps, 0x490) : 0);
            auto &q = g_stand; logf_("  eyes: %.2f m above her %s, moved %.0f mm up or down in the last seconds while the animated head moved %.0f mm, stance changes %d", q.h.y, q.feet ? "feet" : "guessed feet", (q.eMax - q.eMin) * 1000, (q.hMax - q.hMin) * 1000, q.moves); q.eMin = q.hMin = 9; q.eMax = q.hMax = -9; q.moves = 0; } }
    bool ride = cam && !third && ((bool (*)(void *))(*(void ***)cam)[7])(cam); static bool rideGun; if (ride) { rideStep(cam, [&](uint8_t *e, M4 &m) { return rideHead(cam, e, m); }); M4 b; if (g_haveBase && rideCam(b)) { AcquireSRWLockExclusive(&g_cam); memcpy(g_baseCam.m, b.m, 48); ReleaseSRWLockExclusive(&g_cam); gunStep(posOf(b), pairing() && !((g_tick + g_off) & 1)); gunPush(); rideGun = true; } else if (rideGun) { rideGun = false; g_gunHave = false; } }
    hideKay((third || (ride && rideOn())) && g_fpMode == 2 && g_want3D && g_xrLive); return r;
}
static bool isMain(void *v) { return g_haveConst ? at<uint32_t>(v, VID) == g_constView : at<uint8_t>(v, MAIN) != 0; }
static void noteView(void *v) {
    static struct { void *v; uint32_t id, w, h; uint8_t m; } seen[24]; static int n; void *c = at<void *>(v, CAM); if (!c) return; uint32_t id = at<uint32_t>(v, VID), w = at<int>(c, CRECT + 8) - at<int>(c, CRECT), h = at<int>(c, CRECT + 12) - at<int>(c, CRECT + 4); uint8_t m = at<uint8_t>(v, MAIN); int i = 0; for (; i < n; i++) if (seen[i].v == v) break; if (i == 24) return;
    if (i < n && seen[i].id == id && seen[i].w == w && seen[i].h == h && seen[i].m == m) return; seen[i] = {v, id, w, h, m}; if (i == n) n++; static std::map<uint32_t, int> said; if (said[id]++ < 6) logf_("Engine view %u: picture %ux%u at %d,%d, output %ux%u, main flag %d, stereo mode %u, lens %.1f degrees", id, w, h, at<int>(c, CRECT), at<int>(c, CRECT + 4), at<uint32_t>(c, OUTSZ), at<uint32_t>(c, OUTSZ + 4), m, at<uint32_t>(v, MODE), at<float>(c, 0x100) * 57.2958);
}
static uintptr_t h_Build(void *v, void *a, void *b, void *d) {
    if (!v || !at<uint8_t>(v, 0x24)) return o_Build(v, a, b, d); g_nBuild++; noteView(v); void *gc = at<void *>(v, CAM); bool main = gc && isMain(v), nat = main && g_native && g_want3D && g_xrLive;
    if (main && at<uint32_t>(v, MODE) != (nat ? 2u : 0u)) { logf_("Engine stereo mode on view %u: %u -> %u", at<uint32_t>(v, VID), at<uint32_t>(v, MODE), nat ? 2 : 0); at<uint32_t>(v, MODE) = nat ? 2 : 0; }
    if (main && g_rdGame.load()) g_rdGame = nullptr; if (main && (!g_want3D || !g_xrLive)) g_gcKnown = nullptr; if (!main || !g_want3D || !g_xrLive) { g_nOther += !main; return o_Build(v, a, b, d); }
    AcquireSRWLockExclusive(&g_cam); Views vw = g_views; if (vw.ok && g_needOrigin) { Vec f = qrot(vw.head.q, {0, 0, -1}); double y = atan2(-f.x, -f.z); g_origin = {{0, sin(y / 2), 0, cos(y / 2)}, vw.head.p}; g_needOrigin = false; logf_("Recentred on the headset"); } Pose rp[2] = {recentred(vw.eye[0]), recentred(vw.eye[1])}; ReleaseSRWLockExclusive(&g_cam);
    if (!vw.ok) return o_Build(v, a, b, d);
    // pairs: which half is this? Learned from Kay: she only moves in the first half
    static struct { M4 cur; Views vw; Pose rp[2]; uint32_t tick; uint64_t id; } pr; bool pairs = pairing(); uint32_t tk = g_tick;
    bool second = pairs && !((tk + g_off) & 1), join = second && pr.id && pr.tick + 1 == tk;
    if (pairs && !rideOrder(second)) { static Vec lp; static float A, B; M4 sm; bool fly = shipNow(sm); Vec at_ = fly ? posOf(sm) : g_hd; double mv = len(at_ - lp) / (fly ? 40 : 1); lp = at_; if (mv < 1) { (second ? B : A) += (float)mv; } (second ? g_mvB : g_mvA) = second ? B : A; static bool settled; if (A + B > (settled ? 5.0f : 1.0f)) { if (B > (settled ? 3 : 2) * A) { g_off = g_off ^ 1; logf_("Eye pairs: halves swapped, %s moved %.2f in the wrong half and %.2f in the right one", fly ? "the ship" : "Kay", B, A); } settled = true; A = B = 0; } }
    if (join) { vw = pr.vw; rp[0] = pr.rp[0]; rp[1] = pr.rp[1]; }
    Priv *p = nullptr; for (int i = 0; i < g_nPriv; i++) if (g_priv[i].view == v) p = &g_priv[i]; if (!p) { if (g_nPriv == 8) return o_Build(v, a, b, d); p = &g_priv[g_nPriv++]; p->view = v; p->base = p->cam = (uint8_t *)_aligned_malloc(CAMRG * 8, 64); memset(p->base, 0, CAMRG * 8); }
    if (p->in) { gc = p->game; at<void *>(v, CAM) = gc; } if (g_steadyCam) { uint8_t *o = p->cam; p->i = (p->i + 1) & 7; p->cam = p->base + p->i * CAMRG; memcpy(p->cam, o, CAMSZ); at<uint32_t>(p->cam, DIRTY) = 1; } uint8_t *c = p->cam; eCopy(c, gc); M4 cur, prv; memcpy(cur.m, gc, 64); memcpy(prv.m, (uint8_t *)gc + PREV, 64);
    int W = at<int>(c, OUTSZ), H = at<int>(c, OUTSZ + 4); if (g_fullPic && W > 200 && H > 200) for (int o : {CRECT, CRECT2}) { at<int>(c, o) = at<int>(c, o + 4) = 0; at<int>(c, o + 8) = W; at<int>(c, o + 12) = H; } W = at<int>(c, CRECT + 8) - at<int>(c, CRECT); H = at<int>(c, CRECT + 12) - at<int>(c, CRECT + 4); if (W < 200 || H < 200) return o_Build(v, a, b, d); g_mainW = W; g_mainH = H;
    // first person: move the starting point from the third-person camera to Kay's eyes
    static Vec lastRel; static bool lastFp; AcquireSRWLockShared(&g_cam); Vec eyes = g_fp.eyes; int64_t fa = g_fp.at; ReleaseSRWLockShared(&g_cam); bool fresh = fa && qpc() - fa < g_qf.QuadPart / 4, fp = g_fpMode && fresh; if (!fresh && g_hidden && !rideOn()) hideKay(false); M4 rawCur = cur, rawPrv = prv;
    Vec rel{}; if (fp) { static double lastFix; double fix = second ? g_yawFix : yawFix(atan2(cur.m[8], cur.m[10]), qpc(), g_stickAt); turn(cur, fix); turn(prv, lastFp ? lastFix : fix); lastFix = fix; Vec f{cur.m[8], 0, cur.m[10]}; double fl = len(f); rel = eyes; if (fl > 0.05) rel = rel + f * (g_fpFwd / fl) + Vec{f.z, 0, -f.x} * (g_fpRight / fl); rel.y += g_fpUp; setPos(cur, rel); setPos(prv, lastFp ? lastRel : rel); } M4 sc; bool ship = seatCam(sc, rawCur, second); bool ride = !ship && rideLive(), rideFp = ride && rideCam(sc); if (ship || rideFp) { fp = false; cur = sc; } static int wasMode, lastMode; int mode = ship ? 2 : rideFp ? 3 : fp; if (mode != wasMode) { wasMode = mode; logf_(ship ? "Camera: cockpit" : rideFp ? "Camera: first person on the speeder" : fp ? "Camera: first person" : "Camera: third person"); } bool swap = mode != lastMode; lastMode = mode; lastRel = rel; lastFp = fp; if (swap) prv = cur;
    static M4 lastGame; static Pose lastPose[2]; static int lastEye = 0; static bool have; static Lens lastLens; bool cut = !have || len(posOf(rawPrv) - posOf(lastGame)) > (ride ? 4.0 : 0.75); if (have && cut) g_nCut++; float asp = (float)W / H; double ipd = len(vw.eye[1].p - vw.eye[0].p); Lens l[2] = {lensFor(vw.tan[0], asp, 0, ipd), lensFor(vw.tan[1], asp, 1, ipd)};
    static M4 lastBase; if (ship || (rideFp && !join)) { prv = have && !cut && !swap ? lastBase : cur; if (swap) cut = true; } else if (join) { cur = prv = pr.cur; cut = false; if (ride) rideFollow(cur); } else if ((pairs || altLive()) && have && !cut && !swap) prv = lastBase; lastBase = cur; if (!join) { g_baseCam = cur; g_haveBase = true; } if (pairs && !second) { rideMark(ride); pr.cur = cur; pr.vw = vw; pr.rp[0] = rp[0]; pr.rp[1] = rp[1]; pr.tick = tk; pr.id++; g_nPair++; }
    int eye = pairs ? second : 1 - lastEye; Entry n; n.pair = pairs && (join || !second) ? pr.id : 0; n.eye = eye; n.v = vw; n.stereo = true; n.both = nat; n.at = g_head; for (int e = 0; e < 2; e++) memcpy(n.t[e], l[e].t, 16); Pose before[2] = {cut ? rp[0] : lastPose[0], cut ? rp[1] : lastPose[1]};
    if (nat) {      // the engine draws a middle, a left and a right camera itself. We fill in its eye slots
        eMat(c, eyeWorld(cur, rp[0])); eMat(c + PREV, eyeWorld(prv, before[0])); for (int k : {0, (int)PREV}) { eFov(c + k, l[0].fov); eAspect(c + k, l[0].aspect); eOff(c + k, l[0].off); }
        for (int e = 0; e < 2; e++) { uint8_t *s = c + EYES + (e + 1) * 0x70; M4 m = eyeWorld(cur, rp[e]); memcpy(s, m.m, 64); memcpy(s + 0x40, l[e].off, 8); at<float>(s, 0x5C) = l[e].fov; at<float>(s, 0x60) = l[e].aspect; s[0x6C] = 1; g_nat.prev[e] = eyeWorld(prv, before[e]); g_nat.l[e] = l[e]; } g_nat.n = 0; g_nat.on = true; n.iv = eyeWorld(cur, rp[0]);
    } else { n.iv = eyeWorld(cur, rp[eye], ship); n.iv2 = eyeWorld(cur, rp[1 - eye], ship); n.alt = !pairs && altLive(); if (ship && !eye) { g_shipEyeM = n.iv; g_shipEyeTick = g_tick; } int pe = cut ? eye : lastEye; const Lens &pl = cut ? l[eye] : lastLens; eMat(c, n.iv); eFov(c, l[eye].fov); eAspect(c, l[eye].aspect); eOff(c, l[eye].off); eMat(c + PREV, eyeWorld(prv, before[pe], ship)); eFov(c + PREV, pl.fov); eAspect(c + PREV, pl.aspect); eOff(c + PREV, pl.off); }
    if (fp || ship || rideFp) { float nr = g_fpMode == 2 || ship ? g_nearBare : g_fpNear; eNear(c, nr); eNear(c + PREV, nr); }
    at<uint32_t>(c, DIRTY) = 1; lastGame = rawCur; lastPose[0] = rp[0]; lastPose[1] = rp[1]; if (!nat) { lastEye = eye; lastLens = l[eye]; } have = true;
    AcquireSRWLockExclusive(&g_cam); n.seq = ++g_seq; g_ent[g_seq % NE] = n; ReleaseSRWLockExclusive(&g_cam); g_nNew++;
    p->game = gc; p->in = true; at<void *>(v, CAM) = c; g_fovG = at<float>(gc, 0x100); uint8_t oc[2] = {at<uint8_t>(v, 0x16F4), at<uint8_t>(v, 0x16F5)}; bool noOcc = !g_occl; { static int s2; if (s2++ < 2) logf_("Occlusion culling on the main view was %d, readback %d", oc[0], oc[1]); }
    if (noOcc) { at<uint8_t>(v, 0x16F4) = at<uint8_t>(v, 0x16F5) = 0; g_nOcc++; } uintptr_t r = o_Build(v, a, b, d); if (noOcc) { at<uint8_t>(v, 0x16F4) = oc[0]; at<uint8_t>(v, 0x16F5) = oc[1]; } if (g_derOk && g_cullEye && !nat) { if (g_steadyCam) { float fg = at<float>(o_Der((uint8_t *)gc), FOCAL); uint8_t *d = o_Der(c); if (std::isfinite(fg) && fg > at<float>(d, FOCAL)) { g_focG = fg; g_focE = at<float>(d, FOCAL); int way = detWay(); if (way == 1) at<float>(d, FOCAL) = fg; else if (way == 3) mirror(c, d, fg); } } g_gcKnown = (uint8_t *)gc; g_rdEye = c; g_rdGame.store((uint8_t *)gc, std::memory_order_release); } if (g_nat.on) { static int said; if (said++ < 3) logf_("Native build: engine made %d cameras", g_nat.n); g_nat.on = false; }
    static int dbg; if (dbg++ < 4) logf_("Eye %d camera: at %.3f %.3f %.3f, game camera at %.3f %.3f %.3f, lens %.1f degrees wide, shape %.3f, centre %.3f %.3f, picture %dx%d", eye, n.iv.m[12], n.iv.m[13], n.iv.m[14], cur.m[12], cur.m[13], cur.m[14], l[eye].fov * 57.3, asp, l[eye].off[0], l[eye].off[1], W, H);
    return r;
}
static uintptr_t h_Start(void *m, void *a, void *b, void *c) { uintptr_t r = o_Start(m, a, b, c); for (int i = 0; i < g_nPriv; i++) if (g_priv[i].in) { if (at<void *>(g_priv[i].view, CAM) == g_priv[i].cam) at<void *>(g_priv[i].view, CAM) = g_priv[i].game; g_priv[i].in = false; } return r; }
static bool sigOk(const uint8_t *p, const char *s) { for (; *s; s += 2) { while (*s == ' ') s++; if (!*s) break; if (*p++ != (uint8_t)strtol(std::string(s, 2).c_str(), nullptr, 16)) return false; } return true; }
static void hookEngine() {   // under the worker thread, once the first frame has been drawn
    static bool done; if (done) return; done = true; HMODULE ex = GetModuleHandleW(nullptr); int bad = 0; for (auto &f : g_fn) { if ((f.p = (void *)GetProcAddress(ex, (std::string("ovrtest_") + f.name).c_str()))) continue; auto *q = (uint8_t *)ex + f.rva; uint8_t t[64]; SIZE_T g = 0; if (strlen(f.sig) < 64 * 3 && ReadProcessMemory(GetCurrentProcess(), q, t, 64, &g) && g == 64 && sigOk(t, f.sig)) f.p = q; else { bad += &f - g_fn < NCORE; logf_("Engine function %s is not where expected", f.name); } }
    if (g_fn[F_BARS].p && g_fn[F_BARSET].p) { g_barsNow = (uint8_t *)ex + 0x8A77B14; g_barsWant = (uint8_t *)ex + 0x97D25D2; if (auto *t = (uint8_t *)(void *)GetProcAddress(ex, "ovrtest_Bars")) { g_barsNow = t; g_barsWant = t + 1; } logf_("Game's 21:9 option: now %d, wanted %d", *g_barsNow, *g_barsWant); }
    if (g_fn[F_TIMER].p) { MH_STATUS s = MH_CreateHook(g_fn[F_TIMER].p, (void *)h_Timer, (void **)&o_Timer); if (s == MH_OK) s = MH_EnableHook(g_fn[F_TIMER].p); g_pairOk = s == MH_OK;
        if (auto *t = (double *)(void *)GetProcAddress(ex, "ovrtest_Real")) { g_realDt = t; g_realSum = t + 1; g_realMs = (int *)(t + 3); }      // the code that writes these three, addresses included, must be byte for byte as expected
        else { static const char *want = "C5 FB 11 0D 19 AD 8A 08 C5 C3 59 0D 19 AD 8A 08 C4 C1 73 58 C8 C4 E1 FB 2C C1 89 05 11 AD 8A 08 C5 FB 11 35 F1 AC 8A 08"; uint8_t b[40]; SIZE_T g = 0; if (ReadProcessMemory(GetCurrentProcess(), (uint8_t *)ex + 0xD19477, b, 40, &g) && g == 40 && sigOk(b, want)) { g_realDt = (double *)((uint8_t *)ex + 0x95C4190); g_realSum = g_realDt + 1; g_realMs = (int *)(g_realDt + 3); } } logf_("Holding real time for the right eye: %s", !g_realDt ? "not available" : g_holdReal ? "on" : "off"); } logf_("Both eyes at the same moment: %s", g_pairOk ? "ready" : "not available");
    hookGun(); hookSee(); hookShip(); hookHud(); hookApart(); hookPhys(); hookStart();
    if (bad) { check(C_CAM, false, "%d of %d engine functions moved. Was the game patched?", bad, (int)NCORE); return; }
    struct { int f; void *h; void **o; } hk[] = {{F_START, (void *)h_Start, (void **)&o_Start}, {F_BUILD, (void *)h_Build, (void **)&o_Build}, {F_DESC, (void *)h_Desc, (void **)&o_Desc}}; for (auto &h : hk) { MH_STATUS s = MH_CreateHook(g_fn[h.f].p, h.h, h.o); if (s != MH_OK) { check(C_CAM, false, "%s: %s", g_fn[h.f].name, MH_StatusToString(s)); return; } }
    for (auto &h : hk) { MH_STATUS s = MH_EnableHook(g_fn[h.f].p); if (s != MH_OK) { check(C_CAM, false, "%s: %s", g_fn[h.f].name, MH_StatusToString(s)); return; } } g_engOk = true; check(C_CAM, true, "all %d engine functions found, camera hooks placed", (int)NCORE);
    if (g_fn[F_HIDE].p && g_fn[F_BONE].p) { g_pMgr = (void **)(void *)GetProcAddress(ex, "ovrtest_Mgr"); g_pIdx = (uint32_t *)(void *)GetProcAddress(ex, "ovrtest_Idx"); if (!g_pMgr) { g_pMgr = (void **)((uint8_t *)ex + 0x97D20F8); g_pIdx = (uint32_t *)((uint8_t *)ex + 0x8A68540); }
        MH_STATUS a = MH_CreateHook(g_fn[F_HIDE].p, (void *)h_Hide, (void **)&o_Hide); if (a == MH_OK) a = MH_EnableHook(g_fn[F_HIDE].p); g_fpOk = a == MH_OK; } check(C_FP, g_fpOk, "%s", g_fpOk ? "ready" : "not available, third person only");
}
