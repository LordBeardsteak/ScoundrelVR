// Speeders. While Kay rides, the game uses its vehicle camera (class table 0x66B4CD8, its question no. 7 answers "yes"); the vehicle is [[camera+0xA0]+0x28].
// In first person our eyes sit where Kay's head is, measured in the speeder's own frame, and look the way the speeder points.
#pragma once
static std::atomic<bool> g_rideFp{false}, g_rideFix{false}; static std::atomic<float> g_rideOff[3]; static std::atomic<int64_t> g_rideAt{0}; static std::atomic<uint8_t *> g_rideVeh{nullptr}, g_rideVis{nullptr}; static std::atomic<uint32_t> g_nRide{0};
static struct { Vec l{}; bool have = false; double score[4]{}; int nose = -1; int64_t since = 0, last = 0, bad = 0; Vec p{}; double speed = 0; float hMin[3], hMax[3]; } g_rd;
static bool rideLive() { int64_t a = g_rideAt; return a && qpc() - a < g_qf.QuadPart / 4; } static bool rideOn() { return g_rideFp && g_want3D && g_xrLive && g_rd.have && rideLive(); }
static bool rideMat(M4 &m) { M4 a{}, v{}; uint8_t *ag = g_rideVeh, *e = g_rideVis; bool A = ag && peek(ag + 0x40, a.m, 64) && unit(a), V = e && peek(e + EWORLD, v.m, 64) && unit(v) && (!A || len(posOf(v) - posOf(a)) < 8); m = V ? v : a; return A || V; }
static Vec noseOf(const M4 &m, int n) { return rowv(m, n & 1 ? 0 : 2) * (n & 2 ? -1 : 1); }
// Kay's own agent, also while she rides: the player keeps references to its body (+0x160) and to its vehicles
static uint8_t *kayAgent() { uint8_t *p = playerObj(), *r = nullptr, *a = nullptr; return p && peek(p + 0x160, &r, 8) && r && peek(r + 0x28, &a, 8) ? a : nullptr; }
template <class F> static void rideStep(uint8_t *cam, F head) {
    uint8_t *w = at<uint8_t *>(cam, 0xA0), *ag = w ? at<uint8_t *>(w, 0x28) : nullptr; if (!ag) return; int64_t now = qpc(); auto &q = g_rd; uint8_t *e = visualOf(ag);
    if (ag != g_rideVeh || !rideLive()) { q = {}; q.since = now; static int n; if (n++ < 40) logf_("Speeder: camera %p follows vehicle %p, visible object %p", (void *)cam, (void *)ag, (void *)e); } g_rideVeh = ag; g_rideVis = e; g_rideAt = now; g_nRide++;
    M4 m, ka; if (!rideMat(m)) return; uint8_t *kay = kayAgent(); double dt = q.last ? std::clamp(double(now - q.last) / g_qf.QuadPart, 0.0, 0.1) : 0; q.last = now; Vec p = posOf(m), mv = p - q.p; q.p = p; double age = double(now - q.since) / g_qf.QuadPart;
    // which way is forward? The way Kay faces while seated; at speed, the way it travels has the last word
    if (kay && peek(kay + 0x40, ka.m, 64) && unit(ka)) { Vec f = rowv(ka, 2); for (int i = 0; i < 4; i++) q.score[i] += (dot(noseOf(m, i), f) - q.score[i]) * std::min(1.0, dt / 0.4 + (q.nose < 0 ? 1 : 0)); int b = 0; for (int i = 1; i < 4; i++) if (q.score[i] > q.score[b]) b = i; if (q.nose < 0 || (age < 4 && q.score[b] > 0.85)) q.nose = b; } if (q.nose < 0) q.nose = 0;
    if (dt > 0 && len(mv) < 4) { q.speed += (len(mv) / dt - q.speed) * std::min(1.0, dt / 0.3); if (q.speed > 8 && len(mv) > 0.02) { double c = dot(mv, noseOf(m, q.nose)) / len(mv); if (c < -0.8) q.bad += (int64_t)(dt * 1000); else if (c > 0) q.bad = 0; if (q.bad > 1500) { q.bad = 0; q.nose ^= 2; logf_("Speeder: turned the view round, it travels the other way"); } } }
    M4 bm{}; if (kay && head(kay, bm)) { Vec l = into(m, posOf(bm)); if (len(l) < 4) { double k = !q.have ? 1 : 1 - exp(-dt / (age < 2.5 ? 0.15 : 1.5)); q.l = q.l + (l - q.l) * k; q.have = true; } }
    static int64_t next; static int lines; if (now > next && lines < 200) { next = now + 5 * g_qf.QuadPart; lines++; Vec f = noseOf(m, q.nose), gc = into(m, v3(cam, 0x70)); logf_("  speeder: at %.1f %.1f %.1f, %.1f m/s, nose axis %d (Kay agrees %.2f), Kay's head at %.2f %.2f %.2f of it (%s), forward %.2f %.2f %.2f, game camera at %.1f %.1f %.1f of it, view %s, visible object %s", p.x, p.y, p.z, q.speed, q.nose, q.score[q.nose], q.l.x, q.l.y, q.l.z, q.have ? "found" : "not found", f.x, f.y, f.z, gc.x, gc.y, gc.z, g_rideFp ? "first person" : "behind", e ? "yes" : "no"); }
}
static bool rideCam(M4 &out) {
    M4 m; if (!rideOn() || !rideMat(m)) return false; Vec f = noseOf(m, g_rd.nose), u = rowv(m, 1), r = cross(u, f); if (len(f) < 0.5) return false; Vec p = posOf(m) + rowv(m, 0) * g_rd.l.x + rowv(m, 1) * g_rd.l.y + rowv(m, 2) * g_rd.l.z + r * g_rideOff[0].load() + u * g_rideOff[1].load() + f * g_rideOff[2].load();
    Vec row[3] = {r, u, f}; for (int i = 0; i < 3; i++) { out.m[i*4] = (float)row[i].x; out.m[i*4+1] = (float)row[i].y; out.m[i*4+2] = (float)row[i].z; out.m[i*4+3] = 0; } setPos(out, p); out.m[15] = 1; return rigid(out);
}
// Which eye comes first while riding. On foot the order follows Kay's walking, and it used to stay like that for the whole ride. Now the speeder itself is
// measured, at the moment the engine takes its picture: it should move between two pairs, not between the left and the right eye. Nothing in the game is changed.
static std::atomic<bool> &physFlag();
static struct { bool on = false, fix = false, phys = false; uint32_t foot = 0; int learned = -1, swaps = 0; float A = 0, B = 0, PA = 0, PB = 0; Vec lv{}, la{}; bool haveV = false, haveA = false; bool stuck = false; } g_ro; static float g_roV[2], g_roA[2]; static std::atomic<uint32_t> g_roJump{0};
static bool rideOrder(bool second) {                                // game thread, once per picture. True while riding
    auto &q = g_ro; bool ride = rideLive() && !shipLive();
    if (!ride) { if (q.on) { q.on = false; if (g_off != q.foot) { g_off = q.foot; logf_("Eye order: back to the one for walking"); } } return false; }
    if (!q.on) { q.on = true; q.foot = g_off; q.swaps = 0; q.A = q.B = q.PA = q.PB = 0; q.haveV = q.haveA = q.stuck = false; if (q.learned < 0 || physFlag()) q.learned = q.foot; q.phys = physFlag(); }
    if (q.fix != g_rideFix || q.phys != physFlag()) { if (q.phys != physFlag()) { q.phys = physFlag(); q.learned = q.foot; } q.fix = g_rideFix; q.swaps = 0; q.stuck = false; q.A = q.B = q.PA = q.PB = 0; logf_("Speeder depth fix: %s", q.fix ? "on" : "off, walking's eye order"); }
    M4 v, a; bool V = g_rideVis.load() && peek(g_rideVis + EWORLD, v.m, 64), A = g_rideVeh.load() && peek(g_rideVeh + 0x40, a.m, 64); double mv = 0;
    if (V) { if (q.haveV) { mv = len(posOf(v) - q.lv); if (mv < 4) g_roV[second] += (float)mv; else { mv = 0; g_roJump++; } } q.lv = posOf(v); } q.haveV = V; if (A) { if (q.haveA) { double d = len(posOf(a) - q.la); if (d < 4) { g_roA[second] += (float)d; (second ? q.PB : q.PA) += (float)d; } } q.la = posOf(a); } q.haveA = A;
    if (q.fix && !q.stuck) { (second ? q.B : q.A) += (float)mv; if (q.PA + q.PB > 4) { if (q.A + q.B < 0.3f * (q.PA + q.PB)) { q.A = q.PA; q.B = q.PB; }      /* the visible object of some speeders reports no movement at all (Test18's log), then its physics decide */ if (q.B > 2 * q.A) { if (q.swaps >= 2) { q.stuck = true; logf_("Eye order on the speeder: it moves in the right eye's half whichever way round (%.2f m against %.2f m). Order left alone for this ride", q.B, q.A); } else { q.swaps++; q.learned ^= 1; logf_("Eye order on the speeder: swapped, it moved %.2f m between the eyes and %.2f m between pairs", q.B, q.A); } } q.A = q.B = q.PA = q.PB = 0; } }
    uint32_t want = q.fix ? (uint32_t)q.learned : q.foot; if (g_off != want) { g_off = want; q.A = q.B = q.PA = q.PB = 0; } return true;
}
// The engine never steps its clock by less than 1 ms, so between the two eyes the speeder still moves on by 1 ms: 2 to 3 cm at speed. That is the slight doubling of what is close.
// The right eye's camera moves on with the speeder by exactly that much.
static M4 g_rm0{}; static bool g_rmOk = false; static std::atomic<float> g_rfSum{0}, g_rfMax{0}; static std::atomic<uint32_t> g_rfN{0};
static void rideMark(bool ride) { M4 m; g_rmOk = ride && g_rideFix && rideMat(m); if (g_rmOk) g_rm0 = m; }
static void rideFollow(M4 &cur) {
    M4 n; if (!g_rmOk || !g_rideFix || !rideMat(n)) return; double mv = len(posOf(n) - posOf(g_rm0)); if (mv > 0.25 || dot(rowv(n, 2), rowv(g_rm0, 2)) < 0.999 || dot(rowv(n, 1), rowv(g_rm0, 1)) < 0.999) return; M4 o = cur;
    auto turnV = [&](Vec v) { return rowv(n, 0) * dot(v, rowv(g_rm0, 0)) + rowv(n, 1) * dot(v, rowv(g_rm0, 1)) + rowv(n, 2) * dot(v, rowv(g_rm0, 2)); };
    for (int i = 0; i < 3; i++) { Vec r = turnV(rowv(cur, i)); o.m[i*4] = (float)r.x; o.m[i*4+1] = (float)r.y; o.m[i*4+2] = (float)r.z; } setPos(o, posOf(n) + turnV(posOf(cur) - posOf(g_rm0))); if (!rigid(o)) return; cur = o; g_rfSum = g_rfSum + (float)mv; g_rfMax = std::max(g_rfMax.load(), (float)mv); g_rfN++;
}
static void rideLog() { if (!rideLive() && g_roV[0] + g_roV[1] == 0) return; static uint32_t j; uint32_t J = g_roJump; logf_("  speeder and eyes: visible speeder moved %.2f m between pairs and %.2f m between the eyes, its physics %.2f and %.2f, jumps %u | fix %s, order %u, walking order %u, swaps this ride %d%s", g_roV[0], g_roV[1], g_roA[0], g_roA[1], J - j, g_rideFix ? "on" : "off", g_off.load(), g_ro.foot, g_ro.swaps, g_ro.stuck ? ", follows the order" : ""); if (uint32_t n = g_rfN.exchange(0)) logf_("  speeder and eyes: right eye moved along %u times, %.1f mm on average, %.1f at most", n, g_rfSum.exchange(0) / n * 1000, g_rfMax.exchange(0) * 1000); j = J; g_roV[0] = g_roV[1] = g_roA[0] = g_roA[1] = 0; }
