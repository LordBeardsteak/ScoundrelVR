// The other eye, rebuilt from the one the game drew. One eye is drawn per picture, in turns; this makes its partner for the same moment.
// The shader and the order of the passes come from CyberpunkVRPort 0.3.3 (src/Render/Osr.cpp), MIT licence, printed below. The HUD map and the glue are ours.
/*
MIT License

Copyright (c) 2026 dariulone

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
*/
#pragma once
static std::atomic<bool> g_altOn{false}, g_altBad{false}; static bool altWant() { return g_altOn && !g_altBad; }
struct OsrCam { M4 w; float t[4]; };      // t: left, right, up, down, as positive tangents
static const char OSRHLSL[] = R"HLSL(
cbuffer C : register(b0) {
    float4 sPos, sRight, sUp, sFwd, sTan;
    float4 dPos, dRight, dUp, dFwd, dTan;
    float4 hPos, hRight, hUp, hFwd, hTan;
    float4 depthAB;   // A, B, tolerance, history valid
    uint4 sizes;      // depth w, h; colour W, H
    float4 jit;       // source jitter (depth texels), history jitter
    uint4 flags;      // debug, pass (0 stereo, 1 history), longest fill run, history near limit (cm)
    float4 edge;      // edge distance (made-eye pixels), made-eye pixels per unit tangent
};
Texture2D<float4> SrcColor : register(t0);
Texture2D<float>  SrcDepth : register(t1);
Texture2D<float4> HistColor : register(t2);
Texture2D<float>  HistDepth : register(t3);
Texture2D<float4> ResColor : register(t4);
Texture2D<float>  ResDepth : register(t5);
RWTexture2D<uint> StereoT : register(u0);
RWTexture2D<uint> HistT : register(u1);
RWTexture2D<float4> OutColor : register(u2);
RWTexture2D<float> OutDepth : register(u3);
RWTexture2D<float4> Final : register(u4);
Texture2D<float4> UiTex : register(t6);   // ours, for Compose: the game's interface alone
RWTexture2D<float> NearD : register(u5);   // the drawn eye's nearest depth over texels -1..+2 (Clear, read by Trace)
SamplerState Lin : register(s0);

static const uint kSky = 1;   // below every real depth's bits: geometry wins over sky in the max
float ZOf(float d) { return depthAB.y / max(d - depthAB.x, 1e-12); }
float DOf(float z) { return depthAB.x + depthAB.y / z; }
float2 TanOf(float2 uv, float4 t) { return float2(lerp(t.x, t.y, uv.x), lerp(t.z, t.w, uv.y)); }
float2 UvOf(float2 tn, float4 t) { return float2((tn.x - t.x) / (t.y - t.x), (tn.y - t.z) / (t.w - t.z)); }

[numthreads(8, 8, 1)]
void Clear(uint3 id : SV_DispatchThreadID) {
    if (id.x >= sizes.x || id.y >= sizes.y) return;
    StereoT[id.xy] = 0;
    HistT[id.xy] = 0;
    float nearest = 0;
    [unroll] for (int k = 0; k < 16; ++k)
        nearest = max(nearest, SrcDepth[clamp(int2(id.xy) + int2((k & 3) - 1, (k >> 2) - 1), int2(0, 0), int2(sizes.xy) - 1)]);
    NearD[id.xy] = nearest;
}

// Every depth texel of the drawn eye (pass 0) or of the made eye's previous frame (pass 1) forward into the made
// eye's depth grid; each cell keeps the nearest that lands on it (2x2 footprint, so no cracks open between texels).
[numthreads(8, 8, 1)]
void Splat(uint3 id : SV_DispatchThreadID) {
    if (id.x >= sizes.x || id.y >= sizes.y) return;
    const bool hist = flags.y != 0;
    const float d = hist ? HistDepth[id.xy] : SrcDepth[id.xy];
    const float3 P0 = hist ? hPos.xyz : sPos.xyz;
    const float3 R = hist ? hRight.xyz : sRight.xyz, U = hist ? hUp.xyz : sUp.xyz, F = hist ? hFwd.xyz : sFwd.xyz;
    const float4 T = hist ? hTan : sTan;
    const float2 j = hist ? jit.zw : jit.xy;
    const float2 uv = (float2(id.xy) + 0.5 + j) / float2(sizes.xy);
    const float2 tn = TanOf(uv, T);
    const float3 dir = F + tn.x * R + tn.y * U;
    float3 rel;
    if (d <= 0) rel = dir;                                  // sky: a direction, no parallax
    else rel = P0 + ZOf(d) * dir - dPos.xyz;
    const float zd = dot(rel, dFwd.xyz);
    if (zd <= 1e-4) return;
    const float2 uvd = UvOf(float2(dot(rel, dRight.xyz), dot(rel, dUp.xyz)) / zd, dTan);
    const uint value = d <= 0 ? kSky : asuint(max(DOf(zd), 2e-38));
    const int2 b = int2(floor(uvd * float2(sizes.xy) - 0.5));
    [unroll] for (int k = 0; k < 4; ++k) {
        const int2 c = b + int2(k & 1, k >> 1);
        if (c.x < 0 || c.y < 0 || c.x >= (int)sizes.x || c.y >= (int)sizes.y) continue;
        uint before;
        if (hist) InterlockedMax(HistT[c], value, before);
        else InterlockedMax(StereoT[c], value, before);
    }
}

// Whether a surface of the made eye's previous frame, at world point W, is still there: where this frame's drawn eye
// sees that place it must not see past it (beyond the depth tolerance, on all four texels around it: at a silhouette
// the footprint takes in the background too, and failing there pushed every edge of the scene to the fill -- the
// edges then shimmered as the eyes took turns). The hands, the weapon, the body and anyone walking by moved on their
// own and fail -- a frame-old copy of them, reprojected by the camera alone, was the second pair of hands in the holes
// the hands open; still scenery passes. Where the drawn eye cannot tell -- the place hidden behind something nearer,
// or out of its view -- a surface nearer than the near limit (flags.w cm) is taken for the player's own hands, weapon
// or body, which can hide their own old place (the piece of an old forearm by the elbow): it fails too.
bool StillThere(float3 W) {
    const float3 rel = W - sPos.xyz;
    const float zs = dot(rel, sFwd.xyz);
    const bool farEnough = zs >= flags.w * 0.01;
    if (zs <= 1e-4) return farEnough;
    const float2 uvs = UvOf(float2(dot(rel, sRight.xyz), dot(rel, sUp.xyz)) / zs, sTan);
    // Ours: on foot (near limit 1 m) the strip the drawn eye does not see is taken from the last picture whatever its distance: smearing it flickered along the outer edge (seen in testing)
    if (any(uvs < 0) || any(uvs > 1)) return farEnough || flags.w <= 100;
    const int2 b = int2(floor(uvs * float2(sizes.xy) - 0.5 - jit.xy));
    bool seen = false, hidden = false;
    [unroll] for (int k = 0; k < 4; ++k) {
        const int2 c = clamp(b + int2(k & 1, k >> 1), int2(0, 0), int2(sizes.xy) - 1);
        const float ds = SrcDepth[c];
        if (ds <= 0) continue;
        const float z = ZOf(ds);
        if (z > zs * (1 + depthAB.z)) continue;
        if (z >= zs * (1 - depthAB.z)) seen = true;
        else hidden = true;
    }
    return seen || (hidden && farEnough);
}

// Ours: a hole filled from the last picture must have the light of now, not of then: a flash or a shot left dark or bright outlines around people (seen in testing). Both pictures show nearly the same place,
// so their averages over a wide patch around the same spot say how much lighter or darker, and redder or bluer, it has become.
float3 Relight(float3 c, float2 uv) {
    float3 now = 0, then = 0; const float2 px = float2(0.028, 0.032);
    [unroll] for (int y = -2; y <= 2; ++y) [unroll] for (int x = -2; x <= 2; ++x) { const float2 q = saturate(uv + float2(x, y) * px); now += SrcColor.SampleLevel(Lin, q, 0).rgb; then += HistColor.SampleLevel(Lin, q, 0).rgb; }
    now /= 25; then /= 25; const float3 dif = abs(now - then); const float t = saturate((max(dif.r, max(dif.g, dif.b)) - 0.08) * 25);      // small differences are only the other eye's view
    return t <= 0 ? c : saturate(lerp(c, c * clamp((now + 0.01) / (then + 0.01), 0.2, 5), t));
}

// The made eye's ray at a splatted depth, traced into the drawn eye (hist false) or the made eye's previous frame:
// taken when the depth there agrees (sky with sky).
bool Trace(uint v, float3 dir, bool hist, out float4 colour) {
    colour = 0;
    const float3 P0 = hist ? hPos.xyz : sPos.xyz;
    const float3 R = hist ? hRight.xyz : sRight.xyz, U = hist ? hUp.xyz : sUp.xyz, F = hist ? hFwd.xyz : sFwd.xyz;
    const float4 T = hist ? hTan : sTan;
    const float3 rel = v == kSky ? dir : dPos.xyz + ZOf(asfloat(v)) * dir - P0;
    const float zx = dot(rel, F);
    if (zx <= 1e-4) return false;
    const float2 uvx = UvOf(float2(dot(rel, R), dot(rel, U)) / zx, T);
    if (any(uvx < 0) || any(uvx > 1)) return false;
    const float2 j = hist ? jit.zw : jit.xy;
    const int2 b = int2(floor(uvx * float2(sizes.xy) - 0.5 - j));
    bool ok = false;
    [unroll] for (int k = 0; k < 4; ++k) {
        const int2 c = clamp(b + int2(k & 1, k >> 1), int2(0, 0), int2(sizes.xy) - 1);
        const float ds = hist ? HistDepth[c] : SrcDepth[c];
        if (v == kSky) ok = ok || ds <= 0;
        else if (ds > 0) ok = ok || abs(ZOf(ds) - zx) <= depthAB.z * zx;
    }
    if (!ok) return false;
    // A sample beside a nearer surface carries that surface's colour too (its anti-aliased edge, and the colour's
    // grid is finer than the depth's): taken as the farther surface, it drew a thin copy of the near outline where
    // the parallax had moved the near surface away (the outline beside the hands). A nearer texel within reach of
    // the sample (+-1.5 depth texels: the bilinear footprint and the colour edge's offset from the depth edge)
    // makes it a hole for the fill unless that surface lands within edge.x pixels of it in the made eye. In the
    // previous frame a nearer surface that is no longer there (StillThere) moved on its own, so it always counts.
    if (edge.x > 0 && !hist) {
        // the drawn eye: only the nearest of the 16 texels can decide, made once per texel in Clear
        const float dn = NearD[clamp(b, int2(0, 0), int2(sizes.xy) - 1)];
        if (dn > 0) {
            const float invZ = v == kSky ? 0 : 1 / zx;
            const float inv = 1 / ZOf(dn);
            if (inv > invZ * (1 + depthAB.z) && (inv - invZ) * length(P0 - dPos.xyz) * edge.y > edge.x) return false;
        }
    }
    if (edge.x > 0 && hist) {
        const float invZ = v == kSky ? 0 : 1 / zx;
        const float pxPerInvZ = length(P0 - dPos.xyz) * edge.y;
        [loop] for (int e = 0; e < 16; ++e) {
            const int2 c = clamp(b + int2((e & 3) - 1, (e >> 2) - 1), int2(0, 0), int2(sizes.xy) - 1);
            const float ds = HistDepth[c];
            if (ds <= 0) continue;
            const float zt = ZOf(ds);
            const float inv = 1 / zt;
            if (inv <= invZ * (1 + depthAB.z)) continue;
            if ((inv - invZ) * pxPerInvZ > edge.x) return false;
            const float2 tt = TanOf((float2(c) + 0.5 + jit.zw) / float2(sizes.xy), hTan);
            if (!StillThere(hPos.xyz + zt * (hFwd.xyz + tt.x * hRight.xyz + tt.y * hUp.xyz))) return false;
        }
    }
    colour = hist ? HistColor.SampleLevel(Lin, uvx, 0) : SrcColor.SampleLevel(Lin, uvx, 0);
    colour.a = 1;
    return true;
}

// Per pixel of the made eye: its cell's splatted depth (else the farthest, then the nearest of the 3x3 -- at a
// silhouette the background behind the footprint's halo, in thin geometry the strand) traced into the drawn eye,
// then the same with the made eye's previous frame; what neither accounts for is a hole (alpha 0).
[numthreads(8, 8, 1)]
void Resolve(uint3 id : SV_DispatchThreadID) {
    if (id.x >= sizes.z || id.y >= sizes.w) return;
    const float2 uv = (float2(id.xy) + 0.5) / float2(sizes.zw);
    const int2 c = min(int2(uv * float2(sizes.xy)), int2(sizes.xy) - 1);
    const float2 tn = TanOf(uv, dTan);
    const float3 dir = dFwd.xyz + tn.x * dRight.xyz + tn.y * dUp.xyz;
    [loop] for (uint trip = 0; trip < 2; ++trip) {
        const bool hist = trip == 1;
        if (hist && depthAB.w <= 0) break;
        uint own = hist ? HistT[c] : StereoT[c], lo = 0xffffffff, hi = 0;
        [unroll] for (int oy = -1; oy <= 1; ++oy)
            [unroll] for (int ox = -1; ox <= 1; ++ox) {
                const int2 q = clamp(c + int2(ox, oy), int2(0, 0), int2(sizes.xy) - 1);
                const uint v = hist ? HistT[q] : StereoT[q];
                if (v != 0) { lo = min(lo, v); hi = max(hi, v); }
            }
        const uint cand[3] = {own, lo == 0xffffffff ? 0 : lo, hi};
        [loop] for (int i = 0; i < 3; ++i) {
            if (cand[i] == 0) continue;
            // The previous frame fills with what is still there only (StillThere); such a hole goes to the fill.
            if (hist &)HLSL"
R"HLSL(& cand[i] != kSky && !StillThere(dPos.xyz + ZOf(asfloat(cand[i])) * dir)) continue;
            float4 colour;
            if (Trace(cand[i], dir, hist, colour)) {
                [branch] if (hist) colour.rgb = Relight(colour.rgb, uv);
                if (hist && (flags.x & 1)) colour.rgb = lerp(colour.rgb, float3(0, 1, 0), 0.35);
                OutColor[id.xy] = colour;
                OutDepth[id.xy] = cand[i] == kSky ? 0 : asfloat(cand[i]);
                return;
            }
        }
    }
    OutColor[id.xy] = 0;
    OutDepth[id.xy] = 0;
}

// The first resolved pixel from p along dirv within the run (0 = none): one pixel at a time near p, then in strides
// of 4 (a hole's far bound can lie a couple of hundred pixels away), stepping back to the exact bound.
int2 In(int2 p) { return clamp(p, int2(0, 0), int2(sizes.zw) - 1); }      // the graphics card forgives a read outside the picture, but let it never happen
int Bound(int2 p, int2 dirv, int run) {      // every pixel at first, then every 4th, far away every 16th: a picture that is one big hole must not keep the card busy for long
    int hit = 0, stride = 1;
    [loop] for (int n = 1; n <= 16 + 92 + 130; ++n) {
        const int k = n <= 16 ? n : n <= 108 ? 16 + (n - 16) * 4 : 384 + (n - 108) * 16;
        const int2 q = p + dirv * k;
        if (k > run || q.x < 0 || q.y < 0 || q.x >= (int)sizes.z || q.y >= (int)sizes.w) break;
        if (ResColor[In(q)].a > 0.5) { hit = k; stride = n <= 16 ? 1 : n <= 108 ? 4 : 16; break; }
    }
    [loop] for (int b = 1; b < stride; ++b) if (ResColor[In(p + dirv * (hit - 1))].a > 0.5) hit--; else break;
    return hit;
}

// A hole is background this eye sees and the drawn eye does not: along the row, the farther of the two resolved
// pixels bounding it is the background; the hole takes the background mirrored across that edge (the pixel as far
// beyond the edge as the hole is before it), or the edge pixel where the mirror lands on something nearer. Rows the
// run cannot close take the farther of the column's bounds the same way; with neither closed, the farthest single
// bound found (a lone bound is often the near surface itself).
[numthreads(8, 8, 1)]
void Inpaint(uint3 id : SV_DispatchThreadID) {
    if (id.x >= sizes.z || id.y >= sizes.w) return;
    const float4 here = ResColor[id.xy];
    if (here.a > 0.5) { Final[id.xy] = float4(here.rgb, 1); return; }
    const int run = (int)flags.z;
    const int2 p = int2(id.xy);
    float4 colour = 0;
    bool found = false;
    int2 single = int2(-1, -1);
    float singleDepth = 1e30;
    [loop] for (uint axis = 0; axis < 2 && !found; ++axis) {
        const int2 step = axis == 0 ? int2(1, 0) : int2(0, 1);
        const int lo = Bound(p, -step, run), hi = Bound(p, step, run);
        if (lo == 0 && hi == 0) continue;
        if (lo == 0 || hi == 0) {
            const int2 q = lo != 0 ? p - step * lo : p + step * hi;
            if (ResDepth[In(q)] < singleDepth) { singleDepth = ResDepth[In(q)]; single = q; }
            continue;
        }
        const bool useLo = ResDepth[In(p - step * lo)] <= ResDepth[In(p + step * hi)];
        const int dist = useLo ? lo : hi;
        const int2 dirv = useLo ? -step : step;
        const int2 edge = p + dirv * dist;
        const int2 mirror = edge + dirv * dist;
        const float edgeDepth = ResDepth[In(edge)];
        colour = ResColor[In(edge)];
        const bool inside = mirror.x >= 0 && mirror.y >= 0 && mirror.x < (int)sizes.z && mirror.y < (int)sizes.w;
        const int2 mq = clamp(mirror, int2(0, 0), int2(sizes.zw) - 1);
        if (inside && ResColor[mq].a > 0.5 && ResDepth[mq] <= edgeDepth * 1.03 + 1e-9) colour = ResColor[mq];
        found = true;
    }
    // debug tint: magenta closed run, cyan lone bound, yellow the whole-image search
    float3 tint = float3(1, 0, 1);
    if (!found && single.x >= 0) { colour = ResColor[In(single)]; found = true; tint = float3(0, 1, 1); }
    // Nothing within the run (a hole against the image's edge): the farthest bound across the whole image. The drawn
    // eye's pixel at the same place is the last resort only: there it is mostly the near surface that opened the hole.
    if (!found) {
        const int reach = (int)max(sizes.z, sizes.w);
        [loop] for (uint d = 0; d < 4; ++d) {
            const int2 dirv = d == 0 ? int2(-1, 0) : d == 1 ? int2(1, 0) : d == 2 ? int2(0, -1) : int2(0, 1);
            const int k = Bound(p, dirv, reach);
            if (k == 0) continue;
            const int2 q = p + dirv * k;
            if (ResDepth[In(q)] < singleDepth) { singleDepth = ResDepth[In(q)]; single = q; }
        }
        if (single.x >= 0) { colour = ResColor[In(single)]; found = true; tint = float3(1, 1, 0); }
    }
    if (!found) colour = SrcColor.SampleLevel(Lin, (float2(id.xy) + 0.5) / float2(sizes.zw), 0);
    if (flags.x & 1) colour.rgb = lerp(colour.rgb, tint, 0.5);
    Final[id.xy] = float4(colour.rgb, 1);
}

// Ours: the interface on top of the rebuilt world, as this very eye showed it in its last picture (SrcColor the finished picture, HistColor the same without the interface, UiTex the interface
// alone, ResColor the rebuilt world). Its own last one, not the other eye's: a prompt that floats at two metres is at another place in each eye, and would jump to and fro.
[numthreads(8, 8, 1)]
void Compose(uint3 id : SV_DispatchThreadID) {
    if (id.x >= sizes.z || id.y >= sizes.w) return;
    const float3 f = SrcColor[id.xy].rgb, h = HistColor[id.xy].rgb, m = ResColor[id.xy].rgb; const float4 u = UiTex[id.xy];
    const float3 e = abs(u.rgb + (1 - u.a) * h - f), g = abs(u.rgb * u.a + (1 - u.a) * h - f), w = abs(f - h);
    // the cover the game gives is believed where it explains the finished picture; elsewhere the size of the change has to do
    const float a = min(max(e.r, max(e.g, e.b)), max(g.r, max(g.g, g.b))) < 0.06 ? saturate(u.a) : saturate(max(w.r, max(w.g, w.b)) * 4 - 0.02);
    OutColor[id.xy] = float4(saturate(m * (1 - a) + f - h * (1 - a)), 1);
}
)HLSL";
namespace osr {
struct Tex { ID3D12Resource *r = nullptr; D3D12_RESOURCE_STATES s = D3D12_RESOURCE_STATE_COMMON; };
struct Con { float s[5][4], d[5][4], h[5][4]; float ab[4]; uint32_t sizes[4]; float jit[4]; uint32_t flags[4]; float edge[4]; };
constexpr int SL = 3, ND = 14; enum { P_CLEAR, P_SPLAT, P_RESOLVE, P_FILL, P_UI, NP };
static ID3D12Device *dev; static ID3D12RootSignature *rs; static ID3D12PipelineState *ps[NP]; static ID3D12DescriptorHeap *heap; static ID3D12Resource *cb, *qb; static ID3D12QueryHeap *qh; static uint8_t *map; static uint64_t *qmap; static UINT step; static int slot = 0; static uint64_t hz = 0;
static UINT w, h, W, H; static DXGI_FORMAT cf, df; static DXGI_FORMAT depthView(DXGI_FORMAT f) { return f == DXGI_FORMAT_R32G8X24_TYPELESS || f == DXGI_FORMAT_D32_FLOAT_S8X24_UINT ? DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS : f == DXGI_FORMAT_R32_FLOAT || f == DXGI_FORMAT_R32_TYPELESS || f == DXGI_FORMAT_D32_FLOAT ? DXGI_FORMAT_R32_FLOAT : DXGI_FORMAT_UNKNOWN; } static Tex hc[2], hd[2], st, ht, rc, rd, fin, nd, hf[2], hu[2]; static bool hadUi = false; static std::atomic<uint32_t> composed{0}; static OsrCam hcam[2]; static bool hv[2]; static std::atomic<float> gpuMs{0}; static std::atomic<uint32_t> made{0}, failed{0}, past{0};
static bool fail(const char *m) { static int n; if (n++ < 5) logf_("One eye per picture: %s, going back to drawing both", m); failed++; g_altBad = true; return false; }
static void bar(ID3D12GraphicsCommandList *l, ID3D12Resource *r, D3D12_RESOURCE_STATES a, D3D12_RESOURCE_STATES b) { if (a == b) return; D3D12_RESOURCE_BARRIER v{}; v.Transition = {r, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, a, b}; l->ResourceBarrier(1, &v); }
static void to(ID3D12GraphicsCommandList *l, Tex &t, D3D12_RESOURCE_STATES s) { bar(l, t.r, t.s, s); t.s = s; } static void uavs(ID3D12GraphicsCommandList *l) { D3D12_RESOURCE_BARRIER v{}; v.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV; l->ResourceBarrier(1, &v); }
static bool mk(Tex &t, UINT x, UINT y, DXGI_FORMAT f, bool u) { if (t.r) t.r->Release(); t = {}; D3D12_RESOURCE_DESC d{}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = x; d.Height = y; d.DepthOrArraySize = d.MipLevels = 1; d.Format = f; d.SampleDesc.Count = 1; d.Flags = u ? D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS : D3D12_RESOURCE_FLAG_NONE; D3D12_HEAP_PROPERTIES p{}; p.Type = D3D12_HEAP_TYPE_DEFAULT; return SUCCEEDED(dev->CreateCommittedResource(&p, D3D12_HEAP_FLAG_NONE, &d, t.s, nullptr, IID_PPV_ARGS(&t.r))) && SUCCEEDED(t.r->SetName(L"OutlawsVR rebuild picture")); }
static bool buf(ID3D12Resource *&r, UINT64 n, D3D12_HEAP_TYPE t, void **m) { D3D12_RESOURCE_DESC d{}; d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; d.Width = n; d.Height = d.DepthOrArraySize = d.MipLevels = 1; d.SampleDesc.Count = 1; d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR; D3D12_HEAP_PROPERTIES p{}; p.Type = t; return SUCCEEDED(dev->CreateCommittedResource(&p, D3D12_HEAP_FLAG_NONE, &d, t == D3D12_HEAP_TYPE_UPLOAD ? D3D12_RESOURCE_STATE_GENERIC_READ : D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&r))) && SUCCEEDED(r->Map(0, nullptr, m)); }
static bool init(ID3D12Device *d) {      // compiles the shaders: call it once, away from the game's threads
    if (rs) return true; dev = d; HMODULE dc = LoadLibraryExW(L"d3dcompiler_47.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32); if (!dc) dc = LoadLibraryW(L"d3dcompiler_47.dll"); HMODULE d12 = GetModuleHandleW(L"d3d12.dll"); if (!dc || !d12) return fail("no shader compiler");
    auto comp = (decltype(&D3DCompile))(void *)GetProcAddress(dc, "D3DCompile"); auto ser = (decltype(&D3D12SerializeRootSignature))(void *)GetProcAddress(d12, "D3D12SerializeRootSignature"); if (!comp || !ser) return fail("no shader compiler"); int64_t t0 = qpc();
    D3D12_DESCRIPTOR_RANGE g[2]{{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 7, 0, 0, 0}, {D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 6, 0, 0, 0}}; D3D12_ROOT_PARAMETER p[3]{}; p[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV; for (int i = 0; i < 2; i++) { p[i + 1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; p[i + 1].DescriptorTable = {1, &g[i]}; }
    D3D12_STATIC_SAMPLER_DESC sm{}; sm.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR; sm.AddressU = sm.AddressV = sm.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP; sm.MaxLOD = 9; sm.ComparisonFunc = D3D12_COMPARISON_FUNC_ALWAYS; D3D12_ROOT_SIGNATURE_DESC r{3, p, 1, &sm, D3D12_ROOT_SIGNATURE_FLAG_NONE}; ID3DBlob *b = nullptr, *e = nullptr;
    if (FAILED(ser(&r, D3D_ROOT_SIGNATURE_VERSION_1, &b, &e)) || FAILED(d->CreateRootSignature(0, b->GetBufferPointer(), b->GetBufferSize(), IID_PPV_ARGS(&rs)))) { logf_("  %.200s", e ? (char *)e->GetBufferPointer() : "no reason given"); return fail("root signature refused"); } const char *n[NP] = {"Clear", "Splat", "Resolve", "Inpaint", "Compose"};
    for (int i = 0; i < NP; i++) { ID3DBlob *c = nullptr; e = nullptr; if (FAILED(comp(OSRHLSL, sizeof OSRHLSL - 1, "osr", nullptr, nullptr, n[i], "cs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &c, &e))) { logf_("%s: %.300s", n[i], e ? (char *)e->GetBufferPointer() : "?"); return fail("shader did not compile"); } D3D12_COMPUTE_PIPELINE_STATE_DESC q{}; q.pRootSignature = rs; q.CS = {c->GetBufferPointer(), c->GetBufferSize()}; HRESULT hr = d->CreateComputePipelineState(&q, IID_PPV_ARGS(&ps[i])); c->Release(); if (FAILED(hr)) return fail("shader refused"); }
    D3D12_DESCRIPTOR_HEAP_DESC hp{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, SL * 2 * ND, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0}; D3D12_QUERY_HEAP_DESC qd{D3D12_QUERY_HEAP_TYPE_TIMESTAMP, SL * 2, 0}; if (FAILED(d->CreateDescriptorHeap(&hp, IID_PPV_ARGS(&heap))) || !buf(cb, SL * 1024, D3D12_HEAP_TYPE_UPLOAD, (void **)&map)) return fail("no memory");
    if (FAILED(d->CreateQueryHeap(&qd, IID_PPV_ARGS(&qh))) || !buf(qb, SL * 16, D3D12_HEAP_TYPE_READBACK, (void **)&qmap)) qh = nullptr; else memset(qmap, 0, SL * 16); step = d->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV); logf_("One eye per picture: ready, shaders took %.0f ms", double(qpc() - t0) * 1000 / g_qf.QuadPart); return true;
}
static bool same(ID3D12Resource *z, ID3D12Resource *p) { auto a = z->GetDesc(), b = p->GetDesc(); return w == a.Width && h == a.Height && W == b.Width && H == b.Height && cf == b.Format && df == a.Format; }
static bool sizes(UINT a, UINT b, UINT c, UINT d, DXGI_FORMAT f, DXGI_FORMAT z) { if (w == a && h == b && W == c && H == d && cf == f && df == z) return true; if (depthView(z) == DXGI_FORMAT_UNKNOWN) return fail("unknown depth format"); bool ok = true; for (int e = 0; e < 2; e++) { ok = ok && mk(hc[e], c, d, f, false) && mk(hd[e], a, b, z, false); hv[e] = false; for (Tex *t : {&hf[e], &hu[e]}) { if (t->r) t->r->Release(); *t = {}; } } ok = ok && mk(st, a, b, DXGI_FORMAT_R32_UINT, true) && mk(ht, a, b, DXGI_FORMAT_R32_UINT, true) && mk(rc, c, d, f, true) && mk(rd, c, d, DXGI_FORMAT_R32_FLOAT, true) && mk(fin, c, d, f, true) && mk(nd, a, b, DXGI_FORMAT_R32_FLOAT, true); if (!ok) return fail("no memory for its pictures"); w = a; h = b; W = c; H = d; cf = f; df = z; logf_("One eye per picture: depth %ux%u, picture %ux%u %s", a, b, c, d, fmtName(f)); return true; }
static void put(float (&o)[5][4], const OsrCam &c, Vec from) { Vec p = posOf(c.w) - from; float q[3] = {(float)p.x, (float)p.y, (float)p.z}; for (int i = 0; i < 3; i++) { o[0][i] = q[i]; o[1][i] = c.w.m[i]; o[2][i] = c.w.m[4 + i]; o[3][i] = c.w.m[8 + i]; } for (int i = 0; i < 4; i++) o[i][3] = 0; o[4][0] = -c.t[0]; o[4][1] = c.t[1]; o[4][2] = c.t[2]; o[4][3] = -c.t[3]; }
static void reset() { hv[0] = hv[1] = false; }
// drawn: the picture of eye n, in COMMON; bare and ui: the same without the interface, and the interface alone (or neither), in COMMON. depth: R32_FLOAT or R32G8X24 with a readable plane, in NON_PIXEL_SHADER_RESOURCE. out: the partner, in COMMON. The caller has waited until list number `slot` is off the graphics card
static bool record(ID3D12GraphicsCommandList *l, ID3D12Resource *drawn, ID3D12Resource *bare, ID3D12Resource *ui, ID3D12Resource *depth, int n, const OsrCam &src, const OsrCam &dst, float nearZ, float nearLimit, ID3D12Resource *out) {
    auto dd = depth->GetDesc(), cd = drawn->GetDesc(); if (!sizes((UINT)dd.Width, dd.Height, (UINT)cd.Width, cd.Height, cd.Format, dd.Format)) return false; int o = 1 - n; const auto S = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, U = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
    int k = slot; slot = (slot + 1) % SL; if (qh) { uint64_t *q = qmap + k * 2; if (q[1] > q[0] && hz) { float ms = (float)(double(q[1] - q[0]) * 1000 / hz); gpuMs = gpuMs ? gpuMs * 0.97f + 0.03f * ms : ms; } l->EndQuery(qh, D3D12_QUERY_TYPE_TIMESTAMP, k * 2); }
    const bool ap = bare && ui; if (ap != hadUi) { reset(); hadUi = ap; } if (ap) for (int e = 0; e < 2; e++) if (!hf[e].r && !(mk(hf[e], W, H, cf, false) && mk(hu[e], W, H, DXGI_FORMAT_R8G8B8A8_UNORM, false))) return fail("no memory for the interface");
    auto keep = [&](Tex &t, ID3D12Resource *r) { to(l, t, D3D12_RESOURCE_STATE_COPY_DEST); bar(l, r, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_COPY_SOURCE); l->CopyResource(t.r, r); bar(l, r, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_COMMON); }; keep(hc[n], ap ? bare : drawn); if (ap) { keep(hf[n], drawn); keep(hu[n], ui); } to(l, hd[n], D3D12_RESOURCE_STATE_COPY_DEST); bar(l, depth, S, D3D12_RESOURCE_STATE_COPY_SOURCE); { D3D12_TEXTURE_COPY_LOCATION a{}, b{}; a.pResource = hd[n].r; b.pResource = depth; a.Type = b.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; l->CopyTextureRegion(&a, 0, 0, 0, &b, nullptr); } bar(l, depth, D3D12_RESOURCE_STATE_COPY_SOURCE, S);
    for (Tex *t : {&hc[0], &hc[1], &hd[0], &hd[1]}) to(l, *t, S); for (Tex *t : {&st, &ht, &rc, &rd, &fin, &nd}) to(l, *t, U);
    bool old = hv[o]; Con c{}; Vec from = posOf(dst.w); put(c.s, src, from); put(c.d, dst, from); put(c.h, old ? hcam[o] : dst, from); c.ab[0] = 0; c.ab[1] = nearZ; c.ab[2] = 0.03f; c.ab[3] = old; c.sizes[0] = w; c.sizes[1] = h; c.sizes[2] = W; c.sizes[3] = H; c.flags[2] = 384; c.flags[3] = (uint32_t)(nearLimit * 100); c.edge[0] = 0.75f; c.edge[1] = W / (dst.t[0] + dst.t[1]); memcpy(map + k * 1024, &c, sizeof c); c.flags[1] = 1; memcpy(map + k * 1024 + 512, &c, sizeof c);
    auto ch = heap->GetCPUDescriptorHandleForHeapStart(); auto gh = heap->GetGPUDescriptorHandleForHeapStart(); ch.ptr += (SIZE_T)k * 2 * ND * step; gh.ptr += (UINT64)k * 2 * ND * step; auto at_ = [&](int i) { auto q = ch; q.ptr += (SIZE_T)i * step; return q; }; int i = 0;
    auto srv = [&](Tex &t, DXGI_FORMAT f) { D3D12_SHADER_RESOURCE_VIEW_DESC v{}; v.Format = f; v.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D; v.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; v.Texture2D.MipLevels = 1; dev->CreateShaderResourceView(t.r, &v, at_(i++)); }; auto uav = [&](Tex &t, DXGI_FORMAT f) { D3D12_UNORDERED_ACCESS_VIEW_DESC v{}; v.Format = f; v.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D; dev->CreateUnorderedAccessView(t.r, nullptr, &v, at_(i++)); }; const auto R = DXGI_FORMAT_R32_FLOAT, N = DXGI_FORMAT_R32_UINT;
    const auto Z = depthView(df); srv(hc[n], cf); srv(hd[n], Z); srv(hc[o], cf); srv(hd[o], Z); srv(rc, cf); srv(rd, R); srv(rc, cf); uav(st, N); uav(ht, N); uav(rc, cf); uav(rd, R); uav(fin, cf); uav(nd, R);
    l->SetDescriptorHeaps(1, &heap); l->SetComputeRootSignature(rs); auto va = cb->GetGPUVirtualAddress() + k * 1024; l->SetComputeRootConstantBufferView(0, va); l->SetComputeRootDescriptorTable(1, gh); gh.ptr += 7ull * step; l->SetComputeRootDescriptorTable(2, gh); const UINT dx = (w + 7) / 8, dy = (h + 7) / 8, cx = (W + 7) / 8, cy = (H + 7) / 8;
    l->SetPipelineState(ps[P_CLEAR]); l->Dispatch(dx, dy, 1); uavs(l); l->SetPipelineState(ps[P_SPLAT]); l->Dispatch(dx, dy, 1); if (old) { l->SetComputeRootConstantBufferView(0, va + 512); l->Dispatch(dx, dy, 1); l->SetComputeRootConstantBufferView(0, va); } uavs(l);
    l->SetPipelineState(ps[P_RESOLVE]); l->Dispatch(cx, cy, 1); to(l, rc, S); to(l, rd, S); l->SetPipelineState(ps[P_FILL]); l->Dispatch(cx, cy, 1); Tex *res = &fin; if (ap) { const int e = old ? o : n; for (Tex *t : {&fin, &hf[e], &hu[e]}) to(l, *t, S); to(l, rc, U); i = ND; srv(hf[e], cf); srv(hd[n], Z); srv(hc[e], cf); srv(hd[o], Z); srv(fin, cf); srv(rd, R); srv(hu[e], DXGI_FORMAT_R8G8B8A8_UNORM); uav(st, N); uav(ht, N); uav(rc, cf); uav(rd, R); uav(rc, cf); uav(nd, R);
        auto g2 = heap->GetGPUDescriptorHandleForHeapStart(); g2.ptr += (UINT64)(k * 2 + 1) * ND * step; l->SetComputeRootDescriptorTable(1, g2); g2.ptr += 7ull * step; l->SetComputeRootDescriptorTable(2, g2); l->SetPipelineState(ps[P_UI]); l->Dispatch(cx, cy, 1); res = &rc; composed++; }
    to(l, *res, D3D12_RESOURCE_STATE_COPY_SOURCE); bar(l, out, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_COPY_DEST); l->CopyResource(out, res->r); bar(l, out, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_COMMON);
    if (qh) { l->EndQuery(qh, D3D12_QUERY_TYPE_TIMESTAMP, k * 2 + 1); l->ResolveQueryData(qh, D3D12_QUERY_TYPE_TIMESTAMP, k * 2, 2, qb, k * 16); } hcam[n] = src; hv[n] = true; made++; past += old; return true;
}
}
