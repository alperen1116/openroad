// OpenRoad - C++17 / SDL2 / OpenGL 3.3 (desktop) or OpenGL ES 3.0 (Android) / Bullet Physics
#define GLM_FORCE_RADIANS
#include "gl.h"
#include "shaders.h"
#include "engine.h"
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <btBulletDynamicsCommon.h>
#include <BulletCollision/CollisionShapes/btHeightfieldTerrainShape.h>
#include <vector>
#include <string>
#include <unordered_map>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstdarg>
#include <cstring>
#include <functional>
#include <atomic>

using glm::vec2; using glm::vec3; using glm::vec4; using glm::mat3; using glm::mat4;

static const float PI = 3.14159265358979f;
static FILE* gLog = nullptr;
static void LOG(const char* fmt, ...) {
    char b[1024]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
    fputs(b, stderr); fputc('\n', stderr);
#ifdef __ANDROID__
    SDL_Log("%s", b);
#endif
    if (gLog) { fputs(b, gLog); fputc('\n', gLog); fflush(gLog); }
}
static inline float clampf(float x, float a, float b) { return x < a ? a : (x > b ? b : x); }
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static inline float sstep(float a, float b, float x) { float t = clampf((x - a) / (b - a), 0.f, 1.f); return t * t * (3.f - 2.f * t); }
static float frand() { return (float)rand() / (float)RAND_MAX; }
static float frands() { return frand() * 2.f - 1.f; }

// ============================================================== WORLD
namespace W {
const int GN = 257;
const float CELL = 2.f, HALF = 256.f;
const float RZ = -20.f;

static float hash2(int x, int y) {
    unsigned h = (unsigned)x * 374761393u + (unsigned)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 0xffffff) / 16777215.f;
}
static float vn(float x, float y) {
    int xi = (int)floorf(x), yi = (int)floorf(y);
    float fx = x - xi, fy = y - yi;
    fx = fx * fx * (3.f - 2.f * fx); fy = fy * fy * (3.f - 2.f * fy);
    float a = hash2(xi, yi), b = hash2(xi + 1, yi), c = hash2(xi, yi + 1), d = hash2(xi + 1, yi + 1);
    return lerpf(lerpf(a, b, fx), lerpf(c, d, fx), fy);
}
static float fbm(float x, float y, int o) {
    float s = 0, a = 0.5f, n = 0;
    for (int i = 0; i < o; i++) { s += a * vn(x, y); n += a; x = x * 2.03f + 17.f; y = y * 2.03f + 31.f; a *= 0.5f; }
    return s / n;
}
static float roadX(float z) { return 38.f * sinf(z * 0.011f + 0.6f) + 22.f * sinf(z * 0.027f + 2.f); }
static float baseRoad0(float z) { return 5.f * sinf(z * 0.017f + 1.f) + 3.f * sinf(z * 0.041f + 0.3f); }
static float riverC(float z) { float t = (z - RZ) / 15.f; return expf(-t * t); }
static float baseRoad(float z) {
    float w = expf(-powf((z - RZ) / 30.f, 2.f));
    return lerpf(baseRoad0(z), baseRoad0(RZ), w);
}
static float roadY(float z) { return baseRoad(z) - 2.75f * riverC(z); }
static float Wy() { return baseRoad0(RZ) - 2.3f; }
static float hills(float x, float z) {
    return (fbm(x * 0.0048f + 10.f, z * 0.0048f, 5) - 0.30f) * 44.f + (fbm(x * 0.03f, z * 0.03f + 7.f, 3) - 0.5f) * 6.f;
}
static float terrainH(float x, float z) {
    float rx = roadX(z), ry = roadY(z), d = fabsf(x - rx);
    float w = sstep(6.f, 85.f, d);
    float rc = riverC(z);
    float off = hills(x, z) + 8.f;
    off = lerpf(off, Wy() - 1.6f, rc * 0.88f);
    float h = ry + w * (off - ry);
    h += 0.75f * expf(-powf((d - 5.4f) / 1.4f, 2.f)) * (1.f - 0.7f * rc);
    float edge = fmaxf(fabsf(x), fabsf(z));
    h += sstep(200.f, 255.f, edge) * 70.f;
    return h;
}
static std::vector<float> H;
static float rawH(int i, int j) { i = std::max(0, std::min(GN - 1, i)); j = std::max(0, std::min(GN - 1, j)); return H[i + j * GN]; }
static float gridH(float x, float z) {
    float u = (x + HALF) / CELL, v = (z + HALF) / CELL;
    int i = (int)floorf(u), j = (int)floorf(v);
    i = std::max(0, std::min(GN - 2, i)); j = std::max(0, std::min(GN - 2, j));
    float fu = u - i, fv = v - j;
    float h00 = H[i + j * GN], h10 = H[i + 1 + j * GN], h01 = H[i + (j + 1) * GN], h11 = H[i + 1 + (j + 1) * GN];
    if (fu + fv <= 1.f) return h00 + fu * (h10 - h00) + fv * (h01 - h00);
    return h11 + (1.f - fu) * (h01 - h11) + (1.f - fv) * (h10 - h11);
}
static vec3 normalAt(float x, float z) {
    float e = 1.f;
    float hl = terrainH(x - e, z), hr = terrainH(x + e, z), hd = terrainH(x, z - e), hu = terrainH(x, z + e);
    return glm::normalize(vec3(hl - hr, 2.f * e, hd - hu));
}
}  // namespace W

// ============================================================== MESH BUILDER
struct TV { float p[3]; float n[3]; float c[3]; float m; };
struct MB {
    std::vector<TV> v;
    void push(vec3 p, vec3 n, vec3 c, float m) { TV t; memcpy(t.p, &p, 12); memcpy(t.n, &n, 12); memcpy(t.c, &c, 12); t.m = m; v.push_back(t); }
    void tri(vec3 a, vec3 b, vec3 c, vec3 na, vec3 nb, vec3 nc, vec3 col, float m) { push(a, na, col, m); push(b, nb, col, m); push(c, nc, col, m); }
    void quadN(vec3 a, vec3 b, vec3 c, vec3 d, vec3 n, vec3 col, float m) { tri(a, b, c, n, n, n, col, m); tri(a, c, d, n, n, n, col, m); }
    void quadOut(vec3 a, vec3 b, vec3 c, vec3 d, vec3 hint, vec3 col, float m) {
        vec3 n = glm::cross(b - a, d - a);
        if (glm::length(n) < 1e-9f) return;
        n = glm::normalize(n);
        if (glm::dot(n, hint) < 0) n = -n;
        quadN(a, b, c, d, n, col, m);
    }
    void box(vec3 c, vec3 h, vec3 col, float m, const mat3* R = nullptr) {
        static const vec3 N[6] = { {1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1} };
        for (int f = 0; f < 6; f++) {
            vec3 n = N[f];
            vec3 u = (f < 2) ? vec3(0, 1, 0) : (f < 4 ? vec3(0, 0, 1) : vec3(1, 0, 0));
            vec3 w = glm::cross(n, u);
            vec3 hn = n * h, hu = u * h, hw = w * h;
            vec3 p[4] = { n * h * 1.0f, n * h, n * h, n * h };
            vec3 base = vec3(n.x * h.x, n.y * h.y, n.z * h.z);
            vec3 su = vec3(fabsf(u.x) * h.x, fabsf(u.y) * h.y, fabsf(u.z) * h.z);
            vec3 sw = vec3(fabsf(w.x) * h.x, fabsf(w.y) * h.y, fabsf(w.z) * h.z);
            (void)hn; (void)hu; (void)hw; (void)p;
            vec3 q[4] = { base - su - sw, base + su - sw, base + su + sw, base - su + sw };
            vec3 nn = n;
            if (R) { for (auto& x : q) x = (*R) * x; nn = (*R) * n; }
            for (auto& x : q) x += c;
            quadN(q[0], q[1], q[2], q[3], nn, col, m);
        }
    }
    void disc(vec3 c, vec3 n, vec3 up, float r, int segs, vec3 col, float m) {
        vec3 rt = glm::normalize(glm::cross(up, n));
        vec3 u2 = glm::cross(n, rt);
        for (int i = 0; i < segs; i++) {
            float a0 = 2 * PI * i / segs, a1 = 2 * PI * (i + 1) / segs;
            vec3 p0 = c + (rt * cosf(a0) + u2 * sinf(a0)) * r, p1 = c + (rt * cosf(a1) + u2 * sinf(a1)) * r;
            tri(c, p0, p1, n, n, n, col, m);
        }
    }
    void cyl(vec3 a, vec3 b, float r, int segs, vec3 col, float m, bool caps = true) {
        vec3 ax = glm::normalize(b - a);
        vec3 t = fabsf(ax.y) < 0.9f ? vec3(0, 1, 0) : vec3(1, 0, 0);
        vec3 u = glm::normalize(glm::cross(ax, t)), w = glm::cross(ax, u);
        for (int i = 0; i < segs; i++) {
            float a0 = 2 * PI * i / segs, a1 = 2 * PI * (i + 1) / segs;
            vec3 n0 = u * cosf(a0) + w * sinf(a0), n1 = u * cosf(a1) + w * sinf(a1);
            vec3 p00 = a + n0 * r, p01 = a + n1 * r, p10 = b + n0 * r, p11 = b + n1 * r;
            tri(p00, p10, p11, n0, n0, n1, col, m);
            tri(p00, p11, p01, n0, n1, n1, col, m);
        }
        if (caps) { disc(b, ax, t, r, segs, col, m); disc(a, -ax, t, r, segs, col, m); }
    }
    void grid(const std::vector<vec3>& P, int rows, int cols, bool wrap, const std::function<vec3(vec3)>& outward, vec3 col, float m) {
        std::vector<vec3> Nn(P.size());
        for (int r = 0; r < rows; r++) for (int c = 0; c < cols; c++) {
            int r0 = std::max(r - 1, 0), r1 = std::min(r + 1, rows - 1);
            int c0 = wrap ? (c + cols - 1) % cols : std::max(c - 1, 0), c1 = wrap ? (c + 1) % cols : std::min(c + 1, cols - 1);
            vec3 dr = P[r1 * cols + c] - P[r0 * cols + c], dc = P[r * cols + c1] - P[r * cols + c0];
            vec3 n = glm::cross(dr, dc);
            vec3 o = outward(P[r * cols + c]);
            if (glm::length(n) < 1e-10f) n = o; else n = glm::normalize(n);
            if (glm::dot(n, o) < 0) n = -n;
            Nn[r * cols + c] = n;
        }
        int cm = wrap ? cols : cols - 1;
        for (int r = 0; r < rows - 1; r++) for (int c = 0; c < cm; c++) {
            int c1 = (c + 1) % cols;
            int i00 = r * cols + c, i01 = r * cols + c1, i10 = (r + 1) * cols + c, i11 = (r + 1) * cols + c1;
            tri(P[i00], P[i10], P[i01], Nn[i00], Nn[i10], Nn[i01], col, m);
            tri(P[i01], P[i10], P[i11], Nn[i01], Nn[i10], Nn[i11], col, m);
        }
    }
};

struct Sec { float z, hw, yb, yt, n; };
static void loft(MB& mb, const std::vector<Sec>& S, vec3 col, float mat) {
    const int M = 28;
    std::vector<vec3> P;
    for (auto& s : S) {
        float yc = 0.5f * (s.yb + s.yt), hb = 0.5f * (s.yt - s.yb);
        for (int k = 0; k < M; k++) {
            float a = 2 * PI * k / M, cs = cosf(a), sn = sinf(a);
            float e = 2.f / s.n;
            float x = s.hw * (cs < 0 ? -1.f : 1.f) * powf(fabsf(cs), e);
            float y = yc + hb * (sn < 0 ? -1.f : 1.f) * powf(fabsf(sn), e);
            P.push_back(vec3(x, y, s.z));
        }
    }
    int rows = (int)S.size();
    mb.grid(P, rows, M, true, [&](vec3 p) {
        int best = 0; float bd = 1e9f;
        for (int r = 0; r < rows; r++) { float d = fabsf(S[r].z - p.z); if (d < bd) { bd = d; best = r; } }
        float yc = 0.5f * (S[best].yb + S[best].yt);
        return vec3(p.x, p.y - yc, 0.f) + vec3(0, 0, 0.0001f);
    }, col, mat);
    for (int cap = 0; cap < 2; cap++) {
        int r = cap == 0 ? 0 : rows - 1;
        vec3 n(0, 0, cap == 0 ? -1.f : 1.f);
        vec3 c(0, 0.5f * (S[r].yb + S[r].yt), S[r].z);
        for (int k = 0; k < M; k++) mb.tri(c, P[r * M + k], P[r * M + (k + 1) % M], n, n, n, col, mat);
    }
}

static const vec3 PAINT(0.040f, 0.155f, 0.470f);
static const vec3 BLACK(0.012f, 0.012f, 0.014f);
static const vec3 DGRAY(0.045f, 0.047f, 0.052f);
static const vec3 CHROME(0.80f, 0.82f, 0.86f);
static const vec3 GUN(0.07f, 0.075f, 0.085f);

static const float WHEEL_R = 0.359f;
static const float WXs[4] = { 0.678f, -0.678f, 0.678f, -0.678f };
static const float WZs[4] = { 1.506f, 1.506f, -1.120f, -1.120f };

static void buildTruck(MB& mb) {
    std::vector<Sec> low = {
        {-2.72f,0.90f,0.88f,1.30f,6}, {-2.62f,0.97f,0.80f,1.35f,6}, {-2.30f,1.00f,0.78f,1.36f,6},
        {-1.00f,1.00f,0.78f,1.38f,6}, {0.00f,1.00f,0.78f,1.42f,6}, {1.40f,1.00f,0.78f,1.46f,6},
        {1.65f,1.00f,0.78f,1.52f,5}, {2.40f,0.98f,0.80f,1.57f,5}, {2.62f,0.93f,0.84f,1.52f,5}, {2.72f,0.85f,0.92f,1.42f,5} };
    loft(mb, low, PAINT, 0);
    std::vector<Sec> cab = {
        {-1.00f,0.93f,1.34f,2.28f,8}, {-0.90f,0.95f,1.30f,2.36f,8}, {0.60f,0.95f,1.30f,2.40f,8},
        {1.00f,0.95f,1.30f,2.36f,8}, {1.20f,0.94f,1.30f,2.08f,8}, {1.45f,0.93f,1.30f,1.74f,8} };
    loft(mb, cab, PAINT, 0);

    // glass: windshield, rear window, side windows
    vec3 wn = glm::normalize(vec3(0, 0.59f, 0.81f)) * 0.012f;
    mb.quadOut(vec3(-0.80f, 1.77f, 1.43f) + wn, vec3(0.80f, 1.77f, 1.43f) + wn, vec3(0.78f, 2.30f, 1.04f) + wn, vec3(-0.78f, 2.30f, 1.04f) + wn, vec3(0, 0.6f, 0.8f), vec3(0), 1);
    mb.quadOut(vec3(-0.74f, 1.72f, -1.013f), vec3(0.74f, 1.72f, -1.013f), vec3(0.72f, 2.22f, -1.013f), vec3(-0.72f, 2.22f, -1.013f), vec3(0, 0, -1), vec3(0), 1);
    for (int s = -1; s <= 1; s += 2) {
        float x = 0.962f * s; vec3 out(s, 0, 0);
        mb.quadOut(vec3(x, 1.68f, 1.32f), vec3(x, 1.68f, 0.06f), vec3(x, 2.24f, 0.06f), vec3(x, 2.24f, 1.00f), out, vec3(0), 1);
        mb.quadOut(vec3(x, 1.68f, -0.02f), vec3(x, 1.68f, -0.88f), vec3(x, 2.22f, -0.84f), vec3(x, 2.24f, -0.02f), out, vec3(0), 1);
        // door seams + handles
        float zs[3] = { 1.06f, 0.02f, -0.94f };
        for (int i = 0; i < 3; i++) {
            mb.box(vec3(1.003f * s, 1.05f, zs[i]), vec3(0.004f, 0.28f, 0.006f), vec3(0.006f), 7);
            mb.box(vec3(0.957f * s, 1.55f, zs[i]), vec3(0.004f, 0.18f, 0.006f), vec3(0.006f), 7);
        }
        mb.box(vec3(1.007f * s, 1.43f, 0.28f), vec3(0.012f, 0.022f, 0.085f), CHROME, 2);
        mb.box(vec3(1.007f * s, 1.43f, -0.70f), vec3(0.012f, 0.022f, 0.085f), CHROME, 2);
        // mirrors
        mb.box(vec3(1.06f * s, 1.92f, 1.02f), vec3(0.11f, 0.075f, 0.06f), BLACK, 3);
        mb.box(vec3(0.98f * s, 1.88f, 1.02f), vec3(0.03f, 0.03f, 0.03f), BLACK, 3);
        // rock sliders
        mb.box(vec3(1.045f * s, 0.80f, 0.45f), vec3(0.05f, 0.035f, 1.05f), DGRAY, 3);
        // roof rails
        mb.box(vec3(0.58f * s, 2.45f, 0.05f), vec3(0.022f, 0.025f, 0.80f), BLACK, 3);
        // bed rails
        mb.box(vec3(0.92f * s, 1.52f, -1.80f), vec3(0.085f, 0.17f, 0.83f), PAINT, 0);
        mb.box(vec3(0.92f * s, 1.705f, -1.80f), vec3(0.09f, 0.02f, 0.84f), BLACK, 3);
        // tail lights (tall, vertical)
        mb.box(vec3(0.84f * s, 1.20f, -2.735f), vec3(0.11f, 0.26f, 0.03f), vec3(0.65f, 0.02f, 0.015f), 4);
        mb.box(vec3(0.84f * s, 0.96f, -2.745f), vec3(0.11f, 0.05f, 0.03f), vec3(1.0f, 0.95f, 0.85f), 5);
        mb.box(vec3(0.84f * s, 1.43f, -2.745f), vec3(0.11f, 0.03f, 0.03f), vec3(1.0f, 0.42f, 0.05f), 5);
        // headlights (round)
        mb.disc(vec3(0.72f * s, 1.24f, 2.715f), vec3(0, 0, 1), vec3(0, 1, 0), 0.165f, 20, vec3(1.0f, 0.96f, 0.85f), 5);
        mb.disc(vec3(0.72f * s, 1.24f, 2.705f), vec3(0, 0, 1), vec3(0, 1, 0), 0.20f, 20, CHROME * 0.5f, 2);
        mb.box(vec3(0.62f * s, 0.80f, 2.86f), vec3(0.09f, 0.045f, 0.02f), vec3(1.0f, 0.9f, 0.7f), 5);
        mb.box(vec3(0.35f * s, 0.76f, 2.86f), vec3(0.04f, 0.04f, 0.05f), vec3(0.45f, 0.02f, 0.015f), 4);
        // wheel arch: dark half disc clamped above body bottom + flare arc
        for (int w = 0; w < 4; w++) {
            if ((WXs[w] > 0) != (s > 0)) continue;
            float zc = WZs[w], yc = WHEEL_R;
            std::vector<vec3> ring;
            vec3 center(1.003f * s, 1.00f, zc);
            for (int i = 0; i < 24; i++) {
                float a = PI * i / 23.f;
                float y = std::max(yc + 0.70f * sinf(a), 0.785f);
                ring.push_back(vec3(1.003f * s, y, zc + 0.70f * cosf(a)));
            }
            for (int i = 0; i < 23; i++) mb.tri(center, ring[i], ring[i + 1], vec3(s, 0, 0), vec3(s, 0, 0), vec3(s, 0, 0), vec3(0.004f), 7);
            float xs = 0.975f * s, xe = 1.255f * s, ri = 0.64f, ro = 0.745f;
            for (int i = 0; i < 18; i++) {
                float a0 = PI * i / 18.f, a1 = PI * (i + 1) / 18.f;
                vec3 n0(0, sinf(a0), cosf(a0)), n1(0, sinf(a1), cosf(a1));
                vec3 o0 = vec3(0, yc, zc) + n0 * ro, o1 = vec3(0, yc, zc) + n1 * ro;
                vec3 i0 = vec3(0, yc, zc) + n0 * ri, i1 = vec3(0, yc, zc) + n1 * ri;
                vec3 nm = glm::normalize(n0 + n1);
                mb.quadN(vec3(xs, o0.y, o0.z), vec3(xe, o0.y, o0.z), vec3(xe, o1.y, o1.z), vec3(xs, o1.y, o1.z), nm, DGRAY, 3);
                mb.quadN(vec3(xe, i0.y, i0.z), vec3(xe, o0.y, o0.z), vec3(xe, o1.y, o1.z), vec3(xe, i1.y, i1.z), vec3(s, 0, 0), DGRAY, 3);
                mb.quadN(vec3(xs, i0.y, i0.z), vec3(xe, i0.y, i0.z), vec3(xe, i1.y, i1.z), vec3(xs, i1.y, i1.z), -nm, BLACK, 7);
            }
        }
    }
    // bed
    mb.box(vec3(0, 1.355f, -1.80f), vec3(0.84f, 0.012f, 0.80f), vec3(0.025f), 3);
    mb.box(vec3(0, 1.52f, -2.62f), vec3(0.92f, 0.17f, 0.05f), PAINT, 0);
    mb.box(vec3(0, 1.705f, -2.62f), vec3(0.93f, 0.02f, 0.06f), BLACK, 3);
    mb.box(vec3(0, 1.55f, -0.98f), vec3(0.92f, 0.20f, 0.045f), PAINT, 0);
    // roof lamps and rack
    mb.box(vec3(0, 2.50f, 0.88f), vec3(0.58f, 0.04f, 0.045f), vec3(1.0f, 0.96f, 0.86f), 5);
    mb.box(vec3(0, 2.46f, 0.88f), vec3(0.60f, 0.03f, 0.05f), BLACK, 3);
    for (int i = 0; i < 3; i++) mb.box(vec3(0, 2.46f, -0.5f + i * 0.5f), vec3(0.60f, 0.02f, 0.02f), BLACK, 3);
    // grille + bumpers
    mb.box(vec3(0, 1.24f, 2.72f), vec3(0.44f, 0.16f, 0.025f), BLACK, 3);
    for (int i = 0; i < 4; i++) mb.box(vec3(0, 1.13f + i * 0.08f, 2.745f), vec3(0.42f, 0.012f, 0.012f), vec3(0.45f), 2);
    mb.box(vec3(0, 0.84f, 2.70f), vec3(1.03f, 0.13f, 0.16f), DGRAY, 3);
    mb.box(vec3(0, 0.80f, -2.74f), vec3(1.02f, 0.12f, 0.12f), DGRAY, 3);
    mb.box(vec3(0, 1.62f, 2.45f), vec3(0.18f, 0.015f, 0.35f), DGRAY, 3);
    // underbody
    mb.box(vec3(0, 0.80f, 0), vec3(0.85f, 0.04f, 2.4f), vec3(0.01f), 7);
}

static void buildWheel(MB& mb) {
    const float prof[12][2] = { {0.18f,0.32f},{0.205f,0.38f},{0.215f,0.45f},{0.19f,0.51f},{0.14f,0.545f},{0.06f,0.552f},
                                {-0.06f,0.552f},{-0.14f,0.545f},{-0.19f,0.51f},{-0.215f,0.45f},{-0.205f,0.38f},{-0.18f,0.32f} };
    const int SEG = 56, LUGS = 18;
    std::vector<vec3> P;
    for (int r = 0; r < 12; r++) for (int k = 0; k < SEG; k++) {
        float a = 2 * PI * k / SEG, ph = a * LUGS / (2 * PI);
        float x = prof[r][0], rad = prof[r][1];
        float tread = sstep(0.48f, 0.55f, rad);
        float f1 = ph - floorf(ph), f2 = (ph + 0.5f) - floorf(ph + 0.5f);
        float lug = sstep(0.0f, 0.12f, f1) * (1.f - sstep(0.52f, 0.66f, f1));
        float lug2 = sstep(0.0f, 0.12f, f2) * (1.f - sstep(0.52f, 0.66f, f2));
        float shoulder = sstep(0.09f, 0.15f, fabsf(x));
        float amp = (lug * (1.f - shoulder) + lug2 * shoulder) * 0.035f * tread;
        rad = rad - 0.02f * tread + amp;
        P.push_back(vec3(x, rad * cosf(a), rad * sinf(a)));
    }
    mb.grid(P, 12, SEG, true, [](vec3 p) { return vec3(p.x * 3.f, p.y, p.z); }, vec3(0.012f, 0.012f, 0.013f), 3);
    // white sidewall lettering blocks
    for (int i = 0; i < 12; i++) {
        float th = 0.5f + i * 0.085f;
        float ww = 0.012f + 0.01f * fabsf(sinf(i * 2.3f));
        mat3 R = mat3(glm::rotate(mat4(1), th, vec3(1, 0, 0)));
        mb.box(R * vec3(0.2175f, 0.43f, 0.f), vec3(0.003f, 0.024f, ww), vec3(0.55f), 3, &R);
    }
    // rim
    mb.disc(vec3(0.205f, 0, 0), vec3(1, 0, 0), vec3(0, 1, 0), 0.32f, 40, GUN, 6);
    mb.disc(vec3(0.208f, 0, 0), vec3(1, 0, 0), vec3(0, 1, 0), 0.245f, 40, vec3(0.02f), 6);
    for (int i = 0; i < 24; i++) {
        float a = 2 * PI * i / 24.f;
        vec3 c(0.212f, 0.285f * cosf(a), 0.285f * sinf(a));
        mat3 R = mat3(glm::rotate(mat4(1), a, vec3(1, 0, 0)));
        mb.box(c, vec3(0.008f, 0.014f, 0.014f), CHROME, 2, &R);
    }
    for (int i = 0; i < 8; i++) {
        float a = 2 * PI * i / 8.f + 0.2f;
        mat3 R = mat3(glm::rotate(mat4(1), a, vec3(1, 0, 0)));
        mb.box(R * vec3(0.205f, 0.15f, 0.f), vec3(0.016f, 0.095f, 0.030f), vec3(0.16f, 0.165f, 0.18f), 6, &R);
    }
    mb.disc(vec3(0.225f, 0, 0), vec3(1, 0, 0), vec3(0, 1, 0), 0.075f, 20, CHROME * 0.6f, 2);
    mb.disc(vec3(-0.205f, 0, 0), vec3(-1, 0, 0), vec3(0, 1, 0), 0.32f, 24, vec3(0.01f), 7);
}

static void buildTree(MB& mb) {
    srand(1234);
    mb.cyl(vec3(0, 0, 0), vec3(0, 1.8f, 0), 0.20f, 7, vec3(0.06f, 0.035f, 0.02f), 0, false);
    const int TIERS = 6, SEGS = 18;
    for (int t = 0; t < TIERS; t++) {
        float k = (float)t / (TIERS - 1);
        float r = 2.05f * (1.f - k * 0.78f);
        float y0 = 1.0f + t * 1.15f;
        float hgt = 2.2f - k * 0.7f;
        std::vector<vec3> P;
        vec3 g = vec3(0.020f + 0.012f * k, 0.085f + 0.04f * k, 0.045f + 0.015f * k);
        for (int row = 0; row < 3; row++) {
            for (int s = 0; s < SEGS; s++) {
                float a = 2 * PI * s / SEGS + t * 0.7f;
                float j = 0.82f + 0.38f * frand();
                float rr, yy;
                if (row == 0) { rr = 0.0f; yy = y0 + hgt; }
                else if (row == 1) { rr = r * 0.62f * (0.9f + 0.2f * frand()); yy = y0 + hgt * 0.42f; }
                else { rr = r * j; yy = y0 - ((s & 1) ? 0.22f : 0.0f); }
                P.push_back(vec3(rr * cosf(a), yy, rr * sinf(a)));
            }
        }
        mb.grid(P, 3, SEGS, true, [&](vec3 p) { return glm::normalize(vec3(p.x, 0.6f, p.z) + vec3(0.001f)); }, g, 0);
    }
}

// ============================================================== GL HELPERS
struct Prog {
    GLuint id = 0;
    std::unordered_map<std::string, GLint> loc;
    GLint L(const char* n) { auto it = loc.find(n); if (it != loc.end()) return it->second; GLint l = glGetUniformLocation(id, n); loc[n] = l; return l; }
    void use() { glUseProgram(id); }
    void i1(const char* n, int v) { glUniform1i(L(n), v); }
    void f1(const char* n, float v) { glUniform1f(L(n), v); }
    void f2(const char* n, float a, float b) { glUniform2f(L(n), a, b); }
    void v3(const char* n, vec3 v) { glUniform3f(L(n), v.x, v.y, v.z); }
    void m4(const char* n, const mat4& m) { glUniformMatrix4fv(L(n), 1, GL_FALSE, glm::value_ptr(m)); }
    void m3(const char* n, const mat3& m) { glUniformMatrix3fv(L(n), 1, GL_FALSE, glm::value_ptr(m)); }
};
static GLuint compileSh(GLenum t, std::vector<const char*> src, const char* name) {
    GLuint s = glCreateShader(t);
    glShaderSource(s, (GLsizei)src.size(), src.data(), nullptr);
    glCompileShader(s);
    GLint ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char b[4096]; glGetShaderInfoLog(s, sizeof b, nullptr, b); LOG("SHADER HATASI (%s):\n%s", name, b); return 0; }
    return s;
}
static bool makeProg(Prog& p, const char* name, const char* vs, const char* fs, bool vHead, bool fHead) {
    std::vector<const char*> vsrc = { GLSL_VER }, fsrc = { GLSL_VER };
#ifdef OR_GLES
    // OpenGL ES has no gl_ClipDistance: pass the clip value as a varying and discard in the fragment shader
    std::string vheadES, fsES, fheadES;
    if (vHead) {
        vheadES = VS_HEAD;
        size_t k = vheadES.find("gl_ClipDistance[0]");
        if (k != std::string::npos) vheadES.replace(k, 18, "vClip");
        vheadES = "out float vClip;\n" + vheadES;
        vsrc.push_back(vheadES.c_str());
    }
    vsrc.push_back(vs);
    if (fHead) { fheadES = FS_HEAD; fsrc.push_back(fheadES.c_str()); }
    fsES = fs;
    if (vHead) {
        size_t k = fsES.find("void main(){");
        if (k != std::string::npos) fsES.replace(k, 12, "void main(){ if (vClip < 0.0) discard;");
        fsES = "in float vClip;\n" + fsES;
    }
    fsrc.push_back(fsES.c_str());
#else
    if (vHead) vsrc.push_back(VS_HEAD);
    vsrc.push_back(vs);
    if (fHead) fsrc.push_back(FS_HEAD);
    fsrc.push_back(fs);
#endif
    GLuint v = compileSh(GL_VERTEX_SHADER, vsrc, name), f = compileSh(GL_FRAGMENT_SHADER, fsrc, name);
    if (!v || !f) return false;
    p.id = glCreateProgram();
    glAttachShader(p.id, v); glAttachShader(p.id, f);
    glLinkProgram(p.id);
    GLint ok = 0; glGetProgramiv(p.id, GL_LINK_STATUS, &ok);
    if (!ok) { char b[4096]; glGetProgramInfoLog(p.id, sizeof b, nullptr, b); LOG("LINK HATASI (%s):\n%s", name, b); return false; }
    glDeleteShader(v); glDeleteShader(f);
    return true;
}
struct VAOBuf { GLuint vao = 0, vbo = 0, ibo = 0; int count = 0; };
static VAOBuf uploadMesh(const std::vector<TV>& v) {
    VAOBuf b;
    glGenVertexArrays(1, &b.vao); glBindVertexArray(b.vao);
    glGenBuffers(1, &b.vbo); glBindBuffer(GL_ARRAY_BUFFER, b.vbo);
    glBufferData(GL_ARRAY_BUFFER, v.size() * sizeof(TV), v.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(TV), (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(TV), (void*)12);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(TV), (void*)24);
    glEnableVertexAttribArray(3); glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, sizeof(TV), (void*)36);
    b.count = (int)v.size();
    return b;
}

struct TT { float p[3]; float n[3]; float uv[2]; float m; };
static VAOBuf uploadMeshT(const std::vector<TT>& v) {
    VAOBuf b;
    glGenVertexArrays(1, &b.vao); glBindVertexArray(b.vao);
    glGenBuffers(1, &b.vbo); glBindBuffer(GL_ARRAY_BUFFER, b.vbo);
    glBufferData(GL_ARRAY_BUFFER, v.size() * sizeof(TT), v.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(TT), (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(TT), (void*)12);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(TT), (void*)24);
    glEnableVertexAttribArray(3); glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, sizeof(TT), (void*)32);
    b.count = (int)v.size();
    return b;
}

// ============================================================== GAME STATE
struct Cfg { int w = 1280, h = 720; bool msaa = true; int testFrames = 0; std::string shot; float tz = -9999.f; float tx = 0; int cam = 0; bool drive = false; bool full = false; float yawOff = 0; bool touch = false; bool touchTest = false; };
static Cfg cfg;

static Prog pTruckT; static bool gTexTruck = false; static GLuint gTruckTexId = 0;
static Prog pSky, pTerrain, pTree, pTruck, pDepthTruck, pDepthTree, pWater, pTrack, pPart, pFlake, pUI, pBlit;
struct Coin { vec3 p; float ph; bool got; };
static std::vector<Coin> gCoins; static int gMoney = 0; static bool gHasCoin = false;
static VAOBuf gCoin;
static VAOBuf gTerrain, gTruck, gWheel, gWater, gSkyVAO, gFlake, gTrackBuf;
static GLuint gTreeMeshVBO = 0, gTreeVAO[2] = { 0, 0 }, gTreeInst[2] = { 0, 0 };
static int gTreeVerts = 0;
static GLuint gTreeMeshVBOF = 0, gTreeVAOF = 0, gTreeInstF = 0; static int gTreeVertsF = 0; static bool gTreeBaked = false;
static GLuint gPartVAO = 0, gPartVBO = 0;
static GLuint gShadowFBO = 0, gShadowTex = 0; static int gShadowSize = 2048;
static GLuint gReflFBO = 0, gReflTex = 0, gReflDepth = 0; static int gReflW = 0, gReflH = 0;
static int gScrW = 1280, gScrH = 720;      // size of the 3D render (can be smaller than the window on phones)
static int gWinW = 1280, gWinH = 720;      // real drawable size (touch controls, final output)
static float gScale = 1.f;                 // render scale
static GLuint gSceneFBO = 0, gSceneTex = 0, gSceneDepth = 0;
static int gQuality = 2;

struct TreeInst { float x, y, z, rot, sxz, sy; };
static std::vector<TreeInst> gTrees;

static const float COM_Y = 0.95f;
struct Vehicle {
    btDefaultCollisionConfiguration* cc; btCollisionDispatcher* disp; btBroadphaseInterface* bp;
    btSequentialImpulseConstraintSolver* solver; btDiscreteDynamicsWorld* world;
    btRigidBody* chassis; btRaycastVehicle* veh; btVehicleRaycaster* rc;
    btRaycastVehicle::btVehicleTuning tuning;
    float steer = 0;
} V;

static void makeShadowFBO(int size) {
    if (gShadowFBO) { glDeleteFramebuffers(1, &gShadowFBO); glDeleteTextures(1, &gShadowTex); }
    gShadowSize = size;
    glGenTextures(1, &gShadowTex); glBindTexture(GL_TEXTURE_2D, gShadowTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT32F, size, size, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glGenFramebuffers(1, &gShadowFBO); glBindFramebuffer(GL_FRAMEBUFFER, gShadowFBO);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, gShadowTex, 0);
#ifdef OR_GLES
    { GLenum none = GL_NONE; glDrawBuffers(1, &none); glReadBuffer(GL_NONE); }
#else
    glDrawBuffer(GL_NONE); glReadBuffer(GL_NONE);
#endif
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) LOG("Golge FBO eksik");
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}
static void makeReflFBO(int w, int h) {
    if (gReflFBO) { glDeleteFramebuffers(1, &gReflFBO); glDeleteTextures(1, &gReflTex); glDeleteRenderbuffers(1, &gReflDepth); }
    gReflW = w; gReflH = h;
    glGenTextures(1, &gReflTex); glBindTexture(GL_TEXTURE_2D, gReflTex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenRenderbuffers(1, &gReflDepth); glBindRenderbuffer(GL_RENDERBUFFER, gReflDepth);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);
    glGenFramebuffers(1, &gReflFBO); glBindFramebuffer(GL_FRAMEBUFFER, gReflFBO);
    // try a half-float colour buffer first; many phones lack it, then fall back to 8-bit
    for (int attempt = 0; attempt < 2; attempt++) {
        if (attempt == 0) glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, w, h, 0, GL_RGBA, GL_HALF_FLOAT, nullptr);
        else glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, gReflTex, 0);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, gReflDepth);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) break;
        if (attempt == 1) LOG("Yansima FBO eksik");
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

static void applyWinSize() {
    if (gSceneFBO) { glDeleteFramebuffers(1, &gSceneFBO); glDeleteTextures(1, &gSceneTex); glDeleteRenderbuffers(1, &gSceneDepth); gSceneFBO = 0; }
    gScrW = gWinW; gScrH = gWinH;
    if (gScale >= 0.999f) return;
    gScrW = std::max(64, (int)(gWinW * gScale)); gScrH = std::max(64, (int)(gWinH * gScale));
    glGenTextures(1, &gSceneTex); glBindTexture(GL_TEXTURE_2D, gSceneTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, gScrW, gScrH, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenRenderbuffers(1, &gSceneDepth); glBindRenderbuffer(GL_RENDERBUFFER, gSceneDepth);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, gScrW, gScrH);
    glGenFramebuffers(1, &gSceneFBO); glBindFramebuffer(GL_FRAMEBUFFER, gSceneFBO);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, gSceneTex, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, gSceneDepth);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        LOG("Sahne FBO eksik, tam cozunurluge donuluyor");
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDeleteFramebuffers(1, &gSceneFBO); glDeleteTextures(1, &gSceneTex); glDeleteRenderbuffers(1, &gSceneDepth);
        gSceneFBO = 0; gScale = 1.f; gScrW = gWinW; gScrH = gWinH; return;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    LOG("3B cozunurluk %dx%d, pencere %dx%d (olcek %.2f)", gScrW, gScrH, gWinW, gWinH, gScale);
}

// ============================================================== PARTICLES
struct Part { vec3 p, v; float life, maxLife, size, grow, alpha, type, rot, drag, grav; };
static std::vector<Part> gParts;
static const size_t MAXP = 7000;
static void addPart(vec3 p, vec3 v, float life, float size, float grow, float alpha, float type, float drag, float grav) {
    if (gParts.size() >= MAXP) return;
    Part q; q.p = p; q.v = v; q.life = q.maxLife = life; q.size = size; q.grow = grow; q.alpha = alpha; q.type = type; q.rot = frand() * 6.28f; q.drag = drag; q.grav = grav;
    gParts.push_back(q);
}

// ============================================================== AUDIO
struct AudioState { std::atomic<float> rpm{0.2f}, thr{0}, speed{0}, water{0}, ding{0}; } gAud;
static SDL_AudioDeviceID gAudDev = 0;
static void audioCB(void*, Uint8* stream, int len) {
    static float lp1 = 0, lp2 = 0, lp3 = 0, dp1 = 0, dp2 = 0;
    float* o = (float*)stream; int n = len / (int)sizeof(float) / 2;
    float rpm = gAud.rpm, thr = gAud.thr, sp = gAud.speed, wt = gAud.water, dg = gAud.ding;
    static EngineSynth eng;
    for (int i = 0; i < n; i++) {
        float e = eng.next(rpm, thr);
        float r = (float)(rand() & 0xffff) / 32768.f - 1.f;
        lp1 += (r - lp1) * 0.05f; lp2 += (r - lp2) * 0.25f; lp3 += (r - lp3) * 0.6f;
        float wind = lp1 * clampf(sp / 35.f, 0.f, 1.f) * 0.5f;
        float crunch = lp2 * clampf(sp / 12.f, 0.f, 1.f) * 0.10f;
        float splash = lp3 * wt * clampf(sp / 6.f + 0.2f, 0.f, 1.f) * 0.22f;
        float dn = 0.f;
        if (dg > 0.0005f) {
            dp1 += 1318.5f / 44100.f; if (dp1 > 1) dp1 -= 1; dp2 += 1975.5f / 44100.f; if (dp2 > 1) dp2 -= 1;
            dn = (sinf(6.2832f * dp1) * 0.55f + sinf(6.2832f * dp2) * 0.35f) * dg * dg * 0.55f;
            dg *= 0.99987f;
        }
        float s = (e + wind + crunch + splash) * 0.45f + dn;
        o[i * 2] = s; o[i * 2 + 1] = s;
    }
    gAud.ding = dg;
}

// ============================================================== MAIN
struct Tracks { int head = 0, count = 0, cap = 12000; vec3 prevL[4], prevR[4]; bool has[4] = { false, false, false, false }; } gTr;

static void trackQuadWrite(vec3 a, vec3 b, vec3 c, vec3 d, float al) {
    float buf[24];
    vec3 q[6] = { a, b, c, a, c, d };
    for (int i = 0; i < 6; i++) { buf[i * 4] = q[i].x; buf[i * 4 + 1] = q[i].y; buf[i * 4 + 2] = q[i].z; buf[i * 4 + 3] = al; }
    glBindBuffer(GL_ARRAY_BUFFER, gTrackBuf.vbo);
    glBufferSubData(GL_ARRAY_BUFFER, (GLintptr)gTr.head * 24 * sizeof(float), sizeof buf, buf);
    gTr.head = (gTr.head + 1) % gTr.cap;
    if (gTr.count < gTr.cap) gTr.count++;
}

static mat4 mat4FromBt(const btTransform& t) { float m[16]; t.getOpenGLMatrix(m); return glm::make_mat4(m); }
static float wrapAng(float a) { while (a > PI) a -= 2 * PI; while (a < -PI) a += 2 * PI; return a; }

static void buildWorld() {
    W::H.resize(W::GN * W::GN);
    for (int j = 0; j < W::GN; j++) for (int i = 0; i < W::GN; i++)
        W::H[i + j * W::GN] = W::terrainH(-W::HALF + i * W::CELL, -W::HALF + j * W::CELL);
    // render mesh
    std::vector<float> vb; vb.reserve(W::GN * W::GN * 7);
    for (int j = 0; j < W::GN; j++) for (int i = 0; i < W::GN; i++) {
        float x = -W::HALF + i * W::CELL, z = -W::HALF + j * W::CELL, h = W::H[i + j * W::GN];
        vec3 n = W::normalAt(x, z);
        float v[7] = { x, h, z, n.x, n.y, n.z, x - W::roadX(z) };
        vb.insert(vb.end(), v, v + 7);
    }
    std::vector<unsigned> ib; ib.reserve((W::GN - 1) * (W::GN - 1) * 6);
    for (int j = 0; j < W::GN - 1; j++) for (int i = 0; i < W::GN - 1; i++) {
        unsigned a = i + j * W::GN, b = a + 1, c = a + W::GN, d = c + 1;
        unsigned t[6] = { a, c, b, b, c, d };
        ib.insert(ib.end(), t, t + 6);
    }
    glGenVertexArrays(1, &gTerrain.vao); glBindVertexArray(gTerrain.vao);
    glGenBuffers(1, &gTerrain.vbo); glBindBuffer(GL_ARRAY_BUFFER, gTerrain.vbo);
    glBufferData(GL_ARRAY_BUFFER, vb.size() * 4, vb.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 28, (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 28, (void*)12);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, 28, (void*)24);
    glGenBuffers(1, &gTerrain.ibo); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gTerrain.ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, ib.size() * 4, ib.data(), GL_STATIC_DRAW);
    gTerrain.count = (int)ib.size();
    // water
    float wy = W::Wy();
    float wq[12] = { -260, wy, W::RZ - 34, 260, wy, W::RZ - 34, -260, wy, W::RZ + 34, 260, wy, W::RZ + 34 };
    glGenVertexArrays(1, &gWater.vao); glBindVertexArray(gWater.vao);
    glGenBuffers(1, &gWater.vbo); glBindBuffer(GL_ARRAY_BUFFER, gWater.vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof wq, wq, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 12, (void*)0);
    // trees
    srand(99);
    std::vector<unsigned char> occ(128 * 128, 0);
    int tries = 0;
    while (gTrees.size() < 4200 && tries < 120000) {
        tries++;
        float x = (frand() * 2 - 1) * 245.f, z = (frand() * 2 - 1) * 245.f;
        float sd = x - W::roadX(z);
        if (fabsf(sd) < 8.5f) continue;
        float h = W::terrainH(x, z);
        if (h < W::Wy() + 0.7f) continue;
        vec3 n = W::normalAt(x, z);
        if (n.y < 0.74f) continue;
        float f = W::fbm(x * 0.014f + 50.f, z * 0.014f, 3);
        float prob = sstep(0.36f, 0.58f, f);
        if (fabsf(sd) < 18.f) prob *= 0.55f;
        if (frand() > prob) continue;
        int cx = (int)((x + 256) / 4), cz = (int)((z + 256) / 4);
        if (occ[cx + cz * 128]) continue;
        occ[cx + cz * 128] = 1;
        TreeInst t; t.x = x; t.y = h - 0.15f; t.z = z; t.rot = frand() * 6.28f;
        float s = 0.75f + frand() * 0.75f; t.sxz = s * (0.9f + 0.25f * frand()); t.sy = s * (0.95f + 0.35f * frand());
        gTrees.push_back(t);
    }
    LOG("agac sayisi: %d", (int)gTrees.size());
}

static std::string gBase;
#ifdef __ANDROID__
// Android: copy the model files from the APK (assets) to internal storage once, then read them like normal files
static void stageAssets() {
    const char* names[] = { "truck.bin", "wheel.bin", "truck.tex", "tree0.bin", "tree1.bin", "coin.bin" };
    for (const char* n : names) {
        SDL_RWops* in = SDL_RWFromFile(n, "rb");
        if (!in) { LOG("asset yok: %s", n); continue; }
        Sint64 sz = SDL_RWsize(in);
        FILE* old = fopen((gBase + n).c_str(), "rb");
        bool same = false;
        if (old) { fseek(old, 0, SEEK_END); same = (Sint64)ftell(old) == sz; fclose(old); }
        if (!same && sz > 0) {
            std::vector<char> buf((size_t)sz);
            SDL_RWread(in, buf.data(), 1, (size_t)sz);
            FILE* out = fopen((gBase + n).c_str(), "wb");
            if (out) { fwrite(buf.data(), 1, buf.size(), out); fclose(out); LOG("asset kopyalandi: %s (%d bayt)", n, (int)sz); }
            else LOG("asset yazilamadi: %s", n);
        }
        SDL_RWclose(in);
    }
}
#endif
static bool loadBin(const char* name, std::vector<TV>& out) {
    FILE* f = fopen((gBase + name).c_str(), "rb");
    if (!f) f = fopen(name, "rb");
    if (!f) return false;
    char mg[4]; unsigned n = 0;
    if (fread(mg, 1, 4, f) != 4 || memcmp(mg, "TRK1", 4) != 0 || fread(&n, 4, 1, f) != 1 || n == 0 || n > 4000000) { fclose(f); return false; }
    out.resize(n);
    size_t got = fread(out.data(), sizeof(TV), n, f);
    fclose(f);
    if (got != n) { out.clear(); return false; }
    return true;
}

static bool loadBinT(const char* name, std::vector<TT>& out) {
    FILE* f = fopen((gBase + name).c_str(), "rb");
    if (!f) f = fopen(name, "rb");
    if (!f) return false;
    char mg[4]; unsigned n = 0;
    if (fread(mg, 1, 4, f) != 4 || memcmp(mg, "TRK2", 4) != 0 || fread(&n, 4, 1, f) != 1 || n == 0 || n > 4000000) { fclose(f); return false; }
    out.resize(n);
    size_t got = fread(out.data(), sizeof(TT), n, f);
    fclose(f);
    if (got != n) { out.clear(); return false; }
    return true;
}
static GLuint loadTexRaw(const char* name) {
    FILE* f = fopen((gBase + name).c_str(), "rb");
    if (!f) f = fopen(name, "rb");
    if (!f) return 0;
    char mg[4]; unsigned wh[2] = { 0, 0 };
    if (fread(mg, 1, 4, f) != 4 || memcmp(mg, "TEX1", 4) != 0 || fread(wh, 4, 2, f) != 2 || wh[0] == 0 || wh[0] > 8192 || wh[1] == 0 || wh[1] > 8192) { fclose(f); return 0; }
    std::vector<unsigned char> px((size_t)wh[0] * wh[1] * 3);
    size_t got = fread(px.data(), 1, px.size(), f); fclose(f);
    if (got != px.size()) return 0;
    GLuint t = 0; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    std::vector<unsigned char> rgba((size_t)wh[0] * wh[1] * 4);
    for (size_t i = 0, n = (size_t)wh[0] * wh[1]; i < n; i++) { rgba[i * 4] = px[i * 3]; rgba[i * 4 + 1] = px[i * 3 + 1]; rgba[i * 4 + 2] = px[i * 3 + 2]; rgba[i * 4 + 3] = 255; }
    glTexImage2D(GL_TEXTURE_2D, 0, GL_SRGB8_ALPHA8, (GLsizei)wh[0], (GLsizei)wh[1], 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    return t;
}

static void buildMeshes() {
    std::vector<TV> tvv, wvv;
    {
        std::vector<TT> a, b;
        if (loadBinT("truck.bin", a) && loadBinT("wheel.bin", b) && (gTruckTexId = loadTexRaw("truck.tex")) != 0) {
            gTruck = uploadMeshT(a); gWheel = uploadMeshT(b); gTexTruck = true;
            LOG("dokulu arac modeli yuklendi: %d + %d ucgen", (int)a.size() / 3, (int)b.size() / 3);
        }
    }
    if (!gTexTruck) {
    if (loadBin("truck.bin", tvv)) { gTruck = uploadMesh(tvv); LOG("Blender arac modeli yuklendi: %d ucgen", (int)tvv.size() / 3); }
    else { MB t; buildTruck(t); gTruck = uploadMesh(t.v); LOG("yedek arac modeli kullanildi"); }
    if (loadBin("wheel.bin", wvv)) { gWheel = uploadMesh(wvv); LOG("Blender tekerlek modeli yuklendi: %d ucgen", (int)wvv.size() / 3); }
    else { MB w; buildWheel(w); gWheel = uploadMesh(w.v); LOG("yedek tekerlek modeli kullanildi"); }
    }
    std::vector<TV> tr, trF;
    if (loadBin("tree0.bin", tr) && loadBin("tree1.bin", trF)) { gTreeBaked = true; LOG("agac modeli yuklendi: %d + %d ucgen", (int)tr.size() / 3, (int)trF.size() / 3); }
    else { MB t0; buildTree(t0); tr = t0.v; trF.clear(); LOG("yedek agac modeli kullanildi"); }
    gTreeVerts = (int)tr.size();
    glGenBuffers(1, &gTreeMeshVBO); glBindBuffer(GL_ARRAY_BUFFER, gTreeMeshVBO);
    glBufferData(GL_ARRAY_BUFFER, tr.size() * sizeof(TV), tr.data(), GL_STATIC_DRAW);
    for (int k = 0; k < 2; k++) {
        glGenVertexArrays(1, &gTreeVAO[k]); glBindVertexArray(gTreeVAO[k]);
        glBindBuffer(GL_ARRAY_BUFFER, gTreeMeshVBO);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(TV), (void*)0);
        glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(TV), (void*)12);
        glEnableVertexAttribArray(2); glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(TV), (void*)24);
        glGenBuffers(1, &gTreeInst[k]); glBindBuffer(GL_ARRAY_BUFFER, gTreeInst[k]);
        glBufferData(GL_ARRAY_BUFFER, 5000 * 24, nullptr, GL_STREAM_DRAW);
        glEnableVertexAttribArray(3); glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, 24, (void*)0); glVertexAttribDivisor(3, 1);
        glEnableVertexAttribArray(4); glVertexAttribPointer(4, 2, GL_FLOAT, GL_FALSE, 24, (void*)16); glVertexAttribDivisor(4, 1);
    }
    if (gTreeBaked) {
        gTreeVertsF = (int)trF.size();
        glGenBuffers(1, &gTreeMeshVBOF); glBindBuffer(GL_ARRAY_BUFFER, gTreeMeshVBOF);
        glBufferData(GL_ARRAY_BUFFER, trF.size() * sizeof(TV), trF.data(), GL_STATIC_DRAW);
        glGenVertexArrays(1, &gTreeVAOF); glBindVertexArray(gTreeVAOF);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(TV), (void*)0);
        glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(TV), (void*)12);
        glEnableVertexAttribArray(2); glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(TV), (void*)24);
        glGenBuffers(1, &gTreeInstF); glBindBuffer(GL_ARRAY_BUFFER, gTreeInstF);
        glBufferData(GL_ARRAY_BUFFER, 5000 * 24, nullptr, GL_STREAM_DRAW);
        glEnableVertexAttribArray(3); glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, 24, (void*)0); glVertexAttribDivisor(3, 1);
        glEnableVertexAttribArray(4); glVertexAttribPointer(4, 2, GL_FLOAT, GL_FALSE, 24, (void*)16); glVertexAttribDivisor(4, 1);
    }
    { std::vector<TV> cv; if (loadBin("coin.bin", cv)) { gCoin = uploadMesh(cv); gHasCoin = true; LOG("jeton modeli yuklendi: %d ucgen", (int)cv.size() / 3); } }
    // sky vao (empty)
    glGenVertexArrays(1, &gSkyVAO.vao);
    // flakes
    std::vector<float> seeds(2600 * 3);
    for (auto& s : seeds) s = frand();
    glGenVertexArrays(1, &gFlake.vao); glBindVertexArray(gFlake.vao);
    glGenBuffers(1, &gFlake.vbo); glBindBuffer(GL_ARRAY_BUFFER, gFlake.vbo);
    glBufferData(GL_ARRAY_BUFFER, seeds.size() * 4, seeds.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 12, (void*)0);
    gFlake.count = 2600;
    // particles
    glGenVertexArrays(1, &gPartVAO); glBindVertexArray(gPartVAO);
    glGenBuffers(1, &gPartVBO); glBindBuffer(GL_ARRAY_BUFFER, gPartVBO);
    glBufferData(GL_ARRAY_BUFFER, MAXP * 32, nullptr, GL_STREAM_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 32, (void*)0); glVertexAttribDivisor(0, 1);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 32, (void*)16); glVertexAttribDivisor(1, 1);
    // tracks
    glGenVertexArrays(1, &gTrackBuf.vao); glBindVertexArray(gTrackBuf.vao);
    glGenBuffers(1, &gTrackBuf.vbo); glBindBuffer(GL_ARRAY_BUFFER, gTrackBuf.vbo);
    glBufferData(GL_ARRAY_BUFFER, (size_t)gTr.cap * 24 * 4, nullptr, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 16, (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, 16, (void*)12);
}

static void buildPhysics() {
    V.cc = new btDefaultCollisionConfiguration();
    V.disp = new btCollisionDispatcher(V.cc);
    V.bp = new btDbvtBroadphase();
    V.solver = new btSequentialImpulseConstraintSolver();
    V.world = new btDiscreteDynamicsWorld(V.disp, V.bp, V.solver, V.cc);
    V.world->setGravity(btVector3(0, -9.81f, 0));
    V.world->getSolverInfo().m_numIterations = 14;
    float mn = 1e9f, mx = -1e9f;
    for (float h : W::H) { mn = std::min(mn, h); mx = std::max(mx, h); }
    auto* hf = new btHeightfieldTerrainShape(W::GN, W::GN, W::H.data(), 1.f, mn, mx, 1, PHY_FLOAT, false);
    hf->setLocalScaling(btVector3(W::CELL, 1.f, W::CELL));
    btTransform tt; tt.setIdentity(); tt.setOrigin(btVector3(0, (mn + mx) * 0.5f, 0));
    auto* ms = new btDefaultMotionState(tt);
    auto* tb = new btRigidBody(btRigidBody::btRigidBodyConstructionInfo(0, ms, hf, btVector3(0, 0, 0)));
    tb->setFriction(1.f);
    V.world->addRigidBody(tb);
    // tree colliders near the road
    auto* trunk = new btCylinderShape(btVector3(0.3f, 3.f, 0.3f));
    int nc = 0;
    for (auto& t : gTrees) {
        if (fabsf(t.x - W::roadX(t.z)) > 34.f) continue;
        btTransform tr; tr.setIdentity(); tr.setOrigin(btVector3(t.x, t.y + 3.f, t.z));
        auto* m2 = new btDefaultMotionState(tr);
        auto* b = new btRigidBody(btRigidBody::btRigidBodyConstructionInfo(0, m2, trunk, btVector3(0, 0, 0)));
        V.world->addRigidBody(b); nc++;
    }
    LOG("agac carpisma gövdesi: %d", nc);
    // chassis
    auto* comp = new btCompoundShape();
    btTransform t1; t1.setIdentity(); t1.setOrigin(btVector3(0, 0.92f - COM_Y, -0.01f));
    comp->addChildShape(t1, new btBoxShape(btVector3(0.98f, 0.37f, 2.72f)));
    btTransform t2; t2.setIdentity(); t2.setOrigin(btVector3(0, 1.74f - COM_Y, 1.8f));
    comp->addChildShape(t2, new btBoxShape(btVector3(0.95f, 0.45f, 0.95f)));
    float mass = 2300.f;
    btVector3 inertia; comp->calculateLocalInertia(mass, inertia);
    btTransform st; st.setIdentity();
    float sx = W::roadX(-200.f), sy = W::roadY(-200.f);
    st.setOrigin(btVector3(sx, sy + COM_Y + 0.9f, -200.f));
    auto* cms = new btDefaultMotionState(st);
    V.chassis = new btRigidBody(btRigidBody::btRigidBodyConstructionInfo(mass, cms, comp, inertia));
    V.chassis->setActivationState(DISABLE_DEACTIVATION);
    V.chassis->setDamping(0.01f, 0.25f);
    V.world->addRigidBody(V.chassis);
    V.rc = new btDefaultVehicleRaycaster(V.world);
    V.veh = new btRaycastVehicle(V.tuning, V.chassis, V.rc);
    V.world->addVehicle(V.veh);
    V.veh->setCoordinateSystem(0, 1, 2);
    V.tuning.m_suspensionStiffness = 17.f;
    V.tuning.m_suspensionCompression = 3.8f;
    V.tuning.m_suspensionDamping = 4.6f;
    V.tuning.m_maxSuspensionTravelCm = 60.f;
    V.tuning.m_frictionSlip = 1.4f;
    V.tuning.m_maxSuspensionForce = 70000.f;
    for (int i = 0; i < 4; i++) {
        btVector3 cp(WXs[i], 1.0f - COM_Y - 0.0f + 0.0f, WZs[i]);
        cp.setY(WHEEL_R + 0.36f - COM_Y);
        btWheelInfo& w = V.veh->addWheel(cp, btVector3(0, -1, 0), btVector3(-1, 0, 0), 0.5f, WHEEL_R, V.tuning, i < 2);
        w.m_rollInfluence = 0.12f;
        w.m_suspensionStiffness = 17.f;
        w.m_wheelsDampingCompression = 3.8f;
        w.m_wheelsDampingRelaxation = 4.6f;
        w.m_frictionSlip = 1.4f;
        w.m_maxSuspensionTravelCm = 60.f;
        w.m_maxSuspensionForce = 70000.f;
    }
}

static void resetTruck(float x, float z, float yaw) {
    btTransform t; t.setIdentity();
    float y = W::terrainH(x, z);
    t.setOrigin(btVector3(x, y + COM_Y + 1.0f, z));
    btQuaternion q; q.setEuler(yaw, 0, 0);
    t.setRotation(q);
    V.chassis->setWorldTransform(t);
    V.chassis->getMotionState()->setWorldTransform(t);
    V.chassis->setLinearVelocity(btVector3(0, 0, 0));
    V.chassis->setAngularVelocity(btVector3(0, 0, 0));
    V.chassis->clearForces();
}

// ============================================================== TOUCH CONTROLS
struct TBtn { float cx = 0, cy = 0, r = 0; int shape = 0; vec3 tint; bool down = false; };
enum { B_LEFT, B_RIGHT, B_GAS, B_BRAKE, B_HAND, B_CAM, B_RESET, B_LIGHT, B_COUNT };
static TBtn gBtn[B_COUNT];
static bool gTouchUI = false;
struct Finger { vec2 p, last; bool camera; };
static std::unordered_map<long long, Finger> gFing;
static void layoutTouch(float w, float h) {
    float u = std::min(w, h), m = 0.05f * u;
    float rs = 0.13f * u, rg = 0.16f * u, rb = 0.12f * u, rh = 0.075f * u, rt = 0.062f * u;
    gBtn[B_LEFT] = { m + rs, h - m - rs, rs, 0, vec3(0.35f, 0.55f, 0.95f) };
    gBtn[B_RIGHT] = { m + 3.2f * rs, h - m - rs, rs, 1, vec3(0.35f, 0.55f, 0.95f) };
    gBtn[B_GAS] = { w - m - rg, h - m - rg, rg, 2, vec3(0.25f, 0.80f, 0.35f) };
    gBtn[B_BRAKE] = { w - m - 2.0f * rg - 0.04f * u - rb, h - m - rb, rb, 3, vec3(0.90f, 0.30f, 0.25f) };
    gBtn[B_HAND] = { w - m - 2.0f * rg - 0.04f * u - rb, h - m - 2.0f * rb - 0.03f * u - rh, rh, 4, vec3(0.95f, 0.65f, 0.15f) };
    gBtn[B_CAM] = { w - m - rt, m + rt, rt, 5, vec3(0.5f, 0.6f, 0.75f) };
    gBtn[B_RESET] = { w - m - 3.0f * rt - 0.02f * u, m + rt, rt, 6, vec3(0.5f, 0.6f, 0.75f) };
    gBtn[B_LIGHT] = { w - m - 5.0f * rt - 0.04f * u, m + rt, rt, 7, vec3(0.5f, 0.6f, 0.75f) };
}
static int hitButton(vec2 p) {
    for (int i = 0; i < B_COUNT; i++) {
        float dx = p.x - gBtn[i].cx, dy = p.y - gBtn[i].cy, r = gBtn[i].r * 1.15f;
        if (dx * dx + dy * dy <= r * r) return i;
    }
    return -1;
}
static void drawTouchUI(Prog& pUI, GLuint vao) {
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND); glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glViewport(0, 0, gWinW, gWinH);
    pUI.use(); pUI.f2("uRes", (float)gWinW, (float)gWinH);
    glBindVertexArray(vao);
    for (int i = 0; i < B_COUNT; i++) {
        const TBtn& b = gBtn[i];
        glUniform4f(pUI.L("uRect"), b.cx, b.cy, b.r, b.r);
        pUI.f1("uShape", (float)b.shape); pUI.f1("uPress", b.down ? 1.f : 0.f); pUI.v3("uTint", b.tint);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
    glDisable(GL_BLEND); glEnable(GL_DEPTH_TEST);
}

int main(int argc, char** argv) {
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--test" && i + 1 < argc) cfg.testFrames = atoi(argv[++i]);
        else if (a == "--shot" && i + 1 < argc) cfg.shot = argv[++i];
        else if (a == "--z" && i + 1 < argc) cfg.tz = (float)atof(argv[++i]);
        else if (a == "--cam" && i + 1 < argc) cfg.cam = atoi(argv[++i]);
        else if (a == "--yawoff" && i + 1 < argc) cfg.yawOff = (float)atof(argv[++i]);
        else if (a == "--drive") cfg.drive = true;
        else if (a == "--touch") cfg.touch = true;
        else if (a == "--scale" && i + 1 < argc) gScale = (float)atof(argv[++i]);
        else if (a == "--touchtest") { cfg.touch = true; cfg.touchTest = true; }
        else if (a == "--nomsaa") cfg.msaa = false;
        else if (a == "--fullscreen") cfg.full = true;
        else if (a == "--size" && i + 1 < argc) sscanf(argv[++i], "%dx%d", &cfg.w, &cfg.h);
    }
#ifdef __ANDROID__
    { const char* ip = SDL_AndroidGetInternalStoragePath(); if (ip) gBase = std::string(ip) + "/"; }
    cfg.touch = true; cfg.full = true; cfg.msaa = false;
#else
    { char* bp = SDL_GetBasePath(); if (bp) { gBase = bp; SDL_free(bp); } }
#endif
    gLog = fopen((gBase + "openroad.log").c_str(), "w");
    gTouchUI = cfg.touch;
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER | SDL_INIT_EVENTS) != 0) { LOG("SDL_Init: %s", SDL_GetError()); return 1; }
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
#ifdef OR_GLES
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
#else
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
#endif
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_Window* win = nullptr;
    for (int attempt = 0; attempt < 2 && !win; attempt++) {
        bool ms = cfg.msaa && attempt == 0;
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, ms ? 1 : 0);
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, ms ? 4 : 0);
        win = SDL_CreateWindow("OpenRoad", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, cfg.w, cfg.h,
                               SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | (cfg.full ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0));
    }
    if (!win) { LOG("Pencere olusturulamadi: %s", SDL_GetError()); return 1; }
    SDL_GLContext ctx = SDL_GL_CreateContext(win);
    if (!ctx) { LOG("OpenGL 3.3 baglami olusturulamadi: %s", SDL_GetError()); return 1; }
    SDL_GL_SetSwapInterval(cfg.testFrames ? 0 : 1);
    if (!loadGL()) { LOG("OpenGL fonksiyonlari yuklenemedi"); return 1; }
    LOG("GL: %s | %s | %s", glGetString(GL_VENDOR), glGetString(GL_RENDERER), glGetString(GL_VERSION));
    SDL_GL_GetDrawableSize(win, &gWinW, &gWinH);
#ifdef __ANDROID__
    stageAssets();
    gScale = 0.6f;
#endif
    applyWinSize();

    bool ok = true;
    ok &= makeProg(pSky, "sky", SKY_VS, SKY_FS, false, true);
    ok &= makeProg(pTerrain, "terrain", TERRAIN_VS, TERRAIN_FS, true, true);
    ok &= makeProg(pTree, "tree", TREE_VS, TREE_FS, true, true);
    ok &= makeProg(pTruck, "truck", TRUCK_VS, TRUCK_FS, true, true);
    ok &= makeProg(pTruckT, "truckT", TRUCKT_VS, TRUCKT_FS, true, true);
    ok &= makeProg(pDepthTruck, "depthTruck", DEPTH_TRUCK_VS, DEPTH_FS, false, false);
    ok &= makeProg(pDepthTree, "depthTree", DEPTH_TREE_VS, DEPTH_FS, false, false);
    ok &= makeProg(pWater, "water", WATER_VS, WATER_FS, true, true);
    ok &= makeProg(pTrack, "track", TRACK_VS, TRACK_FS, true, true);
    ok &= makeProg(pPart, "particle", PART_VS, PART_FS, true, true);
    ok &= makeProg(pFlake, "flake", FLAKE_VS, FLAKE_FS, true, true);
    ok &= makeProg(pUI, "ui", UI_VS, UI_FS, false, false);
    ok &= makeProg(pBlit, "blit", BLIT_VS, BLIT_FS, false, false);
    GLuint uiVAO = 0; glGenVertexArrays(1, &uiVAO);
    if (!ok) { LOG("Shader derlenemedi"); return 1; }

    LOG("dunya olusturuluyor...");
    buildWorld();
    buildMeshes();
    if (gHasCoin) {
        for (float z = -238.f; z < 238.f; z += 10.f) {
            float lat = 3.4f * sinf(z * 0.045f + 1.0f);
            float x = W::roadX(z) + lat;
            float y = fmaxf(W::terrainH(x, z), W::Wy()) + 1.15f;
            gCoins.push_back({ vec3(x, y, z), z * 0.37f, false });
        }
        LOG("jeton sayisi: %d", (int)gCoins.size());
    }
    SDL_SetWindowTitle(win, "OpenRoad  -  Para: 0");
    buildPhysics();
#ifdef __ANDROID__
    gQuality = 1;   // phones start at medium quality; the auto-drop below lowers it further if needed
#endif
    makeShadowFBO(gQuality == 2 ? 2048 : 1024);
    makeReflFBO(std::max(64, gScrW / 2), std::max(64, gScrH / 2));
    if (cfg.tz > -9000.f) resetTruck(W::roadX(cfg.tz) + cfg.tx, cfg.tz, 0.f);
    else resetTruck(W::roadX(-200.f), -200.f, 0.f);
    // initial orientation along road
    {
        float dz = 1.f, dx = W::roadX((cfg.tz > -9000.f ? cfg.tz : -200.f) + 1.f) - W::roadX(cfg.tz > -9000.f ? cfg.tz : -200.f);
        float yaw = atan2f(dx, dz);
        resetTruck(W::roadX(cfg.tz > -9000.f ? cfg.tz : -200.f) + cfg.tx, cfg.tz > -9000.f ? cfg.tz : -200.f, yaw);
    }

    SDL_AudioSpec want, have; SDL_zero(want);
    want.freq = 44100; want.format = AUDIO_F32SYS; want.channels = 2; want.samples = 1024; want.callback = audioCB;
    if (!cfg.testFrames) { gAudDev = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0); if (gAudDev) SDL_PauseAudioDevice(gAudDev, 0); else LOG("Ses acilamadi: %s", SDL_GetError()); }
    SDL_GameController* pad = nullptr;
    for (int i = 0; i < SDL_NumJoysticks(); i++) if (SDL_IsGameController(i)) { pad = SDL_GameControllerOpen(i); break; }

    glEnable(GL_DEPTH_TEST);
#ifndef OR_GLES
    glEnable(GL_CLIP_DISTANCE0);
    glEnable(GL_PROGRAM_POINT_SIZE);
#endif
    glDisable(GL_CULL_FACE);
#ifndef OR_GLES
    glEnable(GL_MULTISAMPLE);
#endif

    const vec3 sunDir = glm::normalize(vec3(-0.45f, 0.62f, 0.50f));
    const vec3 sunCol = vec3(1.05f, 0.97f, 0.86f) * 1.35f;
    const vec3 fogCol = vec3(0.50f, 0.53f, 0.56f);
    const float fogDen = 0.0040f;
    const float wy = W::Wy();

    int camMode = cfg.cam; float camYaw = 0, camYawOff = 0, camPitchOff = 0; vec3 camPos(0), camLook(0); bool camInit = false;
    float steer = 0, simTime = 0, fpsAcc = 0; int fpsN = 0, lowFpsCount = 0; float lowTimer = 0;
    int gear = 1; bool lights = true; bool running = true; bool mouseDrag = false;
    Uint64 tPrev = SDL_GetPerformanceCounter(); double freq = (double)SDL_GetPerformanceFrequency();
    int frameNo = 0; bool shadowsOn = gQuality > 0; float reflScale = gQuality == 2 ? 0.5f : 0.4f;
    std::vector<float> instMain(5000 * 6), instFar(5000 * 6), instShadow(5000 * 6), partData(MAXP * 8);

    while (running) {
        Uint64 tNow = SDL_GetPerformanceCounter();
        float dt = (float)((tNow - tPrev) / freq); tPrev = tNow;
        if (cfg.testFrames) dt = 1.f / 30.f;
        dt = clampf(dt, 0.0005f, 0.05f);
        simTime += dt;
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) running = false;
            else if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                SDL_GL_GetDrawableSize(win, &gWinW, &gWinH);
                applyWinSize();
                makeReflFBO(std::max(64, (int)(gScrW * reflScale)), std::max(64, (int)(gScrH * reflScale)));
            } else if (e.type == SDL_KEYDOWN && !e.key.repeat) {
                switch (e.key.keysym.sym) {
                    case SDLK_ESCAPE: case SDLK_AC_BACK: running = false; break;
                    case SDLK_c: camMode = (camMode + 1) % 3; break;
                    case SDLK_r: { btTransform t = V.veh->getChassisWorldTransform(); btVector3 o = t.getOrigin(); float yaw = atan2f(t.getBasis()[0][2], t.getBasis()[2][2]); resetTruck(o.x(), o.z(), yaw); } break;
                    case SDLK_h: lights = !lights; break;
                    case SDLK_F1: gQuality = (gQuality + 2) % 3;
                        shadowsOn = gQuality > 0; reflScale = gQuality == 2 ? 0.6f : (gQuality == 1 ? 0.4f : 0.25f);
                        makeShadowFBO(gQuality == 2 ? 2048 : 1024);
                        makeReflFBO(std::max(64, (int)(gScrW * reflScale)), std::max(64, (int)(gScrH * reflScale)));
                        LOG("Kalite: %d", gQuality); break;
                    case SDLK_F11: case SDLK_f: { Uint32 f = SDL_GetWindowFlags(win); SDL_SetWindowFullscreen(win, (f & SDL_WINDOW_FULLSCREEN_DESKTOP) ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP); } break;
                    default: break;
                }
            } else if (e.type == SDL_FINGERDOWN || e.type == SDL_FINGERMOTION || e.type == SDL_FINGERUP) {
                gTouchUI = true;
                long long id = (long long)e.tfinger.fingerId;
                vec2 p(e.tfinger.x * gWinW, e.tfinger.y * gWinH);
                if (e.type == SDL_FINGERDOWN) {
                    int b = hitButton(p);
                    gFing[id] = { p, p, b < 0 };
                    if (b == B_CAM) camMode = (camMode + 1) % 3;
                    else if (b == B_LIGHT) lights = !lights;
                    else if (b == B_RESET) { btTransform t = V.veh->getChassisWorldTransform(); btVector3 o = t.getOrigin(); float yaw = atan2f(t.getBasis()[0][2], t.getBasis()[2][2]); resetTruck(o.x(), o.z(), yaw); }
                } else if (e.type == SDL_FINGERMOTION) {
                    auto it = gFing.find(id);
                    if (it != gFing.end()) {
                        it->second.last = it->second.p; it->second.p = p;
                        if (it->second.camera) { vec2 d = p - it->second.last; camYawOff -= d.x * 0.006f; camPitchOff = clampf(camPitchOff + d.y * 0.004f, -0.6f, 1.0f); }
                    }
                } else gFing.erase(id);
            } else if (e.type == SDL_MOUSEBUTTONDOWN) mouseDrag = true;
            else if (e.type == SDL_MOUSEBUTTONUP) mouseDrag = false;
            else if (e.type == SDL_MOUSEMOTION && mouseDrag) { camYawOff -= e.motion.xrel * 0.006f; camPitchOff = clampf(camPitchOff + e.motion.yrel * 0.004f, -0.6f, 1.0f); }
        }
        layoutTouch((float)gWinW, (float)gWinH);
        bool camTouch = false;
        for (auto& kv : gFing) if (kv.second.camera) camTouch = true;
        if (!mouseDrag && !camTouch) { float k = 1.f - expf(-dt * 1.2f); camYawOff -= camYawOff * k; camPitchOff -= camPitchOff * k; }

        // ---------------- input
        const Uint8* ks = SDL_GetKeyboardState(nullptr);
        float thr = 0, brk = 0, steerIn = 0; bool hand = false;
        if (ks[SDL_SCANCODE_W] || ks[SDL_SCANCODE_UP]) thr += 1;
        if (ks[SDL_SCANCODE_S] || ks[SDL_SCANCODE_DOWN]) thr -= 1;
        if (ks[SDL_SCANCODE_A] || ks[SDL_SCANCODE_LEFT]) steerIn += 1;
        if (ks[SDL_SCANCODE_D] || ks[SDL_SCANCODE_RIGHT]) steerIn -= 1;
        if (ks[SDL_SCANCODE_SPACE]) hand = true;
        for (int i = 0; i < B_COUNT; i++) gBtn[i].down = false;
        for (auto& kv : gFing) { int b = hitButton(kv.second.p); if (b >= 0) gBtn[b].down = true; }
        if (gBtn[B_GAS].down) thr += 1;
        if (gBtn[B_BRAKE].down) thr -= 1;
        if (gBtn[B_LEFT].down) steerIn += 1;
        if (gBtn[B_RIGHT].down) steerIn -= 1;
        if (gBtn[B_HAND].down) hand = true;
        if (pad) {
            float lx = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX) / 32767.f;
            float rt = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) / 32767.f;
            float lt = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT) / 32767.f;
            if (fabsf(lx) > 0.12f) steerIn = -lx;
            if (rt > 0.05f || lt > 0.05f) thr = rt - lt;
            if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_A)) hand = true;
        }
        if (cfg.drive) { thr = 1; steerIn = 0.f; }

        // ---------------- vehicle control
        btTransform chT = V.veh->getChassisWorldTransform();
        float speedMs = V.veh->getCurrentSpeedKmHour() / 3.6f;
        float aspd = fabsf(speedMs);
        float maxSteer = lerpf(0.52f, 0.10f, sstep(3.f, 40.f, aspd));
        float target = steerIn * maxSteer;
        float rate = (steerIn == 0.f) ? 3.5f : 2.6f;
        steer += (target - steer) * (1.f - expf(-dt * rate * 2.f));
        float engine = 0, brake = 0;
        if (thr > 0.01f) {
            if (speedMs < -1.0f) brake = 45.f * thr; else engine = 1;
        } else if (thr < -0.01f) {
            if (speedMs > 1.0f) brake = 45.f * (-thr); else engine = -1;
        } else brake = 3.5f;
        float F = 0;
        if (engine > 0) {
            float maxF = 13500.f, P = 230000.f;
            F = std::min(maxF, P / std::max(aspd, 3.f));
            F *= 1.f - sstep(30.f, 40.f, aspd);
            F *= fabsf(thr);
        } else if (engine < 0) {
            F = -6500.f * (1.f - sstep(6.f, 11.f, aspd)) * fabsf(thr);
        }
        // surface per wheel
        bool inWater[4]; float wheelSpeed[4];
        for (int i = 0; i < 4; i++) {
            btWheelInfo& w = V.veh->getWheelInfo(i);
            vec3 cp(w.m_raycastInfo.m_contactPointWS.x(), w.m_raycastInfo.m_contactPointWS.y(), w.m_raycastInfo.m_contactPointWS.z());
            btVector3 wo = w.m_worldTransform.getOrigin();
            bool water = (wo.y() - WHEEL_R * 0.55f) < wy && fabsf(wo.z() - W::RZ) < 33.f;
            inWater[i] = water;
            float sd = fabsf(cp.x - W::roadX(cp.z));
            float mu = water ? 0.62f : (sd < 3.8f ? 0.92f : 0.86f);
            float base = (i < 2) ? 1.0f : 0.93f;
            w.m_frictionSlip = mu * base * 1.15f;
            float share = (i < 2) ? 0.42f : 0.58f;
            V.veh->applyEngineForce(F * share * 0.5f, i);
            float b = brake * ((i < 2) ? 0.5f : 0.5f);
            if (hand && i >= 2) { b = 80.f; w.m_frictionSlip *= 0.5f; }
            V.veh->setBrake(b, i);
            wheelSpeed[i] = 0;
        }
        V.veh->setSteeringValue(steer, 0);
        V.veh->setSteeringValue(steer, 1);
        // drag + water resistance
        {
            btVector3 vel = V.chassis->getLinearVelocity();
            float sp = vel.length();
            if (sp > 0.01f) V.chassis->applyCentralForce(-vel.normalized() * (1.9f * sp * sp + 450.f));
            int nw = 0; for (int i = 0; i < 4; i++) if (inWater[i]) nw++;
            if (nw) V.chassis->applyCentralForce(-vel * (380.f * nw));
        }
        V.world->stepSimulation(dt, 10, 1.f / 120.f);
        for (int i = 0; i < 4; i++) V.veh->updateWheelTransform(i, true);
        chT = V.veh->getChassisWorldTransform();
        speedMs = V.veh->getCurrentSpeedKmHour() / 3.6f; aspd = fabsf(speedMs);
        // auto gearbox / audio
        {
            const float gmax[5] = { 9.f, 17.f, 26.f, 36.f, 48.f };
            while (gear < 5 && aspd > gmax[gear - 1] * 0.9f) gear++;
            while (gear > 1 && aspd < gmax[gear - 2] * 0.55f) gear--;
            float rpm = clampf(aspd / gmax[gear - 1], 0.12f, 1.f);
            rpm = std::max(rpm, 0.16f + 0.35f * fabsf(thr));
            gAud.rpm = lerpf(gAud.rpm, rpm, 0.2f); gAud.thr = fabsf(thr); gAud.speed = aspd;
            int nw = 0; for (int i = 0; i < 4; i++) if (inWater[i]) nw++;
            gAud.water = nw / 4.f;
        }

        // ---------------- transforms
        mat4 bodyM = mat4FromBt(chT);
        mat4 truckM = bodyM * glm::translate(mat4(1), vec3(0, -COM_Y, 0));
        vec3 tpos = vec3(bodyM[3]);
#ifdef COINTEST
        if (frameNo == 5) gCoins.push_back({ tpos + vec3(0, 0.5f, 1.0f), 0.f, false });
#endif
        for (auto& c : gCoins) {
            if (c.got) continue;
            float dx = c.p.x - tpos.x, dz = c.p.z - tpos.z;
            if (dx * dx + dz * dz < 2.9f * 2.9f && fabsf(c.p.y - tpos.y) < 3.4f) {
                c.got = true; gMoney++; gAud.ding = 1.f;
                char tt[64]; snprintf(tt, sizeof tt, "OpenRoad  -  Para: %d", gMoney); SDL_SetWindowTitle(win, tt);
            }
        }
        vec3 fwd = vec3(bodyM * vec4(0, 0, 1, 0)); fwd.y = 0; if (glm::length(fwd) < 1e-3f) fwd = vec3(0, 0, 1); fwd = glm::normalize(fwd);
        mat4 wheelM[4];
        for (int i = 0; i < 4; i++) {
            mat4 m = mat4FromBt(V.veh->getWheelInfo(i).m_worldTransform);
            if (WXs[i] < 0) m = m * glm::rotate(mat4(1), PI, vec3(0, 1, 0));
            wheelM[i] = m;
        }

        // ---------------- particles & tracks
        {
            vec3 bodyVel = vec3(V.chassis->getLinearVelocity().x(), V.chassis->getLinearVelocity().y(), V.chassis->getLinearVelocity().z());
            float qmul = gQuality == 0 ? 0.5f : 1.f;
            for (int i = 0; i < 4; i++) {
                btWheelInfo& w = V.veh->getWheelInfo(i);
                if (!w.m_raycastInfo.m_isInContact && !inWater[i]) { gTr.has[i] = false; continue; }
                vec3 cp(w.m_raycastInfo.m_contactPointWS.x(), w.m_raycastInfo.m_contactPointWS.y(), w.m_raycastInfo.m_contactPointWS.z());
                if (inWater[i]) { btVector3 wo2 = w.m_worldTransform.getOrigin(); cp = vec3(wo2.x(), wy, wo2.z()); }
                float sp = glm::length(vec2(bodyVel.x, bodyVel.z));
                float spin = fabsf(w.m_deltaRotation / std::max(dt, 1e-4f)) * WHEEL_R;
                float slip = std::max(0.f, spin - sp);
                bool water = inWater[i];
                float rate = water ? (sp * 30.f + slip * 22.f) : (sp * sp * 0.9f + slip * 9.f);
                rate *= qmul;
                float nf = rate * dt; int n = (int)nf; if (frand() < nf - n) n++;
                for (int k = 0; k < n; k++) {
                    vec3 side = glm::normalize(vec3(-fwd.z, 0, fwd.x)) * (WXs[i] > 0 ? 1.f : -1.f);
                    vec3 p = cp + vec3(frands() * 0.15f, 0.05f, frands() * 0.15f);
                    if (water) p.y = wy + 0.03f;
                    if (water) {
                        vec3 v = bodyVel * 0.45f + vec3(0, 1.8f + frand() * 5.5f, 0) + side * (0.8f + frand() * 3.2f) + (-fwd) * (frand() * 2.5f) + vec3(frands(), 0, frands()) * 0.8f;
                        addPart(p, v, 0.7f + frand() * 0.8f, 0.03f + frand() * 0.04f, 0.f, 0.9f, 1.f, 0.12f, 9.8f);
                        if (frand() < 0.35f) addPart(p + vec3(0, 0.1f, 0), v * 0.5f + vec3(0, 0.5f, 0), 0.6f + frand() * 0.6f, 0.30f + frand() * 0.4f, 1.6f, 0.15f, 2.f, 1.6f, -0.3f);
                    } else {
                        vec3 v = bodyVel * 0.30f + (-fwd) * (1.2f + frand() * 2.5f + slip * 0.15f) + vec3(0, 1.0f + frand() * 3.0f, 0) + side * (frands() * 1.6f) + vec3(frands(), 0, frands()) * 0.5f;
                        addPart(p, v, 0.8f + frand() * 0.9f, 0.35f + frand() * 0.45f, 2.0f, 0.26f, 0.f, 1.8f, 0.9f);
                        if (frand() < 0.25f) addPart(p, v * 1.3f + vec3(0, 1.f, 0), 0.7f + frand() * 0.5f, 0.025f + frand() * 0.02f, 0.f, 0.85f, 1.f, 0.2f, 9.8f);
                    }
                }
                // tire tracks
                if (!water) {
                    vec3 ax(w.m_raycastInfo.m_wheelAxleWS.x(), 0, w.m_raycastInfo.m_wheelAxleWS.z());
                    if (glm::length(ax) > 1e-3f) ax = glm::normalize(ax);
                    float hw = 0.19f;
                    vec3 L = cp + ax * hw, R = cp - ax * hw;
                    L.y = W::gridH(L.x, L.z) + 0.045f; R.y = W::gridH(R.x, R.z) + 0.045f;
                    if (!gTr.has[i]) { gTr.prevL[i] = L; gTr.prevR[i] = R; gTr.has[i] = true; }
                    else if (glm::length(vec2(L.x - gTr.prevL[i].x, L.z - gTr.prevL[i].z)) > 0.45f) {
                        float sd = fabsf(cp.x - W::roadX(cp.z));
                        float al = sd < 3.5f ? 0.30f : 0.55f;
                        trackQuadWrite(gTr.prevL[i], gTr.prevR[i], R, L, al);
                        gTr.prevL[i] = L; gTr.prevR[i] = R;
                    }
                } else gTr.has[i] = false;
            }
            // update
            for (size_t i = 0; i < gParts.size();) {
                Part& q = gParts[i];
                q.life -= dt;
                bool dead = q.life <= 0.f;
                q.v.y -= q.grav * dt;
                q.v *= expf(-q.drag * dt);
                q.p += q.v * dt;
                if (q.type == 1.f) {
                    float gy = std::max(W::gridH(q.p.x, q.p.z), fabsf(q.p.z - W::RZ) < 34.f ? wy : -1e9f);
                    if (q.p.y < gy) dead = true;
                }
                if (dead) { gParts[i] = gParts.back(); gParts.pop_back(); } else i++;
            }
        }

        // ---------------- camera
        {
            float yaw = atan2f(fwd.x, fwd.z);
            if (!camInit) { camYaw = yaw; camInit = true; }
            camYaw += wrapAng(yaw - camYaw) * (1.f - expf(-dt * (camMode == 1 ? 1.6f : 3.2f)));
            float cy = camYaw + camYawOff + cfg.yawOff;
            vec3 dirBack(-sinf(cy), 0, -cosf(cy));
            vec3 wantPos, wantLook;
            if (camMode == 0) {
                float dist = 7.4f + aspd * 0.02f, ht = 2.7f + camPitchOff * 4.f;
                wantPos = tpos + dirBack * dist + vec3(0, ht, 0);
                wantLook = tpos + vec3(0, 1.0f, 0) - dirBack * 4.5f;
            } else if (camMode == 1) {
                vec3 right(-dirBack.z, 0, dirBack.x);
                wantPos = tpos + dirBack * 4.9f + right * 3.7f * (1.f) + vec3(0, 0.75f + camPitchOff * 3.f, 0);
                wantLook = tpos + vec3(0, 1.05f, 0) - dirBack * 0.8f;
            } else {
                wantPos = tpos + vec3(0, 1.5f, 0) + (-dirBack) * 1.7f;
                wantLook = tpos + vec3(0, 1.2f, 0) - dirBack * 20.f;
            }
            float h = W::gridH(wantPos.x, wantPos.z) + 0.7f;
            if (wantPos.y < h) wantPos.y = h;
            float k = 1.f - expf(-dt * (camMode == 2 ? 30.f : 9.f));
            camPos = camInit && frameNo > 0 ? camPos + (wantPos - camPos) * k : wantPos;
            camLook = camInit && frameNo > 0 ? camLook + (wantLook - camLook) * k : wantLook;
            if (camPos.y < W::gridH(camPos.x, camPos.z) + 0.6f) camPos.y = W::gridH(camPos.x, camPos.z) + 0.6f;
        }
        float fovy = glm::radians(camMode == 1 ? 58.f : 64.f);
        float aspect = (float)gScrW / (float)gScrH;
        mat4 view = glm::lookAt(camPos, camLook, vec3(0, 1, 0));
        mat4 proj = glm::perspective(fovy, aspect, 0.25f, 1500.f);
        mat4 vp = proj * view;
        float tanH = tanf(fovy * 0.5f);

        // ---------------- visible trees
        int nMain = 0, nFar = 0, nShadow = 0;
        const float lodD = gTreeBaked ? (gQuality == 0 ? 55.f : (gQuality == 1 ? 85.f : 115.f)) : 1e9f;
        for (auto& t : gTrees) {
            vec3 pv = vec3(view * vec4(t.x, t.y + 5.f, t.z, 1.f));
            float d = -pv.z;
            if (d < -14.f || d > (gQuality == 0 ? 260.f : 420.f)) goto shadowCheck;
            if (fabsf(pv.x) > d * tanH * aspect + 14.f) goto shadowCheck;
            if (d > lodD) { if (nFar < 5000) { float* p = &instFar[nFar * 6]; p[0] = t.x; p[1] = t.y; p[2] = t.z; p[3] = t.rot; p[4] = t.sxz; p[5] = t.sy; nFar++; } }
            else if (nMain < 5000) { float* p = &instMain[nMain * 6]; p[0] = t.x; p[1] = t.y; p[2] = t.z; p[3] = t.rot; p[4] = t.sxz; p[5] = t.sy; nMain++; }
        shadowCheck:
            if (fabsf(t.x - tpos.x) < 62.f && fabsf(t.z - tpos.z) < 62.f && nShadow < 5000) { float* p = &instShadow[nShadow * 6]; p[0] = t.x; p[1] = t.y; p[2] = t.z; p[3] = t.rot; p[4] = t.sxz; p[5] = t.sy; nShadow++; }
        }
        glBindBuffer(GL_ARRAY_BUFFER, gTreeInst[0]); glBufferData(GL_ARRAY_BUFFER, 5000 * 24, nullptr, GL_STREAM_DRAW); glBufferSubData(GL_ARRAY_BUFFER, 0, nMain * 24, instMain.data());
        if (gTreeBaked) { glBindBuffer(GL_ARRAY_BUFFER, gTreeInstF); glBufferData(GL_ARRAY_BUFFER, 5000 * 24, nullptr, GL_STREAM_DRAW); glBufferSubData(GL_ARRAY_BUFFER, 0, nFar * 24, instFar.data()); }
        glBindBuffer(GL_ARRAY_BUFFER, gTreeInst[1]); glBufferData(GL_ARRAY_BUFFER, 5000 * 24, nullptr, GL_STREAM_DRAW); glBufferSubData(GL_ARRAY_BUFFER, 0, nShadow * 24, instShadow.data());

        // ---------------- shadow pass
        mat4 lightVP(1.f);
        if (shadowsOn) {
            float R = 46.f;
            vec3 ctr = tpos;
            mat4 lv = glm::lookAt(ctr + sunDir * 110.f, ctr, vec3(0, 1, 0));
            vec4 c4 = lv * vec4(ctr, 1.f);
            float texel = 2.f * R / gShadowSize;
            vec3 snapOff = vec3(-fmodf(c4.x, texel), -fmodf(c4.y, texel), 0.f);
            mat4 lp = glm::ortho(-R, R, -R, R, 10.f, 260.f);
            lp = glm::translate(mat4(1), snapOff) * lp;
            lightVP = lp * lv;
            glBindFramebuffer(GL_FRAMEBUFFER, gShadowFBO);
            glViewport(0, 0, gShadowSize, gShadowSize);
            glClear(GL_DEPTH_BUFFER_BIT);
            glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(2.f, 4.f);
#ifndef OR_GLES
            glDisable(GL_CLIP_DISTANCE0);
#endif
            pDepthTruck.use(); pDepthTruck.m4("uLightVP", lightVP);
            pDepthTruck.m4("uModel", truckM);
            glBindVertexArray(gTruck.vao); glDrawArrays(GL_TRIANGLES, 0, gTruck.count);
            glBindVertexArray(gWheel.vao);
            for (int i = 0; i < 4; i++) { pDepthTruck.m4("uModel", wheelM[i]); glDrawArrays(GL_TRIANGLES, 0, gWheel.count); }
            pDepthTree.use(); pDepthTree.m4("uLightVP", lightVP);
            glBindVertexArray(gTreeVAO[1]);
            glDrawArraysInstanced(GL_TRIANGLES, 0, gTreeVerts, nShadow);
            glDisable(GL_POLYGON_OFFSET_FILL);
#ifndef OR_GLES
            glEnable(GL_CLIP_DISTANCE0);
#endif
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
        }

        // ---------------- render helpers
        auto setCommon = [&](Prog& p, const mat4& vpm, const mat4& refl, float clipOn, float linOut) {
            p.use();
            p.m4("uVP", vpm); p.m4("uRefl", refl); p.f1("uClipOn", clipOn); p.f1("uWy", wy);
            p.v3("uSunDir", sunDir); p.v3("uSunCol", sunCol); p.v3("uCam", camPos);
            p.v3("uFogColor", fogCol); p.f1("uFogDen", fogDen); p.f1("uExposure", 0.82f);
            p.f1("uTime", simTime); p.f1("uLinearOut", linOut);
            p.i1("uShadowMap", 1); p.m4("uShadowVP", lightVP); p.f1("uShadowOn", shadowsOn ? 1.f : 0.f);
            p.f1("uShadowTexel", 1.f / gShadowSize);
        };
        glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, gShadowTex);
        glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, gReflTex);
        glActiveTexture(GL_TEXTURE0);

        auto drawScene = [&](bool refl) {
            mat4 R = refl ? glm::translate(mat4(1), vec3(0, wy, 0)) * glm::scale(mat4(1), vec3(1, -1, 1)) * glm::translate(mat4(1), vec3(0, -wy, 0)) : mat4(1.f);
            float clipOn = refl ? 1.f : 0.f, lin = refl ? 1.f : 0.f;
            // sky
            glDepthMask(GL_FALSE); glDepthFunc(GL_ALWAYS);
            setCommon(pSky, vp, R, 0.f, lin);
            pSky.m3("uInvRot", glm::transpose(mat3(view)));
            pSky.f1("uTanH", tanH); pSky.f1("uAspect", aspect); pSky.f1("uSkyFlip", refl ? 1.f : 0.f);
            glBindVertexArray(gSkyVAO.vao); glDrawArrays(GL_TRIANGLES, 0, 3);
            glDepthMask(GL_TRUE); glDepthFunc(GL_LESS);
            // terrain
            setCommon(pTerrain, vp, R, clipOn, lin);
            glBindVertexArray(gTerrain.vao); glDrawElements(GL_TRIANGLES, gTerrain.count, GL_UNSIGNED_INT, nullptr);
            // trees
            setCommon(pTree, vp, R, clipOn, lin);
            pTree.f1("uBaked", gTreeBaked ? 1.f : 0.f);
            glBindVertexArray(gTreeVAO[0]); glDrawArraysInstanced(GL_TRIANGLES, 0, gTreeVerts, nMain);
            if (gTreeBaked && nFar > 0) { glBindVertexArray(gTreeVAOF); glDrawArraysInstanced(GL_TRIANGLES, 0, gTreeVertsF, nFar); }
            // coins
            if (gHasCoin && !gCoins.empty()) {
                setCommon(pTruck, vp, R, clipOn, lin);
                pTruck.f1("uLamps", 0.f); pTruck.f1("uBody", 0.f);
                glBindVertexArray(gCoin.vao);
                float tsec = (float)(SDL_GetTicks() * 0.001);
                for (auto& c : gCoins) {
                    if (c.got) continue;
                    vec3 dd = c.p - camPos; if (dd.x * dd.x + dd.z * dd.z > 190.f * 190.f) continue;
                    mat4 cm = glm::translate(mat4(1), c.p + vec3(0, 0.12f * sinf(tsec * 2.f + c.ph), 0)) * glm::rotate(mat4(1), tsec * 2.4f + c.ph, vec3(0, 1, 0));
                    pTruck.m4("uModel", cm); glDrawArrays(GL_TRIANGLES, 0, gCoin.count);
                }
            }
            // truck
            Prog& PT = gTexTruck ? pTruckT : pTruck;
            setCommon(PT, vp, R, clipOn, lin);
            if (gTexTruck) { glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, gTruckTexId); glActiveTexture(GL_TEXTURE0); PT.i1("uTex", 3); }
            PT.f1("uLamps", lights ? 1.f : 0.f);
            PT.f1("uBody", 1.f); PT.m4("uModel", truckM);
            glBindVertexArray(gTruck.vao); glDrawArrays(GL_TRIANGLES, 0, gTruck.count);
            PT.f1("uBody", 0.f);
            glBindVertexArray(gWheel.vao);
            for (int i = 0; i < 4; i++) { PT.m4("uModel", wheelM[i]); glDrawArrays(GL_TRIANGLES, 0, gWheel.count); }
        };

        // ---------------- reflection pass
        float zdist = fabsf(camPos.z - W::RZ);
        bool needRefl = (zdist < 120.f || fabsf(tpos.z - W::RZ) < 90.f) && camPos.y > wy - 0.5f;
        if (needRefl) {
            glBindFramebuffer(GL_FRAMEBUFFER, gReflFBO);
            glViewport(0, 0, gReflW, gReflH);
            glClearColor(fogCol.r, fogCol.g, fogCol.b, 1.f);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            drawScene(true);
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
        }

        // ---------------- main pass
        glBindFramebuffer(GL_FRAMEBUFFER, gSceneFBO);
        glViewport(0, 0, gScrW, gScrH);
        glClearColor(fogCol.r, fogCol.g, fogCol.b, 1.f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        drawScene(false);
        glEnable(GL_BLEND); glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        // tracks
        if (gTr.count > 0) {
            setCommon(pTrack, vp, mat4(1.f), 0.f, 0.f);
            glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(-2.f, -2.f);
            glBindVertexArray(gTrackBuf.vao); glDrawArrays(GL_TRIANGLES, 0, gTr.count * 6);
            glDisable(GL_POLYGON_OFFSET_FILL);
        }
        // water
        {
            setCommon(pWater, vp, mat4(1.f), 0.f, 0.f);
            pWater.i1("uReflTex", 2); pWater.f2("uRes", (float)gScrW, (float)gScrH); pWater.f1("uReflOn", needRefl ? 1.f : 0.f);
            float wd[16];
            for (int i = 0; i < 4; i++) {
                btWheelInfo& w = V.veh->getWheelInfo(i);
                wd[i * 4] = w.m_raycastInfo.m_hardPointWS.x(); wd[i * 4 + 1] = w.m_raycastInfo.m_hardPointWS.z();
                float s = inWater[i] ? clampf(0.45f + aspd / 8.f, 0.f, 1.f) : 0.f;
                wd[i * 4 + 2] = s; wd[i * 4 + 3] = 0;
            }
            glUniform4fv(pWater.L("uWheel"), 4, wd);
            glBindVertexArray(gWater.vao); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        }
        // particles
        if (!gParts.empty()) {
            size_t n = gParts.size();
            vec3 right(view[0][0], view[1][0], view[2][0]), upv(view[0][1], view[1][1], view[2][1]);
            for (size_t i = 0; i < n; i++) {
                Part& q = gParts[i];
                float t = 1.f - q.life / q.maxLife;
                float fade = (q.type == 1.f) ? 1.f - t * t : sstep(0.f, 0.12f, t) * (1.f - t);
                float* d = &partData[i * 8];
                d[0] = q.p.x; d[1] = q.p.y; d[2] = q.p.z; d[3] = q.size * (1.f + q.grow * t);
                d[4] = q.alpha * fade; d[5] = q.type; d[6] = q.rot; d[7] = 0;
            }
            setCommon(pPart, vp, mat4(1.f), 0.f, 0.f);
            pPart.v3("uRight", right); pPart.v3("uUp", upv);
            glBindVertexArray(gPartVAO); glBindBuffer(GL_ARRAY_BUFFER, gPartVBO);
            glBufferSubData(GL_ARRAY_BUFFER, 0, n * 32, partData.data());
            glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, (GLsizei)n);
        }
        // falling snow
        setCommon(pFlake, vp, mat4(1.f), 0.f, 0.f);
        pFlake.v3("uBox", vec3(40.f, 22.f, 40.f)); pFlake.f1("uPointScale", (float)gScrH * 0.9f);
        glBindVertexArray(gFlake.vao); glDrawArrays(GL_POINTS, 0, gFlake.count);
        glDepthMask(GL_TRUE); glDisable(GL_BLEND);
        if (gSceneFBO) {
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glViewport(0, 0, gWinW, gWinH);
            glDisable(GL_DEPTH_TEST);
            pBlit.use(); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, gSceneTex); pBlit.i1("uTex", 0);
            glBindVertexArray(uiVAO); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
            glEnable(GL_DEPTH_TEST);
        }
        if (gTouchUI) drawTouchUI(pUI, uiVAO);

        // test helper: press the gas and the right-steer button with synthetic fingers
        if (cfg.touchTest && frameNo == 3) {
            const int ids[2] = { B_GAS, B_RIGHT };
            for (int k = 0; k < 2; k++) {
                SDL_Event te; SDL_zero(te); te.type = SDL_FINGERDOWN;
                te.tfinger.touchId = 1; te.tfinger.fingerId = 100 + k;
                te.tfinger.x = gBtn[ids[k]].cx / gWinW; te.tfinger.y = gBtn[ids[k]].cy / gWinH;
                SDL_PushEvent(&te);
            }
        }

        frameNo++;
        if (cfg.testFrames && frameNo >= cfg.testFrames) {
            if (!cfg.shot.empty()) {
                std::vector<unsigned char> px((size_t)gWinW * gWinH * 4), row((size_t)gWinW * 3);
                glPixelStorei(GL_PACK_ALIGNMENT, 1);
                glReadPixels(0, 0, gWinW, gWinH, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
                FILE* f = fopen(cfg.shot.c_str(), "wb");
                fprintf(f, "P6\n%d %d\n255\n", gWinW, gWinH);
                for (int y = gWinH - 1; y >= 0; y--) {
                    for (int x = 0; x < gWinW; x++) { const unsigned char* q = &px[((size_t)y * gWinW + x) * 4]; row[x * 3] = q[0]; row[x * 3 + 1] = q[1]; row[x * 3 + 2] = q[2]; }
                    fwrite(row.data(), 1, row.size(), f);
                }
                fclose(f);
            }
                        for (int wi = 0; wi < 4; wi++) { btWheelInfo& ww = V.veh->getWheelInfo(wi); LOG("tekerlek %d: temas %d, sus uzunlugu %.3f, merkez y %.3f", wi, (int)ww.m_raycastInfo.m_isInContact, ww.m_raycastInfo.m_suspensionLength, ww.m_worldTransform.getOrigin().y()); }
                        LOG("zemin: terrainH %.3f gridH %.3f roadY %.3f chassis y %.3f", W::terrainH(tpos.x, tpos.z), W::gridH(tpos.x, tpos.z), W::roadY(tpos.z), tpos.y);
                        LOG("test bitti: para %d, hiz %.1f km/s, konum %.1f %.1f %.1f, parcacik %d", gMoney, V.veh->getCurrentSpeedKmHour(), tpos.x, tpos.y, tpos.z, (int)gParts.size());
            break;
        }
        SDL_GL_SwapWindow(win);

        // title / fps / auto quality
        fpsAcc += dt; fpsN++;
        if (fpsAcc > 0.5f) {
            float fps = fpsN / fpsAcc;
            char t[160]; snprintf(t, sizeof t, "Karli Off-Road | %d km/s | %d FPS | WASD surus, Bosluk el freni, C kamera, R sifirla, F1 kalite(%d), F tam ekran", (int)fabsf(V.veh->getCurrentSpeedKmHour()), (int)fps, gQuality);
            SDL_SetWindowTitle(win, t);
            if (fps < 24.f) lowTimer += fpsAcc; else lowTimer = 0.f;
            if (lowTimer > 3.f && gQuality > 0) {
                gQuality--; lowTimer = 0.f;
                shadowsOn = gQuality > 0; reflScale = gQuality == 1 ? 0.4f : 0.25f;
                makeShadowFBO(1024);
                if (gScale < 0.999f && gScale > 0.45f) { gScale = std::max(0.45f, gScale - 0.1f); applyWinSize(); }
                makeReflFBO(std::max(64, (int)(gScrW * reflScale)), std::max(64, (int)(gScrH * reflScale)));
                LOG("FPS dusuk, kalite %d'e indirildi, cozunurluk %.2f", gQuality, gScale);
            }
            fpsAcc = 0; fpsN = 0;
        }
    }
    if (gAudDev) SDL_CloseAudioDevice(gAudDev);
    SDL_GL_DeleteContext(ctx); SDL_DestroyWindow(win); SDL_Quit();
    return 0;
}
