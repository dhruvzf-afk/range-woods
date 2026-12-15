// =====================================================================
//  RANGE + WOODS  0.4  -  bodycam shooting range at night, zombies in the trees
//  One file, C++ + SDL2. Made for Cxxdroid on Android, landscape.
//
//  GUNS: .50 revolver, S&W Model 1917 (.45 ACP, blued + walnut), Glock 18 (full auto),
//        Desert Eagle .50 AE, Taurus PT92, M4, pump shotgun (blued + walnut),
//        M24 SWS (bolt action, top-loaded), Rytex AMR.
//  RAY TRACING (CPU, see RT_REFLECTIONS / RT_SHADOWS below - set false if fps drops):
//        - reflections: a small probe around you is re-traced 32 rays a frame and
//          every gun reflects it (bluing, stainless, clear-coated walnut)
//        - flashlight shadows: 24x24 rays from the light each frame (trees, walls, zombies)
//        - ambient occlusion baked into every gun with real rays at startup
//  WEST: a covered 6-lane shooting range. All guns are on the tables behind
//        the benches, the wooden crate refills every gun you own, and the
//        panel on the back wall resets targets, runs the mover and starts a horde.
//        Paper at 7/15/25 m (scored rings), cans at 10 m, knock-down poppers
//        at 20 m, a moving target at 30 m, swinging steel at 35/50/75/100 m.
//        Bullets have real muzzle velocity, drop and sight zero; far steel
//        rings late because sound travels at 343 m/s.
//  EAST: the dark forest. Step past the gate (or press HORDE) and they come.
//
//  TOUCH CONTROLS
//    Left part of the screen .. floating thumb-stick: walk (push far forward = sprint)
//    Right part ............... drag to look around
//    FIRE ..................... shoot (hold for the M4; drag on it to aim)
//    AIM ...................... aim down the sights / scope (tap again to lower)
//    RELOAD ................... reload (shotgun: tap FIRE to stop loading early)
//    SWAP ..................... next gun you own
//    INSPECT .................. lift the gun; drag to turn it any way
//    USE ...................... take guns / ammo, ammo crate, range control buttons
//    LIGHT .................... flashlight on / off
//    RUN ...................... sprint (tap again or stop to walk; watch the stamina bar)
//  Keyboard (PC test): WASD move, SHIFT run, arrows look, SPACE fire, Z aim, R reload,
//    Q swap, I inspect, E use, F light
// =====================================================================
// ask the compiler for full optimisation even if the IDE builds without it (GCC honours this; for Clang set -O2 in the IDE)
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("O2")
#endif
#include <SDL2/SDL.h>
#include <vector>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <cstdint>
#include <ctime>
#define DT0
#define DT1(k)
#define DTU0
#define DTU1(k)

// ===== 1. SETTINGS: change these and run again =====
static const float FOV_DEG       = 86.0f;  // vertical field of view (wide bodycam lens)
static const float WALK_SPEED    = 1.55f;  // metres per second
static const float RUN_SPEED     = 2.6f;   // jog (push the stick all the way)
static const float SPRINT_SPEED  = 4.6f;   // RUN button
static const float STAMINA_SECS  = 7.0f;   // how long you can sprint
static const float LOOK_SENS     = 2.8f;   // radians per full-width swipe
static const float INSPECT_SENS  = 5.0f;
static const int   START_RESERVE = 6;
static const float AMBIENT       = 0.5f;   // sky light in the shadows (how dark the dark is)
static const float MOON          = 2.3f;  // moonlight strength
static const float FOG_RANGE     = 0.000085f;// haze over the open range
static const float FOG_FOREST    = 0.0030f;// thick mist between the trees
static const bool  FILM_GRAIN    = true;
static const bool  FOREST_ON    = false;
static const bool  ZOMBIES       = true;   // zombies in the forest
static const int   MAX_ZOMBIES   = 8;      // most alive at once
static const int   TREE_COUNT    = 950;    // pines in the forest (fewer = faster)
static const bool  SHOW_FPS      = true;
static const bool  RT_REFLECTIONS = true;   // ray-traced reflections on the guns (cheap: 32 rays a frame)
static const bool  RT_SHADOWS    = true;   // ray-traced flashlight shadows (trees, rocks, walls and zombies)
static const int   FPS_CAP       = 0;      // frame cap on 90/120/144 Hz screens (0 = off)
static const float LIGHT_GAIN    = 1.85f;  // brightness of every lamp
static float GRADE_SAT = 0.78f;           // colour saturation of the 'camera'

static const float CEIL = 60.0f;  // open sky
static const float PI   = 3.14159265f;

// ===================================================================
//  MATH  (FI = always inlined, so the game stays fast even in a debug build)
// ===================================================================
#if defined(__GNUC__) || defined(__clang__)
#define FI static inline __attribute__((always_inline))
#else
#define FI static inline
#endif
// ===================================================================
struct V3 { float x, y, z; };
FI V3 v3(float x, float y, float z) { V3 r = {x, y, z}; return r; }
FI V3 operator+(V3 a, V3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
FI V3 operator-(V3 a, V3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
FI V3 operator-(V3 a) { return v3(-a.x, -a.y, -a.z); }
FI V3 operator*(V3 a, float s) { return v3(a.x * s, a.y * s, a.z * s); }
FI float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
FI V3 cross(V3 a, V3 b) { return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
FI float len(V3 a) { return sqrtf(dot(a, a)); }
FI V3 norm(V3 a) { float l = len(a); return l > 1e-9f ? a * (1.0f / l) : v3(0, 1, 0); }
FI V3 mulv(V3 a, V3 b) { return v3(a.x * b.x, a.y * b.y, a.z * b.z); }
FI float clampf(float x, float a, float b) { return x < a ? a : (x > b ? b : x); }
FI float lerpf(float a, float b, float t) { return a + (b - a) * t; }
FI V3 lerp3(V3 a, V3 b, float t) { return a + (b - a) * t; }
FI float smooth(float a, float b, float x) { float t = clampf((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t); }
FI float sq(float x) { return x * x; }

struct M3 { float m[3][3]; };
FI M3 mident() { M3 r; memset(&r, 0, sizeof r); r.m[0][0] = r.m[1][1] = r.m[2][2] = 1; return r; }
FI M3 rotX(float a) { M3 r = mident(); float c = cosf(a), s = sinf(a); r.m[1][1] = c; r.m[1][2] = -s; r.m[2][1] = s; r.m[2][2] = c; return r; }
FI M3 rotY(float a) { M3 r = mident(); float c = cosf(a), s = sinf(a); r.m[0][0] = c; r.m[0][2] = s; r.m[2][0] = -s; r.m[2][2] = c; return r; }
FI M3 rotZ(float a) { M3 r = mident(); float c = cosf(a), s = sinf(a); r.m[0][0] = c; r.m[0][1] = -s; r.m[1][0] = s; r.m[1][1] = c; return r; }
FI M3 mmul(const M3& A, const M3& B) {
    M3 r;
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++)
        r.m[i][j] = A.m[i][0] * B.m[0][j] + A.m[i][1] * B.m[1][j] + A.m[i][2] * B.m[2][j];
    return r;
}
FI V3 mapply(const M3& M, V3 v) {
    return v3(M.m[0][0] * v.x + M.m[0][1] * v.y + M.m[0][2] * v.z,
              M.m[1][0] * v.x + M.m[1][1] * v.y + M.m[1][2] * v.z,
              M.m[2][0] * v.x + M.m[2][1] * v.y + M.m[2][2] * v.z);
}

static uint32_t rngS = 0x9E3779B9u;
FI uint32_t xr() { rngS ^= rngS << 13; rngS ^= rngS >> 17; rngS ^= rngS << 5; return rngS; }
FI float frand() { return (xr() & 0xFFFFFF) / 16777216.0f; }
FI float frand2() { return frand() * 2 - 1; }

static float hash2(int x, int y, int seed) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u; h ^= h >> 16;
    return (h & 0xFFFFFF) / 16777216.0f;
}
// periodic value noise: x in [0,px), y in [0,py) tiles seamlessly
static float vnoise(float x, float y, int px, int py, int seed) {
    int xi = (int)floorf(x), yi = (int)floorf(y);
    float fx = x - xi, fy = y - yi;
    int x0 = ((xi % px) + px) % px, y0 = ((yi % py) + py) % py, x1 = (x0 + 1) % px, y1 = (y0 + 1) % py;
    float a = hash2(x0, y0, seed), b = hash2(x1, y0, seed), c = hash2(x0, y1, seed), d = hash2(x1, y1, seed);
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}

// ===================================================================
//  TINY 5x7 FONT
// ===================================================================
static const char* FONT_MAP = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ./+-:|!'&";
static const uint8_t FONT[][7] = {
    {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E},{0x04,0x0C,0x04,0x04,0x04,0x04,0x0E},{0x0E,0x11,0x01,0x02,0x04,0x08,0x1F},
    {0x1F,0x02,0x04,0x02,0x01,0x11,0x0E},{0x02,0x06,0x0A,0x12,0x1F,0x02,0x02},{0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E},
    {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E},{0x1F,0x01,0x02,0x04,0x08,0x08,0x08},{0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E},
    {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C},
    {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11},{0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E},{0x0E,0x11,0x10,0x10,0x10,0x11,0x0E},
    {0x1C,0x12,0x11,0x11,0x11,0x12,0x1C},{0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F},{0x1F,0x10,0x10,0x1E,0x10,0x10,0x10},
    {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F},{0x11,0x11,0x11,0x1F,0x11,0x11,0x11},{0x0E,0x04,0x04,0x04,0x04,0x04,0x0E},
    {0x07,0x02,0x02,0x02,0x02,0x12,0x0C},{0x11,0x12,0x14,0x18,0x14,0x12,0x11},{0x10,0x10,0x10,0x10,0x10,0x10,0x1F},
    {0x11,0x1B,0x15,0x15,0x11,0x11,0x11},{0x11,0x11,0x19,0x15,0x13,0x11,0x11},{0x0E,0x11,0x11,0x11,0x11,0x11,0x0E},
    {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10},{0x0E,0x11,0x11,0x11,0x15,0x12,0x0D},{0x1E,0x11,0x11,0x1E,0x14,0x12,0x11},
    {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E},{0x1F,0x04,0x04,0x04,0x04,0x04,0x04},{0x11,0x11,0x11,0x11,0x11,0x11,0x0E},
    {0x11,0x11,0x11,0x11,0x11,0x0A,0x04},{0x11,0x11,0x11,0x15,0x15,0x15,0x0A},{0x11,0x11,0x0A,0x04,0x0A,0x11,0x11},
    {0x11,0x11,0x11,0x0A,0x04,0x04,0x04},{0x1F,0x01,0x02,0x04,0x08,0x10,0x1F},
    {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C},{0x00,0x01,0x02,0x04,0x08,0x10,0x00},{0x00,0x04,0x04,0x1F,0x04,0x04,0x00},
    {0x00,0x00,0x00,0x1F,0x00,0x00,0x00},{0x00,0x0C,0x0C,0x00,0x0C,0x0C,0x00},{0x04,0x04,0x04,0x04,0x04,0x04,0x04},
    {0x04,0x04,0x04,0x04,0x04,0x00,0x04},{0x04,0x04,0x08,0x00,0x00,0x00,0x00},{0x0C,0x12,0x14,0x08,0x15,0x12,0x0D}};
static int glyphIndex(char c) {
    if (c >= 'a' && c <= 'z') c -= 32;
    if (!c) return -1;
    const char* p = strchr(FONT_MAP, c);
    return p ? (int)(p - FONT_MAP) : -1;
}

// ===================================================================
//  GLOBALS (SDL)
// ===================================================================
static SDL_Renderer* ren = nullptr;
static SDL_Texture* atlas = nullptr;
static SDL_Texture* vignetteTex = nullptr;
static SDL_Texture* grainTex = nullptr;
static SDL_Texture *mbScene = nullptr, *mbAcc = nullptr;   // motion blur: the scene is drawn to a texture and blended into a running accumulation
static bool mbOK = false, mbTried = false, mbAccValid = false;
static float mbAmt = 0, mbKick = 0, prevPitchMB = 0;
static int W = 1280, H = 720;
static float FOC = 600;  // focal length in pixels
// the body-cam lens: a barrel-warped, colour-fringed picture inside a rounded frame, drawn from the scene texture through a warped grid
static void drawFisheye(SDL_Texture* t, float k) {
    const int GX = 30, GY = 17; static SDL_Vertex vt[(GX + 1) * (GY + 1)]; static int idx[GX * GY * 6]; static bool idxOK = false;
    if (!idxOK) { int n = 0; for (int y = 0; y < GY; y++) for (int x = 0; x < GX; x++) { int a = y * (GX + 1) + x, b = a + 1, c = a + GX + 1, d = c + 1; idx[n++] = a; idx[n++] = b; idx[n++] = c; idx[n++] = b; idx[n++] = d; idx[n++] = c; } idxOK = true; }
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255); SDL_RenderClear(ren);
    SDL_BlendMode old = SDL_BLENDMODE_BLEND; SDL_GetTextureBlendMode(t, &old); SDL_SetTextureBlendMode(t, SDL_BLENDMODE_ADD);
    const float chan[3][3] = {{255, 0, 0}, {0, 255, 0}, {0, 0, 255}}, sc[3] = {1.006f, 1.0f, 0.994f};
    for (int c = 0; c < 3; c++) {
        for (int y = 0; y <= GY; y++) for (int x = 0; x <= GX; x++) {
            float u = (float)x / GX, v = (float)y / GY, nx = (u - 0.5f) * 2, ny = (v - 0.5f) * 2;
            float r2 = nx * nx * 0.55f + ny * ny * 0.9f, f = (1 + k * 0.55f) / (1 + k * r2) * sc[c] * 1.12f;
            SDL_Vertex& q = vt[y * (GX + 1) + x];
            q.position.x = W * 0.5f + nx * f * W * 0.5f; q.position.y = H * 0.5f + ny * f * H * 0.5f;
            q.color.r = (Uint8)chan[c][0]; q.color.g = (Uint8)chan[c][1]; q.color.b = (Uint8)chan[c][2]; q.color.a = 255; q.tex_coord.x = u; q.tex_coord.y = v;
        }
        SDL_RenderGeometry(ren, t, vt, (GX + 1) * (GY + 1), idx, GX * GY * 6);
    }
    SDL_SetTextureColorMod(t, 255, 255, 255); SDL_SetTextureBlendMode(t, old);
}

#if SDL_VERSION_ATLEAST(2, 0, 18)
typedef SDL_Vertex Vtx;
#else
struct Vtx { SDL_FPoint position; SDL_Color color; SDL_FPoint tex_coord; };
#endif

static void drawTris(SDL_Texture* tex, const Vtx* v, int n) {
#if SDL_VERSION_ATLEAST(2, 0, 18)
    SDL_RenderGeometry(ren, tex, v, n, NULL, 0);
#else
    // very old SDL: flat-coloured fallback (no textures)
    (void)tex;
    for (int t = 0; t + 2 < n; t += 3) {
        const Vtx* a = &v[t]; const Vtx* b = &v[t + 1]; const Vtx* c = &v[t + 2];
        SDL_SetRenderDrawColor(ren, (a->color.r + b->color.r + c->color.r) / 4, (a->color.g + b->color.g + c->color.g) / 4,
                               (a->color.b + b->color.b + c->color.b) / 4, a->color.a);
        float top = std::min({a->position.y, b->position.y, c->position.y}), bot = std::max({a->position.y, b->position.y, c->position.y});
        for (int y = std::max(0, (int)top); y < bot && y < H; y += 2) {
            float l = 1e9f, r = -1e9f; const Vtx* p[3] = {a, b, c};
            for (int i = 0; i < 3; i++) {
                SDL_FPoint s = p[i]->position, e = p[(i + 1) % 3]->position;
                if ((y + 1 >= s.y) != (y + 1 >= e.y)) { float x = s.x + (y + 1 - s.y) * (e.x - s.x) / (e.y - s.y); l = std::min(l, x); r = std::max(r, x); }
            }
            if (r > l) { SDL_Rect rc = {(int)l, y, (int)(r - l) + 1, 2}; SDL_RenderFillRect(ren, &rc); }
        }
    }
#endif
}

// ===================================================================
//  2. TEXTURE ATLAS - every surface is painted by code at start-up
// ===================================================================
enum {
    T_WHITE, T_WOOD, T_PAPER, T_PLASTER, T_PANEL, T_CHECK, T_BTILE, T_RUG,
    T_FABRIC, T_DWOOD, T_GLOW, T_BRICK, T_DOOR, T_SHEET, T_BRUSH, T_AMMO,
    T_PAINT, T_HOLE, T_STIP, T_WINDOW, T_COUNTER, T_BOOKS, T_SCREEN, T_MIRROR,
    T_PAPER2, T_RUNNER, T_CLOCK, T_STAIN, T_NOTE, T_SPARK, T_SMOKE,
    T_SKIN, T_ZSHIRT, T_ZFACE, T_BLOOD, T_AMMO556, T_AMMO12, T_AMMO127, T_CONCRETE, T_PEG,
    T_GMETAL, T_GPOLY, T_GSTEEL, T_GLEATHER,
    T_FOREST, T_GRASS, T_DIRT, T_BARK, T_PINE, T_TARGET, T_N10, T_N25, T_N50, T_N75, T_N100, T_ZHEAD, T_SIGNHOT, T_DANGER,
    T_MOON, T_CAN, T_CTRL, T_CORR, T_COUNT };
static const int T_AMMO9 = T_BOOKS, T_AMMO762 = T_CLOCK, T_AMMO50AE = T_MIRROR;   // old house tiles, repainted
static const int T_GWOOD = T_RUG, T_GPT = T_NOTE, T_GSER = T_STAIN, T_GMARK = T_RUNNER;
static const int T_GWALNUT = T_DOOR, T_GMARK2 = T_CHECK, T_AMMO45 = T_SCREEN;   // more repainted house tiles   // unused house tiles, repainted for the guns
static const int ATL = 1024, TS = 128;
static uint32_t* APX = nullptr;

FI float atU(int t, float u) { return ((t % 8) * TS + 1.5f + clampf(u, 0, 1) * (TS - 3.0f)) / ATL; }
FI float atV(int t, float v) { return ((t / 8) * TS + 1.5f + clampf(v, 0, 1) * (TS - 3.0f)) / ATL; }

static void PUT(int t, int x, int y, float r, float g, float b, float a = 1.0f) {
    if (x < 0 || y < 0 || x >= TS || y >= TS) return;
    int px = (t % 8) * TS + x, py = (t / 8) * TS + y;
    uint32_t R = (uint32_t)(clampf(r, 0, 1) * 255 + 0.5f), G = (uint32_t)(clampf(g, 0, 1) * 255 + 0.5f);
    uint32_t B = (uint32_t)(clampf(b, 0, 1) * 255 + 0.5f), A = (uint32_t)(clampf(a, 0, 1) * 255 + 0.5f);
    APX[py * ATL + px] = (A << 24) | (R << 16) | (G << 8) | B;
}
static void tileText(int t, const char* s, int x0, int y0, int sc, float r, float g, float b) {
    for (int i = 0; s[i]; i++) {
        int gi = glyphIndex(s[i]); if (gi < 0) continue;
        for (int row = 0; row < 7; row++) for (int col = 0; col < 5; col++)
            if (FONT[gi][row] & (0x10 >> col))
                for (int yy = 0; yy < sc; yy++) for (int xx = 0; xx < sc; xx++)
                    PUT(t, x0 + (i * 6 + col) * sc + xx, y0 + row * sc + yy, r, g, b);
    }
}

#define TL for (int y = 0; y < TS; y++) for (int x = 0; x < TS; x++)
#define UV float u = (x + 0.5f) / TS, v = (y + 0.5f) / TS; (void)u; (void)v;

static void buildAtlas() {
    APX = new uint32_t[ATL * ATL];
    for (int i = 0; i < ATL * ATL; i++) APX[i] = 0xFFFFFFFFu;

    TL { PUT(T_WHITE, x, y, 1, 1, 1); }

    // old oak floor boards
    TL { UV; int pl = (int)(v * 4); float fv = v * 4 - pl;
        float tone = 0.78f + 0.38f * hash2(pl, 3, 11), off = hash2(pl, 7, 13);
        float g = vnoise(u * 2, v * 40, 2, 40, 21) * 0.5f + vnoise(u * 6, v * 88, 6, 88, 22) * 0.3f + vnoise(u * 1, v * 12, 1, 12, 23) * 0.2f;
        float fig = 0.5f + 0.5f * sinf(fv * 18.0f + g * 7.0f + u * 6.2832f);
        float c = tone * (0.7f + 0.3f * g) * (0.9f + 0.1f * fig);
        float seam = (fv < 0.04f || fv > 0.96f) ? 0.38f : 1.0f;
        float fu = u - off; fu -= floorf(fu); if (fu < 0.012f) seam *= 0.45f;
        float wear = 0.82f + 0.28f * vnoise(u * 3, v * 3, 3, 3, 24);
        c *= seam * wear;
        PUT(T_WOOD, x, y, 0.42f * c, 0.27f * c, 0.15f * c); }

    // damask wallpaper (grey, tinted per room)
    TL { UV; float cu = u * 2 - floorf(u * 2), cv = v * 2 - floorf(v * 2);
        float dx = cu - 0.5f, dy = cv - 0.5f; float r = sqrtf(dx * dx * 1.7f + dy * dy); float ang = atan2f(dy, dx);
        float petal = 0.13f + 0.07f * cosf(ang * 4);
        float m = 1 - smooth(petal - 0.02f, petal + 0.02f, r);
        float ring = expf(-sq((r - 0.33f) / 0.03f)) * (0.5f + 0.5f * cosf(ang * 8));
        float ddx = fabsf(cu - 0.5f) - 0.5f, ddy = fabsf(cv - 0.5f) - 0.5f; float corner = 1 - smooth(0.05f, 0.08f, sqrtf(ddx * ddx + ddy * ddy));
        float stripe = (fabsf(cu - 0.5f) > 0.485f) ? 1.0f : 0.0f;
        float base = 0.80f - 0.17f * m - 0.10f * ring - 0.12f * corner - 0.08f * stripe;
        base *= 0.84f + 0.16f * vnoise(u * 3, v * 3, 3, 3, 31);
        base *= 0.95f + 0.05f * vnoise(u * 16, v * 16, 16, 16, 32);
        float st = vnoise(u * 2, v * 2, 2, 2, 33); float stain = smooth(0.62f, 0.7f, st) - 0.6f * smooth(0.7f, 0.8f, st);
        PUT(T_PAPER, x, y, base * (1 - 0.15f * stain), base * 0.98f * (1 - 0.2f * stain), base * 0.92f * (1 - 0.3f * stain)); }

    // ceiling plaster with water stains
    TL { UV; float c = 0.80f * (0.9f + 0.1f * vnoise(u * 8, v * 8, 8, 8, 41)) * (0.96f + 0.04f * vnoise(u * 32, v * 32, 32, 32, 42));
        float s = vnoise(u * 2, v * 2, 2, 2, 43) * 0.7f + vnoise(u * 6, v * 6, 6, 6, 44) * 0.3f;
        float stain = smooth(0.55f, 0.62f, s) - 0.5f * smooth(0.62f, 0.75f, s);
        PUT(T_PLASTER, x, y, c * (1 - 0.18f * stain), c * (1 - 0.24f * stain), c * (1 - 0.34f * stain)); }

    // wainscot panels (2 per metre)
    TL { UV; float cu = u * 2 - floorf(u * 2);
        float g = vnoise(u * 30, v * 3, 30, 3, 61) * 0.6f + vnoise(u * 60, v * 6, 60, 6, 62) * 0.4f;
        float c = 0.75f + 0.25f * g, shade = 1.0f;
        bool inP = cu > 0.12f && cu < 0.98f && v > 0.12f && v < 0.76f;
        if (inP) {
            float dl = cu - 0.12f, dr = 0.98f - cu, dt = v - 0.12f, db = 0.76f - v;
            float mn = fminf(fminf(dl, dr), fminf(dt, db));
            if (mn < 0.05f) shade = (mn == dt || mn == dl) ? 1.28f : 0.68f; else shade = 1.06f;
        } else {
            float e = fminf(fabsf(cu - 0.12f), fabsf(cu - 0.98f)), e2 = fminf(fabsf(v - 0.12f), fabsf(v - 0.76f));
            if ((e < 0.012f && v > 0.11f && v < 0.77f) || (e2 < 0.012f && cu > 0.11f && cu < 0.99f)) shade = 0.45f;
        }
        if (v < 0.03f) shade *= 1.2f;
        c *= shade * (0.85f + 0.2f * vnoise(u * 4, v * 4, 4, 4, 63));
        PUT(T_PANEL, x, y, 0.36f * c, 0.22f * c, 0.13f * c); }

    // kitchen checker floor
    TL { UV; int cx = (int)(u * 4), cy = (int)(v * 4); float fx = u * 4 - cx, fy = v * 4 - cy;
        bool wht = ((cx + cy) & 1) == 0;
        float d = vnoise(u * 8, v * 8, 8, 8, 71) * 0.6f + vnoise(u * 32, v * 32, 32, 32, 72) * 0.4f;
        float r, g, b; if (wht) { r = 0.80f; g = 0.78f; b = 0.70f; } else { r = 0.11f; g = 0.11f; b = 0.10f; }
        float k = 0.8f + 0.25f * d; r *= k; g *= k; b *= k;
        if (fx < 0.02f || fx > 0.98f || fy < 0.02f || fy > 0.98f) { r = g = b = 0.26f; }
        float dirt = vnoise(u * 3, v * 3, 3, 3, 73); r *= 0.78f + 0.22f * dirt; g *= 0.76f + 0.22f * dirt; b *= 0.72f + 0.22f * dirt;
        PUT(T_CHECK, x, y, r, g, b); }

    // bathroom tiles
    TL { UV; int cx = (int)(u * 6), cy = (int)(v * 6); float fx = u * 6 - cx, fy = v * 6 - cy;
        float tone = 0.9f + 0.1f * hash2(cx, cy, 81);
        float c = tone * (0.92f + 0.08f * vnoise(u * 24, v * 24, 24, 24, 82));
        float r = 0.80f * c, g = 0.83f * c, b = 0.79f * c;
        float grime = vnoise(u * 4, v * 4, 4, 4, 83);
        bool grout = fx < 0.05f || fx > 0.95f || fy < 0.05f || fy > 0.95f;
        if (grout) { float gc = 0.42f - 0.2f * grime; r = gc; g = gc * 0.98f; b = gc * 0.88f; }
        else {
            float hl = (1 - fx) * (1 - fy) * 0.06f; r += hl; g += hl; b += hl;
            if (hash2(cx, cy, 84) > 0.9f && fabsf(fx - fy * 0.7f - 0.2f) < 0.02f) { r *= 0.4f; g *= 0.4f; b *= 0.4f; }
        }
        float yel = 0.84f + 0.16f * grime; r *= yel; g *= yel; b *= yel * 0.88f;
        PUT(T_BTILE, x, y, r, g, b); }

    // persian rug (stretched)
    TL { UV; float d = fminf(fminf(u, 1 - u), fminf(v, 1 - v));
        float px = u - 0.5f, py = v - 0.5f, rr = sqrtf(px * px + py * py), ang = atan2f(py, px), r, g, b;
        if (d < 0.05f) { float p = 0.5f + 0.5f * sinf((u + v) * 160); r = 0.08f + 0.1f * p; g = 0.09f + 0.08f * p; b = 0.18f + 0.03f * p; }
        else if (d < 0.07f) { r = 0.62f; g = 0.46f; b = 0.20f; }
        else if (d < 0.14f) { r = 0.12f; g = 0.10f; b = 0.20f; if (sinf(u * 90) * sinf(v * 90) > 0.3f) { r = 0.55f; g = 0.38f; b = 0.18f; } }
        else if (d < 0.155f) { r = 0.62f; g = 0.46f; b = 0.20f; }
        else {
            r = 0.42f; g = 0.07f; b = 0.06f;
            float med = rr + 0.04f * cosf(ang * 8);
            if (med < 0.20f) { r = 0.12f; g = 0.10f; b = 0.22f; if (med < 0.12f) { r = 0.6f; g = 0.42f; b = 0.18f; } if (med < 0.06f) { r = 0.42f; g = 0.07f; b = 0.06f; } }
            if (cosf(px * 60) * cosf(py * 60) > 0.75f) { r *= 1.6f; g *= 1.4f; b *= 1.2f; }
        }
        float wear = vnoise(u * 6, v * 6, 6, 6, 91) * 0.5f + vnoise(u * 24, v * 24, 24, 24, 92) * 0.5f;
        float k = (0.7f + 0.4f * wear) * (0.9f + 0.1f * hash2(x, y, 93));
        PUT(T_RUG, x, y, r * k, g * k, b * k); }

    // fabric weave (grey, tinted)
    TL { UV; float c = 0.74f + 0.10f * sinf(x * 1.5708f) * sinf(y * 1.5708f) + 0.12f * (vnoise(u * 16, v * 16, 16, 16, 101) - 0.5f) + 0.12f * (vnoise(u * 4, v * 4, 4, 4, 102) - 0.5f);
        PUT(T_FABRIC, x, y, c, c, c); }

    // dark furniture wood
    TL { UV; float g = vnoise(u * 2, v * 40, 2, 40, 51) * 0.6f + vnoise(u * 6, v * 80, 6, 80, 52) * 0.4f;
        float c = (0.7f + 0.3f * g) * (0.9f + 0.1f * vnoise(u * 4, v * 4, 4, 4, 53)) * 1.15f;
        PUT(T_DWOOD, x, y, 0.30f * c, 0.18f * c, 0.10f * c); }

    // soft glow (additive sprites)
    TL { UV; float d = sqrtf(sq(u - 0.5f) + sq(v - 0.5f)) * 2; float a = powf(fmaxf(0, 1 - d), 2.2f); PUT(T_GLOW, x, y, 1, 1, 1, a); }
    TL { UV; float d = sqrtf(sq(u - 0.5f) + sq(v - 0.5f)) * 2; float a = powf(fmaxf(0, 1 - d), 5.0f) + 0.25f * powf(fmaxf(0, 1 - d), 1.5f); PUT(T_SPARK, x, y, 1, 1, 1, clampf(a, 0, 1)); }
    TL { UV; float d = sqrtf(sq(u - 0.5f) + sq(v - 0.5f)) * 2; float n = vnoise(u * 6, v * 6, 6, 6, 77); float a = fmaxf(0, 1 - d) * (0.5f + 0.5f * n); PUT(T_SMOKE, x, y, 1, 1, 1, a * a); }

    // brick
    TL { UV; int row = (int)(v * 8); float fy = v * 8 - row; float uu = u * 4 + ((row & 1) ? 0.5f : 0.0f);
        int col = (int)floorf(uu); float fx = uu - col; col = ((col % 4) + 4) % 4;
        float tone = 0.72f + 0.38f * hash2(col, row, 105); float n = vnoise(u * 16, v * 16, 16, 16, 106);
        float r = 0.50f * tone * (0.85f + 0.3f * n), g = 0.23f * tone * (0.85f + 0.3f * n), b = 0.15f * tone * (0.85f + 0.3f * n);
        if (fy < 0.09f || fx < 0.035f) { float m = 0.32f + 0.1f * n; r = m; g = m * 0.95f; b = m * 0.88f; }
        float soot = vnoise(u * 2, v * 2, 2, 2, 107); r *= 0.6f + 0.4f * soot; g *= 0.6f + 0.4f * soot; b *= 0.6f + 0.4f * soot;
        PUT(T_BRICK, x, y, r, g, b); }

    // four-panel door (stretched over the door face)
    TL { UV; float g = vnoise(u * 24, v * 3, 24, 3, 111) * 0.6f + vnoise(u * 60, v * 9, 60, 9, 112) * 0.4f;
        float c = 0.72f + 0.28f * g, shade = 1;
        float pa[4][4] = {{0.14f, 0.46f, 0.06f, 0.42f}, {0.54f, 0.86f, 0.06f, 0.42f}, {0.14f, 0.46f, 0.50f, 0.93f}, {0.54f, 0.86f, 0.50f, 0.93f}};
        for (int i = 0; i < 4; i++) {
            if (u < pa[i][0] || u > pa[i][1] || v < pa[i][2] || v > pa[i][3]) continue;
            float dl = u - pa[i][0], dr = pa[i][1] - u, dt = (v - pa[i][2]) * 2.4f, db = (pa[i][3] - v) * 2.4f;
            float mn = fminf(fminf(dl, dr), fminf(dt, db));
            if (mn < 0.012f) shade = 0.45f; else if (mn < 0.06f) shade = (mn == dl || mn == dt) ? 1.25f : 0.7f; else shade = 1.05f;
        }
        float wear = 0.85f + 0.2f * vnoise(u * 4, v * 4, 4, 4, 113); if (v > 0.92f) wear *= 0.75f;
        c *= shade * wear;
        PUT(T_DOOR, x, y, 0.40f * c, 0.25f * c, 0.15f * c); }

    // bed sheet
    TL { UV; float f = sinf(u * 9 * PI + vnoise(u * 3, v * 3, 3, 3, 121) * 5) * 0.5f + 0.5f;
        float c = 0.70f + 0.12f * f + 0.06f * vnoise(u * 20, v * 20, 20, 20, 122);
        float st = vnoise(u * 2, v * 2, 2, 2, 123); float y_ = st > 0.66f ? 0.84f : 1.0f;
        PUT(T_SHEET, x, y, c, c * 0.97f * y_, c * 0.9f * y_ * y_); }

    // brushed metal
    TL { UV; float c = 0.70f + 0.22f * (vnoise(u * 2, v * 96, 2, 96, 131) - 0.5f) + 0.08f * (vnoise(u * 8, v * 8, 8, 8, 132) - 0.5f); PUT(T_BRUSH, x, y, c, c, c * 1.02f); }

    // .50 MAGNUM ammo box label
    TL { UV; float r = 0.82f, g = 0.55f, b = 0.12f; if (v < 0.30f) { r = 0.58f; g = 0.07f; b = 0.05f; } if (v > 0.86f) { r = g = b = 0.08f; }
        float n = 0.88f + 0.12f * vnoise(u * 8, v * 8, 8, 8, 141); PUT(T_AMMO, x, y, r * n, g * n, b * n); }
    tileText(T_AMMO, "MAGNUM", 64 - 35, 12, 2, 0.95f, 0.9f, 0.8f);
    tileText(T_AMMO, ".50", 64 - 34, 50, 4, 0.08f, 0.05f, 0.03f);
    tileText(T_AMMO, "6 ROUNDS", 64 - 23, 115, 1, 0.9f, 0.8f, 0.6f);

    // creepy portrait (frame included)
    TL { UV; float d = fminf(fminf(u, 1 - u), fminf(v, 1 - v)); float r, g, b;
        if (d < 0.08f) { float k = (d < 0.02f || d > 0.065f) ? 0.6f : 1.0f; k *= 0.8f + 0.2f * sinf((u + v) * 120); r = 0.55f * k; g = 0.40f * k; b = 0.15f * k; }
        else {
            float bg = 0.6f + 0.4f * vnoise(u * 4, v * 4, 4, 4, 151); r = 0.16f * bg; g = 0.13f * bg; b = 0.08f * bg;
            float hx = (u - 0.5f) / 0.15f, hy = (v - 0.38f) / 0.2f, hd = hx * hx + hy * hy;
            if (hd < 1) { float sh = 0.55f + 0.45f * (1 - hd) - 0.3f * fmaxf(0, hx); r = 0.55f * sh; g = 0.47f * sh; b = 0.37f * sh; }
            for (int e = -1; e <= 1; e += 2) { float ex = (u - 0.5f - e * 0.055f) / 0.03f, ey = (v - 0.36f) / 0.022f; if (ex * ex + ey * ey < 1) { r = g = b = 0.02f; } }
            float bx = (u - 0.5f) / 0.33f, by = (v - 0.88f) / 0.26f; if (bx * bx + by * by < 1) { r = 0.07f; g = 0.06f; b = 0.06f; }
            // scratched-out eyes
            float s1 = fabsf((v - 0.36f) - (u - 0.5f) * 0.35f + 0.01f * sinf(u * 90)); if (s1 < 0.006f && fabsf(u - 0.5f) < 0.11f) { r = 0.75f; g = 0.7f; b = 0.6f; }
            float crack = vnoise(u * 40, v * 40, 40, 40, 152); if (crack > 0.82f) { r *= 0.6f; g *= 0.6f; b *= 0.6f; }
        }
        PUT(T_PAINT, x, y, r, g, b); }

    // bullet hole (alpha decal)
    TL { UV; float px = u - 0.5f, py = v - 0.5f, r = sqrtf(px * px + py * py) * 2, ang = atan2f(py, px), a = 0, c = 0.05f;
        if (r < 0.16f) { a = 1; c = 0.02f; }
        else if (r < 0.62f) { a = (1 - smooth(0.16f, 0.62f, r)) * 0.85f; c = 0.10f + 0.08f * r; }
        float crk = fabsf(sinf(ang * 5 + 1.3f)); if (r < 0.95f && crk < 0.06f + 0.1f * (1 - r)) { a = fmaxf(a, 0.55f * (1 - r)); c = 0.06f; }
        PUT(T_HOLE, x, y, c, c * 0.95f, c * 0.9f, a); }

    // rubber stipple (revolver grip)
    TL { bool dotp = ((x % 6) < 3) && (((y + ((x / 6) & 1) * 3) % 6) < 3); float c = dotp ? 1.0f : 0.55f; c *= 0.9f + 0.1f * hash2(x, y, 161); PUT(T_STIP, x, y, c, c, c); }

    // window at night (glass)
    TL { UV; float r = 0.05f + 0.05f * (1 - v), g = 0.07f + 0.06f * (1 - v), b = 0.14f + 0.10f * (1 - v);
        float md = sqrtf(sq(u - 0.72f) + sq(v - 0.22f)); float mg = expf(-md * md * 18) * 0.35f; r += mg * 0.7f; g += mg * 0.8f; b += mg;
        float tree = 0.55f + 0.22f * vnoise(u * 7, 0.5f, 7, 1, 171) + 0.08f * vnoise(u * 30, 0.5f, 30, 1, 172);
        if (v > tree) { r = 0.01f; g = 0.015f; b = 0.02f; }
        float grime = vnoise(u * 5, v * 5, 5, 5, 173); float k = 0.75f + 0.25f * grime; r *= k; g *= k; b *= k;
        float streak = vnoise(u * 40, v * 3, 40, 3, 174); if (streak > 0.78f) { r *= 1.3f; g *= 1.3f; b *= 1.25f; }
        PUT(T_WINDOW, x, y, r, g, b); }

    // laminate counter top
    TL { UV; float c = 0.88f + 0.12f * vnoise(u * 6, v * 6, 6, 6, 181); float sp = hash2(x, y, 182);
        if (sp > 0.96f) c *= 0.7f; float st = vnoise(u * 3, v * 3, 3, 3, 183); if (st > 0.68f) c *= 0.85f;
        PUT(T_COUNTER, x, y, 0.72f * c, 0.69f * c, 0.60f * c); }

    // book spines
    {
        float pal[7][3] = {{0.35f, 0.08f, 0.07f}, {0.10f, 0.22f, 0.12f}, {0.30f, 0.20f, 0.10f}, {0.10f, 0.12f, 0.25f}, {0.45f, 0.35f, 0.15f}, {0.18f, 0.06f, 0.10f}, {0.40f, 0.38f, 0.32f}};
        int x = 0, bk = 0;
        while (x < TS) {
            int w = 5 + (int)(hash2(bk, 1, 191) * 9); float hgt = 0.68f + 0.3f * hash2(bk, 2, 192); int ci = (int)(hash2(bk, 3, 193) * 7) % 7;
            for (int xx = 0; xx < w && x + xx < TS; xx++) for (int y = 0; y < TS; y++) {
                float v = (y + 0.5f) / TS, lu = (xx + 0.5f) / w;
                float r, g, b;
                if (v < 1 - hgt) { r = g = b = 0.03f; }
                else {
                    float sh = 0.6f + 0.4f * sinf(lu * PI);
                    r = pal[ci][0] * sh; g = pal[ci][1] * sh; b = pal[ci][2] * sh;
                    float tv = v - (1 - hgt);
                    if ((tv > 0.06f && tv < 0.075f) || (tv > hgt - 0.09f && tv < hgt - 0.075f)) { r = 0.6f * sh; g = 0.48f * sh; b = 0.2f * sh; }
                    float n = 0.85f + 0.15f * hash2(x + xx, y, 194); r *= n; g *= n; b *= n;
                }
                PUT(T_BOOKS, x + xx, y, r, g, b);
            }
            x += w; bk++;
        }
    }

    // old CRT screen
    TL { UV; float dx = u - 0.5f, dy = v - 0.5f, e = 1 - smooth(0.3f, 0.75f, sqrtf(dx * dx + dy * dy) * 1.3f);
        float c = (0.10f + 0.10f * e) * ((y % 3) == 0 ? 0.65f : 1.0f) + 0.10f * hash2(x, y, 201) * e;
        float gl = expf(-sq((u - 0.3f) / 0.15f) - sq((v - 0.25f) / 0.1f)) * 0.15f;
        PUT(T_SCREEN, x, y, c * 0.85f + gl, c + gl, c * 1.05f + gl); }

    // tarnished mirror
    TL { UV; float c = 0.24f + 0.12f * (1 - v) + 0.06f * sinf((u + v * 0.3f) * 9);
        float d = fminf(fminf(u, 1 - u), fminf(v, 1 - v));
        float sp = vnoise(u * 9, v * 9, 9, 9, 211); float r = c * 0.92f, g = c, b = c * 1.06f;
        if (sp > 0.62f + d * 2.0f) { r *= 0.2f; g *= 0.2f; b *= 0.2f; }
        float g2 = vnoise(u * 30, v * 30, 30, 30, 212); r *= 0.9f + 0.1f * g2; g *= 0.9f + 0.1f * g2; b *= 0.9f + 0.1f * g2;
        PUT(T_MIRROR, x, y, r, g, b); }

    // small floral wallpaper
    TL { UV; float cu = u * 4 - floorf(u * 4), cv = v * 4 - floorf(v * 4); float off = ((int)(v * 4) & 1) ? 0.5f : 0.0f;
        cu = cu + off; cu -= floorf(cu);
        float dx = cu - 0.5f, dy = cv - 0.5f, r = sqrtf(dx * dx + dy * dy), ang = atan2f(dy, dx);
        float petal = 0.16f + 0.08f * cosf(ang * 5);
        float m = 1 - smooth(petal - 0.02f, petal + 0.02f, r), ctr = 1 - smooth(0.04f, 0.06f, r);
        float leaf = (fabsf(dx + dy) < 0.03f && r > 0.2f && r < 0.4f) ? 1.0f : 0.0f;
        float base = 0.80f - 0.16f * m + 0.1f * ctr - 0.12f * leaf;
        base *= 0.82f + 0.18f * vnoise(u * 3, v * 3, 3, 3, 221);
        PUT(T_PAPER2, x, y, base, base * 0.97f, base * 0.92f); }

    // hallway runner (repeats along its length)
    TL { UV; float r, g, b;
        if (v < 0.10f || v > 0.90f) { r = 0.10f; g = 0.18f; b = 0.12f; if (fabsf(sinf(u * PI * 16)) > 0.8f) { r = 0.5f; g = 0.38f; b = 0.16f; } }
        else if (v < 0.13f || v > 0.87f) { r = 0.6f; g = 0.45f; b = 0.18f; }
        else {
            r = 0.40f; g = 0.06f; b = 0.06f;
            float dx = u - 0.5f, dy = (v - 0.5f) * 1.3f, d = fabsf(dx) + fabsf(dy);
            if (d < 0.32f && d > 0.26f) { r = 0.6f; g = 0.45f; b = 0.18f; }
            if (d < 0.18f) { r = 0.12f; g = 0.12f; b = 0.24f; }
            if (d < 0.08f) { r = 0.6f; g = 0.45f; b = 0.18f; }
        }
        float k = (0.68f + 0.4f * vnoise(u * 5, v * 3, 5, 3, 231)) * (0.9f + 0.1f * hash2(x, y, 232));
        PUT(T_RUNNER, x, y, r * k, g * k, b * k); }

    // clock face
    TL { UV; float dx = u - 0.5f, dy = v - 0.5f, r = sqrtf(dx * dx + dy * dy), ang = atan2f(dy, dx), a = r < 0.49f ? 1.0f : 0.0f;
        float c = 0.82f, cr = 0.80f, cb = 0.68f;
        if (r > 0.43f) { c = 0.4f; cr = 0.3f; cb = 0.12f; }
        float ta = fmodf(ang + 2 * PI, PI / 6); if (r > 0.34f && r < 0.41f && (ta < 0.05f || ta > PI / 6 - 0.05f)) { c = cr = cb = 0.08f; }
        // hands at 3:07 - frozen
        float h1 = -PI / 2 + 3.0f / 12 * 2 * PI, m1 = -PI / 2 + 7.0f / 60 * 2 * PI;
        float dh = fabsf(sinf(ang - h1)) * r, dm = fabsf(sinf(ang - m1)) * r;
        if (cosf(ang - h1) > 0 && dh < 0.018f && r < 0.24f) { c = cr = cb = 0.05f; }
        if (cosf(ang - m1) > 0 && dm < 0.012f && r < 0.36f) { c = cr = cb = 0.05f; }
        float n = 0.85f + 0.15f * vnoise(u * 6, v * 6, 6, 6, 241);
        PUT(T_CLOCK, x, y, c * n, cr * n, cb * n, a); }

    // dark stain (alpha decal)
    TL { UV; float dx = u - 0.5f, dy = v - 0.5f, r = sqrtf(dx * dx + dy * dy) * 2 + 0.35f * (vnoise(u * 5, v * 5, 5, 5, 251) - 0.5f);
        float a = (1 - smooth(0.45f, 0.85f, r)) * 0.85f; float sp = hash2(x / 3, y / 3, 252); if (r > 0.8f && r < 1.1f && sp > 0.93f) a = 0.6f;
        PUT(T_STAIN, x, y, 0.16f, 0.05f, 0.03f, a); }

    // loose paper note
    TL { UV; float c = 0.78f + 0.08f * vnoise(u * 4, v * 4, 4, 4, 261);
        float lv = v * 14 - floorf(v * 14); bool line = lv < 0.25f && v > 0.12f && v < 0.9f && u > 0.1f && u < 0.9f - 0.3f * hash2((int)(v * 14), 0, 262);
        if (line) c *= 0.55f;
        PUT(T_NOTE, x, y, c, c * 0.96f, c * 0.86f); }

    // ---- zombie skin: pale, mottled, bruised ----
    TL { UV; float n = vnoise(u * 6, v * 6, 6, 6, 301) * 0.6f + vnoise(u * 20, v * 20, 20, 20, 302) * 0.4f;
        float r = 0.58f, g = 0.60f, b = 0.50f; float k = 0.75f + 0.35f * n; r *= k; g *= k; b *= k;
        float br = vnoise(u * 3, v * 3, 3, 3, 303); if (br > 0.62f) { float t = smooth(0.62f, 0.8f, br); r *= 1 - 0.35f * t; g *= 1 - 0.5f * t; b *= 1 - 0.25f * t; }
        float vein = fabsf(sinf(u * 20 + vnoise(u * 4, v * 4, 4, 4, 304) * 6)); if (vein < 0.06f) { r *= 0.78f; g *= 0.8f; b *= 0.95f; }
        float grime = vnoise(u * 5, v * 5, 5, 5, 306); r *= 0.8f + 0.25f * grime; g *= 0.8f + 0.25f * grime; b *= 0.78f + 0.2f * grime;
        float wound = vnoise(u * 4, v * 4, 4, 4, 305); if (wound > 0.72f) { float t = smooth(0.72f, 0.82f, wound); r = lerpf(r, 0.22f, t); g = lerpf(g, 0.05f, t); b = lerpf(b, 0.04f, t); }
        PUT(T_SKIN, x, y, r, g, b); }
    // ---- torn shirt with blood ----
    TL { UV; float c = 0.78f + 0.1f * sinf(x * 1.5708f) * sinf(y * 1.5708f) + 0.15f * (vnoise(u * 8, v * 8, 8, 8, 311) - 0.5f);
        float dirt = vnoise(u * 3, v * 3, 3, 3, 312); c *= 0.7f + 0.3f * dirt;
        float r = c, g = c, b = c;
        float bl = vnoise(u * 4, v * 4, 4, 4, 313) * 0.7f + vnoise(u * 12, v * 12, 12, 12, 314) * 0.3f;
        if (bl > 0.62f) { float t = smooth(0.62f, 0.78f, bl) * 0.85f; r = lerpf(r, 0.24f, t); g = lerpf(g, 0.05f, t); b = lerpf(b, 0.04f, t); }
        float tear = vnoise(u * 10, v * 2, 10, 2, 315); if (tear > 0.8f) { r = 0.45f; g = 0.42f; b = 0.36f; }
        PUT(T_ZSHIRT, x, y, r, g, b); }
    // ---- zombie face ----
    TL { UV; float n = vnoise(u * 8, v * 8, 8, 8, 321); float k = 0.72f + 0.3f * n;
        float r = 0.58f * k, g = 0.60f * k, b = 0.50f * k;
        if (v < 0.2f) { float hk = 0.4f + 0.3f * hash2(x, y / 3, 322); r = 0.10f * hk; g = 0.08f * hk; b = 0.06f * hk; }   // hairline
        for (int e = -1; e <= 1; e += 2) {
            float ex = (u - 0.5f - e * 0.2f) / 0.13f, ey = (v - 0.4f) / 0.09f, d = ex * ex + ey * ey;
            if (d < 1.6f) { float t = 1 - d / 1.6f; r *= 1 - 0.7f * t; g *= 1 - 0.75f * t; b *= 1 - 0.7f * t; }
            if (d < 0.35f) { r = 0.75f; g = 0.74f; b = 0.62f; if (d < 0.05f) { r = g = b = 0.15f; } }
        }
        if (fabsf(u - 0.5f) < 0.05f && v > 0.45f && v < 0.62f) { r *= 0.8f; g *= 0.8f; b *= 0.8f; }
        float mx = (u - 0.5f) / 0.22f, my = (v - 0.76f) / 0.1f, md = mx * mx + my * my;
        if (md < 1) { r = 0.08f; g = 0.02f; b = 0.02f; if (my < -0.45f && fmodf(u * 40, 1.0f) < 0.6f) { r = 0.62f; g = 0.58f; b = 0.42f; } }
        if (v > 0.8f && fabsf(u - 0.5f + 0.05f * sinf(v * 30)) < 0.12f * (v - 0.75f) * 4) { r = 0.35f; g = 0.03f; b = 0.03f; }
        PUT(T_ZFACE, x, y, r, g, b); }
    // ---- blood splatter decal ----
    TL { UV; float dx = u - 0.5f, dy = v - 0.5f, r = sqrtf(dx * dx + dy * dy) * 2, ang = atan2f(dy, dx);
        float edge = 0.42f + 0.18f * vnoise(ang * 1.2732f + 4, 0.5f, 8, 1, 331) + 0.1f * sinf(ang * 7);
        float a = 1 - smooth(edge - 0.06f, edge, r);
        float sp = hash2(x / 4, y / 4, 332); if (r > 0.5f && r < 0.98f && sp > 0.9f) a = std::max(a, 0.85f);
        float streak = fabsf(sinf(ang * 9 + 1)); if (streak < 0.07f && r < 0.95f) a = std::max(a, 0.7f * (1 - r));
        float k = 0.8f + 0.2f * vnoise(u * 10, v * 10, 10, 10, 333);
        PUT(T_BLOOD, x, y, 0.33f * k, 0.015f, 0.015f, a * 0.92f); }
    // ---- ammo boxes for the other guns ----
    auto ammoTile = [&](int t, float br, float bg, float bb, const char* big, const char* small, int sc) {
        TL { UV; float r = br, g = bg, b = bb; if (v < 0.30f) { r *= 0.35f; g *= 0.35f; b *= 0.35f; } if (v > 0.86f) { r = g = b = 0.08f; }
            float n = 0.88f + 0.12f * vnoise(u * 8, v * 8, 8, 8, 341 + t); PUT(t, x, y, r * n, g * n, b * n); }
        int wbig = (int)strlen(big) * 6 * sc - sc, wsm = (int)strlen(small) * 12 - 2;
        tileText(t, small, 64 - wsm / 2, 12, 2, 0.95f, 0.9f, 0.8f);
        tileText(t, big, 64 - wbig / 2, 52, sc, 0.92f, 0.9f, 0.82f);
    };
    ammoTile(T_AMMO556, 0.25f, 0.33f, 0.18f, "5.56", "NATO", 4);
    ammoTile(T_AMMO12, 0.62f, 0.08f, 0.06f, "12GA", "BUCK", 4);
    ammoTile(T_AMMO127, 0.32f, 0.3f, 0.2f, "12.7", "AMR", 4);
    ammoTile(T_AMMO9, 0.22f, 0.24f, 0.3f, "9MM", "LUGER", 5);
    ammoTile(T_AMMO762, 0.3f, 0.26f, 0.14f, "7.62", "NATO", 4);
    ammoTile(T_AMMO50AE, 0.55f, 0.42f, 0.1f, ".50", "AE", 5);
    ammoTile(T_AMMO45, 0.35f, 0.27f, 0.15f, ".45", "ACP", 5);
    // ---- garage concrete ----
    TL { UV; float n = vnoise(u * 6, v * 6, 6, 6, 351) * 0.5f + vnoise(u * 24, v * 24, 24, 24, 352) * 0.3f + hash2(x, y, 353) * 0.2f;
        float c = 0.42f + 0.18f * n; float st = vnoise(u * 2, v * 2, 2, 2, 354); if (st > 0.65f) c *= 0.75f;
        float crk = fabsf(v - 0.5f - 0.2f * sinf(u * 6.2832f) - 0.05f * vnoise(u * 10, 0.5f, 10, 1, 355)); if (crk < 0.006f) c *= 0.45f;
        PUT(T_CONCRETE, x, y, c, c * 0.98f, c * 0.94f); }
    // ---- pegboard ----
    TL { UV; float c = 0.55f + 0.1f * vnoise(u * 8, v * 8, 8, 8, 361); int hx = x % 16, hy = y % 16; if (sq(hx - 8) + sq(hy - 8) < 5) c = 0.08f;
        PUT(T_PEG, x, y, c * 0.85f, c * 0.65f, c * 0.45f); }

    // ---- gun surfaces (grey: they modulate the lit colour): worn coatings, grime, pits, edge wear, machining marks, woven glove cloth ----
    TL { UV; float lo = vnoise(u * 3, v * 3, 3, 3, 403), mi = vnoise(u * 14, v * 14, 14, 14, 402), fi = hash2(x, y, 401);
        float c = 0.76f + 0.07f * (lo - 0.5f) + 0.06f * (mi - 0.5f) + 0.07f * (fi - 0.5f);
        c -= 0.03f * vnoise(u * 2, v * 60, 2, 60, 408);                                  // machining marks
        float gr = vnoise(u * 5, v * 5, 5, 5, 409); if (gr > 0.6f) c *= 1.0f - 0.35f * (gr - 0.6f) / 0.4f;   // grime pooling
        float wm = vnoise(u * 7, v * 7, 7, 7, 410); if (wm > 0.62f && fi > 0.78f) c = 0.95f;   // bare-metal flecks where the coating wore
        if (hash2(x, y, 413) > 0.985f) c *= 0.55f;                                       // pits
        PUT(T_GMETAL, x, y, c, c, c * 1.02f); }
    for (int k = 0; k < 16; k++) {   // scratches: mostly bright bare metal, a few dark gouges
        float a = hash2(k, 1, 404) * PI, cx = hash2(k, 2, 405) * 128, cy = hash2(k, 3, 406) * 128, L = 8 + hash2(k, 4, 407) * 42; float sv = k % 5 == 4 ? 0.45f : 0.98f;
        for (int t = 0; t < (int)L; t++) { int x = (int)(cx + cosf(a) * t) & 127, y = (int)(cy + sinf(a) * t) & 127; PUT(T_GMETAL, x, y, sv, sv, sv); }
    }
    TL { UV; bool dot_ = ((x * 7 + y * 13) % 5) == 0 || ((x + y * 3) % 7) == 0; float lo = vnoise(u * 4, v * 4, 4, 4, 414);
        float c = 0.74f + (dot_ ? 0.1f : 0.0f) + 0.06f * hash2(x, y, 411) + 0.08f * (lo - 0.5f) + 0.05f * (vnoise(u * 8, v * 8, 8, 8, 412) - 0.5f);   // stipple + moulding sheen
        float wm = vnoise(u * 6, v * 6, 6, 6, 415); if (wm > 0.66f && hash2(x, y, 416) > 0.7f) c += 0.12f;   // rubbed-pale high spots
        float gr = vnoise(u * 5, v * 5, 5, 5, 417); if (gr > 0.65f) c *= 0.82f;                               // dirt
        PUT(T_GPOLY, x, y, c, c, c); }
    TL { UV; float c = 0.78f + 0.12f * vnoise(u * 2, v * 72, 2, 72, 421) + 0.05f * hash2(x, y, 422) + 0.04f * vnoise(u * 6, v * 6, 6, 6, 423);
        float tn = vnoise(u * 4, v * 4, 4, 4, 428); if (tn > 0.6f) c *= 1.0f - 0.22f * (tn - 0.6f) / 0.4f;   // tarnish / oil film
        if (hash2(x, y, 429) > 0.99f) c *= 0.6f;
        PUT(T_GSTEEL, x, y, c, c, c * 1.01f); }
    for (int k = 0; k < 14; k++) {
        float a = hash2(k, 1, 424) * PI, cx = hash2(k, 2, 425) * 128, cy = hash2(k, 3, 426) * 128, L = 6 + hash2(k, 4, 427) * 34; float sv = k % 4 == 3 ? 0.7f : 0.93f;
        for (int t = 0; t < (int)L; t++) { int x = (int)(cx + cosf(a) * t) & 127, y = (int)(cy + sinf(a) * t) & 127; PUT(T_GSTEEL, x, y, sv, sv, sv); }
    }
    TL { UV; float rib = 0.5f + 0.5f * cosf((x + ((y / 3) & 1) * 2) * 1.5708f);   // knitted ribs, rows offset like real glove fabric
        float c = 0.62f + 0.2f * rib + 0.05f * hash2(x, y, 432) + 0.12f * (vnoise(u * 3, v * 3, 3, 3, 431) - 0.5f);   // folds
        float sl = vnoise(u * 5, v * 5, 5, 5, 433); if (sl > 0.64f) c *= 0.78f;                                     // sweat and dirt
        PUT(T_GLEATHER, x, y, c, c, c); }

    // ---- outdoors ----
    { // grass tuft: curved blades fanning out of the ground, dark at the root, pale at the tip (alpha cut-out)
        static float bx[34], bh[34], bl[34], bw[34], bc[34];
        for (int k = 0; k < 34; k++) { bx[k] = 0.1f + 0.8f * hash2(k, 1, 601); bh[k] = 0.4f + 0.58f * hash2(k, 2, 602); bl[k] = (hash2(k, 3, 603) - 0.5f) * 0.55f + (bx[k] - 0.5f) * 0.5f; bw[k] = 0.012f + 0.018f * hash2(k, 4, 604); bc[k] = hash2(k, 5, 605); }
        TL { UV; float R = 0, G = 0, B = 0, A = 0; float vh = 1 - v;   // vh: height above the root (0..1)
            for (int k = 0; k < 34; k++) {
                if (vh > bh[k]) continue; float q = vh / bh[k];
                float xc = bx[k] + bl[k] * q * q + 0.04f * sinf(k * 1.7f) * q;
                float w = bw[k] * (1.0f - 0.92f * powf(q, 1.6f)) + 0.002f;
                if (fabsf(u - xc) < w) { float lt = 0.35f + 0.65f * q; float dry = bc[k] > 0.8f ? 1.0f : 0.0f;
                    R = (0.12f + 0.5f * lt * (1 + 0.8f * dry)) * (0.85f + 0.3f * bc[k]); G = (0.2f + 0.55f * lt) * (1 - 0.1f * dry) * (0.9f + 0.2f * bc[k]); B = 0.07f + 0.18f * lt * (1 - 0.5f * dry); A = 1; }
            }
            PUT(T_FOREST, x, y, R, G, B, A); }
    }
    TL { UV; float n = vnoise(u * 8, v * 8, 8, 8, 511) * 0.35f + hash2(x, y, 512) * 0.3f + vnoise(u * 32, v * 32, 32, 32, 513) * 0.35f;
        float st1 = vnoise(u * 64, v * 5, 64, 5, 516), st2 = vnoise(u * 28, v * 3, 28, 3, 518), fine = hash2(x, y / 2, 519);
        float blade = 0.62f + 0.5f * st1 + 0.3f * st2 + 0.22f * fine;
        float dryp = vnoise(u * 3, v * 3, 3, 3, 515), tip = hash2(x / 2, y / 3, 517);
        float r = (0.21f + 0.14f * n) * blade, g = (0.27f + 0.14f * n) * blade, b = (0.09f + 0.06f * n) * blade;
        if (tip > 0.94f) { r *= 1.6f; g *= 1.35f; }
        if (dryp > 0.6f) { r *= 1.3f; g *= 1.08f; b *= 0.8f; }
        PUT(T_GRASS, x, y, r, g, b); }
    TL { UV; float n = vnoise(u * 5, v * 5, 5, 5, 521) * 0.5f + vnoise(u * 20, v * 20, 20, 20, 522) * 0.3f + hash2(x, y, 523) * 0.2f;
        float r = 0.30f + 0.12f * n, g = 0.23f + 0.09f * n, b = 0.16f + 0.06f * n;
        if (hash2(x / 3, y / 3, 524) > 0.95f) { r *= 1.4f; g *= 1.4f; b *= 1.4f; }
        float gr = vnoise(u * 4, v * 4, 4, 4, 525); if (gr > 0.66f) { r *= 0.85f; g *= 1.12f; b *= 0.8f; }
        PUT(T_DIRT, x, y, r, g, b); }
    TL { UV; float f = vnoise(u * 10, v * 2, 10, 2, 531) * 0.6f + vnoise(u * 30, v * 6, 30, 6, 532) * 0.4f;
        float furrow = powf(fabsf(sinf((u + 0.1f * vnoise(u * 3, v * 3, 3, 3, 533)) * 14 * PI)), 0.4f);
        float c = 0.45f + 0.35f * f * furrow; float moss = vnoise(u * 4, v * 4, 4, 4, 534);
        float r = 0.32f * c, g = 0.25f * c, b = 0.19f * c; if (moss > 0.65f) { g *= 1.25f; r *= 0.9f; }
        PUT(T_BARK, x, y, r, g, b); }
    TL { UV; float n = vnoise(u * 16, v * 16, 16, 16, 541) * 0.5f + vnoise(u * 48, v * 48, 48, 48, 542) * 0.3f + hash2(x, y, 543) * 0.2f;
        float clump = vnoise(u * 5, v * 5, 5, 5, 544); float c = (0.5f + 0.6f * n) * (0.6f + 0.6f * clump);
        PUT(T_PINE, x, y, 0.55f * c, 0.75f * c, 0.55f * c); }
    // ---- range: silhouette target (stretched over a 0.6 x 0.9 m board) ----
    TL { UV; float r = 0.86f, g = 0.80f, b = 0.66f;
        float hx = (u - 0.5f) / 0.15f, hy = (v - 0.17f) / 0.10f; bool head = hx * hx + hy * hy < 1;
        float neckW = 0.07f, sh = smooth(0.27f, 0.36f, v), bodyW = lerpf(neckW, 0.36f, sh) - 0.04f * smooth(0.6f, 1.0f, v);
        bool body = v > 0.25f && v < 0.99f && fabsf(u - 0.5f) < bodyW;
        if (head || body) {
            r = g = b = 0.13f;
            float dx = (u - 0.5f) * 0.6f, dy = (v - 0.52f) * 0.9f, rr = sqrtf(dx * dx + dy * dy);
            for (int k = 1; k <= 6; k++) if (fabsf(rr - k * 0.035f) < 0.0022f) { r = 0.75f; g = 0.72f; b = 0.62f; }
            if (rr < 0.006f) { r = 0.8f; g = 0.15f; b = 0.1f; }
            float hd = sqrtf(sq((u - 0.5f) * 0.6f) + sq((v - 0.17f) * 0.9f)); if (fabsf(hd - 0.04f) < 0.002f) { r = 0.75f; g = 0.72f; b = 0.62f; }
        }
        if (fminf(fminf(u, 1 - u), fminf(v, 1 - v)) < 0.012f) { r *= 0.7f; g *= 0.7f; b *= 0.7f; }
        float n = 0.93f + 0.07f * vnoise(u * 8, v * 8, 8, 8, 551); PUT(T_TARGET, x, y, r * n, g * n, b * n); }
    // distance marker signs
    { const char* lab[5] = {"10M", "25M", "50M", "75M", "100M"}; int tl[5] = {T_N10, T_N25, T_N50, T_N75, T_N100};
      for (int k = 0; k < 5; k++) {
          TL { UV; float c = 0.9f; if (fminf(fminf(u, 1 - u), fminf(v, 1 - v)) < 0.06f) c = 0.12f; PUT(tl[k], x, y, c, c * 0.97f, c * 0.88f); }
          int len = (int)strlen(lab[k]), sc = len > 3 ? 5 : 6; tileText(tl[k], lab[k], 64 - (len * 6 * sc - sc) / 2, 64 - 7 * sc / 2, sc, 0.08f, 0.08f, 0.08f); } }
    TL { UV; float c = 0.88f; float r = c, g = c, b = c * 0.95f; if (v < 0.22f) { r = 0.7f; g = 0.08f; b = 0.06f; } if (fminf(fminf(u, 1 - u), fminf(v, 1 - v)) < 0.03f) { r = g = b = 0.1f; } PUT(T_SIGNHOT, x, y, r, g, b); }
    tileText(T_SIGNHOT, "RANGE RULES", 64 - 32, 8, 1, 1, 1, 1);
    tileText(T_SIGNHOT, "MUZZLE DOWNRANGE", 64 - 47, 40, 1, 0.1f, 0.1f, 0.1f);
    tileText(T_SIGNHOT, "FINGER OFF TRIGGER", 64 - 53, 56, 1, 0.1f, 0.1f, 0.1f);
    tileText(T_SIGNHOT, "EYES AND EARS", 64 - 38, 72, 1, 0.1f, 0.1f, 0.1f);
    tileText(T_SIGNHOT, "STAY OUT OF THE", 64 - 44, 92, 1, 0.55f, 0.06f, 0.05f);
    tileText(T_SIGNHOT, "FOREST", 64 - 17, 104, 1, 0.55f, 0.06f, 0.05f);
    TL { UV; float r = 0.85f, g = 0.83f, b = 0.78f; if (v < 0.36f) { r = 0.72f; g = 0.07f; b = 0.05f; } float rust = vnoise(u * 6, v * 6, 6, 6, 561); if (rust > 0.66f) { r *= 0.7f; g *= 0.55f; b *= 0.45f; }
        if (fminf(fminf(u, 1 - u), fminf(v, 1 - v)) < 0.03f) { r = g = b = 0.1f; } PUT(T_DANGER, x, y, r, g, b); }
    tileText(T_DANGER, "DANGER", 64 - 35, 14, 2, 1, 1, 1);
    tileText(T_DANGER, "INFECTED", 64 - 23, 60, 1, 0.1f, 0.1f, 0.1f);
    tileText(T_DANGER, "AREA", 64 - 11, 76, 1, 0.1f, 0.1f, 0.1f);
    tileText(T_DANGER, "TURN BACK", 64 - 26, 100, 1, 0.55f, 0.06f, 0.05f);
    // ---- zombie head, wrapped all the way round (u: 0 back, 0.5 face; v: 0 crown, 1 chin) ----
    TL { UV; float n = vnoise(u * 8, v * 8, 8, 8, 571) * 0.6f + vnoise(u * 24, v * 24, 24, 24, 572) * 0.4f; float k = 0.7f + 0.35f * n;
        float r = 0.60f * k, g = 0.62f * k, b = 0.53f * k;
        float fu = u - 0.5f;
        bool face = fabsf(fu) < 0.17f && v > 0.22f;
        float hairN = vnoise(u * 10, v * 6, 10, 6, 573);
        float strand = vnoise(u * 40, v * 3, 40, 3, 576);
        if ((!face && v < 0.58f && strand > 0.5f && hairN > 0.25f) || (v < 0.16f && hairN > 0.45f && strand > 0.35f)) { float h = 0.35f + 0.4f * hash2(x, y / 2, 574); r = 0.07f * h; g = 0.06f * h; b = 0.05f * h; }
        else if (v < 0.3f && !face) { r *= 0.85f; g *= 0.85f; b *= 0.82f; }
        if (face) {
            float cheek = expf(-sq((fabsf(fu) - 0.09f) / 0.04f) - sq((v - 0.63f) / 0.07f)); r *= 1 - 0.45f * cheek; g *= 1 - 0.45f * cheek; b *= 1 - 0.4f * cheek;
            if (v > 0.33f && v < 0.37f && fabsf(fu) < 0.12f) { r *= 0.6f; g *= 0.6f; b *= 0.6f; }   // brow
            for (int e = -1; e <= 1; e += 2) {
                float ex = (fu - e * 0.065f) / 0.045f, ey = (v - 0.43f) / 0.055f, d = ex * ex + ey * ey;
                if (d < 2.2f) { float t = 1 - d / 2.2f; r *= 1 - 0.85f * t; g *= 1 - 0.88f * t; b *= 1 - 0.85f * t; }
                if (d < 0.5f) { r = 0.02f; g = 0.015f; b = 0.01f; }
                float vein = fabsf(sinf(atan2f(ey, ex) * 5 + d * 3)); if (d > 0.6f && d < 3.5f && vein < 0.08f) { r *= 0.7f; g *= 0.55f; b *= 0.6f; }
            }
            if (fabsf(fabsf(fu) - 0.013f) < 0.007f && fabsf(v - 0.56f) < 0.012f) { r = g = b = 0.03f; }   // nostrils
            float mx = fu / 0.075f, my = (v - 0.745f) / 0.055f, md = mx * mx + my * my;
            if (md < 1) { r = 0.05f; g = 0.01f; b = 0.01f;
                float tooth = fmodf(fu * 90 + 10, 1.0f);
                if ((my < -0.55f || my > 0.6f) && tooth < 0.62f && md > 0.45f) { r = 0.62f; g = 0.56f; b = 0.38f; } }
            else if (md < 1.5f) { r *= 0.55f; g *= 0.35f; b *= 0.35f; }   // torn lips
            float drip = fabsf(fu + 0.03f * sinf(v * 40)); if (v > 0.78f && (drip < 0.02f + 0.03f * (v - 0.78f) || fabsf(fu - 0.05f) < 0.008f)) { r = 0.32f; g = 0.03f; b = 0.03f; }
        }
        float wound = vnoise(u * 5, v * 5, 5, 5, 575); if (wound > 0.76f) { float t = smooth(0.76f, 0.86f, wound); r = lerpf(r, 0.2f, t); g = lerpf(g, 0.04f, t); b = lerpf(b, 0.035f, t); }
        PUT(T_ZHEAD, x, y, r, g, b); }

    // ---- moon, cans, control panel, corrugated metal ----
    TL { UV; float dx = u - 0.5f, dy = v - 0.5f, d = sqrtf(dx * dx + dy * dy); float a = 1 - smooth(0.42f, 0.46f, d);
        float m = 0.85f + 0.15f * vnoise(u * 5, v * 5, 5, 5, 581) - 0.22f * smooth(0.55f, 0.75f, vnoise(u * 3, v * 3, 3, 3, 582));
        float limb = 1 - 0.35f * smooth(0.25f, 0.45f, d); PUT(T_MOON, x, y, m * limb, m * limb, m * limb * 1.03f, a); }
    TL { UV; float r = 0.75f, g = 0.1f, b = 0.08f; if (v < 0.1f || v > 0.9f) { r = g = b = 0.78f; }
        if (fabsf(v - 0.5f) < 0.16f && fabsf(fmodf(u * 3, 1.0f) - 0.5f) < 0.33f) { r = 0.92f; g = 0.9f; b = 0.85f; }
        float sh = 0.8f + 0.2f * sinf(u * 6.2832f * 3); PUT(T_CAN, x, y, r * sh, g * sh, b * sh); }
    TL { UV; float c = 0.2f + 0.04f * vnoise(u * 8, v * 8, 8, 8, 591); float r = c, g = c, b = c * 1.05f;
        if (fminf(fminf(u, 1 - u), fminf(v, 1 - v)) < 0.04f) { r = g = b = 0.35f; }
        for (int k = 0; k < 3; k++) { float cx = 0.2f + k * 0.3f; if (sq(u - cx) + sq(v - 0.62f) < 0.012f) { r = g = b = 0.08f; } }
        PUT(T_CTRL, x, y, r, g, b); }
    tileText(T_CTRL, "RANGE CONTROL", 64 - 38, 10, 1, 0.9f, 0.85f, 0.3f);
    tileText(T_CTRL, "RESET", 26 - 14, 42, 1, 0.85f, 0.85f, 0.8f);
    tileText(T_CTRL, "MOVER", 64 - 14, 42, 1, 0.85f, 0.85f, 0.8f);
    tileText(T_CTRL, "HORDE", 102 - 14, 42, 1, 0.9f, 0.3f, 0.25f);
    TL { UV; float rib = 0.5f + 0.5f * cosf(u * 6.2832f * 6); float c = 0.42f + 0.18f * rib + 0.06f * vnoise(u * 6, v * 6, 6, 6, 601);
        float rust = vnoise(u * 4, v * 8, 4, 8, 602) * smooth(0.3f, 1.0f, v); float r = c, g = c * 1.01f, b = c * 1.04f;
        if (rust > 0.5f) { float k = smooth(0.5f, 0.8f, rust); r = lerpf(r, 0.36f, k); g = lerpf(g, 0.2f, k); b = lerpf(b, 0.12f, k); }
        PUT(T_CORR, x, y, r, g, b); }


    // ---- walnut with diamond checkering (pistol grips) ----
    TL { UV; float gr = vnoise(u * 3, v * 48, 3, 48, 601) * 0.6f + vnoise(u * 8, v * 96, 8, 96, 602) * 0.4f;
        float a = (x + y) * 6.2832f / 6.0f, b = (x - y) * 6.2832f / 6.0f, ch = 0.5f + 0.5f * sinf(a) * sinf(b);
        float c = (0.55f + 0.45f * gr) * (0.55f + 0.45f * ch);
        PUT(T_GWOOD, x, y, c, c * 0.97f, c * 0.92f); }
    // ---- engraving + serration decals (alpha) ----
    auto txtA = [&](int t, const char* str, int x0, int y0, int sx, int sy, float a) {
        for (int i = 0; str[i]; i++) { int gi = glyphIndex(str[i]); if (gi < 0) continue;
            for (int row = 0; row < 7; row++) for (int col = 0; col < 5; col++) if (FONT[gi][row] & (0x10 >> col))
                for (int yy = 0; yy < sy; yy++) for (int xx = 0; xx < sx; xx++) PUT(t, x0 + (i * 6 + col) * sx + xx, y0 + row * sy + yy, 0.05f, 0.05f, 0.055f, a); } };
    TL { PUT(T_GPT, x, y, 0.2f, 0.2f, 0.22f, 0.0f); PUT(T_GMARK, x, y, 0.2f, 0.2f, 0.22f, 0.0f); }
    txtA(T_GPT, "FORJAS TAURUS S.A.", 10, 8, 1, 2, 0.8f);  txtA(T_GPT, "MADE IN BRAZIL", 10, 36, 1, 2, 0.8f);
    txtA(T_GPT, "PT 92 AFS", 10, 68, 2, 3, 0.85f);         txtA(T_GPT, "CAL. 9MM PARA", 10, 104, 1, 2, 0.8f);
    txtA(T_GMARK, "GLOCK 18  9X19", 1, 9, 1, 2, 0.8f);     txtA(T_GMARK, "DESERT EAGLE .50AE", 1, 41, 1, 2, 0.8f);
    txtA(T_GMARK, ".50 MAGNUM MODEL 50", 1, 73, 1, 2, 0.8f); txtA(T_GMARK, "M4 CARBINE 5.56 NATO", 1, 105, 1, 2, 0.8f);
    TL { float g = fmodf((float)x, 128.0f / 22.0f); float a = 0, c = 0.04f;
        if (g < 1.9f) { a = 0.85f * (0.7f + 0.3f * sinf(g / 1.9f * PI)); }
        else if (g < 2.7f) { a = 0.40f; c = 0.95f; }
        PUT(T_GSER, x, y, c, c, c * 1.02f, a); }
    // ---- smooth oiled walnut (1917 stocks) + its roll marks ----
    TL { UV; float gr = vnoise(u * 2, v * 40, 2, 40, 611) * 0.55f + vnoise(u * 6, v * 120, 6, 120, 612) * 0.3f + vnoise(u, v * 6, 1, 6, 613) * 0.15f;
        float fl = 0.5f + 0.5f * sinf(v * 40 + vnoise(u * 3, v * 3, 3, 3, 614) * 6), c = 0.6f + 0.4f * gr * (0.8f + 0.2f * fl);
        PUT(T_GWALNUT, x, y, c, c * 0.95f, c * 0.88f); }
    TL { PUT(T_GMARK2, x, y, 0.2f, 0.2f, 0.22f, 0.0f); }
    txtA(T_GMARK2, "SMITH AND WESSON", 4, 9, 1, 2, 0.75f); txtA(T_GMARK2, "MODEL 1917  .45 ACP", 4, 41, 1, 2, 0.75f);
    txtA(T_GMARK2, "RYTEX AMR 12.7X99", 4, 73, 1, 2, 0.8f); txtA(T_GMARK2, "12 GA PUMP", 4, 105, 1, 2, 0.8f);
    atlas = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, ATL, ATL);
    SDL_UpdateTexture(atlas, NULL, APX, ATL * 4);
    SDL_SetTextureBlendMode(atlas, SDL_BLENDMODE_BLEND);

    // screen vignette + film grain
    static uint32_t vg[256 * 256], gr[256 * 256];
    for (int y = 0; y < 256; y++) for (int x = 0; x < 256; x++) {
        float dx = (x + 0.5f) / 128 - 1, dy = (y + 0.5f) / 128 - 1, r = sqrtf(dx * dx + dy * dy);
        float a = powf(smooth(0.42f, 1.42f, r), 1.2f) * 0.93f;
        vg[y * 256 + x] = ((uint32_t)(a * 255) << 24) | 0x000000;
        uint32_t h = (uint32_t)(hash2(x, y, 999) * 255); uint32_t al = (uint32_t)(hash2(x, y, 998) * 36);
        gr[y * 256 + x] = (al << 24) | (h << 16) | (h << 8) | h;
    }
    vignetteTex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, 256, 256);
    SDL_UpdateTexture(vignetteTex, NULL, vg, 256 * 4); SDL_SetTextureBlendMode(vignetteTex, SDL_BLENDMODE_BLEND);
    grainTex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, 256, 256);
    SDL_UpdateTexture(grainTex, NULL, gr, 256 * 4); SDL_SetTextureBlendMode(grainTex, SDL_BLENDMODE_BLEND);
}

// ===================================================================
//  3. SOUND - every sound is synthesised at start-up (no files needed)
// ===================================================================
enum { S_SHOT, S_DRY, S_CLICK, S_OPEN, S_CLOSE, S_INSERT, S_TINK, S_STEP1, S_STEP2, S_STEP3, S_CREAK,
       S_DOOR, S_DOORSHUT, S_PICKUP, S_IMPACT, S_LOCKED, S_FLASH, S_BUZZ, S_KNOCK, S_EJECT,
       S_M4, S_SG, S_SNIPER, S_PUMP, S_BOLT, S_MAGOUT, S_MAGIN, S_CHARGE, S_SHELLIN, S_SWAP,
       S_GROAN1, S_GROAN2, S_SCREAM, S_FLESH, S_HURT, S_ZDIE, S_BREAK, S_HEADSHOT,
       S_GONG, S_GONG2, S_PAPER, S_CAN, S_POPPER, S_BUTTON, S_OWL, S_G18, S_DE, S_M24, S_SLIDE, S_PT92, S_SW, S_COUNT };
static const int SR = 44100;
static std::vector<float> snd[S_COUNT];
struct Voice { const float* d; int len, pos; float vl, vr; bool on; };
static Voice voices[32];
static SDL_AudioDeviceID audioDev = 0;
static float masterAmb = 1.0f;

static void audioCB(void*, Uint8* stream, int bytes) {
    static uint32_t ar = 777; static float brownL = 0, brownR = 0, lfo = 0, hum = 0, lp = 0;
    int16_t* out = (int16_t*)stream; int frames = bytes / 4;
    for (int f = 0; f < frames; f++) {
        ar ^= ar << 13; ar ^= ar >> 17; ar ^= ar << 5;
        float w1 = ((ar & 0xFFFF) / 32768.0f) - 1, w2 = (((ar >> 16) & 0xFFFF) / 32768.0f) - 1;
        brownL = brownL * 0.996f + w1 * 0.02f; brownR = brownR * 0.996f + w2 * 0.02f;
        lfo += 1.0f / SR; float gust = 0.55f + 0.45f * sinf(lfo * 0.37f) * sinf(lfo * 0.11f + 1.3f);
        lp += (w1 - lp) * 0.002f;
        hum += 2 * PI * 50.0f / SR; if (hum > 2 * PI) hum -= 2 * PI;
        float h = (sinf(hum) * 0.004f + sinf(hum * 2) * 0.002f) * masterAmb;
        float l = brownL * 0.5f * gust * masterAmb + lp * 0.8f + h, r = brownR * 0.5f * gust * masterAmb + lp * 0.8f + h;
        for (int i = 0; i < 32; i++) {
            Voice& v = voices[i]; if (!v.on) continue;
            float s = v.d[v.pos++]; l += s * v.vl; r += s * v.vr;
            if (v.pos >= v.len) v.on = false;
        }
        l = l / (1 + fabsf(l) * 0.3f); r = r / (1 + fabsf(r) * 0.3f);
        out[f * 2] = (int16_t)(clampf(l, -1, 1) * 30000); out[f * 2 + 1] = (int16_t)(clampf(r, -1, 1) * 30000);
    }
}
static void play(int id, float vol, float pan = 0) {
    if (!audioDev || snd[id].empty() || vol < 0.003f) return;
    SDL_LockAudioDevice(audioDev);
    int best = -1, bestPos = -1;
    for (int i = 0; i < 32; i++) { if (!voices[i].on) { best = i; break; } if (voices[i].pos > bestPos) { bestPos = voices[i].pos; best = i; } }
    Voice& v = voices[best];
    v.d = snd[id].data(); v.len = (int)snd[id].size(); v.pos = 0;
    pan = clampf(pan, -1, 1); v.vl = vol * std::min(1.0f, 1 - pan); v.vr = vol * std::min(1.0f, 1 + pan); v.on = true;
    SDL_UnlockAudioDevice(audioDev);
}

static uint32_t sr_ = 4242;
FI float wn() { sr_ ^= sr_ << 13; sr_ ^= sr_ >> 17; sr_ ^= sr_ << 5; return ((sr_ & 0xFFFFFF) / 8388608.0f) - 1; }
static void normalise(std::vector<float>& s, float peak) {
    float m = 1e-6f; for (float x : s) m = std::max(m, fabsf(x));
    for (float& x : s) x *= peak / m;
}
static std::vector<float> metalClick(float dur, float f1, float f2, float decay, float noiseAmt) {
    std::vector<float> s((size_t)(dur * SR));
    for (size_t i = 0; i < s.size(); i++) { float t = i / (float)SR;
        s[i] = (sinf(2 * PI * f1 * t) * 0.6f + sinf(2 * PI * f2 * t) * 0.4f) * expf(-t * decay) + wn() * noiseAmt * expf(-t * decay * 2.5f); }
    return s;
}
static void addAt(std::vector<float>& dst, const std::vector<float>& src, float atSec, float gain) {
    size_t o = (size_t)(atSec * SR);
    if (dst.size() < o + src.size()) dst.resize(o + src.size(), 0);
    for (size_t i = 0; i < src.size(); i++) dst[o + i] += src[i] * gain;
}
static std::vector<float> creak(float dur, float f0, float f1, float rate0, float rate1, float res) {
    std::vector<float> s((size_t)(dur * SR)); float ph = 0, y1 = 0, y2 = 0;
    for (size_t i = 0; i < s.size(); i++) {
        float t = i / (float)SR, k = t / dur;
        float rate = lerpf(rate0, rate1, k) * (1 + 0.3f * sinf(t * 23) + 0.2f * wn());
        ph += rate / SR; float x = 0; if (ph >= 1) { ph -= 1; x = 1.0f + 0.5f * wn(); }
        float f = lerpf(f0, f1, k) * (1 + 0.05f * sinf(t * 7)); float w = 2 * PI * f / SR, r = res;
        float y = 2 * r * cosf(w) * y1 - r * r * y2 + x; y2 = y1; y1 = y;
        float env = sinf(PI * k); env = sqrtf(env);
        s[i] = y * env;
    }
    normalise(s, 0.5f); return s;
}
static void buildSounds() {
    // .50 magnum: crack + boom + room tail
    { std::vector<float>& s = snd[S_SHOT]; s.resize((size_t)(1.8f * SR)); float l1 = 0, l2 = 0, l3 = 0;
      for (size_t i = 0; i < s.size(); i++) { float t = i / (float)SR, n = wn();
          l1 += (n - l1) * 0.18f; l2 += (n - l2) * 0.04f; l3 += (l2 - l3) * 0.2f;
          float crack = n * expf(-t * 140) * 1.2f, body = l1 * expf(-t * 15) * 2.4f;
          float boom = sinf(2 * PI * (52 - 14 * t) * t) * expf(-t * 8) * 1.1f;
          float tail = l3 * expf(-t * 2.6f) * 2.2f;
          s[i] = crack + body + boom + tail; }
      int D[3] = {(int)(0.029f * SR), (int)(0.043f * SR), (int)(0.071f * SR)};
      for (int k = 0; k < 3; k++) for (size_t i = D[k]; i < s.size(); i++) s[i] += s[i - D[k]] * 0.28f;
      normalise(s, 0.98f); }
    snd[S_DRY] = metalClick(0.05f, 2900, 4300, 260, 0.6f); normalise(snd[S_DRY], 0.45f);
    snd[S_CLICK] = metalClick(0.04f, 3800, 5600, 300, 0.4f); normalise(snd[S_CLICK], 0.3f);
    { std::vector<float> s; addAt(s, metalClick(0.05f, 2100, 3300, 160, 0.5f), 0, 1); std::vector<float> sl((size_t)(0.18f * SR)); float lp = 0;
      for (size_t i = 0; i < sl.size(); i++) { float t = i / (float)SR; lp += (wn() - lp) * 0.3f; sl[i] = lp * sinf(PI * t / 0.18f) * 0.5f; }
      addAt(s, sl, 0.03f, 1); addAt(s, metalClick(0.04f, 3100, 4700, 240, 0.4f), 0.17f, 0.8f); normalise(s, 0.45f); snd[S_OPEN] = s; }
    { std::vector<float> s; addAt(s, metalClick(0.07f, 1700, 2600, 110, 0.8f), 0, 1); addAt(s, metalClick(0.04f, 4200, 6100, 300, 0.3f), 0.02f, 0.6f); normalise(s, 0.6f); snd[S_CLOSE] = s; }
    snd[S_INSERT] = metalClick(0.08f, 3400, 5100, 90, 0.25f); normalise(snd[S_INSERT], 0.28f);
    { std::vector<float>& s = snd[S_TINK]; s.resize((size_t)(0.35f * SR)); float f[4] = {4100, 6350, 8900, 11200}, d[4] = {28, 36, 50, 70};
      for (size_t i = 0; i < s.size(); i++) { float t = i / (float)SR, v = 0; for (int k = 0; k < 4; k++) v += sinf(2 * PI * f[k] * t) * expf(-t * d[k]) * (1 - k * 0.2f); s[i] = v; }
      normalise(s, 0.32f); }
    for (int k = 0; k < 3; k++) { std::vector<float>& s = snd[S_STEP1 + k]; s.resize((size_t)(0.28f * SR)); float lp = 0, lp2 = 0; float cut = 0.03f + 0.012f * k;
      for (size_t i = 0; i < s.size(); i++) { float t = i / (float)SR; lp += (wn() - lp) * cut; lp2 += (wn() - lp2) * 0.25f;
          s[i] = lp * expf(-t * 26) * 3.0f + lp2 * expf(-t * 60) * 0.15f; }
      if (k == 2) addAt(s, creak(0.22f, 520, 430, 90, 60, 0.995f), 0.03f, 0.35f);
      normalise(s, 0.32f); }
    snd[S_CREAK] = creak(0.9f, 380, 520, 50, 120, 0.996f);
    snd[S_DOOR] = creak(1.1f, 300, 650, 40, 140, 0.997f);
    { std::vector<float>& s = snd[S_DOORSHUT]; s.resize((size_t)(0.5f * SR)); float lp = 0;
      for (size_t i = 0; i < s.size(); i++) { float t = i / (float)SR; lp += (wn() - lp) * 0.04f; s[i] = lp * expf(-t * 14) * 3 + sinf(2 * PI * 90 * t) * expf(-t * 20) * 0.4f; }
      addAt(s, metalClick(0.05f, 2200, 3100, 140, 0.5f), 0.01f, 0.3f); normalise(s, 0.55f); }
    { std::vector<float> s((size_t)(0.45f * SR)); float lp = 0;
      for (size_t i = 0; i < s.size(); i++) { float t = i / (float)SR; lp += (wn() - lp) * 0.35f; float env = (0.5f + 0.5f * sinf(t * 90)) * expf(-t * 5); s[i] = lp * env * 0.5f; }
      for (int k = 0; k < 4; k++) addAt(s, snd[S_TINK], 0.04f + k * 0.06f + 0.02f * frand(), 0.35f);
      normalise(s, 0.4f); snd[S_PICKUP] = s; }
    { std::vector<float>& s = snd[S_IMPACT]; s.resize((size_t)(0.5f * SR)); float lp = 0;
      for (size_t i = 0; i < s.size(); i++) { float t = i / (float)SR; lp += (wn() - lp) * 0.08f; float deb = (wn() > 0.985f ? wn() : 0) * expf(-t * 7);
          s[i] = lp * expf(-t * 30) * 2.5f + deb * 0.8f; }
      normalise(s, 0.5f); }
    { std::vector<float> s; for (int k = 0; k < 3; k++) addAt(s, metalClick(0.06f, 1500 + k * 140, 2400, 90, 0.9f), k * 0.11f, 1); normalise(s, 0.5f); snd[S_LOCKED] = s; }
    snd[S_FLASH] = metalClick(0.03f, 2400, 3600, 400, 0.8f); normalise(snd[S_FLASH], 0.25f);
    { std::vector<float>& s = snd[S_BUZZ]; s.resize((size_t)(0.35f * SR));
      for (size_t i = 0; i < s.size(); i++) { float t = i / (float)SR; float saw = fmodf(t * 100, 1.0f) * 2 - 1; s[i] = (saw * 0.6f + wn() * 0.4f) * (wn() > 0.3f ? 1.0f : 0.2f) * sinf(PI * t / 0.35f); }
      normalise(s, 0.12f); }
    { std::vector<float>& s = snd[S_KNOCK]; s.resize((size_t)(0.7f * SR)); float lp = 0;
      for (size_t i = 0; i < s.size(); i++) { float t = i / (float)SR; lp += (wn() - lp) * 0.02f; float e = expf(-t * 18) + 0.7f * expf(-fmaxf(0, t - 0.22f) * 18) * (t > 0.22f); s[i] = lp * e * 4; }
      normalise(s, 0.35f); }
    { std::vector<float> s; for (int k = 0; k < 6; k++) addAt(s, snd[S_TINK], 0.03f * k + 0.02f * frand(), 0.5f + 0.4f * frand()); normalise(s, 0.25f); snd[S_EJECT] = s; }
}

// ===================================================================
//  4. THE HOUSE - boxes, faces, rooms, lights
// ===================================================================
enum { F_COL = 1, F_OCC = 2, F_SOLID = 4, F_WALL = 8, F_AO = 16, F_STRUCT = 32 };
struct Box { float x0, y0, z0, x1, y1, z1; int flags; };
static std::vector<Box> boxes;
static std::vector<int> wallIdx;  // full-height walls (for fast 2D occlusion)

static const int NL = 20;
struct Light { V3 p; V3 col; float inten, range, fall; int type; float flick, burst, seed; };
static Light lights[NL];
static int nLights = 0;
static V3 AMBC = {1.0f, 0.74f, 0.52f};   // low sunset sun colour
static V3 MOONDIR = {0.94f, 0.20f, 0.27f};   // the sun, low on the right
static const V3 FOGC = {0.80f, 0.47f, 0.34f};

struct Mat { int tile; float r, g, b; float rep; int emitL; float emit; };
static Mat mk(int tile, float r, float g, float b, float rep, int emitL = -1, float emit = 0) { Mat m = {tile, r, g, b, rep, emitL, emit}; return m; }

struct WVert { V3 p, n; float u, v; float tr, tg, tb; float amb; float lw[3]; uint8_t lid[3]; uint8_t fid; float fw; float sr, sg, sb; float fogk; float emit; int emitL; int obj; };
struct WTri { int a, b, c; V3 n; int obj; uint8_t layer, mode; float bias; };
struct Obj { float x0, z0, x1, z1; bool cull; bool vis; float y0, y1, maxD; V3 c; float rad; int v0, v1, t0, t1; };
static std::vector<WVert> wv;
static std::vector<WTri> wt;
static std::vector<Obj> objs;
static int curObj = -1;
static int g_layer = 2, g_mode = 0;
static float g_bias = 0;
static bool g_insideCull = false;
static float g_cell = 0.5f;   // largest lighting cell for boxes and cylinders
static float g_baseY = 0;     // ground height under whatever is being built (castles and farms sit on flat pads)

static int beginObj(bool cull) {
    Obj o; memset(&o, 0, sizeof o); o.x0 = o.z0 = o.y0 = 1e9f; o.x1 = o.z1 = o.y1 = -1e9f; o.cull = cull; o.vis = true; o.maxD = 1e9f;
    o.v0 = (int)wv.size(); o.t0 = (int)wt.size();
    objs.push_back(o); curObj = (int)objs.size() - 1; return curObj;
}
static int addVert(V3 p, V3 n, float au, float av, const Mat& m) {
    WVert w; memset(&w, 0, sizeof w);
    w.p = p; w.n = n; w.u = au; w.v = av; w.tr = m.r; w.tg = m.g; w.tb = m.b; w.emit = m.emit; w.emitL = m.emitL; w.obj = curObj;
    wv.push_back(w);
    Obj& o = objs[curObj];
    o.x0 = std::min(o.x0, p.x); o.x1 = std::max(o.x1, p.x); o.z0 = std::min(o.z0, p.z); o.z1 = std::max(o.z1, p.z);
    o.y0 = std::min(o.y0, p.y); o.y1 = std::max(o.y1, p.y); o.v1 = (int)wv.size();
    return (int)wv.size() - 1;
}
static void addTriIdx(int a, int b, int c, V3 n) {
    WTri t; t.a = a; t.b = b; t.c = c; t.n = n; t.obj = curObj; t.layer = (uint8_t)g_layer; t.mode = (uint8_t)g_mode; t.bias = g_bias;
    wt.push_back(t); objs[curObj].t1 = (int)wt.size();
}
static bool insideStruct(V3 p) {
    for (const Box& b : boxes) {
        if (!(b.flags & F_STRUCT)) continue;
        if (p.x > b.x0 && p.x < b.x1 && p.y > b.y0 && p.y < b.y1 && p.z > b.z0 && p.z < b.z1) return true;
    }
    return false;
}
static void segs(float L, float cell, float off, std::vector<float>& out) {
    out.clear(); out.push_back(0); float s = 0; int guard = 0;
    while (s < L - 1e-4f && guard++ < 400) {
        float nb = (floorf((s + off) / cell + 1e-4f) + 1) * cell - off;
        if (nb <= s + 1e-5f) nb = s + cell;
        if (nb > L) nb = L;
        out.push_back(nb); s = nb;
    }
}
// a flat rectangle split into small cells (so lighting and sorting look good)
static void addFace(V3 o, V3 eu, V3 ev, float lu, float lv, V3 n, const Mat& m, float uOff = NAN, float vOff = NAN, float maxCell = 0.5f) {
    if (lu <= 1e-4f || lv <= 1e-4f) return;
    bool stretch = m.rep <= 0;
    float rep = stretch ? 1.0f : m.rep, cu, cv;
    static std::vector<float> su, sv;
    if (stretch) {
        int nu = std::max(1, (int)ceilf(lu / maxCell - 1e-3f)), nv = std::max(1, (int)ceilf(lv / maxCell - 1e-3f));
        cu = lu / nu; cv = lv / nv; uOff = vOff = 0;
    } else {
        if (m.tile == T_BTILE || m.tile == T_CHECK) maxCell = std::min(maxCell, 0.23f);
        int k = std::max(1, (int)ceilf(rep / maxCell - 1e-3f)); cu = cv = rep / k;
        if (std::isnan(uOff)) uOff = dot(o, eu);
        if (std::isnan(vOff)) vOff = dot(o, ev);
    }
    segs(lu, cu, uOff, su); segs(lv, cv, vOff, sv);
    for (size_t i = 0; i + 1 < su.size(); i++) for (size_t j = 0; j + 1 < sv.size(); j++) {
        float s0 = su[i], s1 = su[i + 1], t0 = sv[j], t1 = sv[j + 1];
        if (g_insideCull) { V3 c = o + eu * ((s0 + s1) * 0.5f) + ev * ((t0 + t1) * 0.5f) + n * 0.03f; if (insideStruct(c)) continue; }
        float a0, a1, b0, b1;
        if (stretch) { a0 = s0 / lu; a1 = s1 / lu; b0 = t0 / lv; b1 = t1 / lv; }
        else {
            float ri = floorf((s0 + uOff) / rep + 1e-4f), rj = floorf((t0 + vOff) / rep + 1e-4f);
            a0 = (s0 + uOff - ri * rep) / rep; a1 = (s1 + uOff - ri * rep) / rep;
            b0 = (t0 + vOff - rj * rep) / rep; b1 = (t1 + vOff - rj * rep) / rep;
        }
        int p00 = addVert(o + eu * s0 + ev * t0, n, atU(m.tile, a0), atV(m.tile, b0), m);
        int p10 = addVert(o + eu * s1 + ev * t0, n, atU(m.tile, a1), atV(m.tile, b0), m);
        int p11 = addVert(o + eu * s1 + ev * t1, n, atU(m.tile, a1), atV(m.tile, b1), m);
        int p01 = addVert(o + eu * s0 + ev * t1, n, atU(m.tile, a0), atV(m.tile, b1), m);
        addTriIdx(p00, p10, p11, n); addTriIdx(p00, p11, p01, n);
    }
}
static void addTriRaw(V3 a, V3 b, V3 c, V3 n, const Mat& m, float ua = 0.5f, float va = 0.5f, float ub = 0.5f, float vb = 0.5f, float uc = 0.5f, float vc = 0.5f) {
    int ia = addVert(a, n, atU(m.tile, ua), atV(m.tile, va), m), ib = addVert(b, n, atU(m.tile, ub), atV(m.tile, vb), m), ic = addVert(c, n, atU(m.tile, uc), atV(m.tile, vc), m);
    addTriIdx(ia, ib, ic, n);
}
static void addBox(float x0, float y0, float z0, float x1, float y1, float z1, const Mat& m, int flags, int mask = 63, bool newObj = true) {
    y0 += g_baseY; y1 += g_baseY;
    if (flags) { Box b = {x0, y0, z0, x1, y1, z1, flags}; boxes.push_back(b); }
    if (m.tile < 0) return;
    if (newObj) beginObj(true);
    float w = x1 - x0, h = y1 - y0, d = z1 - z0;
    if (y0 - g_baseY < 0.005f) mask &= ~8;
    if (y1 - g_baseY > CEIL - 0.005f) mask &= ~4;
    if (mask & 1) addFace(v3(x1, y1, z0), v3(0, 0, 1), v3(0, -1, 0), d, h, v3(1, 0, 0), m, NAN, NAN, g_cell);
    if (mask & 2) addFace(v3(x0, y1, z1), v3(0, 0, -1), v3(0, -1, 0), d, h, v3(-1, 0, 0), m, NAN, NAN, g_cell);
    if (mask & 4) addFace(v3(x0, y1, z0), v3(1, 0, 0), v3(0, 0, 1), w, d, v3(0, 1, 0), m, NAN, NAN, g_cell);
    if (mask & 8) addFace(v3(x0, y0, z0), v3(1, 0, 0), v3(0, 0, 1), w, d, v3(0, -1, 0), m, NAN, NAN, g_cell);
    if (mask & 16) addFace(v3(x1, y1, z1), v3(-1, 0, 0), v3(0, -1, 0), w, h, v3(0, 0, 1), m, NAN, NAN, g_cell);
    if (mask & 32) addFace(v3(x0, y1, z0), v3(1, 0, 0), v3(0, -1, 0), w, h, v3(0, 0, -1), m, NAN, NAN, g_cell);
}
// rotated box (centre c, unit axes ax/ay/az, half sizes)
static void addOBox(V3 c, V3 ax, V3 ay, V3 az, float hx, float hy, float hz, const Mat& m, bool newObj = true) {
    if (newObj) beginObj(true);
    struct F { V3 n, e1, e2; float hn, h1, h2; };
    F f[6] = {{ax, az, -ay, hx, hz, hy}, {-ax, -az, -ay, hx, hz, hy}, {ay, ax, az, hy, hx, hz},
              {-ay, ax, -az, hy, hx, hz}, {az, -ax, -ay, hz, hx, hy}, {-az, ax, -ay, hz, hx, hy}};
    for (int i = 0; i < 6; i++) {
        V3 o = c + f[i].n * f[i].hn - f[i].e1 * f[i].h1 - f[i].e2 * f[i].h2;
        addFace(o, f[i].e1, f[i].e2, f[i].h1 * 2, f[i].h2 * 2, f[i].n, m, NAN, NAN, g_cell);
    }
}
static void addCylY(float cx, float cz, float r, float y0, float y1, int segN, const Mat& m, bool top = true, bool bot = false, bool newObj = true) {
    y0 += g_baseY; y1 += g_baseY;
    if (newObj) beginObj(true);
    for (int i = 0; i < segN; i++) {
        float a0 = 2 * PI * i / segN, a1 = 2 * PI * (i + 1) / segN, am = (a0 + a1) * 0.5f;
        V3 p0 = v3(cx + r * cosf(a0), y1, cz + r * sinf(a0)), p1 = v3(cx + r * cosf(a1), y1, cz + r * sinf(a1));
        V3 n = v3(cosf(am), 0, sinf(am)); V3 e = p1 - p0; float l = len(e);
        // eu must run "right" when seen from outside: cross(n, up)
        V3 eu = norm(cross(n, v3(0, 1, 0)));
        if (dot(eu, e) < 0) { addFace(p1, eu, v3(0, -1, 0), l, y1 - y0, n, m, NAN, NAN, g_cell); }
        else addFace(p0, eu, v3(0, -1, 0), l, y1 - y0, n, m, NAN, NAN, g_cell);
        if (top) addTriRaw(v3(cx, y1, cz), p1, p0, v3(0, 1, 0), m, NAN, NAN, g_cell);
        if (bot) addTriRaw(v3(cx, y0, cz), v3(p0.x, y0, p0.z), v3(p1.x, y0, p1.z), v3(0, -1, 0), m, NAN, NAN, g_cell);
    }
}
static void floorQuad(float x0, float z0, float x1, float z1, float y, const Mat& m, float uOff = NAN, float vOff = NAN) {
    beginObj(true); int ol = g_layer; float ob = g_bias;
    if (y < 0.05f) g_layer = 1; else { g_layer = 2; g_bias = -0.12f; }
    addFace(v3(x0, y, z0), v3(1, 0, 0), v3(0, 0, 1), x1 - x0, z1 - z0, v3(0, 1, 0), m, uOff, vOff);
    g_layer = ol; g_bias = ob;
}

static void table(float x0, float z0, float x1, float z1, float h, const Mat& m, float th = 0.04f, float lw = 0.055f) {
    addBox(x0, h - th, z0, x1, h, z1, m, F_COL | F_OCC | F_SOLID | F_AO);
    float in = 0.04f;
    addBox(x0 + in, 0, z0 + in, x0 + in + lw, h - th, z0 + in + lw, m, F_SOLID | F_AO, 63, false);
    addBox(x1 - in - lw, 0, z0 + in, x1 - in, h - th, z0 + in + lw, m, F_SOLID | F_AO, 63, false);
    addBox(x0 + in, 0, z1 - in - lw, x0 + in + lw, h - th, z1 - in, m, F_SOLID | F_AO, 63, false);
    addBox(x1 - in - lw, 0, z1 - in - lw, x1 - in, h - th, z1 - in, m, F_SOLID | F_AO, 63, false);
    addBox(x0 + in, h - th - 0.08f, z0 + in, x1 - in, h - th, z1 - in, m, 0, 3 | 48, false);  // apron
}
static int addLight(V3 p, V3 col, float inten, float range, float fall, int type) {
    Light& L = lights[nLights];
    L.p = p; L.col = col; L.inten = inten; L.range = range; L.fall = fall; L.type = type; L.flick = 1; L.burst = 0; L.seed = (float)nLights * 1.7f;
    return nLights++;
}
struct Glow { V3 p; float size, alpha; V3 col; int light; };
static std::vector<Glow> glows;
static void addGlow(V3 p, float size, float alpha, V3 col, int light) { Glow g = {p, size, alpha, col, light}; glows.push_back(g); }

// ---------- doors ----------
struct Door { float hx, hz, a0, dir, w; float open, vel, target; bool locked; bool anim; };
static std::vector<Door> doors;
FI float doorAngle(const Door& d) { return d.a0 + d.dir * d.open * 1.62f; }

// ---------- pickups ----------
// type 0..3 = ammo for weapon 0..3, 10..13 = the weapon itself
struct Pickup { V3 p, v; float yaw, yawv; bool taken; int amount; float bob; int type; V3 home; float homeYaw; };
static std::vector<Pickup> pickups;
static const int AMMO_BOX[9] = {6, 30, 8, 5, 33, 10, 7, 15, 6};
static const int AMMO_TILE[9] = {T_AMMO, T_AMMO556, T_AMMO12, T_AMMO127, T_AMMO9, T_AMMO762, T_AMMO50AE, T_AMMO9, T_AMMO45};
static void addAmmo(float x, float y, float z, float yaw, int type = 0) {
    float yy = type >= 10 ? y + 0.03f : y + 0.026f;
    Pickup p = {v3(x, yy, z), v3(0, 0, 0), yaw, 0, false, type < 10 ? AMMO_BOX[type] : 0, frand() * 6, type, v3(x, yy, z), yaw}; pickups.push_back(p);
}

static const float MX0 = -250, MX1 = 450, MZ0 = -250, MZ1 = 450;   // world edges
// ---------- shooting range objects ----------
enum { RT_PAPER, RT_GONG, RT_POPPER, RT_MOVER };
struct RTarget { int type; V3 home, pos; float w, h, r, L; float ang, angV, downT, dist, flutter; int nh, hh; float hu[40], hv[40]; };
static std::vector<RTarget> rtargets;
struct Can { V3 p, v, up, spinAx, home; float angv; bool rest; float cd; };
static std::vector<Can> cans;
enum { ACT_AMMO, ACT_RESET, ACT_MOVER, ACT_HORDE };
struct Inter { V3 p; int act; };
static std::vector<Inter> inters;
static int moverMode = 1; static bool hordeOn = false; static float moverPh = 0;
static void addPaper(float x, float d, int type = RT_PAPER) {
    RTarget t; memset(&t, 0, sizeof t); t.type = type; t.home = t.pos = v3(x, type == RT_MOVER ? 1.15f : 1.35f, 10 + d); t.w = 0.6f; t.h = 0.9f; t.dist = d; rtargets.push_back(t);
}
static void addGong(float x, float d, float r, float topY) {
    RTarget t; memset(&t, 0, sizeof t); t.type = RT_GONG; t.home = v3(x, topY, 10 + d); t.r = r; t.L = 0.22f + r; t.dist = d; rtargets.push_back(t);
}
static void addPopper(float x, float d) {
    RTarget t; memset(&t, 0, sizeof t); t.type = RT_POPPER; t.home = v3(x, 0.12f, 10 + d); t.dist = d; rtargets.push_back(t);
}
static void addCan(float x, float y, float z) {
    Can c; memset(&c, 0, sizeof c); c.p = c.home = v3(x, y + 0.061f, z); c.up = v3(0, 1, 0); c.spinAx = v3(1, 0, 0); c.rest = true; cans.push_back(c);
}

// ---------- map helpers ----------
static float trailZ(float x) { return 7.0f + 5.0f * sinf((x - 34) * 0.075f) + 2.0f * sinf((x - 34) * 0.19f); }
// ground surface: 0 forest floor, 1 grass, 2 concrete, 3 dirt/gravel
static int groundMat(float x, float z) {
    if (x >= 0 && x < 24 && z >= 0 && z < 10) return 2;
    if (x >= -6 && x < 30 && z >= 10 && z < 144) return 1;
    if (x >= 24 && x < 36 && z >= 0 && z < 14) return 3;
    return 1;
}
static void markTrees(float d) { objs[curObj].maxD = d; }
static const V3 campfire = {40.0f, 0, 24.0f};
static const V3 cabin = {131.0f, 0, 12.0f};   // an abandoned hunting cabin at the end of the trail
static int campLight = -1;
// rectangle a -> b (u) and a -> d (v)
static void addRect(V3 a, V3 b, V3 d, V3 n, const Mat& m, float maxCell = 0.5f) {
    V3 eu = b - a, ev = d - a; float lu = len(eu), lv = len(ev);
    addFace(a, eu * (1 / lu), ev * (1 / lv), lu, lv, n, m, NAN, NAN, maxCell);
}
static void wallBox(float x0, float y0, float z0, float x1, float y1, float z1, const Mat& m) {
    addBox(x0, y0, z0, x1, y1, z1, m, F_COL | F_OCC | F_SOLID | F_WALL | F_AO);
    wallIdx.push_back((int)boxes.size() - 1);
}
static int berm(float x0, float x1, float z0, float z1, float h, float topW, bool alongZ, const Mat& m) {
    // earth bank: sloped both sides, flat top; collision is the footprint
    Box b = {x0, 0, z0, x1, h, z1, F_COL | F_SOLID | F_WALL}; boxes.push_back(b); wallIdx.push_back((int)boxes.size() - 1);
    float seg = 20;
    if (alongZ) {
        float w = x1 - x0, s = (w - topW) * 0.5f, xa = x0 + s, xb = x1 - s; V3 n1 = norm(v3(-h, s, 0)), n2 = norm(v3(h, s, 0));
        for (float z = z0; z < z1 - 0.01f; z += seg) { float ze = std::min(z1, z + seg); beginObj(true);
            addRect(v3(x0, 0, ze), v3(x0, 0, z), v3(xa, h, ze), n1, m, 2.0f);
            addRect(v3(xb, h, z), v3(xb, h, ze), v3(x1, 0, z), n2, m, 2.0f);
            addRect(v3(xa, h, z), v3(xb, h, z), v3(xa, h, ze), v3(0, 1, 0), m, 2.0f); }
    } else {
        float w = z1 - z0, s = (w - topW) * 0.5f, za = z0 + s, zb = z1 - s; V3 n1 = norm(v3(0, s, -h)), n2 = norm(v3(0, s, h));
        for (float x = x0; x < x1 - 0.01f; x += seg) { float xe = std::min(x1, x + seg); beginObj(true);
            addRect(v3(x, 0, z0), v3(xe, 0, z0), v3(x, h, za), n1, m, 2.0f);
            addRect(v3(xe, h, zb), v3(x, h, zb), v3(xe, 0, z1), n2, m, 2.0f);
            addRect(v3(x, h, za), v3(xe, h, za), v3(x, h, zb), v3(0, 1, 0), m, 2.0f); }
    }
    return 0;
}
// a pine: bark trunk + three jagged, drooping cones with smooth normals
static void buildPine(float x, float z, float h, float r, float rnd, bool bush = false) {
    beginObj(true); markTrees(bush ? 45.0f : 85.0f);
    Mat bark = mk(T_BARK, 0.8f, 0.72f, 0.64f, 1), pine = mk(T_PINE, 0.42f + 0.12f * rnd, 0.5f + 0.1f * rnd, 0.42f + 0.06f * rnd, 1);
    Mat under = mk(T_PINE, 0.2f, 0.24f, 0.2f, 1);
    float rt = 0.11f + r * 0.045f;
    if (!bush) {
        const int N = 6; int lo[N + 1], hi[N + 1];
        for (int i = 0; i <= N; i++) { float a = 2 * PI * i / N + rnd * 3; V3 d = v3(cosf(a), 0, sinf(a));
            lo[i] = addVert(v3(x + d.x * rt * 1.25f, 0, z + d.z * rt * 1.25f), d, atU(T_BARK, (float)i / N), atV(T_BARK, 1), bark);
            hi[i] = addVert(v3(x + d.x * rt * 0.55f, h * 0.62f, z + d.z * rt * 0.55f), d, atU(T_BARK, (float)i / N), atV(T_BARK, 0), bark); }
        for (int i = 0; i < N; i++) { float am = 2 * PI * (i + 0.5f) / N + rnd * 3; V3 n = v3(cosf(am), 0, sinf(am)); addTriIdx(lo[i], lo[i + 1], hi[i + 1], n); addTriIdx(lo[i], hi[i + 1], hi[i], n); }
        addBox(x - rt * 0.8f, 0, z - rt * 0.8f, x + rt * 0.8f, h * 0.6f, z + rt * 0.8f, mk(-1, 0, 0, 0, 1), F_COL | F_SOLID | F_AO | F_OCC);
        Box cb = {x - r * 0.45f, h * 0.22f, z - r * 0.45f, x + r * 0.45f, h * 0.85f, z + r * 0.45f, F_OCC}; boxes.push_back(cb);
    }
    int tiers = bush ? 2 : 3;
    for (int t = 0; t < tiers; t++) {
        float yb = bush ? h * (0.05f + 0.35f * t) : h * (0.16f + 0.25f * t), yt = yb + h * (bush ? 0.7f - 0.15f * t : 0.46f - 0.07f * t), rb = r * (1.0f - 0.27f * t);
        const int N = 8; int ring[N + 1], dn[N + 1]; float slope = rb / (yt - yb), sp = rnd * 6 + t * 1.3f;
        for (int i = 0; i <= N; i++) {
            float a = 2 * PI * i / N + sp; bool tip = (i % 2) == 0; float rr = rb * (tip ? 1.0f : 0.68f), droop = tip ? 0.2f * rb : 0.0f;
            V3 p = v3(x + cosf(a) * rr, yb - droop, z + sinf(a) * rr);
            ring[i] = addVert(p, norm(v3(cosf(a), slope, sinf(a))), atU(T_PINE, (float)i / N), atV(T_PINE, 1), pine);
            dn[i] = addVert(p, v3(0, -1, 0), atU(T_PINE, (float)i / N), atV(T_PINE, 0.5f), under);
        }
        int c = addVert(v3(x, yb + rb * 0.12f, z), v3(0, -1, 0), atU(T_PINE, 0.5f), atV(T_PINE, 0.5f), under);
        for (int i = 0; i < N; i++) {
            float am = 2 * PI * (i + 0.5f) / N + sp; V3 n = norm(v3(cosf(am), slope, sinf(am)));
            int ap = addVert(v3(x, yt, z), n, atU(T_PINE, (i + 0.5f) / N), atV(T_PINE, 0), pine);
            addTriIdx(ring[i], ring[i + 1], ap, n);
            addTriIdx(c, dn[i + 1], dn[i], v3(0, -1, 0));
        }
    }
}
static void buildDeadTree(float x, float z, float h, float rnd) {
    beginObj(true); markTrees(80);
    Mat bark = mk(T_BARK, 0.62f, 0.6f, 0.58f, 1); float rt = 0.13f + 0.06f * rnd;
    const int N = 5; int lo[N + 1], hi[N + 1];
    for (int i = 0; i <= N; i++) { float a = 2 * PI * i / N; V3 d = v3(cosf(a), 0, sinf(a));
        lo[i] = addVert(v3(x + d.x * rt * 1.3f, 0, z + d.z * rt * 1.3f), d, atU(T_BARK, (float)i / N), atV(T_BARK, 1), bark);
        hi[i] = addVert(v3(x + d.x * rt * 0.3f + 0.3f * (rnd - 0.5f), h, z + d.z * rt * 0.3f), d, atU(T_BARK, (float)i / N), atV(T_BARK, 0), bark); }
    for (int i = 0; i < N; i++) { float am = 2 * PI * (i + 0.5f) / N; V3 n = v3(cosf(am), 0, sinf(am)); addTriIdx(lo[i], lo[i + 1], hi[i + 1], n); addTriIdx(lo[i], hi[i + 1], hi[i], n); }
    for (int b = 0; b < 4; b++) {
        float a = rnd * 7 + b * 1.9f, y = h * (0.45f + 0.13f * b), l = (1.6f - 0.25f * b) * (0.8f + 0.4f * rnd), up = 0.5f + 0.25f * b;
        V3 dir = norm(v3(cosf(a), up, sinf(a))), c = v3(x, y, z) + dir * (l * 0.5f);
        V3 s = norm(cross(dir, v3(0, 1, 0))), u2 = cross(s, dir);
        addOBox(c, s, u2, dir, 0.035f, 0.035f, l * 0.5f, bark, false);
    }
    addBox(x - rt, 0, z - rt, x + rt, h, z + rt, mk(-1, 0, 0, 0, 1), F_COL | F_SOLID | F_AO | F_OCC);
}
static void buildRock(float x, float z, float s, float rnd) {
    Mat rock = mk(T_CONCRETE, 0.48f, 0.5f, 0.5f, 1.0f);
    float a = rnd * 6; V3 ax = v3(cosf(a), 0, sinf(a)), az = v3(-sinf(a), 0, cosf(a));
    V3 ay = norm(v3(0.15f * (rnd - 0.5f), 1, 0.15f * (0.5f - rnd)));
    addOBox(v3(x, s * 0.25f, z), norm(ax - ay * dot(ax, ay)), ay, norm(az - ay * dot(az, ay)), s * 0.6f, s * 0.42f, s * 0.45f, rock, true); markTrees(60);
    if (s > 0.6f) addBox(x - s * 0.45f, 0, z - s * 0.45f, x + s * 0.45f, s * 0.5f, z + s * 0.45f, mk(-1, 0, 0, 0, 1), F_COL | F_SOLID | F_AO);
}
static void post(float x, float z, float hw, float h, const Mat& m, int fl = F_SOLID | F_AO) { addBox(x - hw, 0, z - hw, x + hw, h, z + hw, m, fl); }

// ---------- terrain base + flat pads, castles and farm buildings ----------
struct Site { float x, z, r, h; int type; int o0 = 0, o1 = 0; };
static std::vector<Site> sites;
static float terrBase(float x, float z) {
    float dx = std::max(std::max(-14.0f - x, 0.0f), x - 46.0f), dz = std::max(std::max(-14.0f - z, 0.0f), z - 160.0f);
    float d = sqrtf(dx * dx + dz * dz);
    float m = smooth(0, 38, d) * (0.7f + 0.5f * smooth(0, 150, d));
    float h = 8.5f * sinf(x * 0.0165f + 1.3f) * sinf(z * 0.0135f + 0.4f) + 4.6f * sinf(x * 0.034f + z * 0.027f + 2.1f)
            + 2.2f * sinf(x * 0.067f - z * 0.051f + 0.7f) + 1.2f * sinf(z * 0.093f + x * 0.041f + 4.0f) + 0.35f * sinf(x * 0.16f + z * 0.13f);
    return h * m;
}
static float terrRaw(float x, float z) {
    float h = terrBase(x, z);
    for (const Site& p : sites) { float dx = x - p.x, dz = z - p.z, R = p.r + 34; if (dx * dx + dz * dz >= R * R) continue; float w = 1 - smooth(p.r, R, sqrtf(dx * dx + dz * dz)); h += (p.h - h) * w; }
    return h;
}
static bool nearBoxes(float x, float z) {
    if (x > -75 && x < 85 && z > -65 && z < 215) return true;
    for (const Site& p : sites) { float dx = x - p.x, dz = z - p.z, R = p.r + 45; if (dx * dx + dz * dz < R * R) return true; }
    return false;
}
static void planWorld() {
    sites.clear();
    return;   // buildings and castles are switched off
    const float CX[4] = {70, -170, 310, 200}, CZ[4] = {340, 230, 190, -140};
    for (int i = 0; i < 4; i++) { Site s = {CX[i], CZ[i], 64, 0, 100 + i}; s.h = terrBase(s.x, s.z); sites.push_back(s); }
    int placed = 0;
    for (int t = 0; t < 4000 && placed < 20; t++) {
        float x = MX0 + 40 + hash2(t, 1, 3001) * (MX1 - MX0 - 80), z = MZ0 + 40 + hash2(t, 2, 3002) * (MZ1 - MZ0 - 80);
        if (x > -40 && x < 80 && z > -40 && z < 190) continue;
        bool ok = true; for (const Site& p : sites) { float need = (p.type >= 100 ? p.r + 36 : p.r + 30); if (sq(x - p.x) + sq(z - p.z) < need * need) ok = false; }
        if (!ok) continue;
        Site s = {x, z, 17, terrBase(x, z), placed % 7}; sites.push_back(s); placed++;
    }
}
struct Op { float a, b, y0, y1; };
static void wallOpen(bool alongX, float a0, float a1, float c, float th, float h, const Mat& m, const std::vector<Op>& ops, int fl) {
    auto B = [&](float p0, float p1, float y0, float y1) { if (p1 - p0 < 0.01f || y1 - y0 < 0.01f) return;
        if (alongX) addBox(p0, y0, c, p1, y1, c + th, m, fl); else addBox(c, y0, p0, c + th, y1, p1, m, fl); };
    float cur = a0;
    for (const Op& o : ops) { B(cur, o.a, -3, h); B(o.a, o.b, -3, o.y0); B(o.a, o.b, o.y1, h); cur = o.b; }
    B(cur, a1, -3, h);
}
static void coneRoof(float cx, float cz, float r, float y0, float h, int seg, const Mat& m) {
    beginObj(true); y0 += g_baseY; V3 apex = v3(cx, y0 + h, cz);
    for (int i = 0; i < seg; i++) {
        float a0 = 2 * PI * i / seg, a1 = 2 * PI * (i + 1) / seg, am = (a0 + a1) * 0.5f;
        V3 p0 = v3(cx + r * cosf(a0), y0, cz + r * sinf(a0)), p1 = v3(cx + r * cosf(a1), y0, cz + r * sinf(a1)), n = norm(v3(h * cosf(am), r, h * sinf(am)));
        addTriRaw(apex, p1, p0, n, m, 0.5f, 0.05f, 0.9f, 0.95f, 0.1f, 0.95f);
    }
}
// a house with windows, a door and a real pitched roof (ridge runs along x)
static void gableHouse(float x0, float z0, float x1, float z1, float h, float rh, const Mat& wm, const Mat& rm, float doorW, float doorH, bool wide) {
    const int FL = F_COL | F_OCC | F_SOLID | F_AO; float t = 0.32f, xc = (x0 + x1) * 0.5f;
    std::vector<Op> front, back, side;
    front.push_back({xc - doorW * 0.5f, xc + doorW * 0.5f, 0, doorH});
    if (wide) { front.insert(front.begin(), {x0 + 1.5f, x0 + 2.7f, 1.0f, 2.1f}); front.push_back({x1 - 2.7f, x1 - 1.5f, 1.0f, 2.1f}); }
    back.push_back({xc - 0.6f, xc + 0.6f, 1.0f, 2.1f});
    float zc = (z0 + z1) * 0.5f; side.push_back({zc - 0.6f, zc + 0.6f, 1.0f, 2.1f});
    wallOpen(true, x0, x1, z1 - t, t, h, wm, front, FL); wallOpen(true, x0, x1, z0, t, h, wm, back, FL);
    wallOpen(false, z0 + t, z1 - t, x0, t, h, wm, side, FL); wallOpen(false, z0 + t, z1 - t, x1 - t, t, h, wm, side, FL);
    addBox(x0, -0.5f, z0, x1, 0.06f, z1, mk(T_DWOOD, 0.5f, 0.4f, 0.3f, 1.5f), 0);
    float ov = 0.45f, zm = (z0 + z1) * 0.5f, B = g_baseY; V3 a, b, d;
    beginObj(true);
    a = v3(x0 - ov, B + h, z1 + ov); b = a + v3(x1 - x0 + 2 * ov, 0, 0); d = v3(x0 - ov, B + h + rh, zm);
    V3 nf = norm(v3(0, z1 + ov - zm, rh)); addRect(a, b, d, nf, rm, 2.0f); addRect(a + v3(0, -0.06f, 0), b + v3(0, -0.06f, 0), d + v3(0, -0.06f, 0), -nf, rm, 2.0f);
    a = v3(x1 + ov, B + h, z0 - ov); b = a + v3(-(x1 - x0 + 2 * ov), 0, 0); d = v3(x1 + ov, B + h + rh, zm);
    V3 nb = norm(v3(0, zm - (z0 - ov), -rh)); addRect(a, b, d, nb, rm, 2.0f); addRect(a + v3(0, -0.06f, 0), b + v3(0, -0.06f, 0), d + v3(0, -0.06f, 0), -nb, rm, 2.0f);
    addTriRaw(v3(x0, B + h, z0), v3(x0, B + h, z1), v3(x0, B + h + rh, zm), v3(-1, 0, 0), wm, 0.1f, 0.9f, 0.9f, 0.9f, 0.5f, 0.05f);
    addTriRaw(v3(x1, B + h, z1), v3(x1, B + h, z0), v3(x1, B + h + rh, zm), v3(1, 0, 0), wm, 0.1f, 0.9f, 0.9f, 0.9f, 0.5f, 0.05f);
    addBox(x1 - 1.4f, h, z0 + 0.6f, x1 - 0.8f, h + rh + 0.9f, z0 + 1.2f, mk(T_BRICK, 0.5f, 0.42f, 0.38f, 1.5f), F_SOLID);   // chimney
    {   // trim so the walls have relief
        Mat trim = mk(T_DWOOD, 0.34f, 0.26f, 0.2f, 1.5f), glass = mk(T_WHITE, 0.03f, 0.04f, 0.06f, -1), pl = mk(T_BRICK, 0.4f, 0.38f, 0.36f, 1.5f);
        float q = 0.12f;
        addBox(x0 - q, 0, z0 - q, x1 + q, 0.55f, z0, pl, 0); addBox(x0 - q, 0, z1, x1 + q, 0.55f, z1 + q, pl, 0); addBox(x0 - q, 0, z0, x0, 0.55f, z1, pl, 0); addBox(x1, 0, z0, x1 + q, 0.55f, z1, pl, 0);
        for (int i = 0; i < 4; i++) { float px = (i & 1) ? x1 - 0.1f : x0 - 0.2f, pz = (i & 2) ? z1 - 0.1f : z0 - 0.2f; addBox(px, 0, pz, px + 0.3f, h, pz + 0.3f, trim, 0); }
        addBox(x0 - q, h - 0.3f, z0 - q, x1 + q, h, z1 + q, trim, 0);
        auto win = [&](float a0, float a1, float y0, float y1, bool front) {
            float zf = front ? z1 : z0, d = front ? 1.0f : -1.0f, zz = front ? zf - t * 0.4f : zf + t * 0.4f;
            addBox(a0 + 0.02f, y0, std::min(zz, zz + d * 0.04f), a1 - 0.02f, y1, std::max(zz, zz + d * 0.04f), glass, 0);
            float o0 = front ? zf : zf - 0.1f, o1 = front ? zf + 0.1f : zf;
            addBox(a0 - 0.12f, y0 - 0.12f, o0, a1 + 0.12f, y0, o1, trim, 0); addBox(a0 - 0.12f, y1, o0, a1 + 0.12f, y1 + 0.12f, o1, trim, 0);
            addBox(a0 - 0.12f, y0, o0, a0, y1, o1, trim, 0); addBox(a1, y0, o0, a1 + 0.12f, y1, o1, trim, 0); addBox((a0 + a1) * 0.5f - 0.03f, y0, o0, (a0 + a1) * 0.5f + 0.03f, y1, o1, trim, 0); };
        if (wide) { win(x0 + 1.5f, x0 + 2.7f, 1.0f, 2.1f, true); win(x1 - 2.7f, x1 - 1.5f, 1.0f, 2.1f, true); }
        win(xc - 0.6f, xc + 0.6f, 1.0f, 2.1f, false);
        addBox(xc - doorW * 0.5f + 0.05f, 0, z1 - t * 0.5f, xc + doorW * 0.5f - 0.05f, doorH - 0.05f, z1 - t * 0.5f + 0.06f, mk(T_DWOOD, 0.42f, 0.3f, 0.2f, 1.0f), 0);
        addBox(xc - doorW * 0.5f - 0.14f, 0, z1, xc - doorW * 0.5f, doorH + 0.12f, z1 + 0.1f, trim, 0); addBox(xc + doorW * 0.5f, 0, z1, xc + doorW * 0.5f + 0.14f, doorH + 0.12f, z1 + 0.1f, trim, 0); addBox(xc - doorW * 0.5f - 0.14f, doorH, z1, xc + doorW * 0.5f + 0.14f, doorH + 0.12f, z1 + 0.1f, trim, 0);
    }
}
static void buildCastle(const Site& S, int var) {
    g_baseY = S.h; const int FL = F_COL | F_OCC | F_SOLID | F_AO;
    Mat stone = mk(T_PLASTER, 0.78f, 0.62f, 0.46f, 3.0f), stoneD = mk(T_PLASTER, 0.56f, 0.44f, 0.34f, 3.0f), roof = mk(T_BRICK, 0.62f, 0.2f, 0.14f, 2.0f), wood = mk(T_DWOOD, 0.6f, 0.45f, 0.3f, 1.5f);
    Mat iron = mk(T_BRUSH, 0.2f, 0.2f, 0.22f, 1.0f), cloth = (var & 1) ? mk(T_FABRIC, 0.12f, 0.15f, 0.5f, 1.0f) : mk(T_FABRIC, 0.75f, 0.1f, 0.1f, 1.0f), gold = mk(T_FABRIC, 0.8f, 0.65f, 0.15f, 1.0f), slit = mk(T_WHITE, 0.02f, 0.02f, 0.03f, -1);
    float cx = S.x, cz = S.z; const float HS = 34, T = 3.2f; float H = 11 + var, oldCell = g_cell; g_cell = 3.0f;
    // curtain walls (south one has the gate)
    wallOpen(true, cx - HS - T * 0.5f, cx + HS + T * 0.5f, cz - HS - T * 0.5f, T, H, stone, std::vector<Op>{{cx - 4.5f, cx + 4.5f, 0, 8.5f}}, FL);
    addBox(cx - HS - T * 0.5f, -3, cz + HS - T * 0.5f, cx + HS + T * 0.5f, H, cz + HS + T * 0.5f, stone, FL);
    addBox(cx - HS - T * 0.5f, -3, cz - HS, cx - HS + T * 0.5f, H, cz + HS, stone, FL);
    addBox(cx + HS - T * 0.5f, -3, cz - HS, cx + HS + T * 0.5f, H, cz + HS, stone, FL);
    // battlements: outer merlons + low inner parapet
    g_cell = 2.0f;
    for (float u = -HS + 8; u <= HS - 8; u += 3.2f) {
        if (fabsf(u) > 4.5f) addBox(cx + u, H, cz - HS - T * 0.5f, cx + u + 1.8f, H + 1.6f, cz - HS - T * 0.5f + 0.9f, stone, F_OCC | F_SOLID);
        addBox(cx + u, H, cz + HS + T * 0.5f - 0.9f, cx + u + 1.8f, H + 1.6f, cz + HS + T * 0.5f, stone, F_OCC | F_SOLID);
        addBox(cx - HS - T * 0.5f, H, cz + u, cx - HS - T * 0.5f + 0.9f, H + 1.6f, cz + u + 1.8f, stone, F_OCC | F_SOLID);
        addBox(cx + HS + T * 0.5f - 0.9f, H, cz + u, cx + HS + T * 0.5f, H + 1.6f, cz + u + 1.8f, stone, F_OCC | F_SOLID);
    }
    addBox(cx - HS, H, cz + HS - T * 0.5f, cx + HS, H + 0.8f, cz + HS - T * 0.5f + 0.35f, stoneD, 0);
    g_cell = 3.0f;
    // wall relief: sloped plinth, pilasters, string course (so walls have depth, not a flat picture)
    g_cell = 2.0f;
    for (int side = 0; side < 4; side++) {
        for (float u = -HS + 4; u <= HS - 3; u += 6.0f) {
            if (side == 0 && fabsf(u + 0.6f) < 8.5f) continue;
            float a = cx + u, b = cz + u;
            if (side == 0) addBox(a, 0, cz - HS - T * 0.5f - 0.9f, a + 1.3f, H - 0.2f, cz - HS - T * 0.5f, stoneD, F_SOLID);
            if (side == 1) addBox(a, 0, cz + HS + T * 0.5f, a + 1.3f, H - 0.2f, cz + HS + T * 0.5f + 0.9f, stoneD, F_SOLID);
            if (side == 2) addBox(cx - HS - T * 0.5f - 0.9f, 0, b, cx - HS - T * 0.5f, H - 0.2f, b + 1.3f, stoneD, F_SOLID);
            if (side == 3) addBox(cx + HS + T * 0.5f, 0, b, cx + HS + T * 0.5f + 0.9f, H - 0.2f, b + 1.3f, stoneD, F_SOLID);
        }
    }
    addBox(cx - HS - T * 0.5f - 0.7f, -3, cz + HS + T * 0.5f, cx + HS + T * 0.5f + 0.7f, 1.8f, cz + HS + T * 0.5f + 0.7f, stoneD, F_SOLID);
    addBox(cx - HS - T * 0.5f - 0.7f, -3, cz - HS - T * 0.5f - 0.7f, cx - HS - 6, 1.8f, cz - HS - T * 0.5f, stoneD, F_SOLID);
    addBox(cx + HS + 6, -3, cz - HS - T * 0.5f - 0.7f, cx + HS + T * 0.5f + 0.7f, 1.8f, cz - HS - T * 0.5f, stoneD, F_SOLID);
    addBox(cx - HS - T * 0.5f - 0.7f, -3, cz - HS, cx - HS - T * 0.5f, 1.8f, cz + HS, stoneD, F_SOLID);
    addBox(cx + HS + T * 0.5f, -3, cz - HS, cx + HS + T * 0.5f + 0.7f, 1.8f, cz + HS, stoneD, F_SOLID);
    addBox(cx - HS, H - 1.4f, cz + HS + T * 0.5f, cx + HS, H - 0.9f, cz + HS + T * 0.5f + 0.4f, stoneD, 0);
    addBox(cx - HS - T * 0.5f - 0.4f, H - 1.4f, cz - HS, cx - HS - T * 0.5f, H - 0.9f, cz + HS, stoneD, 0);
    addBox(cx + HS + T * 0.5f, H - 1.4f, cz - HS, cx + HS + T * 0.5f + 0.4f, H - 0.9f, cz + HS, stoneD, 0);
    g_cell = 3.0f;
    // four round corner towers with machicolations, conical roofs and flags
    for (int i = 0; i < 4; i++) {
        float tx = cx + ((i & 1) ? HS : -HS), tz = cz + ((i & 2) ? HS : -HS), TH = 19 + (i == 3 ? var : 0);
        addCylY(tx, tz, 6.4f, -4, TH, 20, stone, true, false); { Box b = {tx - 5.8f, 0, tz - 5.8f, tx + 5.8f, TH, tz + 5.8f, FL}; boxes.push_back(b); }
        addCylY(tx, tz, 7.3f, TH, TH + 1.5f, 20, stoneD, true, false);
        addCylY(tx, tz, 6.9f, 0, 2.2f, 20, stoneD, true, false); addCylY(tx, tz, 6.7f, TH * 0.5f, TH * 0.5f + 0.7f, 20, stoneD, true, false);
        for (int k = 0; k < 14; k++) { float a = 2 * PI * k / 14; addBox(tx + cosf(a) * 6.9f - 0.5f, TH + 1.5f, tz + sinf(a) * 6.9f - 0.5f, tx + cosf(a) * 6.9f + 0.5f, TH + 2.5f, tz + sinf(a) * 6.9f + 0.5f, stoneD, F_OCC); }
        coneRoof(tx, tz, 6.6f, TH + 1.5f, 11.0f, 20, roof);
        addBox(tx - 0.1f, TH + 12, tz - 0.1f, tx + 0.1f, TH + 18.5f, tz + 0.1f, iron, 0);
        addBox(tx + 0.1f, TH + 15.2f, tz - 0.03f, tx + 3.6f, TH + 18.0f, tz + 0.03f, cloth, 0);
        for (int k = 0; k < 4; k++) { float a = 2 * PI * k / 4 + 0.7f; addBox(tx + cosf(a) * 6.42f - 0.25f, 9, tz + sinf(a) * 6.42f - 0.25f, tx + cosf(a) * 6.42f + 0.25f, 12, tz + sinf(a) * 6.42f + 0.25f, slit, 0); }
    }
    // gatehouse: two square towers, a bridge over the arch, portcullis and banners
    for (int s2 = -1; s2 <= 1; s2 += 2) {
        float gx0 = s2 < 0 ? cx - 13 : cx + 4.5f, gx1 = s2 < 0 ? cx - 4.5f : cx + 13;
        addBox(gx0, -3, cz - HS - 5.5f, gx1, 17, cz - HS + 6, stone, FL);
        for (float u = gx0; u < gx1 - 1.5f; u += 2.6f) addBox(u, 17, cz - HS - 5.5f, u + 1.4f, 18.4f, cz - HS - 4.6f, stone, F_OCC | F_SOLID);
        addBox(gx0 + 2.0f, 11, cz - HS - 5.58f, gx0 + 2.5f, 13.4f, cz - HS - 5.5f, slit, 0); addBox(gx1 - 2.5f, 11, cz - HS - 5.58f, gx1 - 2.0f, 13.4f, cz - HS - 5.5f, slit, 0);
        addBox(gx0 + 1.8f, 4, cz - HS - 5.62f, gx1 - 1.8f, 11, cz - HS - 5.5f, cloth, 0);
        addBox(gx0 + 2.8f, 8, cz - HS - 5.66f, gx1 - 2.8f, 9.0f, cz - HS - 5.62f, gold, 0);
    }
    addBox(cx - 4.5f, 8.5f, cz - HS - 5.5f, cx + 4.5f, 17, cz - HS + 6, stone, FL);
    for (int k = 0; k < 9; k++) addBox(cx - 4.2f + k * 1.0f, 3.6f, cz - HS - 2.2f, cx - 4.2f + k * 1.0f + 0.14f, 8.5f, cz - HS - 2.06f, iron, 0);
    for (float yy = 4.6f; yy < 8.4f; yy += 1.5f) addBox(cx - 4.4f, yy, cz - HS - 2.24f, cx + 4.4f, yy + 0.12f, cz - HS - 2.02f, iron, 0);
    // the keep with corner turrets, slits, banners and a central spire
    float kx = cx, kz = cz + 8, KH = 26 + var * 2; g_cell = 3.0f;
    addBox(kx - 12, -3, kz - 12, kx + 12, KH, kz + 12, stone, FL);
    addBox(kx - 12.6f, KH, kz - 12.6f, kx + 12.6f, KH + 1.2f, kz + 12.6f, stoneD, F_OCC | F_SOLID);
    addBox(kx - 12.7f, 0, kz - 12.7f, kx + 12.7f, 2.0f, kz + 12.7f, stoneD, F_SOLID); addBox(kx - 12.5f, 9.5f, kz - 12.5f, kx + 12.5f, 10.1f, kz + 12.5f, stoneD, 0); addBox(kx - 12.5f, 18.5f, kz - 12.5f, kx + 12.5f, 19.1f, kz + 12.5f, stoneD, 0);
    for (int s3 = 0; s3 < 8; s3++) { float u = -9 + (s3 % 4) * 6.0f; if (s3 < 4) { addBox(kx + u, 0, kz + 12, kx + u + 1.0f, KH - 1, kz + 12.9f, stoneD, F_SOLID); } else { addBox(kx - 12.9f, 0, kz + u, kx - 12, KH - 1, kz + u + 1.0f, stoneD, F_SOLID); } }
    g_cell = 2.0f;
    for (float u = -11; u < 11; u += 3.0f) {
        addBox(kx + u, KH + 1.2f, kz - 12.6f, kx + u + 1.6f, KH + 2.8f, kz - 12.6f + 0.9f, stoneD, F_OCC); addBox(kx + u, KH + 1.2f, kz + 12.6f - 0.9f, kx + u + 1.6f, KH + 2.8f, kz + 12.6f, stoneD, F_OCC);
        addBox(kx - 12.6f, KH + 1.2f, kz + u, kx - 12.6f + 0.9f, KH + 2.8f, kz + u + 1.6f, stoneD, F_OCC); addBox(kx + 12.6f - 0.9f, KH + 1.2f, kz + u, kx + 12.6f, KH + 2.8f, kz + u + 1.6f, stoneD, F_OCC);
    }
    g_cell = 3.0f;
    for (int i = 0; i < 4; i++) { float tx = kx + ((i & 1) ? 12 : -12), tz = kz + ((i & 2) ? 12 : -12);
        addCylY(tx, tz, 3.4f, -3, KH + 7, 14, stone, true, false); coneRoof(tx, tz, 4.0f, KH + 7, 8.5f, 14, roof); }
    addCylY(kx, kz, 5.2f, KH, KH + 9, 16, stoneD, true, false); coneRoof(kx, kz, 6.2f, KH + 9, 13, 16, roof);
    addBox(kx - 0.1f, KH + 22, kz - 0.1f, kx + 0.1f, KH + 29, kz + 0.1f, iron, 0); addBox(kx + 0.1f, KH + 25.5f, kz - 0.03f, kx + 4.5f, KH + 28.5f, kz + 0.03f, cloth, 0);
    for (int row = 0; row < 3; row++) for (int col = 0; col < 3; col++) {
        float wx = kx - 8 + col * 8, wy = 7 + row * 7.5f;
        addBox(wx, wy, kz - 12.07f, wx + 1.0f, wy + 2.6f, kz - 12.0f, slit, 0, 63, false); addBox(wx, wy, kz + 12.0f, wx + 1.0f, wy + 2.6f, kz + 12.07f, slit, 0, 63, false);
        addBox(kx - 12.07f, wy, kz - 8 + col * 8, kx - 12.0f, wy + 2.6f, kz - 7 + col * 8, slit, 0, 63, false); addBox(kx + 12.0f, wy, kz - 8 + col * 8, kx + 12.07f, wy + 2.6f, kz - 7 + col * 8, slit, 0, 63, false);
    }
    addBox(kx - 2.2f, 0, kz - 12.1f, kx + 2.2f, 6.2f, kz - 12.0f, wood, 0); addBox(kx - 2.4f, 0, kz - 12.14f, kx - 2.1f, 6.4f, kz - 12.0f, iron, 0); addBox(kx + 2.1f, 0, kz - 12.14f, kx + 2.4f, 6.4f, kz - 12.0f, iron, 0);
    addBox(kx - 9, 11, kz - 12.18f, kx - 6.8f, 25, kz - 12.1f, cloth, 0); addBox(kx + 6.8f, 11, kz - 12.18f, kx + 9, 25, kz - 12.1f, cloth, 0);
    addBox(kx - 8.6f, 13, kz - 12.22f, kx - 7.2f, 14.4f, kz - 12.18f, gold, 0); addBox(kx + 7.2f, 13, kz - 12.22f, kx + 8.6f, 14.4f, kz - 12.18f, gold, 0);
    // courtyard buildings: barracks, stable, well
    g_cell = 1.5f;
    gableHouse(cx - 30, cz - 26, cx - 14, cz - 16, 5.0f, 3.2f, stone, roof, 2.0f, 3.2f, true);
    gableHouse(cx + 15, cz - 26, cx + 30, cz - 17, 4.4f, 3.0f, mk(T_DWOOD, 0.55f, 0.42f, 0.3f, 1.5f), roof, 3.0f, 3.2f, true);
    gableHouse(cx - 31, cz + 14, cx - 19, cz + 24, 4.6f, 3.2f, stone, roof, 1.6f, 2.8f, true);
    addCylY(cx + 14, cz + 2, 1.5f, -2, 1.1f, 12, stoneD, true, false); { Box b = {cx + 12.5f, 0, cz + 0.5f, cx + 15.5f, 1.1f, cz + 3.5f, FL}; boxes.push_back(b); }
    addBox(cx + 12.7f, 0, cz + 1.8f, cx + 12.9f, 3.0f, cz + 2.0f, wood, F_SOLID); addBox(cx + 15.1f, 0, cz + 1.8f, cx + 15.3f, 3.0f, cz + 2.0f, wood, F_SOLID);
    addBox(cx + 12.5f, 3.0f, cz + 1.7f, cx + 15.5f, 3.25f, cz + 2.1f, wood, 0);
    g_cell = oldCell; g_baseY = 0;
}
static void buildFarm(const Site& S, int idx) {
    g_baseY = S.h; const int FL = F_COL | F_OCC | F_SOLID | F_AO; float x = S.x, z = S.z, oldCell = g_cell; g_cell = 1.5f;
    Mat stone = mk(T_PLASTER, 0.8f, 0.74f, 0.64f, 2.0f), plaster = mk(T_PLASTER, 0.82f, 0.78f, 0.68f, 2.0f), wood = mk(T_DWOOD, 0.58f, 0.44f, 0.3f, 1.5f), roofR = mk(T_BRICK, 0.58f, 0.22f, 0.15f, 2.0f);
    Mat roofM = mk(T_CORR, 0.62f, 0.4f, 0.32f, 2.0f), iron = mk(T_BRUSH, 0.25f, 0.25f, 0.27f, 1.0f), bag = mk(T_FABRIC, 0.62f, 0.55f, 0.4f, 0.5f);
    auto R = [&](int k) { return hash2(idx, k, 3100 + idx); };
    switch (S.type) {
        case 0: case 6: { float w = 9 + R(1) * 3, d = 6 + R(2) * 2; gableHouse(x - w / 2, z - d / 2, x + w / 2, z + d / 2, 3.1f, 2.4f, S.type ? plaster : stone, S.type ? roofM : roofR, 1.3f, 2.3f, true);
            addBox(x + w / 2 + 2, 0, z - 1, x + w / 2 + 4.5f, 1.2f, z + 1.5f, wood, FL); break; }
        case 1: {   // watchtower
            float H = 10 + R(1) * 3;
            for (int i = 0; i < 4; i++) { float px = x + ((i & 1) ? 1.6f : -1.6f), pz = z + ((i & 2) ? 1.6f : -1.6f); addBox(px - 0.22f, -1, pz - 0.22f, px + 0.22f, H, pz + 0.22f, wood, F_COL | F_SOLID | F_OCC | F_AO); }
            for (float yy = 2.5f; yy < H - 1; yy += 3.5f) { addBox(x - 1.8f, yy, z - 1.8f, x + 1.8f, yy + 0.15f, z - 1.62f, wood, F_SOLID); addBox(x - 1.8f, yy, z + 1.62f, x + 1.8f, yy + 0.15f, z + 1.8f, wood, F_SOLID);
                addBox(x - 1.8f, yy, z - 1.8f, x - 1.62f, yy + 0.15f, z + 1.8f, wood, F_SOLID); addBox(x + 1.62f, yy, z - 1.8f, x + 1.8f, yy + 0.15f, z + 1.8f, wood, F_SOLID); }
            addBox(x - 2.5f, H, z - 2.5f, x + 2.5f, H + 0.25f, z + 2.5f, wood, FL);
            addBox(x - 2.5f, H + 0.25f, z - 2.5f, x + 2.5f, H + 1.2f, z - 2.3f, wood, F_SOLID); addBox(x - 2.5f, H + 0.25f, z + 2.3f, x + 2.5f, H + 1.2f, z + 2.5f, wood, F_SOLID);
            addBox(x - 2.5f, H + 0.25f, z - 2.5f, x - 2.3f, H + 1.2f, z + 2.5f, wood, F_SOLID); addBox(x + 2.3f, H + 0.25f, z - 2.5f, x + 2.5f, H + 1.2f, z + 2.5f, wood, F_SOLID);
            coneRoof(x, z, 3.9f, H + 3.2f, 2.4f, 4, roofM);
            for (int i = 0; i < 4; i++) addBox(x + ((i & 1) ? 1.8f : -1.9f), H + 1.2f, z + ((i & 2) ? 1.8f : -1.9f), x + ((i & 1) ? 1.9f : -1.8f), H + 3.2f, z + ((i & 2) ? 1.9f : -1.8f), wood, F_SOLID);
            break; }
        case 2: { float w = 15, d = 10; gableHouse(x - w / 2, z - d / 2, x + w / 2, z + d / 2, 4.6f, 3.6f, mk(T_DWOOD, 0.5f, 0.28f, 0.2f, 2.0f), roofM, 4.0f, 3.6f, true);
            addCylY(x + w / 2 + 3, z, 2.3f, -1, 11, 14, mk(T_CORR, 0.7f, 0.72f, 0.75f, 2.0f), true, false); coneRoof(x + w / 2 + 3, z, 2.5f, 11, 2.4f, 14, roofM); { Box b = {x + w / 2 + 0.9f, 0, z - 2.1f, x + w / 2 + 5.1f, 11, z + 2.1f, FL}; boxes.push_back(b); } break; }
        case 3: {   // ruin: broken walls and rubble
            for (int k = 0; k < 7; k++) { bool ax = k & 1; float len = 3 + R(10 + k) * 5, h1 = 0.8f + R(20 + k) * 2.4f, ox = (R(30 + k) - 0.5f) * 9, oz = (R(40 + k) - 0.5f) * 9;
                if (ax) { addBox(x + ox, -0.5f, z + oz, x + ox + len, h1, z + oz + 0.4f, stone, FL); addBox(x + ox + len * 0.5f, h1, z + oz, x + ox + len, h1 + 0.9f * R(50 + k), z + oz + 0.4f, stone, F_SOLID); }
                else { addBox(x + ox, -0.5f, z + oz, x + ox + 0.4f, h1, z + oz + len, stone, FL); addBox(x + ox, h1, z + oz + len * 0.4f, x + ox + 0.4f, h1 + 0.9f * R(50 + k), z + oz + len, stone, F_SOLID); } }
            for (int k = 0; k < 10; k++) { float ox = (R(60 + k) - 0.5f) * 11, oz = (R(70 + k) - 0.5f) * 11, s2 = 0.3f + R(80 + k) * 0.5f; addBox(x + ox, 0, z + oz, x + ox + s2, s2 * 0.8f, z + oz + s2 * 1.4f, stone, F_SOLID); }
            break; }
        case 4: {   // shipping containers
            const V3 cc[4] = {{0.58f, 0.16f, 0.1f}, {0.14f, 0.3f, 0.46f}, {0.3f, 0.4f, 0.2f}, {0.62f, 0.5f, 0.14f}};
            for (int k = 0; k < 5; k++) { float ox = (k % 3 - 1) * 3.2f + (R(k) - 0.5f) * 1.5f, oz = (k / 3) * 13 - 6 + (R(10 + k) - 0.5f) * 2; Mat cm = mk(T_CORR, cc[k & 3].x, cc[k & 3].y, cc[k & 3].z, 2.0f);
                addBox(x + ox - 1.2f, 0, z + oz - 6, x + ox + 1.2f, 2.6f, z + oz + 6, cm, FL); if (k == 1 || k == 3) addBox(x + ox - 1.2f, 2.6f, z + oz - 6 + R(20 + k) * 2, x + ox + 1.2f, 5.2f, z + oz + 6 - 2, mk(T_CORR, cc[(k + 1) & 3].x, cc[(k + 1) & 3].y, cc[(k + 1) & 3].z, 2.0f), FL); }
            break; }
        case 5: {   // grain silos
            for (int k = 0; k < 2; k++) { float sx = x + k * 5.6f - 2.8f; addCylY(sx, z, 2.3f, -1, 11.5f, 14, mk(T_CORR, 0.72f, 0.74f, 0.76f, 2.0f), true, false); coneRoof(sx, z, 2.5f, 11.5f, 2.4f, 14, roofM); Box b = {sx - 2.0f, 0, z - 2.0f, sx + 2.0f, 11.5f, z + 2.0f, FL}; boxes.push_back(b); }
            gableHouse(x - 5, z + 6, x + 5, z + 12, 3.0f, 2.2f, plaster, roofM, 2.0f, 2.6f, false); break; }
    }
    // a fence or sandbag line near most of them
    if (S.type != 4) for (int k = 0; k < 6; k++) { float fx = x - 8 + k * 3.2f; addBox(fx, 0, z + 10.0f, fx + 1.4f, 0.55f, z + 10.6f, bag, F_SOLID); if (k % 2) addBox(fx + 0.1f, 0.55f, z + 10.05f, fx + 1.3f, 1.1f, z + 10.55f, bag, F_SOLID); }
    g_cell = oldCell; g_baseY = 0;
}
static void buildWorldStructures() {
    for (size_t i = 0; i < sites.size(); i++) { size_t before = objs.size(); if (sites[i].type >= 100) buildCastle(sites[i], sites[i].type - 100); else buildFarm(sites[i], (int)i); sites[i].o0 = (int)before; sites[i].o1 = (int)objs.size(); }
}
static void buildMap() {
    planWorld();
    Mat corr = mk(T_CORR, 0.72f, 0.74f, 0.78f, 2.0f), conc = mk(T_CONCRETE, 0.75f, 0.74f, 0.72f, 2.0f), wood = mk(T_WOOD, 0.85f, 0.72f, 0.55f, 1.0f);
    Mat ply = mk(T_PANEL, 0.75f, 0.68f, 0.55f, 1.2f), steel = mk(T_BRUSH, 0.45f, 0.47f, 0.5f, 1.0f), dark = mk(T_BRUSH, 0.2f, 0.2f, 0.22f, 1.0f);
    Mat bag = mk(T_FABRIC, 0.62f, 0.55f, 0.4f, 0.5f), earth = mk(T_GRASS, 0.62f, 0.66f, 0.55f, 3.0f), yellow = mk(T_WHITE, 0.85f, 0.7f, 0.12f, -1);
    Mat lampOn = mk(T_WHITE, 0.2f, 0.2f, 0.2f, -1, 0, 2.2f);
    // ===== the covered firing shed (x 0..24, z 0..10) =====
    g_cell = 1.0f;
    wallBox(-0.25f, 0, -0.25f, 24.25f, 3.05f, 0, corr);
    wallBox(-0.25f, 0, 0, 0, 3.05f, 10.0f, corr);
    wallBox(24.0f, 0, 0, 24.25f, 3.05f, 3.0f, corr);
    g_cell = 1.25f; addBox(-0.5f, 3.0f, -0.5f, 24.5f, 3.2f, 10.8f, corr, F_OCC | F_SOLID); g_cell = 2.0f;
    for (int i = 0; i <= 4; i++) post(i * 6.0f, 10.4f, 0.07f, 3.0f, steel, F_COL | F_SOLID | F_AO);
    addBox(-0.2f, 2.86f, 10.33f, 24.2f, 3.0f, 10.47f, steel, F_SOLID);
    for (int i = 0; i <= 4; i++) addBox(i * 6.0f - 0.06f, 2.86f, 0, i * 6.0f + 0.06f, 3.0f, 10.4f, steel, F_SOLID);
    g_cell = 0.8f;
    // lane baffles and shooting benches
    const float LC[6] = {2, 6, 10, 14, 18, 22};
    for (int i = 1; i < 6; i++) addBox(i * 4.0f - 0.03f, 0, 6.8f, i * 4.0f + 0.03f, 2.4f, 10.0f, ply, F_COL | F_SOLID | F_OCC | F_AO);
    for (int i = 0; i < 6; i++) {
        table(LC[i] - 0.8f, 9.15f, LC[i] + 0.8f, 9.75f, 0.92f, wood, 0.05f, 0.07f);
        addBox(LC[i] - 0.22f, 0.92f, 9.36f, LC[i] + 0.22f, 1.03f, 9.62f, bag, F_SOLID);
        addBox(LC[i] + 0.4f, 0.92f, 9.3f, LC[i] + 0.62f, 0.97f, 9.45f, dark, F_SOLID);   // spotting mat
    }
    g_cell = 0.5f;
    floorQuad(0, 9.93f, 24, 10.05f, 0.004f, yellow);
    for (int i = 0; i < 6; i++) floorQuad(LC[i] - 0.03f, 6.9f, LC[i] + 0.03f, 9.1f, 0.003f, mk(T_WHITE, 0.6f, 0.6f, 0.58f, -1));
    // fluorescent strips (one is on its way out)
    const float LX[3] = {4, 12, 20}, LZ[2] = {2.4f, 7.6f};
    for (int j = 0; j < 2; j++) for (int i = 0; i < 3; i++) {
        float lz = LZ[j];
        int L = addLight(v3(LX[i], 2.76f, lz), v3(0.86f, 0.93f, 1.0f), 0.95f, 9.0f, 0.1f, (i == 2 && j == 0) ? 4 : (i == 0 && j == 1 ? 1 : 0));
        addBox(LX[i] - 0.7f, 2.83f, lz - 0.08f, LX[i] + 0.7f, 2.86f, lz + 0.08f, dark, 0);
        addBox(LX[i] - 0.65f, 2.80f, lz - 0.05f, LX[i] + 0.65f, 2.83f, lz + 0.05f, mk(T_WHITE, 0.2f, 0.2f, 0.2f, -1, L, 2.4f), 0, 63, false);
        addGlow(v3(LX[i], 2.79f, lz), 0.9f, 0.35f, v3(0.85f, 0.92f, 1.0f), L);
    }
    // ===== supplies along the back wall =====
    table(1.4f, 0.35f, 7.4f, 1.35f, 0.9f, wood);
    addBox(1.5f, 0.9f, 0.45f, 7.3f, 0.905f, 1.25f, mk(T_CONCRETE, 0.25f, 0.3f, 0.26f, 1.0f), 0);   // gun mat
    { const int rw[4] = {1, 3, 2, 5}; /* M4, AMR, shotgun, M24 */ for (int k = 0; k < 4; k++) addAmmo(2.7f + (k & 1) * 3.3f, 0.905f, (k < 2) ? 0.6f : 1.08f, PI / 2, 10 + rw[k]); }
    table(16.9f, 0.35f, 18.7f, 1.0f, 0.9f, wood);
    addBox(17.0f, 0.9f, 0.42f, 18.6f, 0.905f, 0.93f, mk(T_CONCRETE, 0.25f, 0.3f, 0.26f, 1.0f), 0);
    { const int pw[5] = {0, 8, 4, 7, 6}; /* revolver, S&W 1917, Glock, Taurus PT92, Deagle */ for (int k = 0; k < 5; k++) addAmmo(17.15f + k * 0.36f, 0.905f, 0.68f, PI / 2, 10 + pw[k]); }
    // ammo crate (never runs out)
    addBox(8.0f, 0, 0.3f, 9.6f, 0.72f, 1.25f, wood, F_COL | F_OCC | F_SOLID | F_AO);
    addBox(7.96f, 0.6f, 0.26f, 9.64f, 0.66f, 1.29f, dark, 0, 63, false);
    for (int k = 0; k < 4; k++) addBox(8.15f + k * 0.37f, 0.72f, 0.5f, 8.43f + k * 0.37f, 0.78f, 0.7f, mk(AMMO_TILE[k], 1, 1, 1, -1), 0, 63, false);
    { Inter in = {v3(8.8f, 0.8f, 0.8f), ACT_AMMO}; inters.push_back(in); }
    // ammo shelf
    table(10.2f, 0.3f, 13.6f, 0.95f, 0.9f, wood);
    addBox(10.3f, 0.32f, 0.35f, 13.5f, 0.36f, 0.9f, wood, 0, 63, false);
    for (int k = 0; k < 9; k++) { addAmmo(10.35f + k * 0.36f, 0.9f, 0.55f, 0.1f * k, k); addAmmo(10.35f + k * 0.36f, 0.9f, 0.8f, -0.15f, k); addAmmo(10.35f + k * 0.36f, 0.36f, 0.62f, 0.2f, k); }
    // range control panel
    addBox(15.4f, 1.05f, 0, 16.8f, 1.85f, 0.1f, mk(T_CTRL, 1, 1, 1, -1), F_SOLID);
    const int ACTS[3] = {ACT_RESET, ACT_MOVER, ACT_HORDE};
    for (int k = 0; k < 3; k++) {
        float bx = 15.4f + 1.4f * (0.2f + k * 0.3f), by = 1.85f - 0.8f * 0.62f;
        Mat bm = mk(T_WHITE, k == 2 ? 0.7f : 0.25f, k == 2 ? 0.1f : 0.55f, k == 2 ? 0.08f : 0.2f, -1);
        addBox(bx - 0.06f, by - 0.06f, 0.1f, bx + 0.06f, by + 0.06f, 0.15f, bm, 0);
        Inter in = {v3(bx, by, 0.15f), ACTS[k]}; inters.push_back(in);
    }
    // rules sign, barrels, bench
    addBox(18.2f, 1.15f, 0, 19.5f, 2.45f, 0.03f, mk(T_SIGNHOT, 1, 1, 1, -1), F_SOLID);
    addCylY(22.4f, 0.8f, 0.3f, 0, 0.88f, 12, mk(T_PAINT, 0.25f, 0.32f, 0.5f, 1.0f)); addBox(22.1f, 0, 0.5f, 22.7f, 0.88f, 1.1f, mk(-1, 0, 0, 0, 1), F_COL | F_SOLID | F_AO);
    addCylY(23.2f, 1.5f, 0.3f, 0, 0.88f, 12, mk(T_PAINT, 0.55f, 0.18f, 0.12f, 1.0f)); addBox(22.9f, 0, 1.2f, 23.5f, 0.88f, 1.8f, mk(-1, 0, 0, 0, 1), F_COL | F_SOLID | F_AO);
    addBox(19.5f, 0.42f, 3.0f, 22.5f, 0.47f, 3.4f, wood, F_SOLID); post(19.7f, 3.2f, 0.04f, 0.42f, wood); post(22.3f, 3.2f, 0.04f, 0.42f, wood);

    g_cell = 2.0f;
    // ===== downrange =====
    berm(-6, 0, 10, 138, 3.2f, 2.0f, true, earth);
    berm(24, 30, 12, 138, 3.2f, 2.0f, true, earth);
    berm(-6, 30, 138, 144, 7.5f, 1.0f, false, earth);
    // floodlights on poles
    const float FZ[6] = {30, 58, 86, 104, 122, 134};
    for (int i = 0; i < 6; i++) for (int s = 0; s < 2; s++) {
        float px = s ? 23.6f : 0.4f, lx = s ? 22.9f : 1.1f;
        addCylY(px, FZ[i], 0.09f, 0, 7.0f, 6, steel);
        addBox(px - 0.06f, 6.9f, FZ[i] - 0.06f, lx, 6.98f, FZ[i] + 0.06f, steel, 0, 63, false);
        static int poleL[2]; if (i == 0 && false) poleL[s] = 0;
        int L = i < 4 ? (poleL[s] = addLight(v3(lx, 6.75f, FZ[i]), v3(0.85f, 0.9f, 1.0f), i >= 3 ? 1.6f : 1.25f, 27.0f, 0.016f, 0)) : poleL[s];   // far poles share the last lamp's light slot
        addBox(lx - 0.25f, 6.75f, FZ[i] - 0.18f, lx + 0.25f, 7.0f, FZ[i] + 0.18f, dark, 0, 63, false);
        addBox(lx - 0.22f, 6.74f, FZ[i] - 0.15f, lx + 0.22f, 6.76f, FZ[i] + 0.15f, mk(T_WHITE, 0.2f, 0.2f, 0.2f, -1, L, 2.6f), 0, 63, false);
        addGlow(v3(lx, 6.72f, FZ[i]), 1.6f, 0.4f, v3(0.85f, 0.9f, 1.0f), L);
    }
    (void)lampOn;
    // flood lamps on the front edge of the roof, aimed downrange at the near targets
    for (int s = 0; s < 2; s++) {
        float lx = s ? 17.0f : 7.0f;
        int L = addLight(v3(lx, 3.45f, 11.0f), v3(0.9f, 0.92f, 1.0f), 1.35f, 30.0f, 0.012f, 0);
        addBox(lx - 0.3f, 3.2f, 10.75f, lx + 0.3f, 3.6f, 11.05f, dark, 0);
        addBox(lx - 0.26f, 3.24f, 11.05f, lx + 0.26f, 3.56f, 11.07f, mk(T_WHITE, 0.2f, 0.2f, 0.2f, -1, L, 2.6f), 0, 63, false);
        addGlow(v3(lx, 3.4f, 11.12f), 1.2f, 0.45f, v3(0.9f, 0.92f, 1.0f), L);
    }
    // distance markers both sides
    const float DM[5] = {10, 25, 50, 75, 100}; const int DT[5] = {T_N10, T_N25, T_N50, T_N75, T_N100};
    for (int i = 0; i < 5; i++) for (int s = 0; s < 2; s++) {
        float x = s ? 23.55f : 0.45f, z = 10 + DM[i];
        post(x, z, 0.04f, 1.6f, wood);
        g_bias = -0.06f; addRect(v3(x - 0.35f, 2.1f, z - 0.05f), v3(x + 0.35f, 2.1f, z - 0.05f), v3(x - 0.35f, 1.55f, z - 0.05f), v3(0, 0, -1), mk(DT[i], 1, 1, 1, -1), 1.0f); g_bias = 0;
        addBox(x - 0.36f, 1.54f, z - 0.045f, x + 0.36f, 2.11f, z, wood, 0, 63, false);
    }
    g_cell = 1.0f;
    // paper targets (lanes 1-3) on wooden stands
    const float PD[3] = {7, 15, 25};
    for (int i = 0; i < 3; i++) { float x = LC[i], z = 10 + PD[i];
        post(x - 0.34f, z + 0.03f, 0.025f, 1.85f, wood); post(x + 0.34f, z + 0.03f, 0.025f, 1.85f, wood);
        addBox(x - 0.37f, 0, z - 0.25f, x + 0.37f, 0.12f, z + 0.3f, wood, F_SOLID | F_AO);
        addPaper(x, PD[i]); }
    // cans on a table at 10 m and knock-down poppers at 20 m (lane 4)
    table(LC[3] - 0.7f, 19.75f, LC[3] + 0.7f, 20.25f, 0.9f, wood);
    for (int k = 0; k < 6; k++) addCan(LC[3] - 0.55f + k * 0.22f, 0.9f, 20.0f + (k % 2 ? 0.08f : -0.06f));
    addBox(LC[3] - 1.1f, 0, 29.8f, LC[3] + 1.1f, 0.12f, 30.25f, steel, F_SOLID | F_AO);
    for (int k = 0; k < 3; k++) addPopper(LC[3] - 0.65f + k * 0.65f, 20);
    // swinging steel at 35 / 50 / 75 / 100 m
    struct GS_ { float x, d, r; } gs[] = {{17.0f, 35, 0.25f}, {21.2f, 50, 0.3f}, {19.0f, 75, 0.38f}, {22.4f, 100, 0.48f},
        {3.0f, 45, 0.22f}, {8.0f, 60, 0.28f}, {13.0f, 70, 0.32f}, {4.5f, 85, 0.36f}, {9.5f, 95, 0.42f}, {15.0f, 105, 0.46f},
        {2.8f, 110, 0.5f}, {7.5f, 118, 0.55f}, {12.5f, 124, 0.6f}, {18.0f, 120, 0.6f}, {22.0f, 126, 0.65f}, {5.0f, 126, 0.7f}};
    for (auto& g : gs) {
        float top = 1.1f + 2 * g.r + 0.45f, hw = g.r + 0.35f, z = 10 + g.d;
        post(g.x - hw, z, 0.04f, top + 0.05f, steel); post(g.x + hw, z, 0.04f, top + 0.05f, steel);
        addBox(g.x - hw - 0.04f, top, z - 0.035f, g.x + hw + 0.04f, top + 0.07f, z + 0.035f, steel, F_SOLID);
        addGong(g.x, g.d, g.r, top);
    }
    // moving target rail at 30 m with a concrete shield in front
    addBox(1.0f, 0.18f, 39.95f, 23.0f, 0.24f, 40.05f, steel, F_SOLID);
    addBox(0.5f, 0, 39.3f, 23.5f, 0.5f, 39.6f, conc, F_SOLID | F_AO | F_OCC);
    addPaper(12, 30, RT_MOVER);
    // far-back dummies: paper silhouettes on stands all the way down the range, and steel popper banks
    { const float PX[] = {4, 9, 15, 20, 2.5f, 12, 18, 6, 21, 10, 15.5f, 3.5f, 19.5f, 13, 8};
      const float PDD[] = {45, 55, 62, 70, 80, 88, 92, 98, 104, 112, 116, 120, 122, 128, 130};
      for (int i = 0; i < 15; i++) { float x = PX[i], z = 10 + PDD[i];
        post(x - 0.34f, z + 0.03f, 0.025f, 1.85f, wood); post(x + 0.34f, z + 0.03f, 0.025f, 1.85f, wood);
        addBox(x - 0.37f, 0, z - 0.25f, x + 0.37f, 0.12f, z + 0.3f, wood, F_SOLID | F_AO);
        addPaper(x, PDD[i]); }
      const float BD[3] = {55, 85, 115}; const float BX[3] = {11.5f, 6.5f, 17.5f};
      for (int b = 0; b < 3; b++) { float z = 10 + BD[b];
        addBox(BX[b] - 1.5f, 0, z - 0.45f, BX[b] + 1.5f, 0.12f, z + 0.45f, steel, F_SOLID | F_AO);
        for (int k = 0; k < 5; k++) addPopper(BX[b] - 1.2f + k * 0.6f, BD[b]); }
    }

    g_cell = 1.0f;
    // ===== the clearing past the gate =====
    { int L = addLight(v3(31.0f, 4.1f, 9.3f), v3(1.0f, 0.6f, 0.28f), 1.25f, 15.0f, 0.12f, 4);
      addCylY(31.0f, 9.0f, 0.07f, 0, 4.3f, 6, dark); addBox(30.95f, 4.2f, 8.95f, 31.05f, 4.28f, 9.4f, dark, 0, 63, false);
      addBox(30.85f, 4.05f, 9.15f, 31.15f, 4.2f, 9.45f, dark, 0, 63, false);
      addBox(30.88f, 4.03f, 9.18f, 31.12f, 4.05f, 9.42f, mk(T_WHITE, 0.2f, 0.2f, 0.2f, -1, L, 2.2f), 0, 63, false);
      addGlow(v3(31.0f, 4.0f, 9.3f), 1.3f, 0.45f, v3(1.0f, 0.62f, 0.3f), L);
      addBox(30.93f, 0, 8.93f, 31.07f, 4.3f, 9.07f, mk(-1, 0, 0, 0, 1), F_COL | F_SOLID); }
    { post(28.6f, 2.0f, 0.035f, 1.3f, wood); post(29.6f, 2.0f, 0.035f, 1.3f, wood);
      addBox(28.55f, 1.25f, 1.95f, 29.65f, 2.2f, 2.0f, mk(T_DANGER, 1, 1, 1, -1), F_SOLID); }
    // campfire deep in the woods: someone was here
    { V3 cf = campfire; int L = addLight(v3(cf.x, 0.6f, cf.z), v3(1.0f, 0.55f, 0.22f), 1.4f, 11.0f, 0.3f, 2);
      for (int k = 0; k < 9; k++) { float a = k * 2 * PI / 9; buildRock(cf.x + cosf(a) * 0.7f, cf.z + sinf(a) * 0.7f, 0.25f, k * 0.11f); }
      for (int k = 0; k < 3; k++) { float a = k * 2.1f; V3 d = v3(cosf(a), 0.35f, sinf(a)); addOBox(v3(cf.x, 0.12f, cf.z) + v3(d.x, 0, d.z) * 0.15f, norm(cross(norm(d), v3(0, 1, 0))), norm(cross(norm(cross(norm(d), v3(0, 1, 0))), norm(d))), norm(d), 0.05f, 0.05f, 0.35f, mk(T_BARK, 0.3f, 0.25f, 0.2f, 1), true); }
      addGlow(v3(cf.x, 0.35f, cf.z), 1.2f, 0.6f, v3(1.0f, 0.5f, 0.2f), L); campLight = L;
      addBox(cf.x - 3.4f, 0.0f, cf.z + 1.6f, cf.x + 0.4f, 0.45f, cf.z + 2.0f, mk(T_BARK, 0.6f, 0.55f, 0.5f, 1), F_COL | F_SOLID | F_AO | F_OCC); markTrees(70); }
    if (FOREST_ON) // the hunting cabin: plank walls, a doorway facing the trail, a sagging roof and a lantern still burning inside
    { V3 c = cabin; Mat plank = mk(T_WOOD, 0.55f, 0.45f, 0.36f, 1.2f), roofM = mk(T_CORR, 0.45f, 0.36f, 0.3f, 2.0f); g_cell = 1.0f;
      float x0 = c.x - 3, x1 = c.x + 3, z0 = c.z - 2.5f, z1 = c.z + 2.5f, h = 2.4f, t = 0.12f;
      wallBox(x0, 0, z1 - t, x1, h, z1, plank); wallBox(x0, 0, z0, x0 + t, h, z1, plank); wallBox(x1 - t, 0, z0, x1, h, z1, plank);
      wallBox(x0, 0, z0, c.x - 0.55f, h, z0 + t, plank); wallBox(c.x + 0.55f, 0, z0, x1, h, z0 + t, plank);
      addBox(c.x - 0.55f, 2.0f, z0, c.x + 0.55f, h, z0 + t, plank, F_OCC | F_SOLID);
      addBox(x0 + t, 0.0f, z0 + t, x1 - t, 0.06f, z1 - t, plank, F_SOLID);
      for (int s2 = -1; s2 <= 1; s2 += 2) { V3 ax = v3(1, 0, 0), ay = norm(v3(0, 1.0f, s2 * 0.75f)), az = cross(ax, ay);
          addOBox(v3(c.x, h + 0.55f, c.z + s2 * 1.45f), ax, ay, az, 3.3f, 0.06f, 1.75f, roofM, true); }
      addBox(x0, h, z0, x1, h + 1.1f, z1, mk(-1, 0, 0, 0, 1), F_OCC);
      addBox(c.x + 1.2f, 0, c.z + 1.2f, c.x + 2.6f, 0.75f, c.z + 2.2f, plank, F_COL | F_SOLID | F_AO | F_OCC);   // table inside
      int L = addLight(v3(c.x + 1.9f, 1.05f, c.z + 1.7f), v3(1.0f, 0.6f, 0.25f), 1.1f, 9.0f, 0.35f, 2);
      addGlow(v3(c.x + 1.9f, 0.95f, c.z + 1.7f), 0.5f, 0.6f, v3(1.0f, 0.6f, 0.25f), L);
      addBox(c.x + 1.82f, 0.75f, c.z + 1.62f, c.x + 1.98f, 1.0f, c.z + 1.78f, mk(T_WHITE, 0.3f, 0.3f, 0.3f, -1, L, 1.6f), 0);
      markTrees(90); }
    // invisible edges of the world
    addBox(MX0, 0, MZ0, MX0 + 1, 3, MZ1, mk(-1, 0, 0, 0, 1), F_COL | F_SOLID);
    addBox(MX1 - 1, 0, MZ0, MX1, 3, MZ1, mk(-1, 0, 0, 0, 1), F_COL | F_SOLID);
    addBox(MX0, 0, MZ0, MX1, 3, MZ0 + 1, mk(-1, 0, 0, 0, 1), F_COL | F_SOLID);
    addBox(MX0, 0, MZ1 - 0.5f, MX1, 3, MZ1, mk(-1, 0, 0, 0, 1), F_COL | F_SOLID);

    g_cell = 1.0f;
    if (FOREST_ON) {   // ===== the forest =====
    // keep-out zones: the range and its banks, the gate clearing, the trail and the campfire
    auto freeSpot = [&](float x, float z, float pad) {
        if (x < MX0 + 2 || x > MX1 - 2 || z < MZ0 + 2 || z > MZ1 - 1.5f) return false;
        if (x > -6 - pad && x < 30 + pad && z > -0.6f - pad && z < 144) return false;
        if (x > 23 && x < 37 + pad && z > -3 - pad && z < 15 + pad) return false;
        if (x > 33 && x < 128 && fabsf(z - trailZ(x)) < 1.6f + pad) return false;
        if (sq(x - cabin.x) + sq(z - cabin.z) < sq(9.0f + pad)) return false;
        if (sq(x - 64) + sq(z - 38) < sq(5.5f + pad)) return false;
        return true;
    };
    const int CG = 70; std::vector<V3> placed; std::vector<int> cell[CG * CG];
    auto near_ = [&](float x, float z, float d) {
        int cx = (int)((x - MX0) / (MX1 - MX0) * CG), cz = (int)((z - MZ0) / (MZ1 - MZ0) * CG);
        for (int j = std::max(0, cz - 2); j <= std::min(CG - 1, cz + 2); j++) for (int i = std::max(0, cx - 2); i <= std::min(CG - 1, cx + 2); i++)
            for (int k : cell[j * CG + i]) if (sq(placed[k].x - x) + sq(placed[k].z - z) < d * d) return true;
        return false;
    };
    auto put = [&](float x, float z, float r) { int cx = (int)((x - MX0) / (MX1 - MX0) * CG), cz = (int)((z - MZ0) / (MZ1 - MZ0) * CG); cell[std::max(0, std::min(CG - 1, cz)) * CG + std::max(0, std::min(CG - 1, cx))].push_back((int)placed.size()); placed.push_back(v3(x, r, z)); };
    sr_ = 777; int made = 0;
    for (int tries = 0; tries < 150000 && made < TREE_COUNT; tries++) {
        float x = MX0 + (wn() * 0.5f + 0.5f) * (MX1 - MX0), z = MZ0 + (wn() * 0.5f + 0.5f) * (MZ1 - MZ0);
        if (!freeSpot(x, z, 0.8f) || near_(x, z, 3.1f)) continue;
        float r = wn() * 0.5f + 0.5f, h = 7.5f + 6.0f * r + 1.5f * wn();
        buildPine(x, z, h, 1.5f + 1.3f * r, wn() * 0.5f + 0.5f); put(x, z, 1); made++;
    }
    for (int tries = 0, m = 0; tries < 20000 && m < 150; tries++) {
        float x = MX0 + (wn() * 0.5f + 0.5f) * (MX1 - MX0), z = MZ0 + (wn() * 0.5f + 0.5f) * (MZ1 - MZ0);
        if (!freeSpot(x, z, 0.4f) || near_(x, z, 2.2f)) continue;
        buildDeadTree(x, z, 5 + 4 * (wn() * 0.5f + 0.5f), wn() * 0.5f + 0.5f); put(x, z, 1); m++;
    }
    for (int tries = 0, m = 0; tries < 24000 && m < 380; tries++) {
        float x = MX0 + (wn() * 0.5f + 0.5f) * (MX1 - MX0), z = MZ0 + (wn() * 0.5f + 0.5f) * (MZ1 - MZ0);
        if (!freeSpot(x, z, -0.6f) || near_(x, z, 1.4f)) continue;
        float r = wn() * 0.5f + 0.5f; buildPine(x, z, 0.9f + 0.8f * r, 0.55f + 0.45f * r, r, true); put(x, z, 0); m++;
    }
    for (int tries = 0, m = 0; tries < 16000 && m < 150; tries++) {
        float x = MX0 + (wn() * 0.5f + 0.5f) * (MX1 - MX0), z = MZ0 + (wn() * 0.5f + 0.5f) * (MZ1 - MZ0);
        if (!freeSpot(x, z, 0.0f) || near_(x, z, 1.6f)) continue;
        float s = 0.3f + 0.9f * sq(wn() * 0.5f + 0.5f); buildRock(x, z, s, wn() * 0.5f + 0.5f); put(x, z, 0); m++;
    }
    for (int tries = 0, m = 0; tries < 10000 && m < 55; tries++) {   // fallen logs, along x or z so their colliders fit
        float x = MX0 + (wn() * 0.5f + 0.5f) * (MX1 - MX0), z = MZ0 + (wn() * 0.5f + 0.5f) * (MZ1 - MZ0); bool ax = wn() > 0;
        float l = 2.5f + 2.5f * (wn() * 0.5f + 0.5f), r = 0.18f + 0.1f * (wn() * 0.5f + 0.5f);
        if (!freeSpot(x, z, 0.5f) || !freeSpot(x + (ax ? l : 0), z + (ax ? 0 : l), 0.5f) || near_(x, z, 2.5f) || near_(x + (ax ? l : 0), z + (ax ? 0 : l), 2.5f)) continue;
        if (ax) addBox(x, 0, z - r, x + l, 2 * r, z + r, mk(T_BARK, 0.55f, 0.5f, 0.45f, 1), F_COL | F_SOLID | F_AO | F_OCC);
        else addBox(x - r, 0, z, x + r, 2 * r, z + l, mk(T_BARK, 0.55f, 0.5f, 0.45f, 1), F_COL | F_SOLID | F_AO | F_OCC);
        markTrees(55); put(x, z, 0); m++;
    }
    }
    buildWorldStructures();
}

// ===================================================================
//  5. LIGHT BAKING - soft shadows + ambient occlusion, done once
// ===================================================================
static bool segBox3D(V3 a, V3 b, const Box& bx) {
    float t0 = 0, t1 = 1; V3 d = b - a;
    const float lo[3] = {bx.x0, bx.y0, bx.z0}, hi[3] = {bx.x1, bx.y1, bx.z1}, o[3] = {a.x, a.y, a.z}, dd[3] = {d.x, d.y, d.z};
    for (int k = 0; k < 3; k++) {
        if (fabsf(dd[k]) < 1e-9f) { if (o[k] <= lo[k] || o[k] >= hi[k]) return false; continue; }
        float ta = (lo[k] - o[k]) / dd[k], tb = (hi[k] - o[k]) / dd[k]; if (ta > tb) std::swap(ta, tb);
        t0 = std::max(t0, ta); t1 = std::min(t1, tb); if (t0 >= t1) return false;
    }
    return t1 - t0 > 1e-4f;
}
static bool segRect2D(float ax, float az, float bx, float bz, const Box& r) {
    float t0 = 0, t1 = 1, dx = bx - ax, dz = bz - az, e = 0.004f;
    float lo[2] = {r.x0 + e, r.z0 + e}, hi[2] = {r.x1 - e, r.z1 - e}, o[2] = {ax, az}, d[2] = {dx, dz};
    for (int k = 0; k < 2; k++) {
        if (fabsf(d[k]) < 1e-9f) { if (o[k] <= lo[k] || o[k] >= hi[k]) return false; continue; }
        float ta = (lo[k] - o[k]) / d[k], tb = (hi[k] - o[k]) / d[k]; if (ta > tb) std::swap(ta, tb);
        t0 = std::max(t0, ta); t1 = std::min(t1, tb); if (t0 >= t1) return false;
    }
    return true;
}
static bool blocked2D(V3 a, V3 b) {
    for (int i : wallIdx) if (segRect2D(a.x, a.z, b.x, b.z, boxes[i])) return true;
    return false;
}
// ---------- uniform grid of boxes (fast collision, rays, light occlusion) ----------
static const float BG = 4.0f;
static const int BGX = 175, BGZ = 175;
static std::vector<int> bgrid[BGX * BGZ];
static std::vector<int> bstamp; static int bstampN = 0;
static void buildBoxGrid() {
    for (auto& c : bgrid) c.clear();
    bstamp.assign(boxes.size(), 0);
    for (size_t i = 0; i < boxes.size(); i++) {
        const Box& b = boxes[i];
        int x0 = clampf(floorf((b.x0 - MX0) / BG), 0, BGX - 1), x1 = clampf(floorf((b.x1 - MX0) / BG), 0, BGX - 1);
        int z0 = clampf(floorf((b.z0 - MZ0) / BG), 0, BGZ - 1), z1 = clampf(floorf((b.z1 - MZ0) / BG), 0, BGZ - 1);
        for (int z = z0; z <= z1; z++) for (int x = x0; x <= x1; x++) bgrid[z * BGX + x].push_back((int)i);
    }
}
template <class F> static void forBoxesIn(float x0, float z0, float x1, float z1, F f) {
    if (++bstampN == 0x7fffffff) { std::fill(bstamp.begin(), bstamp.end(), 0); bstampN = 1; }
    int ix0 = clampf(floorf((x0 - MX0) / BG), 0, BGX - 1), ix1 = clampf(floorf((x1 - MX0) / BG), 0, BGX - 1);
    int iz0 = clampf(floorf((z0 - MZ0) / BG), 0, BGZ - 1), iz1 = clampf(floorf((z1 - MZ0) / BG), 0, BGZ - 1);
    for (int z = iz0; z <= iz1; z++) for (int x = ix0; x <= ix1; x++)
        for (int i : bgrid[z * BGX + x]) if (bstamp[i] != bstampN) { bstamp[i] = bstampN; f(i); }
}
// 0 on the open range, 1 deep in the trees
static float forestness(float x, float z) {
    if (!FOREST_ON) return 0.0f;
    float inside = std::min(std::min(x + 3, 27 - x), std::min(z + 1, 116 - z));
    return 1 - smooth(-7, 1.5f, inside);
}
FI float fogDens(float x, float z) { return lerpf(FOG_RANGE, FOG_FOREST, forestness(x, z)); }
static bool moonBlocked(V3 p) {
    float t = (10.5f - p.y) / MOONDIR.y; if (t <= 0) return false;
    V3 e = p + MOONDIR * t; bool bl = false;
    forBoxesIn(std::min(p.x, e.x), std::min(p.z, e.z), std::max(p.x, e.x), std::max(p.z, e.z), [&](int i) {
        const Box& b = boxes[i]; if (bl || !(b.flags & F_OCC)) return;
        if (p.x > b.x0 && p.x < b.x1 && p.y > b.y0 && p.y < b.y1 && p.z > b.z0 && p.z < b.z1) return;
        if (segBox3D(p, e, b)) bl = true; });
    return bl;
}
static float aoAt(V3 p, V3 n) {
    V3 q = p + n * 0.04f, own = p - n * 0.012f; float dmin = 1.0f;
    if (n.y < 0.7f) dmin = std::min(dmin, q.y);
    forBoxesIn(q.x - 0.6f, q.z - 0.6f, q.x + 0.6f, q.z + 0.6f, [&](int i) {
        const Box& b = boxes[i]; if (!(b.flags & (F_AO | F_STRUCT))) return;
        if (own.x > b.x0 - 0.002f && own.x < b.x1 + 0.002f && own.y > b.y0 - 0.002f && own.y < b.y1 + 0.002f && own.z > b.z0 - 0.002f && own.z < b.z1 + 0.002f) return;
        V3 c = v3(clampf(q.x, b.x0, b.x1), clampf(q.y, b.y0, b.y1), clampf(q.z, b.z0, b.z1));
        if (dot(c - p, n) < -0.005f) return;
        float d = len(q - c); if (d < dmin) dmin = d; });
    return 0.38f + 0.62f * smooth(0.0f, 0.55f, dmin);
}
static std::vector<int> lightOcc[NL];
static void prepLightOcc() {
    for (int k = 0; k < nLights; k++) {
        const Light& L = lights[k]; lightOcc[k].clear();
        forBoxesIn(L.p.x - L.range, L.p.z - L.range, L.p.x + L.range, L.p.z + L.range, [&](int i) {
            const Box& b = boxes[i]; if (!(b.flags & F_OCC)) return;
            if (L.p.x > b.x0 - 0.03f && L.p.x < b.x1 + 0.03f && L.p.y > b.y0 - 0.03f && L.p.y < b.y1 + 0.03f && L.p.z > b.z0 - 0.03f && L.p.z < b.z1 + 0.03f) return;
            lightOcc[k].push_back(i); });
    }
}
// light k at point p with normal n (with soft shadows), before flicker/colour
static float bakeLight(int k, V3 p, V3 n, float ao, int seed) {
    static const V3 jit[4] = {{0.09f, 0.06f, 0.0f}, {-0.07f, -0.05f, 0.08f}, {0.0f, 0.05f, -0.09f}, {0.06f, -0.06f, -0.05f}};
    const Light& L = lights[k];
    V3 d = L.p - p; float dist = len(d);
    if (dist > L.range || dist < 1e-4f) return 0;
    float lam = (dot(n, d * (1.0f / dist)) + 0.1f) / 1.1f; if (lam <= 0) return 0;
    float att = 1.0f / (1.0f + dist * dist * L.fall) * sq(std::max(0.0f, 1 - sq(dist / L.range)));
    V3 sp = p + n * 0.03f; int vis = 0;
    for (int s = 0; s < 2; s++) {
        V3 lp = L.p + jit[(s * 2 + seed) & 3] * (1 + dist * 0.04f); bool bl = false;
        for (int i : lightOcc[k]) { const Box& b = boxes[i]; if (sp.x > b.x0 && sp.x < b.x1 && sp.y > b.y0 && sp.y < b.y1 && sp.z > b.z0 && sp.z < b.z1) continue; if (segBox3D(sp, lp, b)) { bl = true; break; } }
        if (!bl) vis++;
    }
    return LIGHT_GAIN * L.inten * att * lam * (vis / 2.0f) * (0.55f + 0.45f * ao);
}
static void keepTop(const float* li, int n, int keep, uint8_t* id, float* w) {
    for (int j = 0; j < keep; j++) { id[j] = 0; w[j] = 0; }
    for (int k = 0; k < n; k++) {
        float v = li[k]; if (v <= 0.002f) continue;
        for (int j = 0; j < keep; j++) if (v > w[j]) { for (int m = keep - 1; m > j; m--) { w[m] = w[m - 1]; id[m] = id[m - 1]; } w[j] = v; id[j] = (uint8_t)k; break; }
    }
}
static void bakeLighting() {
    prepLightOcc();
    const V3 mj[2] = {v3(0.12f, 0, 0.07f), v3(-0.1f, 0, -0.09f)};
    for (size_t vi = 0; vi < wv.size(); vi++) {
        WVert& w = wv[vi]; V3 p = w.p, n = w.n;
        float ao = aoAt(p, n);
        float mv = 0; float mlam = dot(n, MOONDIR) * 0.85f + 0.15f;
        if (mlam > 0) for (int s = 0; s < 2; s++) if (!moonBlocked(p + n * 0.05f + mj[s])) mv += 0.5f;
        w.amb = AMBIENT * ao * (0.55f + 0.45f * std::max(0.0f, n.y)) + MOON * std::max(0.0f, mlam) * mv * (0.6f + 0.4f * ao);
        float li[NL] = {0};
        for (int k = 0; k < nLights; k++) li[k] = bakeLight(k, p, n, ao, (int)vi);
        keepTop(li, nLights, 3, w.lid, w.lw);
        // steady lamps are summed once here; only one flickering lamp per vertex stays live
        w.sr = w.amb * AMBC.x; w.sg = w.amb * AMBC.y; w.sb = w.amb * AMBC.z; w.fid = 255; w.fw = 0;
        for (int j = 0; j < 3; j++) {
            if (w.lw[j] <= 0) continue; const Light& L = lights[w.lid[j]];
            if (L.type != 0 && w.fid == 255) { w.fid = w.lid[j]; w.fw = w.lw[j]; continue; }
            float k = w.lw[j] * (L.type == 0 ? 0.975f : 0.8f); w.sr += L.col.x * k; w.sg += L.col.y * k; w.sb += L.col.z * k;
        }
        w.fogk = fogDens(p.x, p.z);
        for (const Site& S : sites) {
            float dx = p.x - S.x, dz = p.z - S.z, R = S.r + 14; if (dx * dx + dz * dz > R * R) continue;
            float hh = clampf((p.y - S.h) / 22.0f, 0, 1);
            float wrap = std::max(0.0f, n.x * MOONDIR.x + n.z * MOONDIR.z) ;          // sun side, even when the sun itself is blocked
            float away = std::max(0.0f, -(n.x * MOONDIR.x + n.z * MOONDIR.z));
            float up = std::max(0.0f, n.y);
            float nz = 0.86f + 0.28f * hash2((int)floorf(p.x * 0.6f), (int)floorf(p.y * 0.6f) + 7 * (int)floorf(p.z * 0.6f), 4141);
            float ao2 = (0.62f + 0.38f * smooth(0.0f, 4.0f, p.y - S.h)) * (0.8f + 0.2f * hh);
            float south = std::max(0.0f, -n.z), west = std::max(0.0f, -n.x), north = std::max(0.0f, n.z);
            float sr = 0.30f + 1.1f * wrap + 0.55f * south + 0.18f * west + 0.45f * up, sg = 0.20f + 0.55f * wrap + 0.30f * south + 0.16f * west + 0.42f * up, sb = 0.24f + 0.25f * wrap + 0.22f * south + 0.42f * west + 0.20f * north + 0.50f * up;
            w.sr = (w.sr + sr * 1.1f) * nz * ao2; w.sg = (w.sg + sg * 1.1f) * nz * ao2; w.sb = (w.sb + sb * 1.1f) * nz * ao2; w.fogk *= 1.2f;
            break;
        }
    }
}

// ---------- the ground: a lightmap at 50 cm, drawn each frame with level of detail ----------
static const float GSP = 0.5f; static const int GNX = 1401, GNZ = 1401;
struct GSamp { float amb; float w[2]; uint8_t l[2]; };
static std::vector<GSamp> gsamp;
static std::vector<float> hgrid;
static void initTerrain() { hgrid.resize((size_t)GNX * GNZ); for (int iz = 0; iz < GNZ; iz++) for (int ix = 0; ix < GNX; ix++) hgrid[(size_t)iz * GNX + ix] = terrRaw(MX0 + ix * GSP, MZ0 + iz * GSP); }
FI float terrainH(float x, float z) {
    if (hgrid.empty()) return 0;
    float fx = (x - MX0) / GSP, fz = (z - MZ0) / GSP; if (fx < 0) fx = 0; if (fz < 0) fz = 0; if (fx > GNX - 1.001f) fx = GNX - 1.001f; if (fz > GNZ - 1.001f) fz = GNZ - 1.001f;
    int ix = (int)fx, iz = (int)fz; float tx = fx - ix, tz = fz - iz; const float* h = hgrid.data() + (size_t)iz * GNX + ix;
    return (h[0] * (1 - tx) + h[1] * tx) * (1 - tz) + (h[GNX] * (1 - tx) + h[GNX + 1] * tx) * tz;
}
static V3 terrainN(float x, float z) { float e = 0.8f; return norm(v3(terrainH(x - e, z) - terrainH(x + e, z), 2 * e, terrainH(x, z - e) - terrainH(x, z + e))); }
// does the ground rise between a and b and hide it?
static bool terrainBlocks(V3 a, V3 b) {
    V3 d = b - a; float L = len(d); if (L < 6) return false;
    for (float t = 3; t < L - 2; t += std::max(3.0f, L * 0.04f)) { float k = t / L; if (a.y + d.y * k < terrainH(a.x + d.x * k, a.z + d.z * k) - 0.05f) return true; }
    return false;
}
static bool terrainRay(V3 o, V3 d, float maxT, float& tOut) {
    if (hgrid.empty()) return false;
    if (d.y >= 0 && o.y > 14) return false;
    float t = 0, step = 1.0f;
    if (o.y < terrainH(o.x, o.z)) return false;
    while (t < maxT) {
        float tn = std::min(maxT, t + step); V3 p = o + d * tn;
        if (p.y < terrainH(p.x, p.z)) { float a = t, b = tn; for (int i = 0; i < 7; i++) { float m = (a + b) * 0.5f; V3 pm = o + d * m; if (pm.y < terrainH(pm.x, pm.z)) b = m; else a = m; } tOut = b; return true; }
        t = tn; if (tn >= maxT) break; step = std::min(8.0f, std::max(1.0f, t * 0.03f));
    }
    return false;
}
static bool sunShadowTerrain(float x, float y, float z) {
    for (float t = 3; t < 100; t += 5) { float px = x + MOONDIR.x * t, pz = z + MOONDIR.z * t; if (px < MX0 || px > MX1 || pz < MZ0 || pz > MZ1) break; if (terrainH(px, pz) > y + MOONDIR.y * t + 0.25f) return true; }
    return false;
}
static void bakeGround() {
    gsamp.assign(GNX * GNZ, GSamp());
    std::vector<float> vis(GNX * GNZ), tmp(GNX * GNZ);
    for (int iz = 0; iz < GNZ; iz++) for (int ix = 0; ix < GNX; ix++)
    { float x = MX0 + ix * GSP, z = MZ0 + iz * GSP, h = hgrid[(size_t)iz * GNX + ix]; bool nearR = nearBoxes(x, z);
      vis[iz * GNX + ix] = ((nearR && moonBlocked(v3(x, h + 0.03f, z))) || sunShadowTerrain(x, h + 0.05f, z)) ? 0.0f : 1.0f; }
    for (int pass = 0; pass < 2; pass++) {   // soften the moon shadows
        for (int iz = 0; iz < GNZ; iz++) for (int ix = 0; ix < GNX; ix++) {
            float s = 0, c = 0;
            for (int dz = -1; dz <= 1; dz++) for (int dx = -1; dx <= 1; dx++) { int x = ix + dx, z = iz + dz; if (x < 0 || z < 0 || x >= GNX || z >= GNZ) continue; float wgt = (dx || dz) ? 1.0f : 2.0f; s += vis[z * GNX + x] * wgt; c += wgt; }
            tmp[iz * GNX + ix] = s / c;
        }
        vis.swap(tmp);
    }
    for (int iz = 0; iz < GNZ; iz++) for (int ix = 0; ix < GNX; ix++) {
        float px_ = MX0 + ix * GSP, pz_ = MZ0 + iz * GSP; V3 p = v3(px_, hgrid[(size_t)iz * GNX + ix], pz_), n = terrainN(px_, pz_);
        GSamp& g = gsamp[iz * GNX + ix];
        bool nearR = nearBoxes(px_, pz_);
        float ao = nearR ? aoAt(p, n) : 1.0f;
        g.amb = AMBIENT * ao + MOON * std::max(0.0f, dot(n, MOONDIR)) * vis[iz * GNX + ix] * (0.6f + 0.4f * ao);
        float li[NL] = {0};
        if (nearR) for (int k = 0; k < nLights; k++) li[k] = bakeLight(k, p, n, ao, ix * 3 + iz);
        keepTop(li, nLights, 2, g.l, g.w);
    }
}
FI const GSamp& gsAt(int ix, int iz) { ix = std::max(0, std::min(GNX - 1, ix)); iz = std::max(0, std::min(GNZ - 1, iz)); return gsamp[iz * GNX + ix]; }
// moonlight reaching a point on the ground (used to light moving things)
static float groundAmb(float x, float z) {
    float fx = (x - MX0) / GSP, fz = (z - MZ0) / GSP; int ix = (int)floorf(fx), iz = (int)floorf(fz); float tx = fx - ix, tz = fz - iz;
    return lerpf(lerpf(gsAt(ix, iz).amb, gsAt(ix + 1, iz).amb, tx), lerpf(gsAt(ix, iz + 1).amb, gsAt(ix + 1, iz + 1).amb, tx), tz);
}


// ===================================================================
//  6. CAMERA + RENDER CORE (painter's algorithm on the GPU)
// ===================================================================
static V3 camPos, camR, camU, camF;
static float yaw = 0, pitch = 0;
static bool flashOn = false;
static V3 flashPos, flashDir;
static float muzzleT = 0;
static bool gCarryOn = false; static V3 gCarryPos;   // where the hand holds the shell / round it is feeding
static V3 muzzleW;
static V3 lcol[NL];

struct CV { float x, y, z, u, v, r, g, b, a; };
struct OutTri { Vtx v[3]; float key; int mode; };
static std::vector<OutTri> L0, L1, L2, LG;
static float NEARZ = 0.05f;

FI V3 toView(V3 p) { V3 d = p - camPos; return v3(dot(d, camR), dot(d, camU), dot(d, camF)); }
FI V3 dirToView(V3 d) { return v3(dot(d, camR), dot(d, camU), dot(d, camF)); }
FI V3 viewToWorld(V3 v) { return camPos + camR * v.x + camU * v.y + camF * v.z; }
FI Uint8 c8(float x) { return (Uint8)(clampf(x, 0, 1) * 255.0f + 0.5f); }
FI CV mkcv(V3 v, float u, float tv, float r, float g, float b, float a) { CV c = {v.x, v.y, v.z, u, tv, r, g, b, a}; return c; }
FI CV lerpCV(const CV& a, const CV& b, float t) {
    CV c = {lerpf(a.x, b.x, t), lerpf(a.y, b.y, t), lerpf(a.z, b.z, t), lerpf(a.u, b.u, t), lerpf(a.v, b.v, t), lerpf(a.r, b.r, t), lerpf(a.g, b.g, t), lerpf(a.b, b.b, t), lerpf(a.a, b.a, t)};
    return c;
}
static void emit(std::vector<OutTri>& out, const CV& a, const CV& b, const CV& c, int mode, float bias) {
    CV poly[4]; int n = 0; const CV* in[3] = {&a, &b, &c};
    for (int i = 0; i < 3; i++) {
        const CV& p = *in[i]; const CV& q = *in[(i + 1) % 3];
        bool pi = p.z >= NEARZ, qi = q.z >= NEARZ;
        if (pi) poly[n++] = p;
        if (pi != qi) poly[n++] = lerpCV(p, q, (NEARZ - p.z) / (q.z - p.z));
    }
    if (n < 3) return;
    Vtx vv[4]; float mnx = 1e9f, mxx = -1e9f, mny = 1e9f, mxy = -1e9f, dsum = 0, dmin = 1e9f;
    for (int i = 0; i < n; i++) {
        const CV& p = poly[i]; float iz = 1.0f / p.z;
        vv[i].position.x = W * 0.5f + p.x * FOC * iz; vv[i].position.y = H * 0.5f - p.y * FOC * iz;
        { float lum = p.r * 0.3f + p.g * 0.59f + p.b * 0.11f, k = GRADE_SAT;
          float r = lum + (p.r - lum) * k, g = lum + (p.g - lum) * k, b = lum + (p.b - lum) * k;
          r = r * (1 + r * 0.25f) - 0.006f; g = g * (1 + g * 0.25f) - 0.006f; b = b * (1 + b * 0.25f) - 0.004f;
          vv[i].color.r = c8(r); vv[i].color.g = c8(g); vv[i].color.b = c8(b); vv[i].color.a = c8(p.a); }
        vv[i].tex_coord.x = p.u; vv[i].tex_coord.y = p.v;
        mnx = std::min(mnx, vv[i].position.x); mxx = std::max(mxx, vv[i].position.x);
        mny = std::min(mny, vv[i].position.y); mxy = std::max(mxy, vv[i].position.y);
        float d = sqrtf(p.x * p.x + p.y * p.y + p.z * p.z); dsum += d; dmin = std::min(dmin, d);
    }
    if (mxx < 0 || mnx > W || mxy < 0 || mny > H) return;
    OutTri t; t.key = dsum / n * 0.6f + dmin * 0.4f + bias; t.mode = mode;
    t.v[0] = vv[0]; t.v[1] = vv[1]; t.v[2] = vv[2]; out.push_back(t);
    if (n == 4) { t.v[1] = vv[2]; t.v[2] = vv[3]; out.push_back(t); }
}
// per-vertex projection, shared by every triangle that uses the vertex (most triangles never need clipping)
struct PV { Vtx v; float d, z; };
FI void projectPV(const CV& p, float d, PV& o) {
    o.z = p.z; o.d = d;
    if (p.z < NEARZ) return;
    float iz = 1.0f / p.z;
    o.v.position.x = W * 0.5f + p.x * FOC * iz; o.v.position.y = H * 0.5f - p.y * FOC * iz;
    float lum = p.r * 0.3f + p.g * 0.59f + p.b * 0.11f, k = GRADE_SAT;
    float r = lum + (p.r - lum) * k, g = lum + (p.g - lum) * k, b = lum + (p.b - lum) * k;
    r = r * (1 + r * 0.25f) - 0.006f; g = g * (1 + g * 0.25f) - 0.006f; b = b * (1 + b * 0.25f) - 0.004f;
    o.v.color.r = c8(r); o.v.color.g = c8(g); o.v.color.b = c8(b); o.v.color.a = c8(p.a);
    o.v.tex_coord.x = p.u; o.v.tex_coord.y = p.v;
}
FI void emitPV(std::vector<OutTri>& out, const PV& a, const PV& b, const PV& c, const CV& ca, const CV& cb, const CV& cc, int mode, float bias) {
    if (a.z < NEARZ || b.z < NEARZ || c.z < NEARZ) { emit(out, ca, cb, cc, mode, bias); return; }
    float ax = a.v.position.x, bx = b.v.position.x, cx = c.v.position.x, ay = a.v.position.y, by = b.v.position.y, cy = c.v.position.y;
    if ((ax < 0 && bx < 0 && cx < 0) || (ax > W && bx > W && cx > W) || (ay < 0 && by < 0 && cy < 0) || (ay > H && by > H && cy > H)) return;
    OutTri t; float mn = a.d < b.d ? a.d : b.d; if (c.d < mn) mn = c.d;
    t.key = (a.d + b.d + c.d) * 0.2f + mn * 0.4f + bias; t.mode = mode; t.v[0] = a.v; t.v[1] = b.v; t.v[2] = c.v;
    out.push_back(t);
}
static std::vector<Vtx> vbuf;
static void flushList(std::vector<OutTri>& L) {
    size_t i = 0;
    while (i < L.size()) {
        int m = L[i].mode; vbuf.clear();
        while (i < L.size() && L[i].mode == m) { vbuf.push_back(L[i].v[0]); vbuf.push_back(L[i].v[1]); vbuf.push_back(L[i].v[2]); i++; }
        SDL_SetTextureBlendMode(atlas, m == 1 ? SDL_BLENDMODE_ADD : SDL_BLENDMODE_BLEND);
        drawTris(atlas, vbuf.data(), (int)vbuf.size());
    }
    SDL_SetTextureBlendMode(atlas, SDL_BLENDMODE_BLEND);
}
// painter's sort on small (key, index) pairs instead of moving whole triangles around
struct KI { float k; int i; };
static std::vector<KI> sortKeys;
static float sortScale = 150.0f, sortOff = 5.0f;   // depth-key resolution: the world needs range, the gun in your hands needs sub-millimetre precision
static void sortFlush(std::vector<OutTri>& L) {
    // two-pass radix sort on 16-bit depth keys (about 7 mm steps): linear time, no comparisons
    static std::vector<uint16_t> rk; static std::vector<int> ra, rb;
    size_t n = L.size(); rk.resize(n); ra.resize(n); rb.resize(n); sortKeys.resize(n);
    const OutTri* Lp = L.data(); uint16_t* K = rk.data(); int* A = ra.data(); int* B = rb.data();
    for (size_t i = 0; i < n; i++) { float k = (Lp[i].key + sortOff) * sortScale; K[i] = (uint16_t)(k < 0 ? 0 : (k > 65535 ? 65535 : k)); }
    int cnt[256];
    memset(cnt, 0, sizeof cnt); for (size_t i = 0; i < n; i++) cnt[K[i] & 255]++;
    for (int j = 1; j < 256; j++) cnt[j] += cnt[j - 1];
    for (size_t i = n; i-- > 0;) B[--cnt[K[i] & 255]] = (int)i;
    memset(cnt, 0, sizeof cnt); for (size_t i = 0; i < n; i++) cnt[K[i] >> 8]++;
    for (int j = 1; j < 256; j++) cnt[j] += cnt[j - 1];
    for (size_t i = n; i-- > 0;) { int id = B[i]; A[--cnt[K[id] >> 8]] = id; }
    KI* S = sortKeys.data();
    for (size_t i = 0; i < n; i++) { S[i].i = A[n - 1 - i]; S[i].k = 0; }   // far to near
    size_t i = 0;
    while (i < sortKeys.size()) {
        int m = L[sortKeys[i].i].mode; vbuf.clear();
        while (i < sortKeys.size() && L[sortKeys[i].i].mode == m) { const OutTri& t = L[sortKeys[i].i]; vbuf.push_back(t.v[0]); vbuf.push_back(t.v[1]); vbuf.push_back(t.v[2]); i++; }
        SDL_SetTextureBlendMode(atlas, m == 1 ? SDL_BLENDMODE_ADD : SDL_BLENDMODE_BLEND);
        drawTris(atlas, vbuf.data(), (int)vbuf.size());
    }
    SDL_SetTextureBlendMode(atlas, SDL_BLENDMODE_BLEND);
}

// ---------- ray-traced flashlight shadows ----------
// a small depth map in the flashlight's own view, filled by real rays against the world boxes and the zombies;
// every lit point compares its distance with it (4-tap filtered, so edges come out soft)
static const int FSN = 24; static const float FSR = 1.2f;   // 24x24 rays over +-1.2 tan (about 50 degrees)
static float fsDepth[FSN * FSN]; static bool fsReady = false; static V3 fsR, fsU, fsF, fsO;
FI float flashShadow(V3 d, float dist) {
    float z = dot(d, fsF); if (z < 0.05f) return 1;
    float iz = 1.0f / z, u = (dot(d, fsR) * iz / FSR * 0.5f + 0.5f) * FSN - 0.5f, v = (dot(d, fsU) * iz / FSR * 0.5f + 0.5f) * FSN - 0.5f;
    if (u < 0 || v < 0 || u >= FSN - 1 || v >= FSN - 1) return 1;
    int x = (int)u, y = (int)v; float fx = u - x, fy = v - y; const float* D = fsDepth + y * FSN + x;
    float b = 0.3f + dist * 0.06f;
    float s00 = dist < D[0] + b, s10 = dist < D[1] + b, s01 = dist < D[FSN] + b, s11 = dist < D[FSN + 1] + b;
    return (s00 * (1 - fx) + s10 * fx) * (1 - fy) + (s01 * (1 - fx) + s11 * fx) * fy;
}
// moving lights: flashlight + muzzle flash (added on top of the baked light)
FI void dynLight(V3 p, V3 n, float& r, float& g, float& b) {
    if (flashOn) {
        V3 d = p - flashPos; float d2 = dot(d, d), dist = sqrtf(d2) + 1e-4f; V3 dn = d * (1.0f / dist);
        float c = dot(dn, flashDir);
        if (c > 0.55f) {
            float spot = smooth(0.84f, 0.97f, c) * 0.85f + smooth(0.55f, 0.9f, c) * 0.3f;
            float lam = -dot(n, dn) * 0.85f + 0.15f;
            if (lam > 0) { float k = 2.3f * spot * lam / (1 + d2 * 0.05f); if (fsReady) k *= 0.1f + 0.9f * flashShadow(p - fsO, dist); r += k; g += k * 0.95f; b += k * 0.86f; }
        }
    }
    if (muzzleT > 0) {
        V3 d = p - muzzleW; float d2 = dot(d, d) + 0.02f; V3 dn = d * (1.0f / sqrtf(d2));
        float lam = -dot(n, dn) * 0.8f + 0.2f;
        if (lam > 0) { float k = muzzleT * 4.0f * lam / (1 + d2 * 1.2f); r += k; g += k * 0.68f; b += k * 0.34f; }
    }
}
// light at any point (for moving objects): baked lights with simple wall occlusion
static V3 lightAt(V3 p, V3 n, bool withDyn = true) {
    float mvis = clampf((groundAmb(p.x, p.z) - AMBIENT * 0.7f) / (MOON * MOONDIR.y * 0.85f), 0, 1);
    if (p.y > 3.3f) mvis = 1;
    V3 c = AMBC * (AMBIENT * (0.6f + 0.4f * std::max(0.0f, n.y)) + MOON * std::max(0.0f, dot(n, MOONDIR) * 0.85f + 0.15f) * mvis);
    for (int k = 0; k < nLights; k++) {
        const Light& L = lights[k];
        V3 d = L.p - p; float dist = len(d); if (dist > L.range || dist < 1e-4f) continue;
        float lam = (dot(n, d * (1.0f / dist)) + 0.3f) / 1.3f; if (lam <= 0) continue;
        if (blocked2D(p, L.p)) continue;
        float att = 1.0f / (1.0f + dist * dist * L.fall) * sq(std::max(0.0f, 1 - sq(dist / L.range)));
        c = c + lcol[k] * (LIGHT_GAIN * L.inten * att * lam * 0.85f);
    }
    if (withDyn) { float r = 0, g = 0, b = 0; dynLight(p, n, r, g, b); c = c + v3(r, g, b); }
    return c;
}
static float camFog = 0.001f;   // the camera's share of the haze (set each frame)
FI float fogAt(float dist, float dens) { return 1.0f / (1.0f + dist * dist * dens); }
FI float fogDensAt(V3 p) { return fogDens(p.x, p.z) * 0.6f + camFog * 0.4f; }

// emit a world-space quad with flat light (used by doors, pickups, decals...)
static void emitQuadW(V3 a, V3 b, V3 c, V3 d, int tile, float u0, float v0, float u1, float v1, V3 col, float alpha, int mode, float bias,
                      V3 n, bool dyn, std::vector<OutTri>* out = nullptr) {
    V3 P[4] = {a, b, c, d}; float U[4] = {u0, u1, u1, u0}, Vv[4] = {v0, v0, v1, v1};
    CV cv[4];
    for (int i = 0; i < 4; i++) {
        V3 vp = toView(P[i]); float r = col.x, g = col.y, bb = col.z;
        if (dyn) { float dr = 0, dg = 0, db = 0; dynLight(P[i], n, dr, dg, db); r += dr * 0.8f; g += dg * 0.8f; bb += db * 0.8f; }
        float f = fogAt(len(vp), fogDensAt(P[i])), fo = mode == 1 ? 0.0f : 1 - f;
        cv[i] = mkcv(vp, atU(tile, U[i]), atV(tile, Vv[i]), r * f + FOGC.x * fo, g * f + FOGC.y * fo, bb * f + FOGC.z * fo, alpha);
    }
    std::vector<OutTri>& o = out ? *out : L2;
    emit(o, cv[0], cv[1], cv[2], mode, bias); emit(o, cv[0], cv[2], cv[3], mode, bias);
}
static void emitSprite(V3 worldP, float size, int tile, V3 col, float alpha, int mode, float bias, float rot = 0) {
    V3 c = toView(worldP); if (c.z < 0.05f) return;
    float cs = cosf(rot) * size, sn = sinf(rot) * size;
    V3 ax = v3(cs, sn, 0), ay = v3(-sn, cs, 0);
    CV q[4] = {mkcv(c - ax - ay, atU(tile, 0), atV(tile, 1), col.x, col.y, col.z, alpha), mkcv(c + ax - ay, atU(tile, 1), atV(tile, 1), col.x, col.y, col.z, alpha),
               mkcv(c + ax + ay, atU(tile, 1), atV(tile, 0), col.x, col.y, col.z, alpha), mkcv(c - ax + ay, atU(tile, 0), atV(tile, 0), col.x, col.y, col.z, alpha)};
    emit(L2, q[0], q[1], q[2], mode, bias); emit(L2, q[0], q[2], q[3], mode, bias);
}
// a lit box (oriented) emitted per face, for moving things
static void emitOBoxDyn(V3 c, V3 ax, V3 ay, V3 az, float hx, float hy, float hz, int tileSide, int tileTop, V3 tint, float bias, int stretchTop = 1) {
    struct F { V3 n, e1, e2; float hn, h1, h2; int tile; };
    F f[6] = {{ax, az, -ay, hx, hz, hy, tileSide}, {-ax, -az, -ay, hx, hz, hy, tileSide}, {ay, ax, az, hy, hx, hz, tileTop},
              {-ay, ax, -az, hy, hx, hz, tileSide}, {az, -ax, -ay, hz, hx, hy, tileSide}, {-az, ax, -ay, hz, hx, hy, tileSide}};
    (void)stretchTop;
    for (int i = 0; i < 6; i++) {
        V3 o = c + f[i].n * f[i].hn;
        if (dot(f[i].n, camPos - o) <= 0) continue;
        V3 lc = mulv(lightAt(o + f[i].n * 0.05f, f[i].n, false), tint);
        V3 A = o - f[i].e1 * f[i].h1 - f[i].e2 * f[i].h2, B = o + f[i].e1 * f[i].h1 - f[i].e2 * f[i].h2;
        V3 C = o + f[i].e1 * f[i].h1 + f[i].e2 * f[i].h2, D = o - f[i].e1 * f[i].h1 + f[i].e2 * f[i].h2;
        emitQuadW(A, B, C, D, f[i].tile, 0, 0, 1, 1, lc, 1, 0, bias, f[i].n, true);
    }
}

// ===================================================================
//  7. THE REVOLVER - stainless .50 six-shooter, built from math
// ===================================================================
enum { GM_STEEL, GM_DARK, GM_RUBBER, GM_BRASS, GM_COPPER, GM_RED, GM_BLACK, GM_SATIN, GM_PARK, GM_POLY, GM_HULL, GM_GLASS, GM_ALU, GM_GLOVE, GM_SLEEVE, GM_NIT, GM_FRAME, GM_WOOD, GM_BLUE, GM_WALNUT, GM_CASE, GM_OD, GM_FDE, GM_CERA, GM_GMET, GM_COUNT };
enum { GP_FRAME, GP_CYL, GP_CRANE, GP_HAMMER, GP_TRIGGER, GP_ROUND,
       GP_M4, GP_M4MAG, GP_M4CH, GP_SG, GP_SGPUMP, GP_SGSHELL, GP_SN, GP_SNBOLT, GP_SNMAG, GP_HANDR, GP_HANDL,
       GP_GLOCK, GP_GLSLIDE, GP_GLBARREL, GP_GLMAG, GP_DEAGLE, GP_DESLIDE, GP_DEMAG, GP_M24, GP_M24BOLT, GP_M24ROUND, GP_PT, GP_PTSLIDE, GP_PTMAG, GP_PTHAM, GP_PTTRIG,
       GP_SWFRAME, GP_SWCYL, GP_SWCRANE, GP_SWHAM, GP_SWTRIG, GP_SWROUND, GP_COUNT };
struct GVert { V3 p, n; float u, v; uint8_t mat; int8_t ch; uint8_t kind; bool uvFixed; uint8_t ao; };   // ao: baked ray-traced occlusion
struct GTri { int a, b, c; float bias; bool ownUV; float uv[6]; };
struct GPart { std::vector<GVert> v; std::vector<GTri> t; };
static GPart gp[GP_COUNT];
static GPart* GPc = &gp[0];
static const float CY = -0.0125f, CRAD = 0.0125f, CYL_R = 0.0205f, CYL_Z0 = -0.0345f, CYL_Z1 = 0.035f;
static const V3 SWING_PIVOT = {-0.0068f, -0.0300f, 0};

static int gV(V3 p, V3 n, int mat, float u = -1, float v = -1, int ch = -1, int kind = 0) {
    GVert g; g.p = p; g.n = n; g.mat = (uint8_t)mat; g.ch = (int8_t)ch; g.kind = (uint8_t)kind; g.ao = 255;
    if (u < 0) { g.u = atU(T_WHITE, 0.5f); g.v = atV(T_WHITE, 0.5f); g.uvFixed = false; } else { g.u = u; g.v = v; g.uvFixed = true; }
    GPc->v.push_back(g); return (int)GPc->v.size() - 1;
}
static int matTile(int mat) {
    switch (mat) {
        case GM_STEEL: case GM_SATIN: case GM_BRASS: case GM_COPPER: return T_GSTEEL;
        case GM_PARK: case GM_ALU: case GM_BLACK: case GM_NIT: return T_GMETAL;
        case GM_POLY: case GM_HULL: case GM_RUBBER: case GM_FRAME: case GM_OD: case GM_FDE: return T_GPOLY;
        case GM_CERA: case GM_GMET: return T_GMETAL;
        case GM_GLOVE: case GM_SLEEVE: return T_GLEATHER;
        case GM_WOOD: return T_GWOOD;
        case GM_WALNUT: return T_GWALNUT;
        case GM_BLUE: case GM_CASE: return T_GSTEEL;
    }
    return T_WHITE;
}
// every triangle gets its own little patch of texture (planar, ~6 cm per tile, random offset)
static void gT(int a, int b, int c, float bias = 0) {
    GTri t; t.a = a; t.b = b; t.c = c; t.bias = bias; t.ownUV = false;
    const GVert& A = GPc->v[a]; const GVert& B = GPc->v[b]; const GVert& C = GPc->v[c];
    int tile = matTile(A.mat);
    if (!A.uvFixed && tile != T_WHITE) {
        V3 n = cross(B.p - A.p, C.p - A.p); float ax = fabsf(n.x), ay = fabsf(n.y), az = fabsf(n.z);
        V3 P[3] = {A.p, B.p, C.p}; float U[3], Vv[3];
        for (int i = 0; i < 3; i++) {
            if (ax >= ay && ax >= az) { U[i] = P[i].z; Vv[i] = P[i].y; }
            else if (ay >= az) { U[i] = P[i].z; Vv[i] = P[i].x; }
            else { U[i] = P[i].x; Vv[i] = P[i].y; }
        }
        float u0 = std::min(U[0], std::min(U[1], U[2])), v0 = std::min(Vv[0], std::min(Vv[1], Vv[2]));
        float ext = std::max(std::max(U[0], std::max(U[1], U[2])) - u0, std::max(Vv[0], std::max(Vv[1], Vv[2])) - v0);
        float sc = 1.0f / std::max(0.06f, ext);
        float ou = hash2(a, b, 501) * std::max(0.0f, 1 - (std::max(U[0], std::max(U[1], U[2])) - u0) * sc);
        float ov = hash2(b, c, 502) * std::max(0.0f, 1 - (std::max(Vv[0], std::max(Vv[1], Vv[2])) - v0) * sc);
        for (int i = 0; i < 3; i++) { t.uv[i * 2] = atU(tile, (U[i] - u0) * sc + ou); t.uv[i * 2 + 1] = atV(tile, (Vv[i] - v0) * sc + ov); }
        t.ownUV = true;
    }
    GPc->t.push_back(t);
}
static int gQuadMax = 6;   // polished steel needs fine faces; matte black guns don't
static void gQuad(V3 a, V3 b, V3 c, V3 d, V3 n, int mat, float bias = 0) {
    // split big flat faces so the reflections can slide across them
    int nu = std::max(1, std::min(gQuadMax, (int)(len(b - a) / 0.007f))), nv = std::max(1, std::min(gQuadMax, (int)(len(d - a) / 0.007f)));
    std::vector<int> I((nu + 1) * (nv + 1));
    for (int j = 0; j <= nv; j++) for (int i = 0; i <= nu; i++) {
        float u = (float)i / nu, v = (float)j / nv;
        V3 p = lerp3(lerp3(a, b, u), lerp3(d, c, u), v);
        I[j * (nu + 1) + i] = gV(p, n, mat);
    }
    for (int j = 0; j < nv; j++) for (int i = 0; i < nu; i++) {
        int p0 = I[j * (nu + 1) + i], p1 = I[j * (nu + 1) + i + 1], p2 = I[(j + 1) * (nu + 1) + i + 1], p3 = I[(j + 1) * (nu + 1) + i];
        gT(p0, p1, p2, bias); gT(p0, p2, p3, bias);
    }
}
static void gBox(float x0, float y0, float z0, float x1, float y1, float z1, int mat, int segz = 1, float bias = 0) {
    for (int s = 0; s < segz; s++) {
        float za = lerpf(z0, z1, (float)s / segz), zb = lerpf(z0, z1, (float)(s + 1) / segz);
        gQuad(v3(x1, y0, za), v3(x1, y0, zb), v3(x1, y1, zb), v3(x1, y1, za), v3(1, 0, 0), mat, bias);
        gQuad(v3(x0, y0, zb), v3(x0, y0, za), v3(x0, y1, za), v3(x0, y1, zb), v3(-1, 0, 0), mat, bias);
        gQuad(v3(x0, y1, za), v3(x1, y1, za), v3(x1, y1, zb), v3(x0, y1, zb), v3(0, 1, 0), mat, bias);
        gQuad(v3(x0, y0, zb), v3(x1, y0, zb), v3(x1, y0, za), v3(x0, y0, za), v3(0, -1, 0), mat, bias);
    }
    gQuad(v3(x0, y0, z1), v3(x1, y0, z1), v3(x1, y1, z1), v3(x0, y1, z1), v3(0, 0, 1), mat, bias);
    gQuad(v3(x1, y0, z0), v3(x0, y0, z0), v3(x0, y1, z0), v3(x1, y1, z0), v3(0, 0, -1), mat, bias);
}
static void gOBox(V3 c, V3 ax, V3 ay, V3 az, float hx, float hy, float hz, int mat, float bias = 0) {
    V3 P[8]; for (int i = 0; i < 8; i++) P[i] = c + ax * ((i & 1) ? hx : -hx) + ay * ((i & 2) ? hy : -hy) + az * ((i & 4) ? hz : -hz);
    int F[6][4] = {{1, 3, 7, 5}, {0, 4, 6, 2}, {2, 6, 7, 3}, {0, 1, 5, 4}, {4, 5, 7, 6}, {0, 2, 3, 1}};
    V3 N[6] = {ax, -ax, ay, -ay, az, -az};
    for (int f = 0; f < 6; f++) gQuad(P[F[f][0]], P[F[f][1]], P[F[f][2]], P[F[f][3]], N[f], mat, bias);
}
// grid of points (rows i, columns j). normals from neighbours, pointing away from each row's centre
static void gGrid(const std::vector<std::vector<V3>>& P, bool wrap, int mat, bool quadUV = false, int tile = T_WHITE, float bias = 0) {
    int R = (int)P.size(), C = (int)P[0].size();
    std::vector<std::vector<V3>> N(R, std::vector<V3>(C));
    for (int i = 0; i < R; i++) {
        V3 cen = v3(0, 0, 0); for (int j = 0; j < C; j++) cen = cen + P[i][j]; cen = cen * (1.0f / C);
        for (int j = 0; j < C; j++) {
            int jp = j + 1, jm = j - 1;
            if (wrap) { jp %= C; jm = (jm + C) % C; } else { jp = std::min(jp, C - 1); jm = std::max(jm, 0); }
            int ip = std::min(i + 1, R - 1), im = std::max(i - 1, 0);
            V3 dj = P[i][jp] - P[i][jm], di = P[ip][j] - P[im][j];
            V3 n = norm(cross(dj, di));
            if (dot(n, P[i][j] - cen) < 0) n = -n;
            N[i][j] = n;
        }
    }
    int cols = wrap ? C : C - 1;
    if (!quadUV) {
        std::vector<std::vector<int>> I(R, std::vector<int>(C));
        for (int i = 0; i < R; i++) for (int j = 0; j < C; j++) I[i][j] = gV(P[i][j], N[i][j], mat);
        for (int i = 0; i + 1 < R; i++) for (int j = 0; j < cols; j++) {
            int j2 = (j + 1) % C; gT(I[i][j], I[i + 1][j], I[i + 1][j2], bias); gT(I[i][j], I[i + 1][j2], I[i][j2], bias);
        }
    } else {
        for (int i = 0; i + 1 < R; i++) for (int j = 0; j < cols; j++) {
            int j2 = (j + 1) % C;
            int a = gV(P[i][j], N[i][j], mat, atU(tile, 0), atV(tile, 0)), b = gV(P[i + 1][j], N[i + 1][j], mat, atU(tile, 0), atV(tile, 1));
            int c = gV(P[i + 1][j2], N[i + 1][j2], mat, atU(tile, 1), atV(tile, 1)), d = gV(P[i][j2], N[i][j2], mat, atU(tile, 1), atV(tile, 0));
            gT(a, b, c, bias); gT(a, c, d, bias);
        }
    }
}
static int gPrimDepth = 0;
FI int gSmoothN(int n) { return n >= 8 ? std::min(40, n + n / 2 + (n & 1)) : n; }   // rounder round things
static void gDisc(V3 c, V3 n, float r, int segN, int mat, float bias, int ch = -1, int kind = 0, float dome = 0, float star = 0) {
    if (!gPrimDepth && ch < 0 && star == 0) segN = gSmoothN(segN);
    V3 t1 = norm(fabsf(n.y) < 0.9f ? cross(n, v3(0, 1, 0)) : cross(n, v3(1, 0, 0))), t2 = cross(n, t1);
    int ci = gV(c, n, mat, -1, -1, ch, kind);
    std::vector<int> ring;
    for (int i = 0; i < segN; i++) {
        float a = 2 * PI * i / segN, rr = r * ((star > 0 && (i & 1)) ? (1 - star) : 1);
        V3 dir = t1 * cosf(a) + t2 * sinf(a);
        V3 nn = dome > 0 ? norm(n + dir * dome) : n;
        ring.push_back(gV(c + dir * rr, nn, mat, -1, -1, ch, kind));
    }
    for (int i = 0; i < segN; i++) gT(ci, ring[i], ring[(i + 1) % segN], bias);
}
static void gCylZ(float cx, float cy, float r, float z0, float z1, int segN, int mat, bool capF, bool capB, int zsegs = 1) {
    segN = gSmoothN(segN); gPrimDepth++; struct G_ { ~G_() { gPrimDepth--; } } g_;
    std::vector<std::vector<V3>> P;
    for (int i = 0; i <= zsegs; i++) {
        std::vector<V3> row; float z = lerpf(z0, z1, (float)i / zsegs);
        for (int j = 0; j < segN; j++) { float a = 2 * PI * j / segN; row.push_back(v3(cx + r * cosf(a), cy + r * sinf(a), z)); }
        P.push_back(row);
    }
    gGrid(P, true, mat);
    if (capF) gDisc(v3(cx, cy, z1), v3(0, 0, 1), r, segN, mat, 0);
    if (capB) gDisc(v3(cx, cy, z0), v3(0, 0, -1), r, segN, mat, 0);
}
// extrude a CCW (x,y) profile along z. repeated points make sharp corners
static void gExtrudeZ(const std::vector<float>& px, const std::vector<float>& py, float z0, float z1, int zs, int mat, bool capF) {
    int n = (int)px.size();
    std::vector<V3> nrm(n);
    for (int j = 0; j < n; j++) {
        int jp = (j + 1) % n, jm = (j + n - 1) % n;
        float ex1 = px[j] - px[jm], ey1 = py[j] - py[jm], ex2 = px[jp] - px[j], ey2 = py[jp] - py[j];
        V3 s = v3(0, 0, 0);
        if (ex1 * ex1 + ey1 * ey1 > 1e-12f) s = s + norm(v3(ey1, -ex1, 0));
        if (ex2 * ex2 + ey2 * ey2 > 1e-12f) s = s + norm(v3(ey2, -ex2, 0));
        nrm[j] = norm(s);
    }
    for (int i = 0; i < zs; i++) {
        float za = lerpf(z0, z1, (float)i / zs), zb = lerpf(z0, z1, (float)(i + 1) / zs);
        for (int j = 0; j < n; j++) {
            int jp = (j + 1) % n;
            if (sq(px[jp] - px[j]) + sq(py[jp] - py[j]) < 1e-12f) continue;
            int a = gV(v3(px[j], py[j], za), nrm[j], mat), b = gV(v3(px[jp], py[jp], za), nrm[jp], mat);
            int c = gV(v3(px[jp], py[jp], zb), nrm[jp], mat), d = gV(v3(px[j], py[j], zb), nrm[j], mat);
            gT(a, b, c); gT(a, c, d);
        }
    }
    if (capF) {
        float cx = 0, cy = 0; for (int j = 0; j < n; j++) { cx += px[j]; cy += py[j]; } cx /= n; cy /= n;
        int ci = gV(v3(cx, cy, z1), v3(0, 0, 1), mat);
        for (int j = 0; j < n; j++) { int jp = (j + 1) % n; gT(ci, gV(v3(px[j], py[j], z1), v3(0, 0, 1), mat), gV(v3(px[jp], py[jp], z1), v3(0, 0, 1), mat)); }
    }
}
// side-view (z,y) polygon pushed out along x - for the frame
static void gExtrudeX(const std::vector<float>& pz, const std::vector<float>& py, float x0, float x1, int mat) {
    int n = (int)pz.size(); float cz = 0, cy = 0; for (int j = 0; j < n; j++) { cz += pz[j]; cy += py[j]; } cz /= n; cy /= n;
    for (int s = 0; s < 2; s++) {
        float x = s ? x1 : x0; V3 nn = v3(s ? 1.0f : -1.0f, 0, 0);
        int ci = gV(v3(x, cy, cz), nn, mat);
        const int RG = 4;
        std::vector<int> prev(n, ci);
        for (int r = 1; r <= RG; r++) {
            float k = (float)r / RG; std::vector<int> cur(n);
            for (int j = 0; j < n; j++) cur[j] = gV(v3(x, cy + (py[j] - cy) * k, cz + (pz[j] - cz) * k), nn, mat);
            for (int j = 0; j < n; j++) {
                int jp = (j + 1) % n;
                if (r == 1) gT(ci, cur[j], cur[jp]); else { gT(prev[j], cur[j], cur[jp]); gT(prev[j], cur[jp], prev[jp]); }
            }
            prev = cur;
        }
    }
    for (int j = 0; j < n; j++) {
        int jp = (j + 1) % n; float dz = pz[jp] - pz[j], dy = py[jp] - py[j];
        V3 nn = norm(v3(0, dz, -dy)); V3 mid = v3(0, (py[j] + py[jp]) * 0.5f - cy, (pz[j] + pz[jp]) * 0.5f - cz);
        if (dot(nn, mid) < 0) nn = -nn;
        gQuad(v3(x0, py[j], pz[j]), v3(x1, py[j], pz[j]), v3(x1, py[jp], pz[jp]), v3(x0, py[jp], pz[jp]), nn, mat);
    }
}
// rectangular tube swept along a (y,z) path (trigger guard, trigger)
static void gTube(const std::vector<V3>& path, float hw, float th, int mat, V3 centre) {
    int n = (int)path.size(); std::vector<V3> outN(n);
    for (int i = 0; i < n; i++) {
        V3 t = norm(path[std::min(i + 1, n - 1)] - path[std::max(i - 1, 0)]);
        V3 nn = norm(cross(t, v3(1, 0, 0)));
        if (dot(nn, path[i] - centre) < 0) nn = -nn;
        outN[i] = nn;
    }
    for (int i = 0; i + 1 < n; i++) {
        V3 a = path[i], b = path[i + 1], na = outN[i], nb = outN[i + 1];
        V3 ao = a + na * (th * 0.5f), ai = a - na * (th * 0.5f), bo = b + nb * (th * 0.5f), bi = b - nb * (th * 0.5f);
        V3 X = v3(hw, 0, 0);
        int q[4];
        q[0] = gV(ao - X, na, mat); q[1] = gV(bo - X, nb, mat); q[2] = gV(bo + X, nb, mat); q[3] = gV(ao + X, na, mat); gT(q[0], q[1], q[2]); gT(q[0], q[2], q[3]);
        q[0] = gV(ai - X, -na, mat); q[1] = gV(ai + X, -na, mat); q[2] = gV(bi + X, -nb, mat); q[3] = gV(bi - X, -nb, mat); gT(q[0], q[1], q[2]); gT(q[0], q[2], q[3]);
        gQuad(ao + X, bo + X, bi + X, ai + X, v3(1, 0, 0), mat);
        gQuad(ao - X, ai - X, bi - X, bo - X, v3(-1, 0, 0), mat);
    }
}
static float fluteR(float th, float amount) {
    float r = CYL_R;
    for (int k = 0; k < 6; k++) {
        float fc = PI / 2 + PI / 6 + k * PI / 3; float d = th - fc;
        while (d > PI) d -= 2 * PI; while (d < -PI) d += 2 * PI;
        const float w = 0.26f;
        if (fabsf(d) < w) r = std::min(r, CYL_R - amount * 0.0044f * sqrtf(1 - sq(d / w)));
    }
    return r;
}
static void buildGun() {
    // ---------- FRAME ----------
    GPc = &gp[GP_FRAME];
    {
        std::vector<float> px, py;
        auto P = [&](float x, float y) { px.push_back(x); py.push_back(y); };
        auto PC = [&](float x, float y) { P(x, y); P(x, y); };
        const float br = 0.0088f;
        PC(0.0045f, 0.0115f); PC(-0.0045f, 0.0115f); PC(-0.0045f, 0.00756f);
        for (int i = 1; i < 9; i++) { float a = lerpf(120.8f, 211.5f, i / 9.0f) * PI / 180; P(br * cosf(a), br * sinf(a)); }
        PC(-0.0075f, -0.0046f); P(-0.0075f, -0.017f);
        for (int i = 1; i < 12; i++) { float a = PI + PI * i / 12.0f; P(0.0075f * cosf(a), -0.017f + 0.0075f * sinf(a)); }
        P(0.0075f, -0.017f); PC(0.0075f, -0.0046f);
        for (int i = 1; i < 9; i++) { float a = lerpf(-31.5f, 59.2f, i / 9.0f) * PI / 180; P(br * cosf(a), br * sinf(a)); }
        PC(0.0045f, 0.00756f);
        gExtrudeZ(px, py, 0.047f, 0.200f, 10, GM_STEEL, true);
        gDisc(v3(0, 0, 0.2003f), v3(0, 0, 1), 0.0046f, 16, GM_DARK, -0.002f);
        gDisc(v3(0, -0.0165f, 0.2003f), v3(0, 0, 1), 0.0026f, 10, GM_BLACK, -0.002f);  // ejector rod shroud hole
    }
    // front sight ramp with red insert
    gBox(-0.0034f, 0.0115f, 0.172f, 0.0034f, 0.0134f, 0.198f, GM_STEEL);
    gOBox(v3(0, 0.0158f, 0.1895f), v3(1, 0, 0), norm(v3(0, 1, -0.55f)), norm(v3(0, 0.55f, 1)), 0.0017f, 0.0036f, 0.0072f, GM_STEEL);
    gOBox(v3(0, 0.0162f, 0.1868f), v3(1, 0, 0), norm(v3(0, 1, -0.55f)), norm(v3(0, 0.55f, 1)), 0.00185f, 0.0021f, 0.0036f, GM_RED, -0.001f);
    // frame front post, bottom bar
    gBox(-0.0098f, -0.031f, 0.036f, 0.0098f, 0.0115f, 0.048f, GM_STEEL);
    gBox(-0.0098f, -0.046f, -0.0355f, 0.0098f, -0.0335f, 0.048f, GM_STEEL, 3);
    // top strap (bevelled)
    {
        std::vector<float> px = {0.0088f, 0.0088f, 0.0056f, -0.0056f, -0.0088f, -0.0088f}, py = {0.0085f, 0.0121f, 0.0150f, 0.0150f, 0.0121f, 0.0085f};
        gExtrudeZ(px, py, -0.064f, 0.048f, 6, GM_STEEL, false);
        // underside
        gQuad(v3(-0.0088f, 0.0085f, -0.064f), v3(0.0088f, 0.0085f, -0.064f), v3(0.0088f, 0.0085f, 0.048f), v3(-0.0088f, 0.0085f, 0.048f), v3(0, -1, 0), GM_STEEL);
        // rear end
        gQuad(v3(0.0088f, 0.0085f, -0.064f), v3(-0.0088f, 0.0085f, -0.064f), v3(-0.0088f, 0.0121f, -0.064f), v3(0.0088f, 0.0121f, -0.064f), v3(0, 0, -1), GM_STEEL);
    }
    // rear sight (black, notched)
    gBox(-0.0056f, 0.0150f, -0.040f, 0.0056f, 0.0178f, -0.027f, GM_BLACK);
    gBox(0.0013f, 0.0178f, -0.040f, 0.0056f, 0.0198f, -0.035f, GM_BLACK);
    gBox(-0.0056f, 0.0178f, -0.040f, -0.0013f, 0.0198f, -0.035f, GM_BLACK);
    // rear frame / recoil shield (side profile)
    {
        std::vector<float> pz = {-0.0355f, -0.0355f, -0.052f, -0.066f, -0.080f, -0.089f, -0.091f, -0.086f, -0.076f, -0.064f},
                           py = {0.0090f, -0.0500f, -0.0525f, -0.0475f, -0.0400f, -0.0280f, -0.0120f, 0.0000f, 0.0075f, 0.0090f};
        gExtrudeX(pz, py, -0.0099f, 0.0099f, GM_STEEL);
    }
    // cylinder latch (left), side screws (right)
    gBox(-0.0122f, -0.0055f, -0.0545f, -0.0099f, 0.0030f, -0.0405f, GM_STEEL);
    for (int i = 0; i < 4; i++) gBox(-0.0124f, -0.005f + i * 0.0021f, -0.0547f, -0.0120f, -0.0042f + i * 0.0021f, -0.0403f, GM_SATIN, 1, -0.0005f);
    gDisc(v3(0.01, -0.020f, -0.055f), v3(1, 0, 0), 0.0018f, 10, GM_BLACK, -0.0008f);
    gDisc(v3(0.01, 0.0010f, -0.078f), v3(1, 0, 0), 0.0018f, 10, GM_BLACK, -0.0008f);
    gDisc(v3(0.01, -0.038f, -0.072f), v3(1, 0, 0), 0.0018f, 10, GM_BLACK, -0.0008f);
    // trigger guard
    {
        std::vector<V3> path;
        for (int i = 0; i <= 16; i++) { float a = PI * i / 16; path.push_back(v3(0, -0.046f - 0.025f * sinf(a), -0.026f + 0.0265f * cosf(a))); }
        gTube(path, 0.0042f, 0.0034f, GM_STEEL, v3(0, -0.046f, -0.026f));
    }
    // rubber grip: lofted rings with finger grooves
    {
        std::vector<std::vector<V3>> P; const int RN = 16, CN = 22;
        for (int i = 0; i < RN; i++) {
            float t = i / (float)(RN - 1);
            V3 S = v3(0, -0.040f - 0.088f * t, -0.069f - 0.026f * t - 0.008f * t * t);
            V3 T = norm(v3(0, -0.094f, -0.026f - 0.016f * t));
            V3 F = norm(v3(0, T.z, -T.y)); if (F.z < 0) F = -F;
            float hx = 0.0128f + 0.0022f * sinf(PI * t), hd = 0.0176f + 0.0022f * sinf(PI * t);
            float shrink = t > 0.86f ? sqrtf(std::max(0.0f, 1 - sq((t - 0.86f) / 0.14f) * 0.55f)) : 1.0f;
            std::vector<V3> row;
            for (int j = 0; j < CN; j++) {
                float ph = 2 * PI * j / CN, cs = cosf(ph), sn = sinf(ph);
                float fc = (cs >= 0 ? 1 : -1) * powf(fabsf(cs), 0.72f), sc = (sn >= 0 ? 1 : -1) * powf(fabsf(sn), 0.72f);
                float d = hd;
                if (cs > 0 && t > 0.12f && t < 0.86f) { float gr = 0.5f + 0.5f * cosf(2 * PI * ((t - 0.12f) / 0.74f * 3.0f)); d -= 0.0026f * (1 - gr) * cs * cs; }
                row.push_back(S + v3(hx * sc * shrink, 0, 0) + F * (d * fc * shrink));
            }
            P.push_back(row);
        }
        gGrid(P, true, GM_RUBBER, true, T_STIP);
        V3 bot = v3(0, -0.128f, -0.106f);
        { int ci = gV(bot, v3(0, -1, -0.2f), GM_RUBBER, atU(T_STIP, 0.5f), atV(T_STIP, 0.5f));
          for (int j = 0; j < CN; j++) { int j2 = (j + 1) % CN; gT(ci, gV(P[RN - 1][j2], v3(0, -1, -0.2f), GM_RUBBER), gV(P[RN - 1][j], v3(0, -1, -0.2f), GM_RUBBER)); } }
        // medallions
        for (int s = -1; s <= 1; s += 2) {
            V3 c = v3(s * 0.0153f, -0.088f, -0.095f);
            gDisc(c, v3((float)s, 0, 0), 0.0047f, 18, GM_STEEL, -0.0015f, -1, 0, 0.35f);
            gDisc(c + v3(s * 0.0002f, 0, 0), v3((float)s, 0, 0), 0.0030f, 14, GM_SATIN, -0.0025f, -1, 0, 0.2f);
        }
    }
    // ---------- CYLINDER (spins + swings out) ----------
    GPc = &gp[GP_CYL];
    {
        struct Ring { float z, fl, ch; } rings[] = {{CYL_Z0, 0, 0.0017f}, {-0.0332f, 0, 0}, {-0.022f, 0, 0}, {-0.0165f, 1, 0}, {0.0225f, 1, 0}, {0.0275f, 0, 0}, {0.0337f, 0, 0}, {CYL_Z1, 0, 0.0017f}};
        std::vector<std::vector<V3>> P; const int CN = 72;
        for (auto& rg : rings) {
            std::vector<V3> row;
            for (int j = 0; j < CN; j++) { float th = 2 * PI * j / CN, r = fluteR(th, rg.fl) - rg.ch; row.push_back(v3(r * cosf(th), CY + r * sinf(th), rg.z)); }
            P.push_back(row);
        }
        gGrid(P, true, GM_STEEL);
        gDisc(v3(0, CY, CYL_Z0), v3(0, 0, -1), CYL_R - 0.0017f, 48, GM_STEEL, 0);
        gDisc(v3(0, CY, CYL_Z1), v3(0, 0, 1), CYL_R - 0.0017f, 48, GM_STEEL, 0);
        gDisc(v3(0, CY, CYL_Z0 - 0.0004f), v3(0, 0, -1), 0.0078f, 12, GM_SATIN, -0.0012f, 0, 4, 0, 0.3f);  // ejector star
        gDisc(v3(0, CY, CYL_Z1 + 0.0002f), v3(0, 0, 1), 0.0036f, 12, GM_DARK, -0.001f);
        for (int k = 0; k < 6; k++) {
            float a = PI / 2 + k * PI / 3; V3 c = v3(CRAD * cosf(a), CY + CRAD * sinf(a), 0);
            gDisc(v3(c.x, c.y, CYL_Z0 - 0.0003f), v3(0, 0, -1), 0.0066f, 18, GM_BRASS, -0.0010f, k, 1);
            gDisc(v3(c.x, c.y, CYL_Z0 - 0.0006f), v3(0, 0, -1), 0.0021f, 10, GM_STEEL, -0.0020f, k, 2, 0.4f);
            gDisc(v3(c.x, c.y, CYL_Z1 + 0.0003f), v3(0, 0, 1), 0.0059f, 18, GM_COPPER, -0.0010f, k, 3, 0.9f);
        }
    }
    // ---------- CRANE + EJECTOR ROD ----------
    GPc = &gp[GP_CRANE];
    gBox(-0.0075f, -0.0335f, 0.0352f, 0.0040f, -0.0255f, 0.0400f, GM_STEEL);
    gCylZ(0, CY, 0.0027f, CYL_Z1, 0.096f, 10, GM_STEEL, false, false, 3);
    gCylZ(0, CY, 0.0034f, 0.090f, 0.0975f, 12, GM_SATIN, true, false);
    // ---------- HAMMER ----------
    GPc = &gp[GP_HAMMER];
    gBox(-0.0038f, -0.004f, -0.0745f, 0.0038f, 0.0165f, -0.059f, GM_SATIN);
    {
        V3 A = v3(0, 0.0125f, -0.0715f), B = v3(0, 0.0238f, -0.0885f), d = norm(B - A), up = norm(cross(v3(1, 0, 0), d));
        if (up.y < 0) up = -up;
        V3 c = (A + B) * 0.5f;
        gOBox(c, v3(1, 0, 0), up, d, 0.0047f, 0.0026f, len(B - A) * 0.5f + 0.001f, GM_SATIN);
        gOBox(c + up * 0.0026f, v3(1, 0, 0), up, d, 0.0042f, 0.0004f, len(B - A) * 0.42f, GM_BLACK, -0.0005f);
    }
    // ---------- TRIGGER ----------
    GPc = &gp[GP_TRIGGER];
    {
        std::vector<V3> path;
        for (int i = 0; i <= 8; i++) { float t = i / 8.0f; path.push_back(v3(0, -0.044f - 0.021f * t, -0.021f - 0.002f * t - 0.0055f * sinf(PI * t * 0.9f))); }
        gTube(path, 0.0034f, 0.0030f, GM_SATIN, v3(0, -0.055f, -0.035f));
    }
    // ---------- A .50 ROUND (used while loading) ----------
    GPc = &gp[GP_ROUND];
    gCylZ(0, 0, 0.0058f, -0.0345f, -0.002f, 14, GM_BRASS, false, false, 2);
    gCylZ(0, 0, 0.0066f, -0.0362f, -0.0345f, 14, GM_BRASS, false, true);
    {
        std::vector<std::vector<V3>> P; float rz[4][2] = {{-0.0022f, 0.0055f}, {0.0018f, 0.0050f}, {0.0052f, 0.0036f}, {0.0072f, 0.0016f}};
        for (int i = 0; i < 4; i++) { std::vector<V3> row; for (int j = 0; j < 14; j++) { float a = 2 * PI * j / 14; row.push_back(v3(rz[i][1] * cosf(a), rz[i][1] * sinf(a), rz[i][0])); } P.push_back(row); }
        gGrid(P, true, GM_COPPER);
        gDisc(v3(0, 0, 0.0072f), v3(0, 0, 1), 0.0016f, 14, GM_COPPER, 0, -1, 0, 0.8f);
    }
}

// ---------- extra shape helpers ----------
static void gLatheZ(float cx, float cy, const std::vector<float>& zs, const std::vector<float>& rs, int segN, int mat, bool capF, bool capB, int capMatF = -1) {
    segN = gSmoothN(segN); gPrimDepth++; struct G_ { ~G_() { gPrimDepth--; } } g_;
    std::vector<std::vector<V3>> P;
    for (size_t i = 0; i < zs.size(); i++) { std::vector<V3> row; for (int j = 0; j < segN; j++) { float a = 2 * PI * j / segN; row.push_back(v3(cx + rs[i] * cosf(a), cy + rs[i] * sinf(a), zs[i])); } P.push_back(row); }
    gGrid(P, true, mat);
    if (capF) gDisc(v3(cx, cy, zs.back()), v3(0, 0, 1), rs.back(), segN, capMatF >= 0 ? capMatF : mat, 0);
    if (capB) gDisc(v3(cx, cy, zs.front()), v3(0, 0, -1), rs.front(), segN, mat, 0);
}
static void gCylA(V3 a, V3 b, float r, int segN, int mat, bool caps) {
    segN = gSmoothN(segN); gPrimDepth++; struct G_ { ~G_() { gPrimDepth--; } } g_;
    V3 ax = norm(b - a), t1 = norm(fabsf(ax.y) < 0.9f ? cross(ax, v3(0, 1, 0)) : cross(ax, v3(1, 0, 0))), t2 = cross(ax, t1);
    std::vector<std::vector<V3>> P(2);
    for (int j = 0; j < segN; j++) { float an = 2 * PI * j / segN; V3 d = t1 * cosf(an) + t2 * sinf(an); P[0].push_back(a + d * r); P[1].push_back(b + d * r); }
    gGrid(P, true, mat);
    if (caps) { gDisc(b, ax, r, segN, mat, 0); gDisc(a, -ax, r, segN, mat, 0); }
}
static void gRail(float x0, float x1, float y, float z0, float z1, int mat) {   // picatinny rail with teeth
    gBox(x0, y - 0.008f, z0, x1, y, z1, mat);
    int n = (int)((z1 - z0) / 0.0105f);
    for (int i = 0; i < n; i++) { float z = z0 + 0.003f + i * 0.0105f; gBox(x0, y, z, x1, y + 0.0042f, z + 0.0052f, mat); }
}

// ---------- detail helpers ----------
// lofted pistol grip with finger grooves (top -> bottom along its spine)
static void gGripLoft(V3 top, V3 bot, float hx, float hdF, float hdB, int mat, float grooves, float swell, float bottomFlare = 0.0f) {
    std::vector<std::vector<V3>> P; const int RN = 12, CN = 20;
    V3 T = norm(bot - top), F = norm(v3(0, T.z, -T.y)); if (F.z < 0) F = -F;
    for (int i = 0; i < RN; i++) {
        float t = i / (float)(RN - 1); V3 S = lerp3(top, bot, t);
        float sw = 1 + swell * sinf(PI * t) + bottomFlare * smooth(0.75f, 1.0f, t);
        float sh = t > 0.9f ? sqrtf(std::max(0.0f, 1 - sq((t - 0.9f) / 0.1f) * 0.45f)) : 1.0f;
        std::vector<V3> row;
        for (int j = 0; j < CN; j++) {
            float ph = 2 * PI * j / CN, cs = cosf(ph), sn = sinf(ph);
            float fc = (cs >= 0 ? 1 : -1) * powf(fabsf(cs), 0.7f), sc = (sn >= 0 ? 1 : -1) * powf(fabsf(sn), 0.7f);
            float d = cs >= 0 ? hdF : hdB;
            if (cs > 0 && grooves > 0 && t > 0.12f && t < 0.88f) { float g = 0.5f + 0.5f * cosf(2 * PI * ((t - 0.12f) / 0.76f * 3.0f)); d -= 0.0028f * grooves * (1 - g) * cs * cs; }
            row.push_back(S + v3(hx * sw * sc * sh, 0, 0) + F * (d * sw * fc * sh));
        }
        P.push_back(row);
    }
    gGrid(P, true, mat);
    gDisc(bot + T * 0.001f, T, std::min(hx, hdF) * 0.75f, 14, mat, 0);
}
// knurled ring (alternating ridges) - turrets, caps, knobs
static void gKnurlZ(float cx, float cy, float r, float z0, float z1, int ridges, int mat) {
    std::vector<std::vector<V3>> P;
    for (int i = 0; i <= 1; i++) { std::vector<V3> row; float z = i ? z1 : z0;
        for (int j = 0; j < ridges * 2; j++) { float a = 2 * PI * j / (ridges * 2), rr = (j & 1) ? r * 0.93f : r; row.push_back(v3(cx + rr * cosf(a), cy + rr * sinf(a), z)); }
        P.push_back(row); }
    gGrid(P, true, mat);
}
static void gKnurlA(V3 a, V3 b, float r, int ridges, int mat, bool caps) {
    V3 ax = norm(b - a), t1 = norm(fabsf(ax.y) < 0.9f ? cross(ax, v3(0, 1, 0)) : cross(ax, v3(1, 0, 0))), t2 = cross(ax, t1);
    std::vector<std::vector<V3>> P(2);
    for (int j = 0; j < ridges * 2; j++) { float an = 2 * PI * j / (ridges * 2), rr = (j & 1) ? r * 0.92f : r; V3 d = t1 * cosf(an) + t2 * sinf(an); P[0].push_back(a + d * rr); P[1].push_back(b + d * rr); }
    gGrid(P, true, mat);
    if (caps) { gDisc(b, ax, r * 0.95f, ridges * 2, mat, 0, -1, 0, 0.25f); gDisc(a, -ax, r * 0.95f, ridges * 2, mat, 0); }
}
static void gScrew(V3 c, V3 n, float r, int mat) {   // screw head with slot
    gDisc(c, n, r, 12, mat, -0.0006f, -1, 0, 0.5f);
    V3 t1 = norm(fabsf(n.y) < 0.9f ? cross(n, v3(0, 1, 0)) : cross(n, v3(1, 0, 0))), t2 = cross(n, t1);
    gOBox(c + n * 0.0002f, t1, t2, n, r * 0.85f, r * 0.18f, 0.0002f, GM_DARK, -0.0012f);
}
// round capsule chain (fingers): a list of joint points
static void gCapsules(const std::vector<V3>& pts, float r, int mat) {
    for (size_t i = 0; i + 1 < pts.size(); i++) {
        float rr = r * (1 - 0.08f * i);
        gCylA(pts[i], pts[i + 1], rr, 10, mat, false);
        V3 d = norm(pts[i + 1] - pts[i]);
        gDisc(pts[i + 1], d, rr, 10, mat, 0, -1, 0, 0.9f);   // rounded knuckle / fingertip
        if (i == 0) gDisc(pts[0], -d, rr, 10, mat, 0, -1, 0, 0.9f);
    }
}

// ---------- M4 CARBINE ----------
static void buildM4() {
    GPc = &gp[GP_M4]; const float BY = 0.065f;
    // lower receiver (side profile) + flared magwell
    { std::vector<float> pz = {0.102f, 0.102f, 0.095f, 0.093f, 0.018f, 0.016f, -0.045f, -0.062f, -0.088f, -0.098f, -0.104f},
                         py = {0.040f, 0.000f, -0.006f, -0.058f, -0.058f, -0.020f, -0.020f, -0.028f, -0.012f, 0.012f, 0.040f};
      gExtrudeX(pz, py, -0.0115f, 0.0115f, GM_PARK); }
    gBox(-0.0163f, -0.059f, 0.019f, 0.0163f, -0.046f, 0.094f, GM_PARK);
    gBox(-0.0132f, -0.046f, 0.022f, 0.0132f, -0.002f, 0.091f, GM_PARK);
    for (int i = 0; i < 3; i++) gBox(-0.0136f, -0.042f + i * 0.012f, 0.088f, 0.0136f, -0.039f + i * 0.012f, 0.094f, GM_PARK);   // front grip ribs
    for (int s = -1; s <= 1; s += 2) {   // pins
        gDisc(v3(s * 0.0117f, 0.029f, 0.089f), v3((float)s, 0, 0), 0.0034f, 14, GM_BLACK, -0.0005f, -1, 0, 0.5f);
        gDisc(v3(s * 0.0117f, 0.031f, -0.078f), v3((float)s, 0, 0), 0.0034f, 14, GM_BLACK, -0.0005f, -1, 0, 0.5f);
        gDisc(v3(s * 0.0117f, 0.002f, -0.012f), v3((float)s, 0, 0), 0.0021f, 10, GM_SATIN, -0.0005f);
        gDisc(v3(s * 0.0117f, 0.004f, -0.032f), v3((float)s, 0, 0), 0.0021f, 10, GM_SATIN, -0.0005f);
    }
    gOBox(v3(-0.0127f, 0.02f, 0.011f), v3(1, 0, 0), norm(v3(0, 1, -0.3f)), norm(v3(0, 0.3f, 1)), 0.0015f, 0.011f, 0.006f, GM_PARK);   // bolt catch
    gDisc(v3(0.0119f, 0.004f, 0.03f), v3(1, 0, 0), 0.0046f, 16, GM_PARK, -0.0005f, -1, 0, 0.45f);                                     // mag release
    gBox(0.0115f, -0.004f, 0.022f, 0.0135f, 0.012f, 0.024f, GM_PARK); gBox(0.0115f, -0.004f, 0.036f, 0.0135f, 0.012f, 0.038f, GM_PARK);   // fence
    gOBox(v3(-0.0127f, 0.012f, -0.052f), v3(1, 0, 0), norm(v3(0, 1, 0.5f)), norm(v3(0, -0.5f, 1)), 0.0013f, 0.004f, 0.013f, GM_PARK);   // selector
    gDisc(v3(-0.0128f, 0.012f, -0.052f), v3(-1, 0, 0), 0.0045f, 14, GM_PARK, -0.0006f);
    // upper receiver (chamfered extrusion)
    { std::vector<float> px = {0.0145f, 0.0145f, 0.0118f, -0.0118f, -0.0145f, -0.0145f}, py = {0.040f, 0.078f, 0.0855f, 0.0855f, 0.078f, 0.040f};
      gExtrudeZ(px, py, -0.112f, 0.122f, 6, GM_PARK, true);
      gQuad(v3(0.0145f, 0.040f, -0.112f), v3(-0.0145f, 0.040f, -0.112f), v3(-0.0145f, 0.078f, -0.112f), v3(0.0145f, 0.078f, -0.112f), v3(0, 0, -1), GM_PARK); }
    gOBox(v3(0.0172f, 0.066f, -0.072f), v3(1, 0, 0), v3(0, 1, 0), v3(0, 0, 1), 0.003f, 0.012f, 0.032f, GM_PARK);   // FA housing
    gLatheZ(0.0205f, 0.071f, {-0.102f, -0.099f, -0.06f}, {0.0058f, 0.0068f, 0.0068f}, 16, GM_PARK, false, true);
    gKnurlZ(0.0205f, 0.071f, 0.0062f, -0.108f, -0.102f, 10, GM_SATIN);
    gBox(0.0146f, 0.051f, -0.018f, 0.0151f, 0.072f, 0.054f, GM_DARK, 1, -0.0004f);         // ejection port
    gBox(0.0147f, 0.055f, -0.010f, 0.0152f, 0.068f, 0.044f, GM_SATIN, 1, -0.0008f);       // bolt carrier
    gBox(0.0148f, 0.058f, 0.018f, 0.0154f, 0.065f, 0.026f, GM_STEEL, 1, -0.0012f);         // bolt lug glint
    gCylZ(0.0153f, 0.049f, 0.0014f, -0.022f, 0.058f, 6, GM_SATIN, false, false);          // dust cover hinge
    gBox(0.0145f, 0.056f, -0.044f, 0.0215f, 0.082f, -0.028f, GM_PARK);                     // brass deflector
    gRail(-0.0105f, 0.0105f, 0.0935f, -0.108f, 0.121f, GM_PARK);
    // flip-up rear sight with protective ears + windage knob
    gBox(-0.0105f, 0.0975f, -0.101f, 0.0105f, 0.1045f, -0.068f, GM_PARK);
    gBox(-0.0105f, 0.1045f, -0.094f, -0.0072f, 0.123f, -0.076f, GM_PARK); gBox(0.0072f, 0.1045f, -0.094f, 0.0105f, 0.123f, -0.076f, GM_PARK);
    gBox(-0.0058f, 0.1045f, -0.0885f, 0.0058f, 0.125f, -0.0825f, GM_PARK);
    gDisc(v3(0, 0.1135f, -0.0888f), v3(0, 0, -1), 0.0026f, 12, GM_DARK, -0.0005f); gDisc(v3(0, 0.1135f, -0.0822f), v3(0, 0, 1), 0.0026f, 12, GM_DARK, -0.0005f);
    gKnurlA(v3(0.0105f, 0.1005f, -0.074f), v3(0.0175f, 0.1005f, -0.074f), 0.0045f, 8, GM_PARK, true);
    // buffer tube (with stock position holes) + castle nut + end plate
    gCylZ(0, 0.05f, 0.0158f, -0.345f, -0.104f, 22, GM_PARK, false, false, 4);
    for (int k = 0; k < 6; k++) gDisc(v3(0, 0.0343f, -0.165f - k * 0.024f), v3(0, -1, 0), 0.0022f, 8, GM_DARK, -0.0005f);
    gLatheZ(0, 0.05f, {-0.114f, -0.112f, -0.104f}, {0.0185f, 0.0205f, 0.0205f}, 18, GM_PARK, false, true);
    for (int k = 0; k < 3; k++) { float a = PI * 0.25f + k * PI / 3; gOBox(v3(0.0205f * cosf(a), 0.05f + 0.0205f * sinf(a), -0.108f), v3(cosf(a), sinf(a), 0), v3(-sinf(a), cosf(a), 0), v3(0, 0, 1), 0.0008f, 0.0022f, 0.0045f, GM_DARK, -0.0005f); }
    gBox(-0.0125f, 0.028f, -0.116f, 0.0125f, 0.07f, -0.111f, GM_PARK);   // end plate
    // collapsible stock
    { std::vector<float> pz = {-0.255f, -0.405f, -0.426f, -0.432f, -0.41f, -0.37f, -0.29f, -0.262f}, py = {0.071f, 0.071f, 0.062f, -0.066f, -0.071f, -0.045f, 0.012f, 0.03f};
      gExtrudeX(pz, py, -0.019f, 0.019f, GM_POLY); }
    gBox(-0.0205f, 0.056f, -0.40f, 0.0205f, 0.0725f, -0.25f, GM_POLY, 2);   // tube shroud
    for (int s = -1; s <= 1; s += 2) { float x = s * 0.0222f;
        float xx = s * 0.0192f;
        gBox(std::min(xx, xx + s * 0.0006f), -0.05f, -0.418f, std::max(xx, xx + s * 0.0006f), -0.028f, -0.398f, GM_DARK, 1, -0.0005f);   // sling slot
        (void)x; }
    gOBox(v3(0, 0.022f, -0.285f), v3(1, 0, 0), norm(v3(0, 1, -0.5f)), norm(v3(0, 0.5f, 1)), 0.006f, 0.012f, 0.016f, GM_POLY);   // adjust lever
    gBox(-0.021f, -0.072f, -0.447f, 0.021f, 0.073f, -0.430f, GM_RUBBER);
    for (int k = 0; k < 6; k++) gBox(-0.0242f, -0.066f + k * 0.022f, -0.4475f, 0.0242f, -0.062f + k * 0.022f, -0.4465f, GM_DARK, 1, -0.0004f);
    // pistol grip, trigger guard, trigger
    gGripLoft(v3(0, -0.018f, -0.046f), v3(0, -0.112f, -0.079f), 0.0128f, 0.0185f, 0.0205f, GM_FDE, 1.0f, 0.08f, 0.12f);
    { std::vector<V3> path; V3 pts[] = {v3(0, -0.016f, 0.018f), v3(0, -0.035f, 0.018f), v3(0, -0.046f, 0.008f), v3(0, -0.047f, -0.012f), v3(0, -0.044f, -0.03f), v3(0, -0.034f, -0.04f)};
      for (auto& q : pts) path.push_back(q); gTube(path, 0.0068f, 0.0034f, GM_PARK, v3(0, -0.025f, -0.01f)); }
    { std::vector<V3> path; for (int i = 0; i <= 6; i++) { float t = i / 6.0f; path.push_back(v3(0, -0.019f - 0.017f * t, -0.004f - 0.006f * sinf(PI * t * 0.9f) + 0.002f * t)); }
      gTube(path, 0.0026f, 0.0024f, GM_SATIN, v3(0, -0.03f, -0.02f)); }
    // delta ring + ribbed two-piece handguard + front cap
    gLatheZ(0, BY, {0.116f, 0.118f, 0.128f, 0.131f}, {0.0255f, 0.0292f, 0.0292f, 0.027f}, 24, GM_PARK, false, true);
    { std::vector<std::vector<V3>> P;
      for (int i = 0; i <= 10; i++) { float z = lerpf(0.131f, 0.296f, i / 10.0f); std::vector<V3> row;
          for (int j = 0; j < 60; j++) { float a = 2 * PI * j / 60, r = 0.0258f + 0.0017f * cosf(a * 12); row.push_back(v3(r * cosf(a), BY + r * sinf(a) * 1.04f, z)); }
          P.push_back(row); }
      gGrid(P, true, GM_FDE); }
    for (int s = -1; s <= 1; s += 2) gBox(s * 0.0278f - 0.0006f, BY - 0.0012f, 0.131f, s * 0.0278f + 0.0006f, BY + 0.0012f, 0.296f, GM_DARK, 1, -0.0005f);   // seam
    gLatheZ(0, BY, {0.296f, 0.298f, 0.307f}, {0.0275f, 0.0275f, 0.0255f}, 24, GM_PARK, true, false);
    // gas block / front sight tower with two legs + protective wings + post
    gLatheZ(0, BY, {0.305f, 0.307f, 0.334f, 0.336f}, {0.0115f, 0.0128f, 0.0128f, 0.0115f}, 18, GM_PARK, true, true);
    for (int s = -1; s <= 1; s += 2) gOBox(v3(0, 0.086f, 0.308f + (s > 0 ? 0.024f : 0.0f) - 0.0f), v3(1, 0, 0), norm(v3(0, 1, s > 0 ? -0.22f : 0.2f)), norm(v3(0, s > 0 ? 0.22f : -0.2f, 1)), 0.0068f, 0.014f, 0.0028f, GM_PARK);
    gBox(-0.0068f, 0.097f, 0.309f, 0.0068f, 0.101f, 0.331f, GM_PARK);
    gBox(-0.0085f, 0.101f, 0.316f, -0.0055f, 0.113f, 0.324f, GM_PARK); gBox(0.0055f, 0.101f, 0.316f, 0.0085f, 0.113f, 0.324f, GM_PARK);   // wings
    gBox(-0.0016f, 0.101f, 0.3185f, 0.0016f, 0.1142f, 0.3215f, GM_PARK);   // post
    gBox(-0.0055f, BY - 0.027f, 0.309f, 0.0055f, BY - 0.012f, 0.331f, GM_PARK);   // bayonet lug
    { std::vector<V3> ring; for (int i = 0; i <= 14; i++) { float a = PI * i / 14; ring.push_back(v3(0, BY - 0.018f - 0.012f * sinf(a), 0.32f + 0.012f * cosf(a))); }
      gTube(ring, 0.002f, 0.0024f, GM_SATIN, v3(0, BY - 0.02f, 0.32f)); }   // sling swivel
    // barrel (stepped) + birdcage flash hider
    gLatheZ(0, BY, {0.296f, 0.34f, 0.343f, 0.41f}, {0.0095f, 0.0095f, 0.0084f, 0.0084f}, 16, GM_PARK, false, false);
    gLatheZ(0, BY, {0.408f, 0.412f, 0.452f, 0.456f}, {0.0094f, 0.0108f, 0.0108f, 0.0098f}, 18, GM_PARK, false, false);
    for (int k = 0; k < 5; k++) { float a = PI / 2 + PI / 5 + k * 2 * PI / 6; V3 rd = v3(cosf(a), sinf(a), 0), tg = v3(-sinf(a), cosf(a), 0);
        gOBox(v3(0.0108f * cosf(a), BY + 0.0108f * sinf(a), 0.437f), rd, tg, v3(0, 0, 1), 0.0005f, 0.0016f, 0.0115f, GM_DARK, -0.0005f); }
    gDisc(v3(0, BY, 0.4561f), v3(0, 0, 1), 0.0098f, 18, GM_PARK, 0);
    gDisc(v3(0, BY, 0.4565f), v3(0, 0, 1), 0.0058f, 14, GM_DARK, -0.0006f);
    // magazine with ribs + feed lips + a round on top
    GPc = &gp[GP_M4MAG];
    { V3 top = v3(0, -0.005f, 0.056f);
      gBox(-0.0105f, -0.006f, 0.026f, 0.0105f, 0.0f, 0.086f, GM_ALU);
      gCylA(v3(0, 0.0005f, 0.03f), v3(0, 0.0005f, 0.07f), 0.0045f, 10, GM_BRASS, true);
      for (int i = 0; i < 4; i++) { float a = i * 0.11f + 0.055f; V3 dir = v3(0, -cosf(a), sinf(a)), ay = -dir, az = norm(cross(v3(1, 0, 0), ay));
          gOBox(top + dir * 0.0225f, v3(1, 0, 0), ay, az, 0.0112f, 0.0235f, 0.031f, GM_ALU);
          if (i > 0) for (int sd = -1; sd <= 1; sd += 2) gOBox(top + dir * 0.0225f + v3(sd * 0.0114f, 0, 0), v3(1, 0, 0), ay, az, 0.0006f, 0.02f, 0.006f, GM_ALU);
          top = top + dir * 0.045f; }
      float a = 0.44f; V3 dir = v3(0, -cosf(a), sinf(a)), ay = -dir, az = norm(cross(v3(1, 0, 0), ay));
      gOBox(top + dir * 0.004f, v3(1, 0, 0), ay, az, 0.0135f, 0.0045f, 0.035f, GM_PARK); }
    // charging handle (animated)
    GPc = &gp[GP_M4CH];
    gBox(-0.0185f, 0.0765f, -0.13f, 0.0185f, 0.0855f, -0.117f, GM_PARK);
    gBox(-0.004f, 0.078f, -0.117f, 0.004f, 0.084f, -0.104f, GM_PARK);
    gBox(-0.0205f, 0.0765f, -0.128f, -0.0175f, 0.0865f, -0.119f, GM_PARK);   // latch
}
// ---------- PUMP SHOTGUN ----------
static void buildShotgun() {
    GPc = &gp[GP_SG]; const float SB = 0.036f;
    { std::vector<float> px, py;   // rounded receiver
      px.push_back(0.0175f); py.push_back(-0.012f); px.push_back(0.0175f); py.push_back(0.040f);
      for (int i = 1; i < 8; i++) { float a = PI * i / 8; px.push_back(0.0175f * cosf(a)); py.push_back(0.040f + 0.016f * sinf(a)); }
      px.push_back(-0.0175f); py.push_back(0.040f); px.push_back(-0.0175f); py.push_back(-0.012f);
      gExtrudeZ(px, py, -0.065f, 0.145f, 6, GM_BLUE, true);
      gQuad(v3(0.0175f, -0.012f, -0.065f), v3(-0.0175f, -0.012f, -0.065f), v3(-0.0175f, 0.04f, -0.065f), v3(0.0175f, 0.04f, -0.065f), v3(0, 0, -1), GM_BLUE);
      gQuad(v3(-0.0175f, -0.012f, -0.065f), v3(0.0175f, -0.012f, -0.065f), v3(0.0175f, -0.012f, 0.145f), v3(-0.0175f, -0.012f, 0.145f), v3(0, -1, 0), GM_BLUE); }
    gBox(0.0174f, 0.012f, 0.02f, 0.0182f, 0.040f, 0.085f, GM_DARK, 1, -0.0005f);      // ejection port
    gBox(0.0175f, 0.016f, 0.03f, 0.0185f, 0.035f, 0.07f, GM_SATIN, 1, -0.0009f);       // bolt face
    gBox(-0.012f, -0.0128f, 0.0f, 0.012f, -0.0122f, 0.11f, GM_DARK, 1, -0.0005f);      // loading port
    gBox(-0.008f, -0.0129f, 0.02f, 0.008f, -0.0124f, 0.09f, GM_SATIN, 1, -0.0009f);    // elevator
    gBox(-0.016f, -0.02f, -0.062f, 0.016f, -0.012f, 0.03f, GM_POLY);                    // trigger plate
    gCylA(v3(-0.0175f, -0.017f, -0.052f), v3(0.0175f, -0.017f, -0.052f), 0.0032f, 12, GM_RED, true);   // cross-bolt safety
    gDisc(v3(-0.0176f, 0.0f, 0.02f), v3(-1, 0, 0), 0.004f, 12, GM_BLUE, -0.0005f, -1, 0, 0.4f);        // slide release
    for (int s = -1; s <= 1; s += 2) { gDisc(v3(s * 0.0176f, -0.004f, -0.03f), v3((float)s, 0, 0), 0.0025f, 10, GM_SATIN, -0.0005f); gDisc(v3(s * 0.0176f, -0.004f, 0.12f), v3((float)s, 0, 0), 0.0025f, 10, GM_SATIN, -0.0005f); }
    // side-saddle with four red shells (left)
    gBox(-0.0215f, -0.004f, 0.0f, -0.0176f, 0.046f, 0.112f, GM_POLY);
    for (int k = 0; k < 4; k++) { float z = 0.014f + k * 0.0265f;
        gCylA(v3(-0.0305f, -0.008f, z), v3(-0.0305f, 0.040f, z), 0.0106f, 14, GM_HULL, false);
        gCylA(v3(-0.0305f, 0.040f, z), v3(-0.0305f, 0.052f, z), 0.0110f, 14, GM_BRASS, false);
        gDisc(v3(-0.0305f, 0.052f, z), v3(0, 1, 0), 0.0110f, 14, GM_BRASS, 0, -1, 0, 0.2f);
        gDisc(v3(-0.0305f, 0.0522f, z), v3(0, 1, 0), 0.0032f, 10, GM_SATIN, -0.0006f);
        gDisc(v3(-0.0305f, -0.008f, z), v3(0, -1, 0), 0.0106f, 14, GM_HULL, 0); }
    // barrel, vent rib on posts, bead
    gLatheZ(0, SB, {0.145f, 0.16f, 0.615f, 0.62f}, {0.0128f, 0.0118f, 0.0118f, 0.0112f}, 20, GM_BLUE, false, false);
    gBox(-0.0036f, SB + 0.0148f, 0.15f, 0.0036f, SB + 0.0168f, 0.616f, GM_BLUE, 6);
    for (int i = 0; i < 12; i++) gBox(-0.0018f, SB + 0.0112f, 0.16f + i * 0.039f, 0.0018f, SB + 0.0149f, 0.168f + i * 0.039f, GM_BLUE);
    gLatheZ(0, SB + 0.019f, {0.604f, 0.606f, 0.611f}, {0.0012f, 0.0024f, 0.0018f}, 10, GM_BRASS, true, false);
    gDisc(v3(0, SB, 0.6202f), v3(0, 0, 1), 0.0112f, 20, GM_BLUE, 0);
    gDisc(v3(0, SB, 0.6206f), v3(0, 0, 1), 0.0092f, 18, GM_DARK, -0.0006f);
    // magazine tube + knurled cap + swivel
    gCylZ(0, 0.004f, 0.0108f, 0.145f, 0.585f, 18, GM_BLUE, false, false, 3);
    gKnurlZ(0, 0.004f, 0.0124f, 0.585f, 0.603f, 14, GM_BLUE);
    gDisc(v3(0, 0.004f, 0.603f), v3(0, 0, 1), 0.0115f, 18, GM_BLUE, 0, -1, 0, 0.3f);
    { std::vector<V3> ring; for (int i = 0; i <= 14; i++) { float a = PI * i / 14; ring.push_back(v3(0, -0.006f - 0.011f * sinf(a), 0.594f + 0.011f * cosf(a))); }
      gTube(ring, 0.0018f, 0.0022f, GM_SATIN, v3(0, -0.01f, 0.594f)); }
    gBox(-0.0075f, -0.002f, 0.55f, 0.0075f, SB, 0.566f, GM_BLUE);   // barrel clamp
    // stock: shaped, with pistol-grip swell, butt pad, sling stud
    { std::vector<float> pz = {-0.060f, -0.105f, -0.375f, -0.405f, -0.412f, -0.392f, -0.17f, -0.115f, -0.08f, -0.06f},
                         py = {0.048f, 0.042f, 0.030f, 0.026f, -0.118f, -0.124f, -0.052f, -0.068f, -0.040f, -0.012f};
      gExtrudeX(pz, py, -0.0205f, 0.0205f, GM_WALNUT); }
    gBox(-0.0225f, -0.127f, -0.433f, 0.0225f, 0.032f, -0.41f, GM_RUBBER);
    for (int k = 0; k < 7; k++) gBox(-0.0228f, -0.12f + k * 0.022f, -0.4335f, 0.0228f, -0.116f + k * 0.022f, -0.4325f, GM_DARK, 1, -0.0004f);
    gCylA(v3(0, -0.11f, -0.36f), v3(0, -0.122f, -0.36f), 0.004f, 10, GM_SATIN, true);
    for (int s = -1; s <= 1; s += 2) gBox(s * 0.0206f - 0.0004f, -0.06f, -0.16f, s * 0.0206f + 0.0004f, -0.02f, -0.1f, GM_WOOD, 1, -0.0004f);   // checkered grip panels
    { std::vector<V3> path; for (int i = 0; i <= 10; i++) { float t = i / 10.0f; path.push_back(v3(0, -0.018f - 0.03f * sinf(PI * t), 0.006f - 0.058f * t)); }
      gTube(path, 0.0062f, 0.0036f, GM_BLUE, v3(0, -0.018f, -0.023f)); }
    { std::vector<V3> path; for (int i = 0; i <= 6; i++) { float t = i / 6.0f; path.push_back(v3(0, -0.02f - 0.017f * t, -0.016f - 0.006f * sinf(PI * t * 0.9f))); }
      gTube(path, 0.0026f, 0.0024f, GM_SATIN, v3(0, -0.03f, -0.03f)); }
    gBox(-0.0045f, 0.0555f, -0.052f, 0.0045f, 0.0605f, -0.04f, GM_BLUE);   // tang safety
    // pump with grooves + action bars (slide with it)
    GPc = &gp[GP_SGPUMP];
    { std::vector<std::vector<V3>> P;
      for (int i = 0; i <= 18; i++) { float z = lerpf(0.25f, 0.43f, i / 18.0f), g = (i == 0 || i == 18) ? 0.86f : ((i % 2 == 1 && i > 1 && i < 17) ? 0.93f : 1.0f);
          std::vector<V3> row; for (int j = 0; j < 26; j++) { float a = 2 * PI * j / 26; row.push_back(v3(0.0235f * g * cosf(a), 0.010f + 0.0215f * g * sinf(a), z)); }
          P.push_back(row); }
      gGrid(P, true, GM_WALNUT);
      gDisc(v3(0, 0.010f, 0.43f), v3(0, 0, 1), 0.0235f * 0.86f, 26, GM_WALNUT, 0);
      gDisc(v3(0, 0.010f, 0.25f), v3(0, 0, -1), 0.0235f * 0.86f, 26, GM_WALNUT, 0); }
    for (int s = -1; s <= 1; s += 2) gBox(s * 0.0125f - 0.0015f, -0.002f, 0.13f, s * 0.0125f + 0.0015f, 0.006f, 0.26f, GM_SATIN);
    // one 12ga shell (loading / ejected)
    GPc = &gp[GP_SGSHELL];
    gCylZ(0, 0, 0.0104f, 0.0f, 0.056f, 14, GM_HULL, true, false, 2);
    gCylZ(0, 0, 0.0108f, -0.013f, 0.0f, 14, GM_BRASS, false, true);
    gCylZ(0, 0, 0.0118f, -0.0145f, -0.013f, 14, GM_BRASS, false, true);
    gDisc(v3(0, 0, -0.0147f), v3(0, 0, -1), 0.0033f, 10, GM_SATIN, -0.0006f);
}
// ---------- RYTEX-STYLE ANTI-MATERIEL RIFLE ----------
static void buildSniper() {
    GPc = &gp[GP_SN]; const float BB = 0.05f, SY = 0.128f;
    // receiver with flats + recoil lug
    gLatheZ(0, BB, {-0.075f, -0.07f, 0.165f, 0.17f}, {0.019f, 0.021f, 0.021f, 0.019f}, 22, GM_CERA, true, true);
    gBox(-0.0185f, BB - 0.006f, -0.06f, 0.0185f, BB + 0.006f, 0.16f, GM_CERA, 3);
    gBox(0.0196f, BB - 0.004f, -0.002f, 0.0212f, BB + 0.012f, 0.07f, GM_DARK, 1, -0.0005f);
    gBox(0.0197f, BB - 0.001f, 0.006f, 0.0214f, BB + 0.009f, 0.06f, GM_SATIN, 1, -0.0009f);
    // chassis + forend with M-LOK slots and lightening cuts
    { std::vector<float> px = {0.027f, 0.027f, 0.023f, -0.023f, -0.027f, -0.027f}, py = {-0.010f, BB - 0.01f, BB - 0.006f, BB - 0.006f, BB - 0.01f, -0.010f};
      gExtrudeZ(px, py, -0.08f, 0.17f, 3, GM_CERA, false); }
    { std::vector<float> px = {0.030f, 0.030f, 0.026f, -0.026f, -0.030f, -0.030f, -0.026f, 0.026f}, py = {-0.006f, 0.074f, 0.078f, 0.078f, 0.074f, -0.006f, -0.011f, -0.011f};
      gExtrudeZ(px, py, 0.17f, 0.48f, 8, GM_CERA, true); }
    for (int k = 0; k < 5; k++) for (int sd = -1; sd <= 1; sd += 2) { float x = sd * 0.0301f, z = 0.19f + k * 0.056f;
        gBox(std::min(x, x + sd * 0.0006f), 0.012f, z, std::max(x, x + sd * 0.0006f), 0.022f, z + 0.032f, GM_DARK, 1, -0.0005f);
        gBox(std::min(x, x + sd * 0.0006f), 0.04f, z + 0.006f, std::max(x, x + sd * 0.0006f), 0.062f, z + 0.026f, GM_DARK, 1, -0.0005f); }
    for (int k = 0; k < 4; k++) gBox(-0.01f, -0.0116f, 0.2f + k * 0.065f, 0.01f, -0.0108f, 0.235f + k * 0.065f, GM_DARK, 1, -0.0005f);
    gRail(-0.011f, 0.011f, 0.086f, 0.18f, 0.47f, GM_CERA);
    gRail(-0.011f, 0.011f, BB + 0.03f, -0.085f, 0.165f, GM_CERA);
    // fluted barrel
    { std::vector<std::vector<V3>> P; float zs[] = {0.48f, 0.53f, 0.545f, 0.80f, 0.815f, 0.865f};
      for (int i = 0; i < 6; i++) { std::vector<V3> row; float fl = (i >= 2 && i <= 3) ? 1.0f : 0.0f;
          for (int j = 0; j < 36; j++) { float a = 2 * PI * j / 36, r = 0.0138f - fl * 0.0017f * std::max(0.0f, cosf(a * 6)); row.push_back(v3(r * cosf(a), BB + r * sinf(a), zs[i])); }
          P.push_back(row); }
      gGrid(P, true, GM_PARK); }
    // muzzle brake: chamfered, side ports + top ports
    gLatheZ(0, BB, {0.862f, 0.868f, 0.962f, 0.972f}, {0.0175f, 0.0228f, 0.0228f, 0.0185f}, 24, GM_PARK, true, false);
    for (int k = 0; k < 3; k++) for (int sd = -1; sd <= 1; sd += 2) {
        float x = sd * 0.0229f; gBox(std::min(x, x + sd * 0.0006f), BB - 0.0085f, 0.878f + k * 0.03f, std::max(x, x + sd * 0.0006f), BB + 0.0085f, 0.896f + k * 0.03f, GM_DARK, 1, -0.0006f); }
    for (int k = 0; k < 4; k++) gBox(-0.003f, BB + 0.0229f, 0.875f + k * 0.022f, 0.003f, BB + 0.0235f, 0.884f + k * 0.022f, GM_DARK, 1, -0.0006f);
    gDisc(v3(0, BB, 0.9724f), v3(0, 0, 1), 0.0085f, 14, GM_DARK, -0.0006f);
    // scope: rings with cap screws, tube, bell, knurled rings, glass, turrets
    for (int r = 0; r < 2; r++) { float z = r ? 0.125f : -0.03f;
        gBox(-0.018f, BB + 0.03f, z, 0.018f, SY - 0.012f, z + 0.022f, GM_PARK);
        gLatheZ(0, SY, {z, z + 0.022f}, {0.0215f, 0.0215f}, 24, GM_PARK, true, true);
        for (int sd = -1; sd <= 1; sd += 2) { gScrew(v3(sd * 0.0216f, SY + 0.012f, z + 0.011f), v3((float)sd, 0, 0), 0.0028f, GM_BLACK); gScrew(v3(sd * 0.0216f, SY - 0.012f, z + 0.011f), v3((float)sd, 0, 0), 0.0028f, GM_BLACK); } }
    gCylZ(0, SY, 0.0172f, -0.08f, 0.17f, 28, GM_PARK, false, false, 5);
    gLatheZ(0, SY, {0.17f, 0.19f, 0.215f, 0.29f, 0.292f, 0.312f, 0.316f}, {0.0172f, 0.022f, 0.031f, 0.031f, 0.0325f, 0.0325f, 0.029f}, 32, GM_PARK, false, false);
    gKnurlZ(0, SY, 0.033f, 0.294f, 0.31f, 24, GM_PARK);
    gDisc(v3(0, SY, 0.311f), v3(0, 0, 1), 0.029f, 32, GM_GLASS, -0.0005f, -1, 0, 0.35f);
    gLatheZ(0, SY, {-0.08f, -0.095f, -0.105f, -0.15f, -0.155f}, {0.0172f, 0.021f, 0.0225f, 0.0225f, 0.0205f}, 28, GM_PARK, false, false);
    gKnurlZ(0, SY, 0.0238f, -0.128f, -0.112f, 20, GM_RUBBER);
    gDisc(v3(0, SY, -0.1545f), v3(0, 0, -1), 0.0185f, 24, GM_GLASS, -0.0005f, -1, 0, 0.3f);
    gKnurlA(v3(0, SY + 0.017f, 0.045f), v3(0, SY + 0.043f, 0.045f), 0.0135f, 16, GM_PARK, true);   // elevation
    gKnurlA(v3(0.017f, SY, 0.045f), v3(0.04f, SY, 0.045f), 0.0125f, 16, GM_PARK, true);           // windage
    gKnurlA(v3(-0.017f, SY, 0.045f), v3(-0.036f, SY, 0.045f), 0.0115f, 14, GM_PARK, true);        // parallax
    for (int k = 0; k < 10; k++) { float a = k * 2 * PI / 10; gBox(0.0136f * cosf(a) - 0.0004f, SY + 0.03f, 0.045f + 0.0136f * sinf(a) - 0.0004f, 0.0136f * cosf(a) + 0.0004f, SY + 0.038f, 0.045f + 0.0136f * sinf(a) + 0.0004f, GM_STEEL); }   // turret marks
    gLatheZ(0, SY, {0.0f, 0.02f}, {0.0179f, 0.0179f}, 28, GM_PARK, false, false);   // magnification ring
    gBox(0.017f, SY - 0.003f, -0.07f, 0.03f, SY + 0.003f, -0.064f, GM_PARK);        // throw lever
    // grip + trigger guard + trigger
    gGripLoft(v3(0, -0.012f, -0.058f), v3(0, -0.118f, -0.08f), 0.014f, 0.019f, 0.021f, GM_FDE, 1.0f, 0.1f, 0.15f);
    { std::vector<V3> path; V3 pts[] = {v3(0, -0.01f, 0.02f), v3(0, -0.036f, 0.02f), v3(0, -0.048f, 0.006f), v3(0, -0.049f, -0.02f), v3(0, -0.044f, -0.04f), v3(0, -0.03f, -0.05f)};
      for (auto& q : pts) path.push_back(q); gTube(path, 0.0075f, 0.0034f, GM_CERA, v3(0, -0.025f, -0.015f)); }
    { std::vector<V3> path; for (int i = 0; i <= 6; i++) { float t = i / 6.0f; path.push_back(v3(0, -0.012f - 0.018f * t, -0.008f - 0.005f * sinf(PI * t * 0.9f))); }
      gTube(path, 0.0028f, 0.0025f, GM_SATIN, v3(0, -0.02f, -0.025f)); }
    gBox(-0.003f, -0.012f, 0.122f, 0.003f, -0.004f, 0.134f, GM_CERA);   // mag release paddle
    // skeleton stock: beam, adjustable cheek riser, butt plate, lower bar, monopod
    gBox(-0.017f, 0.03f, -0.42f, 0.017f, 0.072f, -0.075f, GM_CERA, 5);
    for (int k = 0; k < 3; k++) for (int sd = -1; sd <= 1; sd += 2) { float x = sd * 0.0171f; gBox(std::min(x, x + sd * 0.0006f), 0.038f, -0.37f + k * 0.08f, std::max(x, x + sd * 0.0006f), 0.064f, -0.32f + k * 0.08f, GM_DARK, 1, -0.0005f); }
    gBox(-0.02f, 0.078f, -0.36f, 0.02f, 0.098f, -0.17f, GM_FDE, 3);
    gBox(-0.008f, 0.072f, -0.3f, 0.008f, 0.078f, -0.29f, GM_SATIN); gBox(-0.008f, 0.072f, -0.23f, 0.008f, 0.078f, -0.22f, GM_SATIN);
    gKnurlA(v3(0.017f, 0.06f, -0.26f), v3(0.03f, 0.06f, -0.26f), 0.008f, 10, GM_CERA, true);   // cheek knob
    gBox(-0.022f, -0.135f, -0.448f, 0.022f, 0.082f, -0.42f, GM_CERA);
    gBox(-0.025f, -0.137f, -0.47f, 0.025f, 0.084f, -0.448f, GM_RUBBER);
    for (int k = 0; k < 8; k++) gBox(-0.0252f, -0.13f + k * 0.027f, -0.4705f, 0.0252f, -0.126f + k * 0.027f, -0.4695f, GM_DARK, 1, -0.0004f);
    { V3 A = v3(0, -0.03f, -0.11f), Bp = v3(0, -0.115f, -0.425f), d = norm(Bp - A), up = norm(cross(d, v3(1, 0, 0))); if (up.y < 0) up = -up;
      gOBox((A + Bp) * 0.5f, v3(1, 0, 0), up, d, 0.015f, 0.012f, len(Bp - A) * 0.5f, GM_CERA); }
    gBox(-0.008f, -0.18f, -0.395f, 0.008f, -0.115f, -0.375f, GM_CERA);
    gKnurlA(v3(-0.016f, -0.16f, -0.385f), v3(0.016f, -0.16f, -0.385f), 0.011f, 12, GM_CERA, true);
    gBox(-0.014f, -0.196f, -0.405f, 0.014f, -0.18f, -0.365f, GM_RUBBER);
    // folded bipod: hinge block, round legs with adjust collars, rubber feet
    gBox(-0.022f, -0.03f, 0.40f, 0.022f, -0.011f, 0.447f, GM_CERA);
    gKnurlA(v3(-0.026f, -0.022f, 0.424f), v3(0.026f, -0.022f, 0.424f), 0.006f, 10, GM_CERA, true);
    for (int sd = -1; sd <= 1; sd += 2) {
        gCylA(v3(sd * 0.0145f, -0.034f, 0.44f), v3(sd * 0.0145f, -0.034f, 0.62f), 0.0058f, 12, GM_CERA, false);
        gCylA(v3(sd * 0.0145f, -0.034f, 0.60f), v3(sd * 0.0145f, -0.034f, 0.68f), 0.0046f, 12, GM_SATIN, false);
        gKnurlA(v3(sd * 0.0145f, -0.034f, 0.555f), v3(sd * 0.0145f, -0.034f, 0.57f), 0.0072f, 10, GM_CERA, false);
        gLatheZ(sd * 0.0145f, -0.034f, {0.68f, 0.683f, 0.70f}, {0.006f, 0.009f, 0.007f}, 12, GM_RUBBER, true, true); }
    // bolt
    GPc = &gp[GP_SNBOLT];
    gLatheZ(0, BB, {-0.118f, -0.115f, -0.072f}, {0.0105f, 0.0122f, 0.0122f}, 20, GM_SATIN, false, true);
    gDisc(v3(0, BB, -0.118f), v3(0, 0, -1), 0.0105f, 20, GM_SATIN, 0, -1, 0, 0.3f);
    gDisc(v3(0, BB, -0.1183f), v3(0, 0, -1), 0.004f, 12, GM_DARK, -0.0006f);
    { V3 a = v3(0.008f, BB, -0.062f), b = v3(0.05f, BB - 0.022f, -0.068f), d = norm(b - a);
      gCylA(a, b, 0.0042f, 12, GM_SATIN, false);
      std::vector<V3> knob = {b - d * 0.004f, b + d * 0.004f, b + d * 0.016f};
      gCylA(knob[0], knob[2], 0.0098f, 16, GM_POLY, true);
      gKnurlA(knob[1], knob[2] - d * 0.002f, 0.0108f, 12, GM_POLY, false); }
    // magazine
    GPc = &gp[GP_SNMAG];
    gBox(-0.019f, -0.088f, 0.02f, 0.019f, -0.006f, 0.13f, GM_PARK, 3);
    for (int sd = -1; sd <= 1; sd += 2) gBox(sd * 0.0191f - 0.0005f, -0.08f, 0.04f, sd * 0.0191f + 0.0005f, -0.015f, 0.11f, GM_ALU, 1, -0.0004f);
    gBox(-0.0215f, -0.097f, 0.015f, 0.0215f, -0.088f, 0.135f, GM_ALU);
    gCylA(v3(0, -0.004f, 0.03f), v3(0, -0.004f, 0.118f), 0.0068f, 12, GM_BRASS, true);
}
// ---------- gloved hands with real fingers ----------
static void gGloveRing(V3 p, V3 d, float r, int mat) { gCylA(p - d * 0.0013f, p + d * 0.0013f, r * 1.07f, 10, mat, false); }
static void buildHands() {
    // right hand around a pistol grip: origin = grip centre, +y up the grip, +z forward
    GPc = &gp[GP_HANDR];
    gOBox(v3(0.006f, -0.004f, -0.036f), v3(1, 0, 0), v3(0, 1, 0), v3(0, 0, 1), 0.024f, 0.042f, 0.017f, GM_GLOVE);   // palm behind the grip
    gOBox(v3(0.025f, -0.004f, -0.006f), v3(1, 0, 0), v3(0, 1, 0), v3(0, 0, 1), 0.009f, 0.042f, 0.03f, GM_GLOVE);    // back of the hand
    for (int i = 0; i < 4; i++) {
        float y = 0.026f - i * 0.0185f, r = i == 3 ? 0.0074f : 0.0085f;
        std::vector<V3> f = {v3(0.026f, y, 0.016f), v3(0.018f, y, 0.036f), v3(-0.004f, y - 0.002f, 0.04f), v3(-0.021f, y - 0.003f, 0.026f)};
        gCapsules(f, r, GM_GLOVE);
        for (int j = 1; j <= 2; j++) gGloveRing(f[j], norm(f[j + 1] - f[j]), r * (1 - 0.08f * j), GM_RUBBER);   // glove finger seams
        gCapsules({v3(0.0285f, y, 0.010f), v3(0.0285f, y, 0.022f)}, 0.0072f, GM_RUBBER);                       // knuckle guard
    }
    gOBox(v3(0.0345f, -0.004f, -0.006f), v3(1, 0, 0), v3(0, 1, 0), v3(0, 0, 1), 0.0016f, 0.03f, 0.022f, GM_RUBBER, -0.0003f);   // back-of-hand plate
    { std::vector<V3> th = {v3(-0.012f, 0.03f, -0.036f), v3(-0.024f, 0.04f, -0.01f), v3(-0.024f, 0.043f, 0.012f)}; gCapsules(th, 0.0098f, GM_GLOVE); }   // thumb over the top
    gOBox(v3(0.0f, 0.037f, -0.03f), v3(1, 0, 0), v3(0, 1, 0), v3(0, 0, 1), 0.017f, 0.008f, 0.012f, GM_GLOVE);   // web of the thumb
    gCylA(v3(0.01f, -0.04f, -0.05f), v3(0.025f, -0.15f, -0.2f), 0.033f, 16, GM_GLOVE, false);                   // wrist
    gKnurlA(v3(0.022f, -0.13f, -0.175f), v3(0.026f, -0.145f, -0.195f), 0.042f, 14, GM_SLEEVE, false);        // cuff
    gCylA(v3(0.025f, -0.14f, -0.19f), v3(0.06f, -0.36f, -0.46f), 0.047f, 18, GM_SLEEVE, false);              // sleeve
    { V3 a = v3(0.01f, -0.04f, -0.05f), b = v3(0.025f, -0.15f, -0.2f); gCylA(lerp3(a, b, 0.5f), lerp3(a, b, 0.66f), 0.0345f, 16, GM_RUBBER, false);   // wrist strap
      gOBox(lerp3(a, b, 0.58f) + v3(0.034f, 0, 0), v3(1, 0, 0), norm(b - a), v3(0, 0, 1), 0.003f, 0.009f, 0.007f, GM_RUBBER, -0.0003f);                  // buckle
      V3 a2 = v3(0.025f, -0.14f, -0.19f), b2 = v3(0.06f, -0.36f, -0.46f), d2 = norm(b2 - a2); float ft[3] = {0.1f, 0.28f, 0.5f};
      for (int k = 0; k < 3; k++) gCylA(lerp3(a2, b2, ft[k]), lerp3(a2, b2, ft[k]) + d2 * 0.013f, 0.0488f - 0.0004f * k, 18, GM_SLEEVE, false); }   // fabric folds
    // left support hand cupping a forend: origin = forend axis, palm under, fingers up the left side
    GPc = &gp[GP_HANDL];
    gOBox(v3(0.0f, -0.043f, 0.0f), v3(1, 0, 0), v3(0, 1, 0), v3(0, 0, 1), 0.024f, 0.012f, 0.042f, GM_GLOVE);     // palm
    for (int i = 0; i < 4; i++) {
        float z = 0.03f - i * 0.0195f, r = i == 3 ? 0.0072f : 0.0083f;
        std::vector<V3> f = {v3(-0.022f, -0.042f, z), v3(-0.034f, -0.024f, z), v3(-0.036f, 0.0f, z + 0.001f), v3(-0.029f, 0.02f, z + 0.002f)};
        gCapsules(f, r, GM_GLOVE);
        for (int j = 1; j <= 2; j++) gGloveRing(f[j], norm(f[j + 1] - f[j]), r * (1 - 0.08f * j), GM_RUBBER);
    }
    gCapsules({v3(-0.0405f, -0.02f, 0.04f), v3(-0.0405f, -0.02f, -0.04f)}, 0.0058f, GM_RUBBER);   // knuckle guard strip
    { std::vector<V3> th = {v3(0.02f, -0.045f, -0.025f), v3(0.031f, -0.026f, -0.004f), v3(0.032f, -0.006f, 0.016f)}; gCapsules(th, 0.0095f, GM_GLOVE); }
    gCylA(v3(-0.005f, -0.05f, -0.03f), v3(-0.04f, -0.15f, -0.16f), 0.032f, 16, GM_GLOVE, false);
    gKnurlA(v3(-0.034f, -0.135f, -0.14f), v3(-0.04f, -0.15f, -0.16f), 0.041f, 14, GM_SLEEVE, false);
    gCylA(v3(-0.04f, -0.145f, -0.155f), v3(-0.13f, -0.34f, -0.42f), 0.046f, 18, GM_SLEEVE, false);
    { V3 a = v3(-0.005f, -0.05f, -0.03f), b = v3(-0.04f, -0.15f, -0.16f); gCylA(lerp3(a, b, 0.5f), lerp3(a, b, 0.66f), 0.0335f, 16, GM_RUBBER, false);   // wrist strap
      V3 a2 = v3(-0.04f, -0.145f, -0.155f), b2 = v3(-0.13f, -0.34f, -0.42f), d2 = norm(b2 - a2); float ft[3] = {0.1f, 0.28f, 0.5f};
      for (int k = 0; k < 3; k++) gCylA(lerp3(a2, b2, ft[k]), lerp3(a2, b2, ft[k]) + d2 * 0.013f, 0.0468f - 0.0004f * k, 18, GM_SLEEVE, false); }
}
// ---------- helpers for the new guns ----------
// (x,y) profile extruded along z with BOTH ends capped; points are doubled so every corner stays sharp
static void gSlabZ(std::vector<float> px, std::vector<float> py, float z0, float z1, int zs, int mat) {
    std::vector<float> qx, qy; for (size_t i = 0; i < px.size(); i++) { qx.push_back(px[i]); qy.push_back(py[i]); qx.push_back(px[i]); qy.push_back(py[i]); }
    gExtrudeZ(qx, qy, z0, z1, zs, mat, true);
    float cx = 0, cy = 0; int n = (int)px.size(); for (int j = 0; j < n; j++) { cx += px[j]; cy += py[j]; } cx /= n; cy /= n;
    int ci = gV(v3(cx, cy, z0), v3(0, 0, -1), mat);
    for (int j = 0; j < n; j++) { int jp = (j + 1) % n; gT(ci, gV(v3(px[jp], py[jp], z0), v3(0, 0, -1), mat), gV(v3(px[j], py[j], z0), v3(0, 0, -1), mat)); }
}
// symmetric cross-section from the right half (x >= 0, listed bottom to top)
static void gSlabSym(const std::vector<float>& hx, const std::vector<float>& hy, float z0, float z1, int zs, int mat) {
    std::vector<float> px, py;
    for (size_t i = 0; i < hx.size(); i++) { px.push_back(hx[i]); py.push_back(hy[i]); }
    for (size_t i = hx.size(); i-- > 0;) { px.push_back(-hx[i]); py.push_back(hy[i]); }
    gSlabZ(px, py, z0, z1, zs, mat);
}
// thin dark grooves on both flanks (serrations)
static void gSerr(float x, float y0, float y1, float z0, float pitch, int n, float w) {
    for (int k = 0; k < n; k++) for (int sd = -1; sd <= 1; sd += 2) {
        float z = z0 + k * pitch; gBox(sd > 0 ? x : -x - 0.0005f, y0, z, sd > 0 ? x + 0.0005f : -x, y1, z + w, GM_DARK, 1, -0.0005f); }
}
// a box laid along an axis, cut into short pieces (keeps painter's sorting honest inside a magwell)
static void gOBoxSeg(V3 a, V3 b, V3 side, float hx, float hz, int segs, int mat) {
    V3 ay = norm(b - a), ax = norm(side - ay * dot(side, ay)), az = cross(ax, ay);
    for (int i = 0; i < segs; i++) {
        V3 p0 = lerp3(a, b, (float)i / segs), p1 = lerp3(a, b, (float)(i + 1) / segs);
        gOBox((p0 + p1) * 0.5f, ax, ay, az, hx, len(p1 - p0) * 0.5f, hz, mat);
    }
}
// rounded-rectangle loft along z (rifle stock): stations of z, top y, bottom y, half width
struct StockSt { float z, top, bot, hw; };
static void gStock(const std::vector<StockSt>& S, int mat) {
    const int CN = 18; std::vector<std::vector<V3>> P;
    for (const StockSt& s : S) {
        std::vector<V3> row; float cy = (s.top + s.bot) * 0.5f, h = (s.top - s.bot) * 0.5f;
        for (int j = 0; j < CN; j++) {
            float a = 2 * PI * j / CN, cs = cosf(a), sn = sinf(a);
            float fx = (cs >= 0 ? 1 : -1) * powf(fabsf(cs), 0.45f), fy = (sn >= 0 ? 1 : -1) * powf(fabsf(sn), 0.45f);
            row.push_back(v3(s.hw * fx, cy + h * fy, s.z));
        }
        P.push_back(row);
    }
    gGrid(P, true, mat);
    for (int e = 0; e < 2; e++) {   // end caps
        const std::vector<V3>& r = e ? P.back() : P.front(); V3 c = v3(0, 0, 0); for (const V3& q : r) c = c + q; c = c * (1.0f / CN);
        V3 n = v3(0, 0, e ? 1.0f : -1.0f); int ci = gV(c, n, mat);
        for (int j = 0; j < CN; j++) { int a = gV(r[j], n, mat), b = gV(r[(j + 1) % CN], n, mat); if (e) gT(ci, a, b); else gT(ci, b, a); }
    }
}
static void gRound(V3 base, V3 dir, float r, float caseL, float bulletL, int caseMat) {   // a cartridge
    V3 d = norm(dir), tip = base + d * (caseL + bulletL);
    gCylA(base, base + d * caseL, r, 12, caseMat, false);
    gDisc(base, -d, r, 12, caseMat, 0);
    gDisc(base - d * 0.0001f, -d, r * 0.35f, 8, GM_COPPER, -0.0004f);
    std::vector<V3> path; for (int i = 0; i <= 3; i++) { float t = i / 3.0f; path.push_back(base + d * (caseL + bulletL * t)); }
    for (int i = 0; i < 3; i++) gCylA(path[i], path[i + 1], r * 0.92f * (1 - 0.55f * sq((float)i / 3)), 10, GM_COPPER, false);
    gDisc(tip, d, r * 0.35f, 8, GM_COPPER, 0, -1, 0, 0.8f);
}

// ---------- GLOCK 18 (full auto, 33-round extended mag) ----------
static const V3 GL_GT = {0, -0.022f, -0.042f}, GL_GB = {0, -0.124f, -0.072f};   // grip top / bottom
static void buildGlock() {
    GPc = &gp[GP_GLOCK];
    // polymer frame: dust cover with accessory rail, receiver, beavertail
    gSlabSym({0.0105f, 0.0116f, 0.0116f}, {-0.0255f, -0.0235f, -0.0105f}, -0.072f, 0.104f, 6, GM_FDE);
    for (int k = 0; k < 3; k++) gBox(-0.0095f, -0.0259f, 0.06f + k * 0.0125f, 0.0095f, -0.0253f, 0.066f + k * 0.0125f, GM_DARK, 1, -0.0005f);
    for (int sd = -1; sd <= 1; sd += 2) gBox(sd > 0 ? 0.0116f : -0.0121f, -0.0205f, 0.04f, sd > 0 ? 0.0121f : -0.0116f, -0.0185f, 0.1f, GM_DARK, 1, -0.0004f);
    gBox(-0.0118f, -0.034f, -0.075f, 0.0118f, -0.0105f, -0.03f, GM_FDE, 2);
    gBox(-0.0112f, -0.03f, -0.088f, 0.0112f, -0.0205f, -0.07f, GM_FDE);   // beavertail
    gGripLoft(GL_GT, GL_GB, 0.0148f, 0.0215f, 0.022f, GM_FDE, 0.0f, 0.04f, 0.1f);
    // stippled grip panels + thumb ledge texture (darker patches)
    for (int sd = -1; sd <= 1; sd += 2) for (int k = 0; k < 5; k++) {
        V3 c = lerp3(GL_GT, GL_GB, 0.25f + k * 0.13f) + v3(sd * 0.0162f, 0, 0.0f);
        gOBox(c, v3(1, 0, 0), norm(GL_GT - GL_GB), norm(cross(v3(1, 0, 0), norm(GL_GT - GL_GB))), 0.0003f, 0.006f, 0.012f, GM_RUBBER, -0.0004f);
    }
    // trigger guard (square front) + trigger with safety blade
    { std::vector<V3> path = {v3(0, -0.024f, 0.037f), v3(0, -0.05f, 0.037f), v3(0, -0.0556f, 0.031f), v3(0, -0.057f, 0.004f), v3(0, -0.0555f, -0.02f), v3(0, -0.047f, -0.033f), v3(0, -0.032f, -0.04f)};
      gTube(path, 0.0058f, 0.0045f, GM_FDE, v3(0, -0.04f, 0)); }
    { std::vector<V3> path; for (int i = 0; i <= 6; i++) { float t = i / 6.0f; path.push_back(v3(0, -0.019f - 0.026f * t, 0.012f - 0.008f * sinf(PI * t * 0.8f) - 0.004f * t)); }
      gTube(path, 0.0034f, 0.003f, GM_BLACK, v3(0, -0.03f, -0.01f));
      gBox(-0.0011f, -0.038f, 0.004f, 0.0011f, -0.026f, 0.009f, GM_BLACK); }
    // controls: slide stop, takedown, mag release, pins
    gBox(-0.0129f, -0.0145f, -0.014f, -0.0118f, -0.0105f, 0.014f, GM_BLACK);
    gBox(-0.0127f, -0.0128f, 0.012f, -0.0118f, -0.0098f, 0.017f, GM_BLACK);
    for (int sd = -1; sd <= 1; sd += 2) gBox(sd > 0 ? 0.0116f : -0.0124f, -0.0175f, 0.004f, sd > 0 ? 0.0124f : -0.0116f, -0.0118f, 0.0095f, GM_BLACK);
    gBox(-0.0134f, -0.034f, -0.036f, -0.0116f, -0.0255f, -0.0255f, GM_BLACK);
    for (int sd = -1; sd <= 1; sd += 2) { gDisc(v3(sd * 0.0119f, -0.0225f, -0.012f), v3((float)sd, 0, 0), 0.0016f, 10, GM_SATIN, -0.0005f);
                                          gDisc(v3(sd * 0.0119f, -0.016f, 0.024f), v3((float)sd, 0, 0), 0.0016f, 10, GM_SATIN, -0.0005f); }
    // slide (moves)
    GPc = &gp[GP_GLSLIDE];
    gSlabSym({0.0128f, 0.0128f, 0.0098f}, {-0.0105f, 0.0128f, 0.0207f}, -0.084f, 0.1105f, 8, GM_NIT);
    gSlabSym({0.0122f, 0.0122f, 0.0092f}, {-0.0098f, 0.012f, 0.0196f}, 0.1105f, 0.1125f, 1, GM_NIT);   // nose step
    gSerr(0.0128f, -0.0085f, 0.0118f, -0.079f, 0.0046f, 8, 0.0019f);
    gSerr(0.0128f, -0.0085f, 0.0118f, 0.07f, 0.0046f, 6, 0.0019f);
    gBox(0.0128f, 0.0035f, -0.013f, 0.0134f, 0.0196f, 0.033f, GM_DARK, 1, -0.0005f);          // ejection port
    gBox(-0.0005f, 0.0207f, -0.012f, 0.0099f, 0.0211f, 0.031f, GM_ALU, 1, -0.0004f);          // barrel hood in the port
    gBox(0.0129f, 0.0092f, -0.037f, 0.0136f, 0.0132f, -0.006f, GM_NIT);                      // extractor
    gBox(-0.0139f, 0.001f, -0.073f, -0.0128f, 0.0085f, -0.061f, GM_BLACK);                     // full-auto selector
    gDisc(v3(-0.014f, 0.0048f, -0.067f), v3(-1, 0, 0), 0.0026f, 10, GM_BLACK, -0.0004f, -1, 0, 0.5f);
    gBox(-0.009f, -0.006f, -0.0846f, 0.009f, 0.016f, -0.0839f, GM_FDE, 1, -0.0004f);         // slide cover plate
    gBox(-0.0082f, 0.0207f, -0.078f, -0.0024f, 0.0287f, -0.067f, GM_BLACK); gBox(0.0024f, 0.0207f, -0.078f, 0.0082f, 0.0287f, -0.067f, GM_BLACK);
    gBox(-0.0024f, 0.0207f, -0.078f, 0.0024f, 0.0232f, -0.067f, GM_BLACK);                     // rear sight
    gBox(-0.0016f, 0.0207f, 0.1f, 0.0016f, 0.0286f, 0.1065f, GM_BLACK);                        // front sight
    gDisc(v3(0, 0.0262f, 0.0997f), v3(0, 0, -1), 0.0011f, 10, GM_STEEL, -0.0006f);
    for (int sd = -1; sd <= 1; sd += 2) gBox(sd * 0.0025f - 0.0006f, 0.0222f, -0.0784f, sd * 0.0025f + 0.0006f, 0.0278f, -0.0779f, GM_STEEL, 1, -0.0006f);
    gDisc(v3(0, 0, 0.1127f), v3(0, 0, 1), 0.0063f, 16, GM_ALU, -0.0004f);
    gDisc(v3(0, 0, 0.1129f), v3(0, 0, 1), 0.0046f, 14, GM_DARK, -0.0008f);
    // barrel (only seen when the slide is back)
    GPc = &gp[GP_GLBARREL];
    gCylZ(0, 0, 0.0062f, 0.03f, 0.108f, 16, GM_ALU, false, false, 2);
    gBox(-0.0076f, -0.002f, -0.012f, 0.0076f, 0.0102f, 0.031f, GM_ALU);
    // 33-round extended magazine (seated position)
    GPc = &gp[GP_GLMAG];
    { V3 T = norm(GL_GB - GL_GT), top = GL_GT + T * 0.004f + v3(0, 0, 0.004f), bot = top + T * 0.168f;
      gOBoxSeg(top, bot, v3(1, 0, 0), 0.0104f, 0.0158f, 8, GM_FDE);
      V3 F = norm(cross(v3(1, 0, 0), -T));
      gOBox(bot + T * 0.004f + F * 0.002f, v3(1, 0, 0), -T, F, 0.0125f, 0.004f, 0.019f, GM_FDE);                   // base plate
      for (int k = 0; k < 6; k++) gOBox(top + T * (0.105f + k * 0.009f) + v3(0.0105f, 0, 0), v3(1, 0, 0), -T, F, 0.0003f, 0.0012f, 0.011f, GM_DARK, -0.0004f);   // witness ridges
      gRound(top - T * 0.002f + F * -0.009f, F, 0.0048f, 0.0145f, 0.007f, GM_BRASS); }
}

// ---------- DESERT EAGLE .50 AE ----------
static const V3 DE_GT = {0, -0.028f, -0.078f}, DE_GB = {0, -0.136f, -0.102f};
// a flat polygon in the (z,y) plane extruded across x (x0..x1), ear-clipped, with sharp side faces: for building real side profiles
static void gTri3(V3 a, V3 b, V3 c, V3 n, int mat, float bias) {
    if (dot(cross(b - a, c - a), n) > 0) std::swap(b, c);
    int ia = gV(a, n, mat), ib = gV(b, n, mat), ic = gV(c, n, mat); gT(ia, ib, ic, bias);
}
static void gSide(const std::vector<float>& pz, const std::vector<float>& py, float x0, float x1, int mat, float bias = 0) {
    int n = (int)pz.size(); float area = 0; for (int i = 0; i < n; i++) { int j = (i + 1) % n; area += pz[i] * py[j] - pz[j] * py[i]; }
    std::vector<int> v(n); for (int i = 0; i < n; i++) v[i] = i; if (area < 0) std::reverse(v.begin(), v.end());
    std::vector<int> ring = v;   // counter-clockwise order, used for the side walls
    auto cap = [&](int a, int b, int c) {
        gTri3(v3(x1, py[a], pz[a]), v3(x1, py[b], pz[b]), v3(x1, py[c], pz[c]), v3(1, 0, 0), mat, bias);
        gTri3(v3(x0, py[a], pz[a]), v3(x0, py[b], pz[b]), v3(x0, py[c], pz[c]), v3(-1, 0, 0), mat, bias);
    };
    int guard = 0;
    while (v.size() > 3 && guard++ < 2000) {
        bool clipped = false; int m = (int)v.size();
        for (int i = 0; i < m && !clipped; i++) {
            int a = v[(i + m - 1) % m], b = v[i], c = v[(i + 1) % m];
            float cr = (pz[b] - pz[a]) * (py[c] - py[a]) - (py[b] - py[a]) * (pz[c] - pz[a]); if (cr <= 1e-12f) continue;
            bool inside = false;
            for (int k = 0; k < m && !inside; k++) { int p = v[k]; if (p == a || p == b || p == c) continue;
                float d1 = (pz[b] - pz[a]) * (py[p] - py[a]) - (py[b] - py[a]) * (pz[p] - pz[a]), d2 = (pz[c] - pz[b]) * (py[p] - py[b]) - (py[c] - py[b]) * (pz[p] - pz[b]), d3 = (pz[a] - pz[c]) * (py[p] - py[c]) - (py[a] - py[c]) * (pz[p] - pz[c]);
                if (d1 >= -1e-12f && d2 >= -1e-12f && d3 >= -1e-12f) inside = true; }
            if (inside) continue;
            cap(a, b, c); v.erase(v.begin() + i); clipped = true;
        }
        if (!clipped) break;
    }
    if (v.size() == 3) cap(v[0], v[1], v[2]);
    for (int i = 0; i < n; i++) {
        int p = ring[i], q = ring[(i + 1) % n]; float du = pz[q] - pz[p], dv = py[q] - py[p]; float l = sqrtf(du * du + dv * dv); if (l < 1e-7f) continue;
        V3 nn = v3(0, -du / l, dv / l);
        V3 A = v3(x0, py[p], pz[p]), B = v3(x1, py[p], pz[p]), C = v3(x1, py[q], pz[q]), D = v3(x0, py[q], pz[q]);
        if (dot(cross(B - A, C - A), nn) > 0) gQuad(A, D, C, B, nn, mat, bias); else gQuad(A, B, C, D, nn, mat, bias);
    }
}
static void buildDeagle() {
    // the side profile is traced from a photo (pixel coordinates), then scaled to metres and lined up on the grip
    const float K = 0.000355f;
    auto Z = [K](float px) { return -0.09f + (px - 188) * K; };
    auto Y = [K](float py) { return -0.082f + (310 - py) * K; };
    typedef std::vector<std::pair<float, float>> Poly;
    auto SPv = [&](const Poly& pts, float x0, float x1, int mat, float bias = 0) {
        std::vector<float> pz, py; for (auto& p : pts) { pz.push_back(Z(p.first)); py.push_back(Y(p.second)); } gSide(pz, py, x0, x1, mat, bias); };
    // stepped slabs give a rounded, bevelled edge instead of a raw box: outline shrunk by 'in' pixels about its centre
    auto bevelled = [&](const Poly& pts, float hw, int mat, float inpx) {
        float cx = 0, cy = 0; for (auto& p : pts) { cx += p.first; cy += p.second; } cx /= pts.size(); cy /= pts.size();
        Poly q; for (auto& p : pts) { float dx = p.first - cx, dy = p.second - cy, l = sqrtf(dx * dx + dy * dy); float k = l > 1 ? (l - inpx) / l : 1; q.push_back({cx + dx * k, cy + dy * k}); }
        SPv(q, -hw, hw, mat); SPv(pts, -hw * 0.9f, hw * 0.9f, mat); };
    GPc = &gp[GP_DEAGLE];
    // ---- barrel (fixed): wedge shroud with a long rail, groove, muzzle crown and front sight
    SPv({{372, 30}, {842, 30}, {842, 100}, {372, 100}}, -0.0115f, 0.0115f, GM_STEEL);
    gRail(-0.0062f, 0.0062f, Y(30), Z(385), Z(800), GM_STEEL);
    // fill the shroud: solid wedge under the muzzle down to the dust cover, and the ramp up from the slide top to the rail
    SPv({{690, 98}, {842, 100}, {842, 148}, {690, 150}}, -0.0102f, 0.0102f, GM_STEEL);
    SPv({{820, 100}, {842, 100}, {842, 148}, {820, 148}}, -0.0108f, 0.0108f, GM_STEEL);
    SPv({{318, 48}, {372, 30}, {372, 100}, {318, 100}}, -0.0115f, 0.0115f, GM_STEEL);
    gBox(-0.0060f, Y(31), Z(318), 0.0060f, Y(30) + 0.0004f, Z(372), GM_SATIN);
    for (int k = 0; k < 4; k++) gBox(-0.0100f, Y(58 + k * 12), Z(700), 0.0100f, Y(56 + k * 12), Z(842), GM_DARK, 1, -0.0003f);
    gBox(-0.0066f, Y(31), Z(380), 0.0066f, Y(30) + 0.0006f, Z(842), GM_STEEL);   // bright top of the rail
    for (int sd = -1; sd <= 1; sd += 2) gBox(sd > 0 ? 0.0115f : -0.0119f, Y(64), Z(520), sd > 0 ? 0.0119f : -0.0115f, Y(61), Z(800), GM_DARK, 1, -0.0004f);   // long barrel groove
    gDisc(v3(0, Y(65), Z(842) + 0.0002f), v3(0, 0, 1), 0.0096f, 20, GM_STEEL, -0.0003f);
    gDisc(v3(0, Y(65), Z(842) + 0.0004f), v3(0, 0, 1), 0.0074f, 20, GM_DARK, -0.0007f);
    SPv({{790, 30}, {796, 6}, {832, 6}, {838, 30}}, -0.0026f, 0.0026f, GM_STEEL);
    gBox(-0.0008f, Y(24), Z(822), 0.0008f, Y(10), Z(826), GM_STEEL, 1, -0.0004f);   // sight dot
    // ---- frame: beavertail, tang, long dust cover, solid body round the trigger
    bevelled({{5, 176}, {38, 162}, {108, 150}, {330, 148}, {812, 148}, {814, 160}, {792, 174}, {452, 178}, {447, 192}, {330, 198}, {300, 178}, {150, 174}, {62, 182}}, 0.0128f, GM_SATIN, 3.0f);
    SPv({{40, 56}, {64, 50}, {108, 62}, {108, 96}, {80, 88}, {52, 72}}, -0.0042f, 0.0042f, GM_STEEL);   // hammer spur
    for (int k = 0; k < 5; k++) gBox(-0.0043f, Y(80 - k * 4), Z(52 + k * 5), 0.0043f, Y(78 - k * 4), Z(52 + k * 5) + 0.003f, GM_STEEL, 1, -0.0004f);
    // ---- grip: flat panelled sides with a stippled rubber insert, a back strap and a magazine base plate
    {
        Poly g = {{148, 160}, {292, 166}, {284, 200}, {268, 300}, {248, 400}, {236, 458}, {75, 440}, {64, 420}, {78, 350}, {105, 270}, {128, 205}};
        SPv(g, -0.0146f, 0.0146f, GM_SATIN);
        Poly in = {{160, 174}, {280, 178}, {274, 210}, {258, 300}, {240, 400}, {230, 446}, {88, 430}, {80, 418}, {92, 352}, {116, 274}, {140, 208}};
        for (int sd = -1; sd <= 1; sd += 2) SPv(in, sd > 0 ? 0.0146f : -0.0171f, sd > 0 ? 0.0171f : -0.0146f, GM_RUBBER);
        for (int sd = -1; sd <= 1; sd += 2) for (int r = 0; r < 12; r++) for (int c = 0; c < 6; c++) {   // stipple
            float t = 0.08f + r * 0.075f, back = lerpf(150, 82, t) + 12, front = lerpf(278, 238, t) - 10, px = lerpf(back, front, (c + ((r & 1) ? 0.5f : 0.0f) + 0.3f) / 6.0f), py = 186 + t * 250;
            gDisc(v3(sd * 0.0172f, Y(py), Z(px)), v3((float)sd, 0, 0), 0.0011f, 6, GM_DARK, -0.0003f);
        }
        for (int sd = -1; sd <= 1; sd += 2) { gScrew(v3(sd * 0.0172f, Y(215), Z(205)), v3((float)sd, 0, 0), 0.0024f, GM_STEEL); gScrew(v3(sd * 0.0172f, Y(395), Z(150)), v3((float)sd, 0, 0), 0.0022f, GM_STEEL); }
        gDisc(v3(0.0172f, Y(300), Z(170)), v3(1, 0, 0), 0.0078f, 14, GM_STEEL, -0.0003f);   // maker's badge
        gDisc(v3(0.0173f, Y(300), Z(170)), v3(1, 0, 0), 0.0050f, 14, GM_DARK, -0.0007f);
        SPv({{98, 452}, {268, 468}, {270, 490}, {100, 474}}, -0.0176f, 0.0176f, GM_STEEL);   // magazine base plate
    }
    // ---- trigger guard (thick, hooked) and trigger
    { std::vector<V3> path; const float gp_[7][2] = {{447, 178}, {455, 224}, {432, 258}, {388, 272}, {348, 260}, {322, 228}, {302, 194}};
      for (int i = 0; i < 7; i++) path.push_back(v3(0, Y(gp_[i][1]), Z(gp_[i][0])));
      gTube(path, 0.0066f, 0.0088f, GM_SATIN, v3(0, Y(225), Z(385))); }
    { std::vector<V3> path = {v3(0, Y(192), Z(380)), v3(0, Y(212), Z(366)), v3(0, Y(240), Z(348))};
      gTube(path, 0.0034f, 0.0042f, GM_STEEL, v3(0, Y(225), Z(430))); }
    gBox(-0.0146f, Y(178), Z(395), -0.0130f, Y(160), Z(474), GM_STEEL);   // slide stop lever
    gBox(-0.0156f, Y(215), Z(330), -0.0134f, Y(203), Z(348), GM_STEEL);   // mag release button
    // ---- slide (moves)
    GPc = &gp[GP_DESLIDE];
    bevelled({{105, 64}, {120, 48}, {770, 48}, {778, 60}, {778, 140}, {768, 148}, {135, 148}, {112, 130}, {105, 100}}, 0.0158f, GM_STEEL, 3.0f);
    gBox(-0.0140f, Y(48) - 0.0001f, Z(124), 0.0140f, Y(48) + 0.0004f, Z(766), GM_STEEL);   // polished top edge
    for (int sd = -1; sd <= 1; sd += 2) gBox(sd > 0 ? 0.0140f : -0.0146f, Y(148) + 0.0004f, Z(138), sd > 0 ? 0.0146f : -0.0140f, Y(148) + 0.0009f, Z(764), GM_STEEL);
    SPv({{140, 50}, {146, 12}, {158, 6}, {196, 6}, {204, 50}}, -0.0075f, 0.0075f, GM_STEEL);   // rear sight blade
    gBox(-0.0016f, Y(26), Z(204), 0.0016f, Y(8), Z(204) + 0.0006f, GM_DARK, 1, -0.0004f);
    gBox(-0.0075f, Y(7), Z(150), 0.0075f, Y(6) + 0.0004f, Z(194), GM_STEEL);
    { V3 ey = norm(v3(0, 90, 55)), ez = norm(v3(0, -55, 90)); float hl = 0.5f * sqrtf(90 * 90 + 55 * 55) * K;
      for (int sd = -1; sd <= 1; sd += 2) for (int k = 0; k < 10; k++) { float px = 232 + k * 12.5f;
          V3 c = v3(sd * 0.0159f, Y(98), Z(px));
          gOBox(c, v3(1, 0, 0), ey, ez, 0.0006f, hl * 0.9f, 0.00075f, GM_DARK, -0.0004f); } }
    gBox(0.0158f, Y(114), Z(560), 0.0164f, Y(76), Z(650), GM_DARK, 1, -0.0005f);   // ejection port
    for (int sd = -1; sd <= 1; sd += 2) {   // ambidextrous safety
        V3 c = v3(sd * 0.0166f, Y(62), Z(155));
        gCylA(c - v3(sd * 0.0008f, 0, 0), c + v3(sd * 0.0012f, 0, 0), 0.0068f, 16, GM_STEEL, true);
        gBox(sd > 0 ? 0.0166f : -0.0178f, Y(62) + 0.001f, Z(150), sd > 0 ? 0.0178f : -0.0166f, Y(62) + 0.006f, Z(205), GM_STEEL);
        if (sd < 0) gDisc(c + v3(-0.0014f, -0.0025f, 0.002f), v3(-1, 0, 0), 0.0012f, 8, GM_RED, -0.0006f);
    }
    // ---- 7-round steel magazine
    GPc = &gp[GP_DEMAG];
    { V3 T = norm(DE_GB - DE_GT), top = DE_GT + T * 0.004f + v3(0, 0, 0.003f), bot = top + T * 0.103f;
      gOBoxSeg(top, bot, v3(1, 0, 0), 0.0112f, 0.0215f, 6, GM_SATIN);
      V3 F = norm(cross(v3(1, 0, 0), -T));
      (void)F; }
}

// ---------- M24 SWS (Remington 700 action, HS composite stock, 10x scope) ----------
static const float M24_BB = 0.045f, M24_SY = 0.093f;
static void buildM24() {
    const float BB = M24_BB, SY = M24_SY;
    GPc = &gp[GP_M24];
    gStock({{-0.468f, 0.06f, -0.104f, 0.019f}, {-0.43f, 0.064f, -0.1f, 0.0205f}, {-0.33f, 0.064f, -0.08f, 0.0215f}, {-0.22f, 0.058f, -0.05f, 0.0205f},
            {-0.155f, 0.046f, -0.04f, 0.0175f}, {-0.125f, 0.042f, -0.075f, 0.0168f}, {-0.095f, 0.038f, -0.112f, 0.017f}, {-0.07f, 0.034f, -0.108f, 0.018f},
            {-0.045f, 0.032f, -0.04f, 0.021f}, {0.02f, 0.032f, -0.028f, 0.0225f}, {0.15f, 0.033f, -0.03f, 0.0232f}, {0.28f, 0.032f, -0.027f, 0.022f},
            {0.335f, 0.029f, -0.02f, 0.019f}, {0.35f, 0.024f, -0.012f, 0.014f}}, GM_OD);
    // adjustable butt: spacers + plate + recoil pad
    gBox(-0.018f, -0.1f, -0.478f, 0.018f, 0.058f, -0.468f, GM_GMET);
    gBox(-0.0165f, -0.097f, -0.49f, 0.0165f, 0.055f, -0.478f, GM_SATIN);
    gBox(-0.019f, -0.104f, -0.505f, 0.019f, 0.061f, -0.49f, GM_RUBBER);
    for (int k = 0; k < 7; k++) gBox(-0.0192f, -0.098f + k * 0.022f, -0.5055f, 0.0192f, -0.095f + k * 0.022f, -0.5045f, GM_DARK, 1, -0.0004f);
    gKnurlA(v3(-0.022f, -0.02f, -0.484f), v3(0.022f, -0.02f, -0.484f), 0.0055f, 10, GM_GMET, true);
    // round receiver, recoil lug, scope bases
    gLatheZ(0, BB, {-0.112f, -0.107f, 0.107f, 0.112f}, {0.0158f, 0.0172f, 0.0172f, 0.0158f}, 24, GM_GMET, true, true);
    gBox(0.0168f, BB - 0.003f, -0.032f, 0.0176f, BB + 0.012f, 0.036f, GM_DARK, 1, -0.0005f);   // loading / ejection port
    gBox(-0.0175f, BB - 0.004f, 0.075f, 0.0175f, BB + 0.004f, 0.083f, GM_GMET);
    gBox(-0.009f, BB + 0.015f, -0.1f, 0.009f, BB + 0.021f, -0.03f, GM_GMET); gBox(-0.009f, BB + 0.015f, 0.04f, 0.009f, BB + 0.021f, 0.1f, GM_GMET);
    // heavy barrel, crown, hooded front sight
    gLatheZ(0, BB, {0.107f, 0.125f, 0.2f, 0.45f, 0.69f, 0.735f}, {0.0148f, 0.0148f, 0.0142f, 0.0122f, 0.0106f, 0.0106f}, 22, GM_GMET, true, false);
    gDisc(v3(0, BB, 0.7353f), v3(0, 0, 1), 0.0072f, 14, GM_SATIN, -0.0004f);
    gDisc(v3(0, BB, 0.7356f), v3(0, 0, 1), 0.0039f, 12, GM_DARK, -0.0008f);
    gBox(-0.006f, BB + 0.009f, 0.695f, 0.006f, BB + 0.014f, 0.725f, GM_GMET);
    gLatheZ(0, BB + 0.022f, {0.698f, 0.722f}, {0.0085f, 0.0085f}, 16, GM_GMET, false, false);
    gBox(-0.0009f, BB + 0.014f, 0.708f, 0.0009f, BB + 0.0225f, 0.712f, GM_GMET);
    // hinged floorplate, trigger guard, trigger, sling studs
    gBox(-0.0125f, -0.033f, -0.035f, 0.0125f, -0.0275f, 0.075f, GM_GMET);
    gScrew(v3(0, -0.0333f, 0.068f), v3(0, -1, 0), 0.0028f, GM_GMET); gScrew(v3(0, -0.0333f, -0.078f), v3(0, -1, 0), 0.0028f, GM_GMET);
    { std::vector<V3> path = {v3(0, -0.028f, -0.025f), v3(0, -0.05f, -0.03f), v3(0, -0.058f, -0.045f), v3(0, -0.057f, -0.07f), v3(0, -0.048f, -0.083f), v3(0, -0.03f, -0.085f)};
      gTube(path, 0.0065f, 0.0035f, GM_GMET, v3(0, -0.04f, -0.055f)); }
    { std::vector<V3> path; for (int i = 0; i <= 6; i++) { float t = i / 6.0f; path.push_back(v3(0, -0.03f - 0.018f * t, -0.05f - 0.005f * sinf(PI * t * 0.9f))); }
      gTube(path, 0.0028f, 0.0026f, GM_SATIN, v3(0, -0.04f, -0.06f)); }
    for (int k = 0; k < 2; k++) { float z = k ? 0.3f : -0.38f, y = k ? -0.025f : -0.088f;
        gCylA(v3(0, y, z), v3(0, y - 0.008f, z), 0.004f, 10, GM_SATIN, true);
        gKnurlA(v3(-0.004f, y - 0.012f, z), v3(0.004f, y - 0.012f, z), 0.0045f, 8, GM_SATIN, false); }
    // scope: rings, 30 mm tube, eyepiece, objective bell, turrets, glass
    for (int r = 0; r < 2; r++) { float z = r ? 0.06f : -0.075f;
        gBox(-0.0125f, BB + 0.021f, z, 0.0125f, SY - 0.012f, z + 0.02f, GM_PARK);
        gLatheZ(0, SY, {z, z + 0.02f}, {0.0188f, 0.0188f}, 22, GM_PARK, true, true);
        for (int sd = -1; sd <= 1; sd += 2) gScrew(v3(sd * 0.019f, SY + 0.009f, z + 0.01f), v3((float)sd, 0, 0), 0.0024f, GM_BLACK); }
    gCylZ(0, SY, 0.0152f, -0.12f, 0.17f, 26, GM_PARK, false, false, 4);
    gLatheZ(0, SY, {0.17f, 0.2f, 0.24f, 0.272f, 0.276f}, {0.0152f, 0.021f, 0.0262f, 0.0262f, 0.0245f}, 28, GM_PARK, false, false);
    gDisc(v3(0, SY, 0.2755f), v3(0, 0, 1), 0.0245f, 28, GM_GLASS, -0.0005f, -1, 0, 0.35f);
    gLatheZ(0, SY, {-0.12f, -0.135f, -0.15f, -0.19f, -0.193f}, {0.0152f, 0.0185f, 0.0198f, 0.0198f, 0.0185f}, 26, GM_PARK, false, false);
    gKnurlZ(0, SY, 0.0206f, -0.168f, -0.152f, 20, GM_RUBBER);
    gDisc(v3(0, SY, -0.1928f), v3(0, 0, -1), 0.017f, 22, GM_GLASS, -0.0005f, -1, 0, 0.3f);
    gKnurlA(v3(0, SY + 0.014f, 0.0f), v3(0, SY + 0.036f, 0.0f), 0.0118f, 14, GM_PARK, true);
    gKnurlA(v3(0.014f, SY, 0.0f), v3(0.034f, SY, 0.0f), 0.0112f, 14, GM_PARK, true);
    gLatheZ(0, SY, {-0.11f, -0.095f}, {0.0172f, 0.0172f}, 22, GM_PARK, false, false);
    // bolt (moves): body, shroud, straight handle with round knob
    GPc = &gp[GP_M24BOLT];
    gLatheZ(0, BB, {-0.135f, -0.132f, -0.118f, -0.112f}, {0.008f, 0.0118f, 0.0118f, 0.0098f}, 18, GM_PARK, false, false);
    gDisc(v3(0, BB, -0.135f), v3(0, 0, -1), 0.008f, 18, GM_PARK, 0, -1, 0, 0.3f);
    gLatheZ(0, BB, {-0.112f, -0.06f}, {0.0094f, 0.0094f}, 18, GM_SATIN, false, false);
    { V3 a = v3(0.008f, BB, -0.088f), b = v3(0.042f, BB - 0.027f, -0.094f), d = norm(b - a);
      gCylA(a, b, 0.0036f, 10, GM_SATIN, false);
      gCylA(b - d * 0.002f, b + d * 0.012f, 0.0082f, 14, GM_SATIN, false);
      gDisc(b + d * 0.012f, d, 0.0082f, 14, GM_SATIN, 0, -1, 0, 0.8f); gDisc(b - d * 0.002f, -d, 0.0082f, 14, GM_SATIN, 0, -1, 0, 0.6f); }
    // a 7.62 round (for loading through the port)
    GPc = &gp[GP_M24ROUND];
    gRound(v3(0, 0, -0.035f), v3(0, 0, 1), 0.006f, 0.051f, 0.02f, GM_BRASS);
}

// ---------- flat decal quad (alpha-textured), subdivided so the gun lighting follows the surface ----------
static void gDecal(V3 a, V3 b, V3 c, V3 d, V3 n, int mat, int tile, float u0, float v0, float u1, float v1, int nu, int nv, float bias = -0.0015f) {
    std::vector<int> I((nu + 1) * (nv + 1));
    for (int j = 0; j <= nv; j++) for (int i = 0; i <= nu; i++) {
        float s = (float)i / nu, t = (float)j / nv;
        V3 p = lerp3(lerp3(a, b, s), lerp3(d, c, s), t);
        I[j * (nu + 1) + i] = gV(p, n, mat, atU(tile, lerpf(u0, u1, s)), atV(tile, lerpf(v0, v1, t)));
    }
    for (int j = 0; j < nv; j++) for (int i = 0; i < nu; i++) {
        int p0 = I[j * (nu + 1) + i], p1 = I[j * (nu + 1) + i + 1], p2 = I[(j + 1) * (nu + 1) + i + 1], p3 = I[(j + 1) * (nu + 1) + i];
        gT(p0, p1, p2, bias); gT(p0, p2, p3, bias);
    }
}
// a decal on a vertical flank (x = const). zA..zB along the barrel, yA..yB up. 'side' = +1 right flank, -1 left flank.
// (x,y,z is left-handed here: looking at the right flank, +z runs to the right; on the left flank the text is flipped so it still reads correctly)
static void gFlankDecal(float x, int side, float zA, float zB, float yA, float yB, int mat, int tile, float u0, float v0, float u1, float v1, int nu, int nv, float bias = -0.0015f) {
    if (side < 0) gDecal(v3(x, yA, zB), v3(x, yA, zA), v3(x, yB, zA), v3(x, yB, zB), v3(-1, 0, 0), mat, tile, u0, v1, u1, v0, nu, nv, bias);
    else gDecal(v3(x, yA, zA), v3(x, yA, zB), v3(x, yB, zB), v3(x, yB, zA), v3(1, 0, 0), mat, tile, u0, v1, u1, v0, nu, nv, bias);
}

// ---------- TAURUS PT92 AFS (polished stainless, walnut grips, 15 round magazine) ----------
static const V3 PT_GT = {0, -0.004f, -0.047f}, PT_GB = {0, -0.104f, -0.0688f};
static const float PT_TRAVEL = 0.040f;
static void buildPT92() {
    int savedQ = gQuadMax; gQuadMax = 5;
    const V3 T = norm(PT_GB - PT_GT);
    // ---- frame: dust cover, rails, barrel, grip core ----
    GPc = &gp[GP_PT];
    gSlabSym({0.0092f, 0.0098f, 0.0098f}, {-0.0205f, -0.0150f, -0.0030f}, -0.0720f, 0.0950f, 5, GM_STEEL);
    gBox(-0.0100f, -0.0055f, -0.0720f, 0.0100f, -0.0030f, -0.0300f, GM_STEEL);                       // rear rail block
    // barrel with chamber block, locking lug and crowned muzzle
    gLatheZ(0, 0.0115f, {0.0f, 0.004f, 0.102f, 0.1135f, 0.1160f, 0.1215f}, {0.0072f, 0.0078f, 0.0078f, 0.0078f, 0.0083f, 0.0074f}, 20, GM_STEEL, true, false);
    gBox(-0.0090f, 0.0020f, 0.0f, 0.0090f, 0.0190f, 0.034f, GM_STEEL, 3);
    gBox(-0.0046f, -0.0030f, 0.036f, 0.0046f, 0.0050f, 0.070f, GM_DARK);
    gDisc(v3(0, 0.0115f, 0.1217f), v3(0, 0, 1), 0.0043f, 14, GM_DARK, -0.0006f);
    for (int s = -1; s <= 1; s += 2) {   // ejection port + chamber slot (dark)
        gBox(s > 0 ? 0.0 : -0.0050f, 0.0185f, 0.004f, s > 0 ? 0.0050f : 0.0f, 0.0192f, 0.030f, GM_DARK, 1, -0.0004f);
    }
    // grip core (backstrap, front strap) from the photo's side profile
    std::vector<float> gz = {-0.072f, -0.076f, -0.082f, -0.087f, -0.090f, -0.0475f, -0.040f, -0.030f, -0.0235f, -0.022f};
    std::vector<float> gy = {-0.004f, -0.020f, -0.045f, -0.072f, -0.103f, -0.104f, -0.072f, -0.040f, -0.0165f, -0.004f};
    gExtrudeX(gz, gy, -0.0100f, 0.0100f, GM_STEEL);
    { float cz = 0, cy = 0; for (size_t i = 0; i < gz.size(); i++) { cz += gz[i]; cy += gy[i]; } cz /= gz.size(); cy /= gy.size();
      for (int sd = -1; sd <= 1; sd += 2) for (int layer = 0; layer < 2; layer++) {
          float kz = layer ? 0.80f : 0.945f, ky = layer ? 0.925f : 0.985f;
          std::vector<float> pz, py; for (size_t i = 0; i < gz.size(); i++) { pz.push_back(cz + (gz[i] - cz) * kz); py.push_back(cy + (gy[i] - cy) * ky); }
          float xa = layer ? 0.0150f : 0.0100f, xb = layer ? 0.0166f : 0.0150f;
          if (sd > 0) gExtrudeX(pz, py, xa, xb, GM_WOOD); else gExtrudeX(pz, py, -xb, -xa, GM_WOOD);
      } }
    for (int sd = -1; sd <= 1; sd += 2) {
        float x = sd * 0.0168f; V3 n = v3((float)sd, 0, 0);
        gDisc(v3(x, -0.052f, -0.074f), n, 0.0049f, 20, GM_BRASS, -0.0012f, -1, 0, 0.30f);          // Taurus medallion
        gDisc(v3(x + sd * 0.0003f, -0.052f, -0.074f), n, 0.0038f, 16, GM_SATIN, -0.0020f, -1, 0, 0.2f);
        gDisc(v3(x + sd * 0.0005f, -0.052f, -0.074f), n, 0.0016f, 10, GM_BRASS, -0.0026f, -1, 0, 0.5f);
        gScrew(v3(x, -0.027f, -0.063f), n, 0.0028f, GM_STEEL);                                      // grip screws
        gScrew(v3(x, -0.088f, -0.078f), n, 0.0028f, GM_STEEL);
        gDisc(v3(sd * 0.0107f, -0.041f, -0.0268f), n, 0.0044f, 16, GM_STEEL, -0.0010f, -1, 0, 0.35f);   // magazine release button
        gDisc(v3(sd * 0.0110f, -0.041f, -0.0268f), n, 0.0026f, 12, GM_SATIN, -0.0016f, -1, 0, 0.4f);
        gDisc(v3(sd * 0.0100f, -0.0112f, 0.0230f), n, 0.0050f, 16, GM_STEEL, -0.0010f, -1, 0, 0.3f);    // take-down pin
        gDisc(v3(sd * 0.0103f, -0.0112f, 0.0230f), n, 0.0030f, 12, GM_DARK, -0.0016f);
        gBox(sd > 0 ? 0.0098f : -0.0114f, -0.0150f, 0.0300f, sd > 0 ? 0.0114f : -0.0098f, -0.0112f, 0.0450f, GM_STEEL);   // take-down lever
        gBox(sd > 0 ? 0.0098f : -0.0116f, -0.0105f, -0.0200f, sd > 0 ? 0.0116f : -0.0098f, -0.0068f, 0.0030f, GM_STEEL);   // slide stop
        gBox(sd > 0 ? 0.0098f : -0.0114f, -0.0108f, -0.0235f, sd > 0 ? 0.0114f : -0.0098f, -0.0068f, -0.0200f, GM_SATIN);
    }
    // lanyard loop under the grip
    { std::vector<V3> ring; for (int i = 0; i <= 12; i++) { float a = PI * i / 12; ring.push_back(v3(0, -0.109f - 0.0055f * sinf(a), -0.0690f + 0.0065f * cosf(a))); }
      gTube(ring, 0.0016f, 0.0018f, GM_SATIN, v3(0, -0.108f, -0.069f)); }
    // beavertail spur
    { std::vector<float> bz = {-0.060f, -0.072f, -0.084f, -0.0905f, -0.0895f, -0.078f, -0.060f}, by = {-0.0030f, -0.0030f, -0.0045f, -0.0085f, -0.0135f, -0.0125f, -0.0100f};
      gExtrudeX(bz, by, -0.0092f, 0.0092f, GM_STEEL); }
    // trigger guard
    { std::vector<V3> path = {v3(0, -0.0200f, 0.0340f), v3(0, -0.0330f, 0.0350f), v3(0, -0.0440f, 0.0300f), v3(0, -0.0500f, 0.0170f), v3(0, -0.0525f, 0.0010f),
                              v3(0, -0.0495f, -0.0150f), v3(0, -0.0410f, -0.0245f), v3(0, -0.0300f, -0.0290f), v3(0, -0.0180f, -0.0295f)};
      gTube(path, 0.0050f, 0.0050f, GM_STEEL, v3(0, -0.036f, 0.003f)); }

    // ---- slide ----
    GPc = &gp[GP_PTSLIDE]; gQuadMax = 9;
    gSlabSym({0.0105f, 0.0123f, 0.0123f, 0.0108f, 0.0070f}, {-0.0030f, -0.0005f, 0.0175f, 0.0207f, 0.0215f}, -0.0760f, 0.0f, 9, GM_STEEL);
    { std::vector<float> wz = {-0.0010f, -0.0010f, 0.0800f, 0.1135f, 0.1135f, 0.1030f}, wy = {-0.0030f, 0.0215f, 0.0215f, 0.0187f, 0.0010f, -0.0030f};
      gExtrudeX(wz, wy, -0.0123f, -0.0093f, GM_STEEL); gExtrudeX(wz, wy, 0.0093f, 0.0123f, GM_STEEL); }
    gBox(-0.0123f, -0.0030f, 0.1020f, 0.0123f, 0.0187f, 0.1135f, GM_STEEL, 1);                  // front bridge
    gBox(-0.0093f, -0.0030f, 0.0f, 0.0093f, -0.0024f, 0.1020f, GM_DARK);                         // inside floor
    gDisc(v3(0, 0.0115f, 0.11358f), v3(0, 0, 1), 0.0088f, 18, GM_DARK, -0.0005f);                // barrel hole
    gQuadMax = 5;
    // sights (black, with white dots)
    gBox(-0.0056f, 0.0215f, -0.0600f, -0.0017f, 0.0266f, -0.0480f, GM_BLACK);
    gBox(0.0017f, 0.0215f, -0.0600f, 0.0056f, 0.0266f, -0.0480f, GM_BLACK);
    gBox(-0.0017f, 0.0215f, -0.0600f, 0.0017f, 0.0238f, -0.0480f, GM_BLACK);
    gDisc(v3(-0.0037f, 0.0247f, -0.06008f), v3(0, 0, -1), 0.0011f, 10, GM_SATIN, -0.0008f);
    gDisc(v3(0.0037f, 0.0247f, -0.06008f), v3(0, 0, -1), 0.0011f, 10, GM_SATIN, -0.0008f);
    gBox(-0.0030f, 0.0190f, 0.0970f, 0.0030f, 0.0215f, 0.1090f, GM_STEEL);                       // dovetail
    gBox(-0.0016f, 0.0215f, 0.0990f, 0.0016f, 0.0262f, 0.1068f, GM_BLACK);
    gDisc(v3(0, 0.0243f, 0.09895f), v3(0, 0, -1), 0.0010f, 10, GM_SATIN, -0.0008f);
    // ambidextrous safety / de-cocking levers, slid-mounted
    for (int sd = -1; sd <= 1; sd += 2) {
        float x = sd * 0.0127f; V3 n = v3((float)sd, 0, 0);
        gDisc(v3(x, 0.0125f, -0.0690f), n, 0.0074f, 18, GM_STEEL, -0.0030f, -1, 0, 0.2f);
        gDisc(v3(x + sd * 0.0003f, 0.0125f, -0.0690f), n, 0.0030f, 12, GM_SATIN, -0.0042f, -1, 0, 0.3f);
        V3 a = v3(0, 0.0125f, -0.0690f), b = v3(0, 0.0232f, -0.0510f), d = norm(b - a), up = norm(cross(d, v3(1, 0, 0))); if (up.y < 0) up = -up;
        gOBox((a + b) * 0.5f + v3(sd * 0.0142f, 0, 0), v3(1, 0, 0), up, d, 0.0014f, 0.0034f, len(b - a) * 0.5f + 0.001f, GM_STEEL, -0.0035f);
        for (int k = 0; k < 4; k++) gOBox(a + d * (0.007f + k * 0.0038f) + v3(sd * 0.0157f, 0, 0), v3(1, 0, 0), up, d, 0.0002f, 0.0031f, 0.0007f, GM_DARK, -0.0048f);
    }
    // serrations and engraving come from the decal tiles
    for (int sd = -1; sd <= 1; sd += 2) {
        float x = sd * 0.01245f;
        gFlankDecal(x, sd, -0.0630f, -0.0055f, 0.0010f, 0.0198f, GM_STEEL, T_GSER, 0.0f, 0.0f, 1.0f, 1.0f, 8, 1);
        gFlankDecal(x, sd, 0.0095f, 0.0515f, 0.0045f, 0.0160f, GM_STEEL, T_GPT, 0.0f, 0.0f, 1.0f, 0.5f, 5, 1);
        gFlankDecal(x, sd, 0.0540f, 0.0900f, 0.0045f, 0.0160f, GM_STEEL, T_GPT, 0.0f, 0.5f, 1.0f, 1.0f, 4, 1);
    }

    // ---- hammer (ring hammer behind the slide) ----
    GPc = &gp[GP_PTHAM];
    gCylA(v3(-0.0042f, 0.0080f, -0.0825f), v3(0.0042f, 0.0080f, -0.0825f), 0.0050f, 14, GM_SATIN, true);
    gDisc(v3(-0.00425f, 0.0080f, -0.0825f), v3(-1, 0, 0), 0.0028f, 10, GM_DARK, -0.0006f);
    gDisc(v3(0.00425f, 0.0080f, -0.0825f), v3(1, 0, 0), 0.0028f, 10, GM_DARK, -0.0006f);
    gBox(-0.0042f, -0.0030f, -0.0850f, 0.0042f, 0.0040f, -0.0800f, GM_SATIN);
    // ---- trigger ----
    GPc = &gp[GP_PTTRIG];
    { std::vector<V3> path = {v3(0, -0.0090f, 0.0045f), v3(0, -0.0190f, -0.0010f), v3(0, -0.0300f, -0.0030f), v3(0, -0.0400f, 0.0005f), v3(0, -0.0460f, 0.0090f)};
      gTube(path, 0.0030f, 0.0032f, GM_SATIN, v3(0, -0.03f, 0.012f)); }
    // ---- 15-round magazine ----
    GPc = &gp[GP_PTMAG];
    { V3 top = PT_GT + T * 0.004f + v3(0, 0, 0.003f), bot = top + T * 0.100f;
      gOBoxSeg(top, bot, v3(1, 0, 0), 0.0098f, 0.0200f, 7, GM_BLACK);
      V3 F = norm(cross(v3(1, 0, 0), -T));
      for (int sd = -1; sd <= 1; sd += 2) for (int k = 0; k < 7; k++)      // witness holes
          gDisc(top + T * (0.020f + k * 0.0115f) + F * 0.010f + v3(sd * 0.0099f, 0, 0), v3((float)sd, 0, 0), 0.0016f, 8, GM_DARK, -0.0005f);
      gOBox(bot + T * 0.004f - F * 0.001f, v3(1, 0, 0), -T, F, 0.0118f, 0.0045f, 0.0235f, GM_POLY);   // base plate
      for (int k = 0; k < 5; k++) gOBox(bot + T * 0.0092f - F * (0.014f - k * 0.0065f), v3(1, 0, 0), -T, F, 0.0120f, 0.0004f, 0.0006f, GM_DARK, -0.0004f);
      gRound(top - T * 0.002f + F * -0.011f, F, 0.0048f, 0.0145f, 0.007f, GM_BRASS); }
    gQuadMax = savedQ;
}

// ---------- engraved markings on the older guns (decals: no extra depth cost) ----------
// ---------- SMITH & WESSON MODEL 1917 (.45 ACP, deep blued steel, smooth walnut, lanyard ring) ----------
// built on the same cylinder / crane / hammer / trigger geometry as the .50 revolver so it shares its reload
static void buildSW1917() {
    int savedQ = gQuadMax; gQuadMax = 4;
    // ---- frame + barrel ----
    GPc = &gp[GP_SWFRAME];
    // tapered round barrel, thicker shank at the frame, crowned muzzle
    gLatheZ(0, 0, {0.0355f, 0.049f, 0.054f, 0.100f, 0.186f, 0.1895f, 0.1912f}, {0.0104f, 0.0104f, 0.0085f, 0.0079f, 0.0071f, 0.0071f, 0.0066f}, 26, GM_BLUE, false, false);
    gDisc(v3(0, 0, 0.1912f), v3(0, 0, 1), 0.0066f, 26, GM_BLUE, 0);
    gDisc(v3(0, 0, 0.1915f), v3(0, 0, 1), 0.0057f, 20, GM_DARK, -0.0008f);
    for (int k = 0; k < 6; k++) { float a = k * PI / 3 + 0.3f;   // rifling lands just visible in the bore
        gOBox(v3(0.0054f * cosf(a), 0.0054f * sinf(a), 0.1908f), v3(cosf(a), sinf(a), 0), v3(-sinf(a), cosf(a), 0), v3(0, 0, 1), 0.0004f, 0.0007f, 0.0004f, GM_BLUE, -0.0012f); }
    // half-moon front sight
    { std::vector<float> pz, py; pz.push_back(0.1885f); py.push_back(0.0062f);
      for (int i = 0; i <= 10; i++) { float a = PI * i / 10; pz.push_back(0.1825f + 0.0060f * cosf(a)); py.push_back(0.0062f + 0.0064f * sinf(a)); }
      pz.push_back(0.1765f); py.push_back(0.0062f);
      gExtrudeX(pz, py, -0.0016f, 0.0016f, GM_BLUE); }
    // ejector-rod locking lug under the barrel
    gBox(-0.0036f, -0.0175f, 0.079f, 0.0036f, -0.0060f, 0.095f, GM_BLUE, 2);
    gDisc(v3(0, CY, 0.0788f), v3(0, 0, -1), 0.0028f, 12, GM_DARK, -0.0006f);
    // frame: front post, bottom strap, rounded top strap with sight groove
    gBox(-0.0099f, -0.031f, 0.0355f, 0.0099f, 0.0110f, 0.048f, GM_BLUE, 2);
    gBox(-0.0099f, -0.046f, -0.0355f, 0.0099f, -0.0335f, 0.048f, GM_BLUE, 3);
    { std::vector<float> px, py; px.push_back(0.0090f); py.push_back(0.0082f);
      for (int i = 0; i <= 8; i++) { float a = PI * i / 8; px.push_back(0.0090f * cosf(a)); py.push_back(0.0108f + 0.0046f * sinf(a)); }
      px.push_back(-0.0090f); py.push_back(0.0082f);
      gExtrudeZ(px, py, -0.064f, 0.048f, 8, GM_BLUE, true);
      gQuad(v3(-0.009f, 0.0082f, -0.064f), v3(0.009f, 0.0082f, -0.064f), v3(0.009f, 0.0082f, 0.048f), v3(-0.009f, 0.0082f, 0.048f), v3(0, -1, 0), GM_BLUE);
      gQuad(v3(0.009f, 0.0082f, -0.064f), v3(-0.009f, 0.0082f, -0.064f), v3(-0.009f, 0.0130f, -0.064f), v3(0.009f, 0.0130f, -0.064f), v3(0, 0, -1), GM_BLUE); }
    gBox(-0.0011f, 0.01535f, -0.062f, 0.0011f, 0.01555f, 0.046f, GM_DARK, 1, -0.0004f);   // sighting groove
    gBox(-0.0013f, 0.0146f, -0.064f, 0.0013f, 0.0157f, -0.058f, GM_DARK, 1, -0.0006f);    // rear notch
    // rear frame / recoil shield and the hump behind the hammer
    { std::vector<float> pz = {-0.0355f, -0.0355f, -0.052f, -0.066f, -0.080f, -0.090f, -0.093f, -0.088f, -0.077f, -0.064f},
                         py = {0.0088f, -0.0500f, -0.0528f, -0.0480f, -0.0405f, -0.0285f, -0.0115f, 0.0010f, 0.0078f, 0.0088f};
      gExtrudeX(pz, py, -0.0100f, 0.0100f, GM_BLUE); }
    // thumb latch (left) with grooves, side-plate screws + monogram (right)
    gBox(-0.0124f, -0.0050f, -0.0550f, -0.0100f, 0.0028f, -0.0400f, GM_BLUE);
    for (int i = 0; i < 5; i++) gBox(-0.0126f, -0.0046f + i * 0.0016f, -0.0552f, -0.0122f, -0.0039f + i * 0.0016f, -0.0398f, GM_DARK, 1, -0.0005f);
    gScrew(v3(0.0101f, -0.020f, -0.055f), v3(1, 0, 0), 0.0019f, GM_BLUE);
    gScrew(v3(0.0101f, 0.0004f, -0.079f), v3(1, 0, 0), 0.0019f, GM_BLUE);
    gScrew(v3(0.0101f, -0.039f, -0.073f), v3(1, 0, 0), 0.0019f, GM_BLUE);
    gScrew(v3(0.0101f, -0.030f, 0.041f), v3(1, 0, 0), 0.0017f, GM_BLUE);
    gDisc(v3(0.0101f, -0.024f, -0.0745f), v3(1, 0, 0), 0.0062f, 22, GM_BLUE, -0.0006f, -1, 0, 0.12f);
    gDisc(v3(0.0102f, -0.024f, -0.0745f), v3(1, 0, 0), 0.0050f, 20, GM_SATIN, -0.0010f, -1, 0, 0.08f);
    gDisc(v3(0.0103f, -0.024f, -0.0745f), v3(1, 0, 0), 0.0042f, 18, GM_BLUE, -0.0014f, -1, 0, 0.1f);
    // trigger guard
    { std::vector<V3> path;
      for (int i = 0; i <= 18; i++) { float a = PI * i / 18; path.push_back(v3(0, -0.046f - 0.026f * sinf(a), -0.026f + 0.0268f * cosf(a))); }
      gTube(path, 0.0044f, 0.0036f, GM_BLUE, v3(0, -0.046f, -0.026f)); }
    // grip: smooth walnut stocks over a blued frame, square butt, lanyard swivel
    { std::vector<std::vector<V3>> P; const int RN = 16, CN = 24;
      for (int i = 0; i < RN; i++) {
          float t = i / (float)(RN - 1);
          V3 S = v3(0, -0.040f - 0.091f * t, -0.070f - 0.027f * t - 0.006f * t * t);
          V3 T = norm(v3(0, -0.094f, -0.026f - 0.012f * t)); V3 F = norm(v3(0, T.z, -T.y)); if (F.z < 0) F = -F;
          float hx = 0.0136f + 0.0018f * sinf(PI * t * 0.9f), hd = 0.0170f + 0.0030f * t;
          float sh = t > 0.92f ? sqrtf(std::max(0.0f, 1 - sq((t - 0.92f) / 0.08f) * 0.35f)) : 1.0f;
          std::vector<V3> row;
          for (int j = 0; j < CN; j++) { float ph = 2 * PI * j / CN, cs = cosf(ph), sn = sinf(ph);
              float fc = (cs >= 0 ? 1 : -1) * powf(fabsf(cs), 0.55f), sc = (sn >= 0 ? 1 : -1) * powf(fabsf(sn), 0.62f);
              row.push_back(S + v3(hx * sc * sh, 0, 0) + F * (hd * fc * sh)); }
          P.push_back(row);
      }
      gGrid(P, true, GM_WALNUT);
      V3 bot = v3(0, -0.1325f, -0.103f);
      { int ci = gV(bot, v3(0, -1, -0.2f), GM_BLUE);
        for (int j = 0; j < CN; j++) { int j2 = (j + 1) % CN; gT(ci, gV(P[RN - 1][j2], v3(0, -1, -0.2f), GM_BLUE), gV(P[RN - 1][j], v3(0, -1, -0.2f), GM_BLUE)); } }
      // blued front strap and backstrap showing between the stocks
      for (int e = 0; e < 2; e++) {
          int j0 = e ? CN / 2 : 0; std::vector<V3> spine;
          for (int i = 0; i < RN; i++) spine.push_back(P[i][j0]);
          std::vector<std::vector<V3>> SP;   // rounded across its width, so it catches light as a soft band instead of a flat plate
          for (int i = 0; i < RN; i++) {
              V3 cen = v3(0, 0, 0); for (int j = 0; j < CN; j++) cen = cen + P[i][j]; cen = cen * (1.0f / CN);
              V3 out = spine[i] - cen; out.x = 0; out = norm(out);
              std::vector<V3> row;
              for (int k = 0; k <= 6; k++) { float th = (k / 6.0f * 2 - 1) * 1.25f; row.push_back(spine[i] + v3(0.0064f * sinf(th), 0, 0) + out * (0.0013f * cosf(th) - 0.0002f)); }
              SP.push_back(row);
          }
          gGrid(SP, false, GM_BLUE);
      }
      // escutcheon + grip screw (the dark dot), on both stocks
      for (int sd = -1; sd <= 1; sd += 2) { V3 c = (P[9][CN / 4 * (sd > 0 ? 1 : 3)] + P[10][CN / 4 * (sd > 0 ? 1 : 3)]) * 0.5f + v3(sd * 0.0002f, 0, 0);
          gDisc(c, v3((float)sd, 0, 0), 0.0024f, 12, GM_SATIN, -0.0008f, -1, 0, 0.3f);
          gDisc(c + v3(sd * 0.0003f, 0, 0), v3((float)sd, 0, 0), 0.0015f, 10, GM_DARK, -0.0014f); }
      // lanyard swivel + ring
      gBox(-0.0030f, -0.1345f, -0.106f, 0.0030f, -0.1310f, -0.098f, GM_BLUE);
      std::vector<V3> ring; for (int i = 0; i <= 20; i++) { float a = 2 * PI * i / 20; ring.push_back(v3(0.0068f * cosf(a), -0.1405f - 0.0060f * sinf(a), -0.1035f)); }
      gTube(ring, 0.0013f, 0.0013f, GM_SATIN, v3(0, -0.1405f, -0.1035f)); }
    // barrel roll marks
    gFlankDecal(-0.0079f, -1, 0.062f, 0.150f, -0.0030f, 0.0032f, GM_BLUE, T_GMARK2, 0.0f, 0.0f, 1.0f, 0.25f, 6, 1);
    gFlankDecal(0.0079f, 1, 0.062f, 0.150f, -0.0030f, 0.0032f, GM_BLUE, T_GMARK2, 0.0f, 0.25f, 1.0f, 0.5f, 6, 1);
    // ---- cylinder: deep polished blue, long flutes, chambers for .45 ACP ----
    GPc = &gp[GP_SWCYL];
    { struct Ring { float z, fl, ch; } rings[] = {{CYL_Z0, 0, 0.0019f}, {-0.0330f, 0, 0}, {-0.0225f, 0, 0}, {-0.0170f, 1, 0}, {0.0240f, 1, 0}, {0.0285f, 0, 0}, {0.0335f, 0, 0}, {CYL_Z1, 0, 0.0019f}};
      std::vector<std::vector<V3>> P; const int CN = 72;
      for (auto& rg : rings) { std::vector<V3> row;
          for (int j = 0; j < CN; j++) { float th = 2 * PI * j / CN, r = fluteR(th, rg.fl * 1.15f) - rg.ch; row.push_back(v3(r * cosf(th), CY + r * sinf(th), rg.z)); }
          P.push_back(row); }
      gGrid(P, true, GM_BLUE);
      gDisc(v3(0, CY, CYL_Z0), v3(0, 0, -1), CYL_R - 0.0019f, 48, GM_BLUE, 0);
      gDisc(v3(0, CY, CYL_Z1), v3(0, 0, 1), CYL_R - 0.0019f, 48, GM_BLUE, 0);
      for (int k = 0; k < 6; k++) { float a = PI / 2 + PI / 6 + k * PI / 3;   // cylinder stop notches
          gOBox(v3(CYL_R * 0.98f * cosf(a), CY + CYL_R * 0.98f * sinf(a), -0.0255f), v3(cosf(a), sinf(a), 0), v3(-sinf(a), cosf(a), 0), v3(0, 0, 1), 0.0004f, 0.0011f, 0.0022f, GM_DARK, -0.0006f); }
      gDisc(v3(0, CY, CYL_Z0 - 0.0004f), v3(0, 0, -1), 0.0075f, 12, GM_SATIN, -0.0012f, 0, 4, 0, 0.3f);
      gDisc(v3(0, CY, CYL_Z1 + 0.0002f), v3(0, 0, 1), 0.0034f, 12, GM_DARK, -0.001f);
      for (int k = 0; k < 6; k++) {
          float a = PI / 2 + k * PI / 3; V3 c = v3(CRAD * cosf(a), CY + CRAD * sinf(a), 0);
          gDisc(v3(c.x, c.y, CYL_Z0 - 0.0003f), v3(0, 0, -1), 0.0064f, 18, GM_BRASS, -0.0010f, k, 1);
          gDisc(v3(c.x, c.y, CYL_Z0 - 0.0006f), v3(0, 0, -1), 0.0020f, 10, GM_STEEL, -0.0020f, k, 2, 0.4f);
          gDisc(v3(c.x, c.y, CYL_Z1 + 0.0003f), v3(0, 0, 1), 0.0060f, 18, GM_DARK, -0.0010f);
      } }
    // ---- crane + exposed ejector rod with knurled head ----
    GPc = &gp[GP_SWCRANE];
    gBox(-0.0075f, -0.0335f, 0.0352f, 0.0040f, -0.0255f, 0.0400f, GM_BLUE);
    gCylZ(0, CY, 0.0026f, CYL_Z1, 0.080f, 10, GM_BLUE, false, false, 3);
    gKnurlA(v3(0, CY, 0.0755f), v3(0, CY, 0.0790f), 0.0036f, 10, GM_BLUE, true);
    // ---- hammer: blued, checkered spur ----
    GPc = &gp[GP_SWHAM];
    gBox(-0.0038f, -0.004f, -0.0745f, 0.0038f, 0.0160f, -0.059f, GM_BLUE);
    { std::vector<V3> path;   // curved spur sweeping back from the hammer body
      for (int i = 0; i <= 8; i++) { float t = i / 8.0f; path.push_back(v3(0, 0.0105f + 0.0105f * sinf(t * PI * 0.55f), -0.0690f - 0.0175f * t)); }
      gTube(path, 0.0036f, 0.0034f, GM_BLUE, v3(0, -0.01f, -0.066f));
      for (int k = 2; k <= 7; k++) {   // checkering across the top of the spur
          V3 P0 = path[k], d = norm(path[k + 1] - path[k - 1]), up = norm(cross(v3(1, 0, 0), d)); if (up.y < 0) up = -up;
          gOBox(P0 + up * 0.0034f, v3(1, 0, 0), up, d, 0.0033f, 0.00035f, 0.0004f, GM_DARK, -0.0006f);
      } }
    // ---- trigger: smooth, wide, bright ----
    GPc = &gp[GP_SWTRIG];
    { std::vector<V3> path;
      for (int i = 0; i <= 8; i++) { float t = i / 8.0f; path.push_back(v3(0, -0.044f - 0.022f * t, -0.021f - 0.002f * t - 0.0058f * sinf(PI * t * 0.9f))); }
      gTube(path, 0.0040f, 0.0030f, GM_CASE, v3(0, -0.055f, -0.035f)); }
    // ---- a .45 ACP round, same rim position as the .50 so the loader puts it in the right place ----
    GPc = &gp[GP_SWROUND];
    gCylZ(0, 0, 0.0060f, -0.0345f, -0.0118f, 14, GM_BRASS, false, false, 2);
    gCylZ(0, 0, 0.0064f, -0.0362f, -0.0345f, 14, GM_BRASS, false, true);
    { std::vector<std::vector<V3>> P; float rz[4][2] = {{-0.0122f, 0.0057f}, {-0.0080f, 0.0055f}, {-0.0040f, 0.0043f}, {-0.0012f, 0.0022f}};
      for (int i = 0; i < 4; i++) { std::vector<V3> row; for (int j = 0; j < 14; j++) { float a = 2 * PI * j / 14; row.push_back(v3(rz[i][1] * cosf(a), rz[i][1] * sinf(a), rz[i][0])); } P.push_back(row); }
      gGrid(P, true, GM_COPPER);
      gDisc(v3(0, 0, -0.0012f), v3(0, 0, 1), 0.0022f, 14, GM_COPPER, 0, -1, 0, 0.8f); }
    gQuadMax = savedQ;
}

static void buildMarkings() {
    for (int sd = -1; sd <= 1; sd += 2) {
        GPc = &gp[GP_GLSLIDE]; gFlankDecal(sd * 0.01285f, sd, 0.004f, 0.070f, 0.0055f, 0.0150f, GM_NIT, T_GMARK, 0.0f, 0.0f, 14 * 6 / 128.0f, 0.25f, 4, 1);
        GPc = &gp[GP_DESLIDE]; gFlankDecal(sd * 0.0159f, sd, 0.02f, 0.076f, -0.0165f, -0.0080f, GM_NIT, T_GMARK, 0.0f, 0.25f, 18 * 6 / 128.0f, 0.5f, 4, 1);
        GPc = &gp[GP_FRAME];   gFlankDecal(sd * 0.0090f, sd, 0.075f, 0.165f, -0.0040f, 0.0030f, GM_STEEL, T_GMARK, 0.0f, 0.5f, 19 * 6 / 128.0f, 0.75f, 5, 1);
        GPc = &gp[GP_M4];      gFlankDecal(sd * 0.01325f, sd, 0.026f, 0.088f, -0.0300f, -0.0180f, GM_PARK, T_GMARK, 0.0f, 0.75f, 20 * 6 / 128.0f, 1.0f, 4, 1);
    }
}
// ---------- level of detail: guns lying around are drawn from a welded, simplified copy ----------
static GPart gpL[GP_COUNT];
static void decimate(const GPart& S, GPart& D, float cell) {
    D.v.clear(); D.t.clear();
    std::vector<int> remap(S.v.size()); std::vector<V3> sum; std::vector<int> cnt;
    std::vector<std::pair<long long, int>> keys; keys.reserve(S.v.size());
    for (size_t i = 0; i < S.v.size(); i++) {
        const GVert& g = S.v[i];
        long long qx = (long long)floorf(g.p.x / cell) + 4096, qy = (long long)floorf(g.p.y / cell) + 4096, qz = (long long)floorf(g.p.z / cell) + 4096;
        long long nx = (long long)lroundf(g.n.x * 1.1f) + 2, ny = (long long)lroundf(g.n.y * 1.1f) + 2, nz = (long long)lroundf(g.n.z * 1.1f) + 2;
        long long key = (((qx * 8192 + qy) * 8192 + qz) * 5 + nx) * 25 + ny * 5 + nz;
        key = key * 32 + g.mat;
        keys.push_back(std::make_pair(key, (int)i));
    }
    std::sort(keys.begin(), keys.end());
    for (size_t k = 0; k < keys.size(); k++) {
        if (k == 0 || keys[k].first != keys[k - 1].first) { D.v.push_back(S.v[keys[k].second]); sum.push_back(v3(0, 0, 0)); cnt.push_back(0); }
        int id = (int)D.v.size() - 1; remap[keys[k].second] = id; sum[id] = sum[id] + S.v[keys[k].second].p; cnt[id]++;
    }
    for (size_t i = 0; i < D.v.size(); i++) D.v[i].p = sum[i] * (1.0f / cnt[i]);
    for (const GTri& t : S.t) {
        int a = remap[t.a], b = remap[t.b], c = remap[t.c];
        if (a == b || b == c || a == c) continue;
        GTri n = t; n.a = a; n.b = b; n.c = c; D.t.push_back(n);
    }
}
// ---------- ray-traced ambient occlusion, baked into every gun vertex at load ----------
// each vertex fires short rays over its hemisphere against all triangles of its gun (grid accelerated)
static void bakeGunAO(const std::vector<int>& parts, float cell) {
    struct Tri { V3 a, b, c; };
    std::vector<Tri> T;
    for (int pi : parts) for (const GTri& t : gp[pi].t) { Tri q = {gp[pi].v[t.a].p, gp[pi].v[t.b].p, gp[pi].v[t.c].p}; T.push_back(q); }
    if (T.empty()) return;
    V3 lo = T[0].a, hi = T[0].a;
    for (const Tri& t : T) { const V3 P[3] = {t.a, t.b, t.c}; for (int k = 0; k < 3; k++) { lo = v3(std::min(lo.x, P[k].x), std::min(lo.y, P[k].y), std::min(lo.z, P[k].z)); hi = v3(std::max(hi.x, P[k].x), std::max(hi.y, P[k].y), std::max(hi.z, P[k].z)); } }
    lo = lo - v3(0.03f, 0.03f, 0.03f); hi = hi + v3(0.03f, 0.03f, 0.03f);
    int nx = std::max(1, (int)((hi.x - lo.x) / cell) + 1), ny = std::max(1, (int)((hi.y - lo.y) / cell) + 1), nz = std::max(1, (int)((hi.z - lo.z) / cell) + 1);
    std::vector<int> cnt((size_t)nx * ny * nz + 1, 0);
    auto cellOf = [&](V3 p, int& x, int& y, int& z) { x = clampf((p.x - lo.x) / cell, 0, nx - 1); y = clampf((p.y - lo.y) / cell, 0, ny - 1); z = clampf((p.z - lo.z) / cell, 0, nz - 1); };
    auto forTriCells = [&](const Tri& t, int pass, std::vector<int>& list, int ti) {
        int x0, y0, z0, x1, y1, z1, xa, ya, za;
        cellOf(v3(std::min(std::min(t.a.x, t.b.x), t.c.x), std::min(std::min(t.a.y, t.b.y), t.c.y), std::min(std::min(t.a.z, t.b.z), t.c.z)), x0, y0, z0);
        cellOf(v3(std::max(std::max(t.a.x, t.b.x), t.c.x), std::max(std::max(t.a.y, t.b.y), t.c.y), std::max(std::max(t.a.z, t.b.z), t.c.z)), x1, y1, z1);
        (void)xa; (void)ya; (void)za;
        for (int z = z0; z <= z1; z++) for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
            size_t c = ((size_t)z * ny + y) * nx + x;
            if (pass == 0) cnt[c]++; else list[--cnt[c]] = ti;
        }
    };
    std::vector<int> dummy;
    for (size_t i = 0; i < T.size(); i++) forTriCells(T[i], 0, dummy, (int)i);
    std::vector<int> start(cnt.size());
    { int acc = 0; for (size_t c = 0; c < cnt.size(); c++) { acc += cnt[c]; start[c] = acc; cnt[c] = acc; } }
    std::vector<int> list(start.empty() ? 0 : start.back());
    for (size_t i = 0; i < T.size(); i++) forTriCells(T[i], 1, list, (int)i);   // cnt now holds each cell's first index
    std::vector<int> stamp(T.size(), 0); int stampN = 0;
    auto hitTri = [&](const Tri& t, V3 o, V3 d, float maxT) {
        V3 e1 = t.b - t.a, e2 = t.c - t.a, pv = cross(d, e2); float det = dot(e1, pv);
        if (fabsf(det) < 1e-12f) return false;
        float inv = 1 / det; V3 tv = o - t.a; float u = dot(tv, pv) * inv; if (u < 0 || u > 1) return false;
        V3 qv = cross(tv, e1); float v = dot(d, qv) * inv; if (v < 0 || u + v > 1) return false;
        float tt = dot(e2, qv) * inv; return tt > 0.0003f && tt < maxT;
    };
    const int NR = 10; const float RL = 0.022f;
    for (int pi : parts) for (GVert& g : gp[pi].v) {
        V3 n = g.n, t1 = norm(fabsf(n.y) < 0.9f ? cross(n, v3(0, 1, 0)) : cross(n, v3(1, 0, 0))), t2 = cross(n, t1);
        V3 o = g.p + n * 0.0005f; float occ = 0;
        for (int r = 0; r < NR; r++) {
            float a = r * 2.39996f, cz = sqrtf(1 - (r + 0.5f) / NR * 0.85f), sr = sqrtf(std::max(0.0f, 1 - cz * cz));
            V3 d = norm(t1 * (cosf(a) * sr) + t2 * (sinf(a) * sr) + n * cz);
            stampN++; bool hit = false; int lx = -1, ly = -1, lz = -1;
            for (float s = 0; s <= RL && !hit; s += cell * 0.5f) {
                int x, y, z; cellOf(o + d * s, x, y, z); if (x == lx && y == ly && z == lz) continue; lx = x; ly = y; lz = z;
                size_t c = ((size_t)z * ny + y) * nx + x;
                for (int k = cnt[c]; k < start[c]; k++) { int ti = list[k]; if (stamp[ti] == stampN) continue; stamp[ti] = stampN; if (hitTri(T[ti], o, d, RL)) { hit = true; break; } }
            }
            if (hit) occ += cz;
        }
        float ao = 1 - 0.8f * occ / (NR * 0.7f); g.ao = (uint8_t)(clampf(ao, 0.2f, 1.0f) * 255);
    }
}
static void bakeAllGunAO() {
    bakeGunAO({GP_FRAME, GP_CYL, GP_CRANE, GP_HAMMER, GP_TRIGGER}, 0.004f);
    bakeGunAO({GP_SWFRAME, GP_SWCYL, GP_SWCRANE, GP_SWHAM, GP_SWTRIG}, 0.004f);
    bakeGunAO({GP_M4, GP_M4MAG, GP_M4CH}, 0.006f);
    bakeGunAO({GP_SG, GP_SGPUMP}, 0.006f);
    bakeGunAO({GP_SN, GP_SNBOLT, GP_SNMAG}, 0.007f);
    bakeGunAO({GP_GLOCK, GP_GLSLIDE, GP_GLMAG}, 0.004f);
    bakeGunAO({GP_DEAGLE, GP_DESLIDE, GP_DEMAG}, 0.004f);
    bakeGunAO({GP_M24, GP_M24BOLT}, 0.007f);
    bakeGunAO({GP_PT, GP_PTSLIDE, GP_PTMAG, GP_PTHAM, GP_PTTRIG}, 0.004f);
    bakeGunAO({GP_HANDR}, 0.006f); bakeGunAO({GP_HANDL}, 0.006f);
}
// ---------- extra detail for the older guns: rails, slots, grips, shades and engraved markings ----------
static void buildUpgrades() {
    // M4: free-float rail over the handguard, M-LOK slots, an angled foregrip and a tan QD end plate
    { GPc = &gp[GP_M4]; const float BY = 0.065f;
      gRail(-0.0105f, 0.0105f, 0.0935f, 0.121f, 0.296f, GM_PARK);
      for (int sd = -1; sd <= 1; sd += 2) for (int k = 0; k < 6; k++) { float x = sd * 0.0277f, z = 0.142f + k * 0.0255f;
          gBox(std::min(x, x + sd * 0.0006f), BY - 0.0095f, z, std::max(x, x + sd * 0.0006f), BY + 0.0095f, z + 0.016f, GM_DARK, 1, -0.0007f);
          gBox(std::min(x, x + sd * 0.0006f), BY - 0.0085f, z + 0.002f, std::max(x, x + sd * 0.0006f), BY + 0.0085f, z + 0.014f, GM_SATIN, 1, -0.0004f); }
      // ambi safety lever on the right and a front takedown pin
      gOBox(v3(0.0128f, 0.012f, -0.052f), v3(1, 0, 0), norm(v3(0, 1, 0.5f)), norm(v3(0, -0.5f, 1)), 0.0013f, 0.004f, 0.013f, GM_PARK); }
    // sniper: sunshade, eye-cup, scope level, tan QD cups, sling studs
    { GPc = &gp[GP_SN]; const float SY = 0.128f;
      gLatheZ(0, SY, {0.312f, 0.318f, 0.395f, 0.399f}, {0.0305f, 0.0325f, 0.0325f, 0.0315f}, 32, GM_BLACK, false, false);
      gLatheZ(0, SY, {0.318f, 0.396f}, {0.0300f, 0.0300f}, 32, GM_DARK, false, false);
      gLatheZ(0, SY, {-0.1545f, -0.158f, -0.178f, -0.182f}, {0.0185f, 0.0215f, 0.0228f, 0.0205f}, 28, GM_RUBBER, false, true);
      gCylA(v3(0.0215f, SY + 0.013f, 0.095f), v3(0.0215f, SY + 0.013f, 0.12f), 0.0036f, 10, GM_GLASS, true);   // level
      gBox(0.0175f, SY + 0.008f, 0.09f, 0.0235f, SY + 0.0185f, 0.125f, GM_BLACK);
      for (int sd = -1; sd <= 1; sd += 2) { gCylA(v3(sd * 0.031f, 0.025f, -0.22f), v3(sd * 0.037f, 0.025f, -0.22f), 0.0075f, 14, GM_SATIN, true);
          gDisc(v3(sd * 0.0372f, 0.025f, -0.22f), v3((float)sd, 0, 0), 0.0045f, 12, GM_DARK, -0.0005f); }
      GPc = &gp[GP_SN]; gFlankDecal(-0.0273f, -1, -0.065f, 0.055f, 0.0075f, 0.0263f, GM_CERA, T_GMARK2, 0.0f, 0.5f, 0.80f, 0.75f, 5, 1);
      gFlankDecal(0.0273f, 1, -0.065f, 0.055f, 0.0075f, 0.0263f, GM_CERA, T_GMARK2, 0.0f, 0.5f, 0.80f, 0.75f, 5, 1); }
    // M24: sunshade + eyecup + bubble level
    { GPc = &gp[GP_M24]; const float SY = M24_SY;
      gLatheZ(0, SY, {0.276f, 0.282f, 0.345f, 0.349f}, {0.0258f, 0.0275f, 0.0275f, 0.0265f}, 28, GM_BLACK, false, false);
      gLatheZ(0, SY, {0.282f, 0.346f}, {0.0252f, 0.0252f}, 28, GM_DARK, false, false);
      gLatheZ(0, SY, {-0.1928f, -0.196f, -0.215f, -0.218f}, {0.017f, 0.0195f, 0.0205f, 0.0185f}, 24, GM_RUBBER, false, true);
      gBox(0.014f, SY + 0.004f, 0.045f, 0.021f, SY + 0.0145f, 0.075f, GM_BLACK); gCylA(v3(0.0212f, SY + 0.009f, 0.048f), v3(0.0212f, SY + 0.009f, 0.072f), 0.0032f, 10, GM_GLASS, true); }
    // shotgun: engraved receiver marking
    for (int sd = -1; sd <= 1; sd += 2) { GPc = &gp[GP_SG]; gFlankDecal(sd * 0.0177f, sd, -0.062f, -0.004f, 0.0055f, 0.0225f, GM_BLUE, T_GMARK2, 0.0f, 0.75f, 0.47f, 1.0f, 4, 1); }
}
static bool gLOD = false;
static void buildWeapons() {
    gQuadMax = 2; buildM4(); buildShotgun(); buildSniper(); buildHands(); buildGlock(); buildDeagle(); buildM24(); buildPT92(); buildSW1917(); buildMarkings(); buildUpgrades(); gQuadMax = 6;
    bakeAllGunAO();   // ray-traced ambient occlusion, once at load
    for (int i = 0; i < GP_COUNT; i++) {
        bool small = i <= GP_ROUND || (i >= GP_GLOCK && i <= GP_DEMAG) || (i >= GP_PT && i <= GP_SWROUND);
        decimate(gp[i], gpL[i], small ? 0.008f : 0.016f);
    }
}


// ===================================================================
//  8. WEAPONS - four guns, one shared physics rig
// ===================================================================
enum { CH_EMPTY, CH_LIVE, CH_SPENT };
enum { W_REV, W_M4, W_SG, W_SN, W_GL, W_M24, W_DE, W_PT, W_SW, W_COUNT };
FI bool isRevolver(int w) { return w == W_REV || w == W_SW; }
FI bool isPistol(int w) { return w == W_GL || w == W_DE || w == W_PT; }
FI bool is9mm(int w) { return w == W_GL || w == W_PT; }
FI bool isBolt(int w) { return w == W_SN || w == W_M24; }
FI bool isScoped(int w) { return w == W_SN || w == W_M24; }
FI bool isHandgun(int w) { return isRevolver(w) || isPistol(w); }
// springs are stepped in small pieces so a slow frame can never make them blow up
struct Spring { float x, v; void step(float target, float k, float damp, float dt) {
    int n = (int)(dt * 240.0f) + 1; float h = dt / n;
    for (int i = 0; i < n; i++) { float a = -k * (x - target) - damp * v; v += a * h; x += v * h; }
    if (!(x == x) || !(v == v) || fabsf(x) > 1e4f) { x = target; v = 0; } } };

struct WDef {
    const char* name; const char* ammo; int magSize, maxRes;
    float rof; bool autoFire; float dmg; int pellets; float spreadHip, spreadAds;
    float kickP, kickZ, kickRoll, camKick, climb; int snd;
    V3 hipPos; float hipYaw, hipPitch; V3 pivot; V3 sight; float adsDist, zoom;
    V3 muzzle, eject, centre; float inspDist; int pen; float flashSize;
    float hipRoll;
};
static const WDef WD[W_COUNT] = {
    {"REVOLVER", ".50 MAGNUM", 6, 60, 0.42f, false, 170, 1, 0.012f, 0.002f, 14.0f, 1.9f, 3.0f, 3.2f, 0.035f, S_SHOT,
     {0.05f, -0.102f, 0.48f}, -0.10f, 0.13f, {0, -0.06f, -0.08f}, {0, 0.0188f, -0.034f}, 0.30f, 1.15f,
     {0, 0, 0.215f}, {0, 0, 0}, {0, -0.02f, 0.03f}, 0.255f, 1, 1.0f, 0.08f},
    {"M4 CARBINE", "5.56 NATO", 30, 210, 0.075f, true, 38, 1, 0.022f, 0.003f, 2.4f, 0.8f, 1.2f, 0.7f, 0.011f, S_M4,
     {0.10f, -0.155f, 0.33f}, -0.12f, 0.09f, {0, -0.062f, -0.057f}, {0, 0.113f, -0.092f}, 0.18f, 1.35f,
     {0, 0.065f, 0.46f}, {0.018f, 0.062f, 0.02f}, {0, 0.03f, -0.02f}, 0.74f, 1, 0.8f, 0.12f},
    {"PUMP SHOTGUN", "12 GAUGE", 6, 40, 0.12f, false, 22, 9, 0.06f, 0.042f, 11.0f, 2.6f, 2.5f, 3.6f, 0.045f, S_SG,
     {0.12f, -0.135f, 0.35f}, -0.16f, 0.15f, {0, -0.045f, -0.1f}, {0, 0.059f, -0.05f}, 0.21f, 1.15f,
     {0, 0.036f, 0.62f}, {0.019f, 0.027f, 0.05f}, {0, 0.0f, 0.08f}, 0.86f, 1, 1.4f, 0.12f},
    {"RYTEX AMR", "12.7MM", 5, 25, 0.3f, false, 700, 1, 0.035f, 0.0f, 9.0f, 3.4f, 1.5f, 5.5f, 0.06f, S_SNIPER,
     {0.125f, -0.15f, 0.37f}, -0.15f, 0.15f, {0, -0.063f, -0.072f}, {0, 0.128f, -0.16f}, 0.10f, 5.0f,
     {0, 0.05f, 0.975f}, {0.022f, 0.054f, 0.035f}, {0, 0.02f, 0.22f}, 1.2f, 4, 1.6f, 0.12f},
    {"GLOCK 18", "9MM", 33, 198, 0.052f, true, 30, 1, 0.032f, 0.008f, 4.2f, 1.1f, 1.8f, 0.55f, 0.010f, S_G18,
     {0.05f, -0.102f, 0.48f}, -0.10f, 0.13f, {0, -0.06f, -0.06f}, {0, 0.0262f, -0.073f}, 0.30f, 1.15f,
     {0, 0, 0.114f}, {0.013f, 0.012f, 0.01f}, {0, -0.03f, 0.0f}, 0.26f, 1, 0.75f, 0.08f},
    {"M24 SWS", "7.62 NATO", 5, 40, 0.3f, false, 260, 1, 0.03f, 0.0f, 7.5f, 3.0f, 1.2f, 3.8f, 0.045f, S_M24,
     {0.125f, -0.15f, 0.37f}, -0.15f, 0.15f, {0, -0.065f, -0.095f}, {0, 0.093f, -0.193f}, 0.085f, 6.0f,
     {0, 0.045f, 0.737f}, {0.019f, 0.05f, 0.0f}, {0, 0.02f, 0.1f}, 1.2f, 3, 1.3f, 0.12f},
    {"DESERT EAGLE", ".50 AE", 7, 49, 0.3f, false, 150, 1, 0.016f, 0.003f, 17.0f, 2.3f, 3.6f, 3.6f, 0.042f, S_DE,
     {0.05f, -0.106f, 0.5f}, -0.10f, 0.13f, {0, -0.07f, -0.09f}, {0, 0.026f, -0.094f}, 0.33f, 1.15f,
     {0, 0.0055f, 0.1425f}, {0.016f, -0.004f, 0.03f}, {0, -0.035f, 0.0f}, 0.31f, 2, 1.25f, 0.08f},
    {"TAURUS PT92", "9MM", 15, 105, 0.11f, false, 32, 1, 0.020f, 0.004f, 6.5f, 1.4f, 2.2f, 1.0f, 0.016f, S_PT92,
     {0.05f, -0.106f, 0.49f}, -0.10f, 0.13f, {0, -0.052f, -0.058f}, {0, 0.0262f, -0.054f}, 0.30f, 1.15f,
     {0, 0.0115f, 0.121f}, {0.0125f, 0.0185f, -0.010f}, {0, -0.03f, 0.012f}, 0.27f, 1, 0.8f, 0.08f},
    {"S&W MODEL 1917", ".45 ACP", 6, 60, 0.36f, false, 105, 1, 0.013f, 0.0025f, 10.0f, 1.7f, 2.6f, 2.4f, 0.03f, S_SW,
     {0.05f, -0.102f, 0.48f}, -0.10f, 0.13f, {0, -0.06f, -0.08f}, {0, 0.0158f, -0.061f}, 0.31f, 1.15f,
     {0, 0, 0.192f}, {0, 0, 0}, {0, -0.025f, 0.03f}, 0.26f, 1, 1.0f, 0.08f}};
static const V3 MAGC[W_COUNT] = {{0, 0, 0}, {0, -0.09f, 0.08f}, {0, 0, 0}, {0, -0.05f, 0.075f}, {0, -0.103f, -0.063f}, {0, 0, 0}, {0, -0.09f, -0.092f}, {0, -0.075f, -0.058f}, {0, 0, 0}};
static const int MAGPART[W_COUNT] = {-1, GP_M4MAG, -1, GP_SNMAG, GP_GLMAG, -1, GP_DEMAG, GP_PTMAG, -1};
FI V3 pGT(int w) { return w == W_GL ? GL_GT : (w == W_PT ? PT_GT : DE_GT); }
FI V3 pGB(int w) { return w == W_GL ? GL_GB : (w == W_PT ? PT_GB : DE_GB); }

struct WState { bool owned; int mag; int reserve; bool chambered; };
static WState ws[W_COUNT];
static int revSave[W_COUNT][6], revCur[W_COUNT];   // each revolver keeps its own cylinder
static int curW = W_REV, nextW = -1;

struct Gun {
    int ch[6]; int cur;                               // revolver cylinder
    Spring cyl, hammer, trig, recoilP, recoilZ, recoilX, swayX, swayY, roll, inspect, lower, ads, swap, leftAway, toBolt;
    float cylTarget; bool inspecting; float inspYaw, inspPitch, inspIdle;
    int reloadState; float reloadT; float loadAnim; int loadingCh; bool ejected;   // revolver reload
    float fireCD, flash, flashRot;
    bool aiming, fireHeld;
    int act; float actT; int actStage; bool flagA, flagB, flagC, emptyReload, stopReload; float stageT;   // long-gun actions
    float pump, bolt, boltRot, charge, shellK; bool magVis; V3 magOff; float magRot; bool spentInChamber;
    Spring slide, sprint; bool slideLocked; float slideHold;   // pistol slide, running pose
    float fumbleT; bool willFumble, fumbled; int fumbleKind;   // shaky-handed reloads
} gun;

struct GunPose { V3 pos; float yaw, pitch, roll; V3 pivot; float swing; };
static GunPose curPose;
static float tNow = 0;
static float lookPitchKick = 0, lookYawKick = 0;   // recoil that actually moves your aim

static void resetWeapons() {
    memset(&gun, 0, sizeof gun);
    for (int i = 0; i < 6; i++) gun.ch[i] = CH_LIVE;
    gun.magVis = true;
    for (int w = 0; w < W_COUNT; w++) { ws[w].owned = false; ws[w].mag = WD[w].magSize; ws[w].reserve = 0; ws[w].chambered = true; }
    ws[W_REV].owned = true; ws[W_REV].reserve = START_RESERVE;
    ws[W_M4].reserve = 60; ws[W_SG].reserve = 10; ws[W_SN].reserve = 10; ws[W_GL].reserve = 66; ws[W_M24].reserve = 15; ws[W_DE].reserve = 14; ws[W_PT].reserve = 60; ws[W_SW].reserve = 24;
    for (int w = 0; w < W_COUNT; w++) { for (int i = 0; i < 6; i++) revSave[w][i] = CH_LIVE; revCur[w] = 0; }
    curW = W_REV; nextW = -1;
}
static M3 poseRot(const GunPose& P) { return mmul(rotY(P.yaw), mmul(rotX(-P.pitch), rotZ(P.roll))); }
static V3 gunToView(V3 p, const GunPose& P, const M3& R) { return P.pos + mapply(R, p - P.pivot); }
static void rotAbout(const M3& R, V3 pv, M3& Rl, V3& tl) { Rl = R; tl = pv - mapply(R, pv); }
static M3 basisUp(V3 ay) {
    ay = norm(ay); V3 az = norm(cross(v3(1, 0, 0), ay)); V3 ax = cross(ay, az); M3 m;
    m.m[0][0] = ax.x; m.m[1][0] = ax.y; m.m[2][0] = ax.z; m.m[0][1] = ay.x; m.m[1][1] = ay.y; m.m[2][1] = ay.z; m.m[0][2] = az.x; m.m[1][2] = az.y; m.m[2][2] = az.z;
    return m;
}
static M3 viewMat() { M3 m; m.m[0][0] = camR.x; m.m[0][1] = camR.y; m.m[0][2] = camR.z; m.m[1][0] = camU.x; m.m[1][1] = camU.y; m.m[1][2] = camU.z; m.m[2][0] = camF.x; m.m[2][1] = camF.y; m.m[2][2] = camF.z; return m; }

// revolver moving parts
static void revolverXF(int part, const GunPose& P, M3& Rl, V3& tl, float extraZ = 0, int chamber = 0) {
    Rl = mident(); tl = v3(0, 0, 0);
    M3 Sw = rotZ(P.swing);
    switch (part) {
        case GP_CYL: case GP_ROUND: {
            M3 Sp = rotZ(-gun.cyl.x); V3 a = v3(0, CY, 0);
            Rl = mmul(Sw, Sp); tl = mapply(Sw, a - mapply(Sp, a) - SWING_PIVOT) + SWING_PIVOT;
            if (part == GP_ROUND) { float an = PI / 2 + chamber * PI / 3; V3 o = v3(CRAD * cosf(an), CY + CRAD * sinf(an), CYL_Z0 + 0.0362f + extraZ); tl = tl + mapply(Rl, o); }
            break;
        }
        case GP_CRANE: Rl = Sw; tl = SWING_PIVOT - mapply(Sw, SWING_PIVOT); break;
        case GP_HAMMER: rotAbout(rotX(-0.62f * clampf(gun.hammer.x, -0.1f, 1.2f)), v3(0, -0.002f, -0.064f), Rl, tl); break;
        case GP_TRIGGER: rotAbout(rotX(0.32f * clampf(gun.trig.x, 0, 1.2f)), v3(0, -0.044f, -0.021f), Rl, tl); break;
    }
}

// ---------- gun lighting ----------
struct GLight { V3 dir; V3 col; bool point; V3 pos; };
static GLight gl[7]; static int ngl = 0;
static V3 gAmb; static float gEnv = 0.1f; static V3 upVS;

static void prepLightsAt(V3 eye, bool firstPerson) {
    ngl = 0;
    struct C { int k; float v; } best[2] = {{-1, 0}, {-1, 0}};
    float total = 0;
    for (int k = 0; k < nLights; k++) {
        const Light& L = lights[k]; float dist = len(L.p - eye); if (dist > L.range) continue;
        if (blocked2D(eye, L.p)) continue;
        float att = 1.0f / (1.0f + dist * dist * L.fall) * sq(std::max(0.0f, 1 - sq(dist / L.range)));
        float v = L.inten * att * L.flick; total += v;
        if (v > best[0].v) { best[1] = best[0]; best[0].k = k; best[0].v = v; } else if (v > best[1].v) { best[1].k = k; best[1].v = v; }
    }
    for (int i = 0; i < 2; i++) if (best[i].k >= 0) {
        gl[ngl].dir = norm(dirToView(lights[best[i].k].p - eye)); gl[ngl].col = lcol[best[i].k] * (best[i].v * 1.4f); gl[ngl].point = false; ngl++;
    }
    if (flashOn) {
        if (firstPerson) { gl[ngl].point = true; gl[ngl].pos = v3(0.05f, 0.09f, -0.02f); gl[ngl].col = v3(1.0f, 0.95f, 0.86f) * 0.55f; ngl++; }
        else { V3 d = eye - flashPos; float dist = len(d) + 0.01f; float c = dot(d * (1 / dist), flashDir);
            if (c > 0.6f) { gl[ngl].point = false; gl[ngl].dir = norm(dirToView(-d)); gl[ngl].col = v3(1, 0.95f, 0.86f) * (2.2f * smooth(0.7f, 0.95f, c) / (1 + dist * dist * 0.2f)); ngl++; } }
    }
    float mvis = clampf((groundAmb(eye.x, eye.z) - AMBIENT * 0.7f) / (MOON * MOONDIR.y * 0.85f), 0, 1);
    if (ngl < 5) { gl[ngl].point = false; gl[ngl].dir = norm(dirToView(MOONDIR)); gl[ngl].col = AMBC * (1.5f * (0.25f + 0.75f * mvis)); ngl++; }
    if (firstPerson && ngl < 5) {   // soft fill so dark steel still shows its shape
        float k = 0.55f + std::min(0.28f, total * 0.3f);
        V3 fc = lerp3(v3(0.85f, 0.62f, 0.62f), v3(1.0f, 0.88f, 0.72f), std::min(1.0f, total * 1.5f));
        gl[ngl].point = false; gl[ngl].dir = norm(v3(-0.45f, 0.75f, -0.5f)); gl[ngl].col = fc * k; ngl++;
    }
    if (muzzleT > 0) { gl[ngl].point = true; gl[ngl].pos = toView(muzzleW); gl[ngl].col = v3(1.0f, 0.7f, 0.35f) * (muzzleT * 2.5f); ngl++; }
    gEnv = std::min(1.2f, total * 0.8f + (flashOn ? 0.3f : 0) + 0.12f);
    gAmb = v3(1.0f, 0.82f, 0.62f) * (total * 0.18f + 0.16f) + AMBC * (0.55f + 0.1f * mvis);
    upVS = v3(dot(v3(0, 1, 0), camR), dot(v3(0, 1, 0), camU), dot(v3(0, 1, 0), camF));
}
struct GMat { V3 base; float kd, ke, ks, ex; bool metal; V3 emis; float clear, aniso, rough; };   // clear = lacquer / clear-coat, aniso = brushed streaks, rough = how blurred the reflections are
static const GMat GMATS[GM_COUNT] = {
    {{0.66f, 0.67f, 0.70f}, 0.16f, 0.82f, 1.5f, 90, true, {0, 0, 0}, 0.0f, 0.45f, 0.05f},     // polished stainless
    {{0.02f, 0.02f, 0.02f}, 1.00f, 0.04f, 0.05f, 10, false, {0, 0, 0}, 0, 0, 1},               // bore / holes
    {{0.13f, 0.13f, 0.135f}, 0.90f, 0.12f, 0.25f, 9, false, {0, 0, 0}, 0, 0, 1},               // black rubber
    {{0.88f, 0.66f, 0.32f}, 0.40f, 0.85f, 1.10f, 55, true, {0, 0, 0}, 0.0f, 0.3f, 0.25f},     // brass
    {{0.80f, 0.46f, 0.30f}, 0.45f, 0.75f, 0.90f, 45, true, {0, 0, 0}, 0, 0, 0.35f},            // copper
    {{1.00f, 0.12f, 0.05f}, 1.00f, 0.10f, 0.40f, 30, false, {0.30f, 0.02f, 0.01f}, 0, 0, 1},
    {{0.06f, 0.06f, 0.065f}, 0.80f, 0.30f, 0.55f, 40, false, {0, 0, 0}, 0.1f, 0, 0.5f},       // black steel
    {{0.54f, 0.55f, 0.58f}, 0.30f, 0.70f, 0.95f, 38, true, {0, 0, 0}, 0.0f, 0.8f, 0.55f},     // satin steel
    {{0.17f, 0.175f, 0.185f}, 0.80f, 1.10f, 1.20f, 24, false, {0, 0, 0}, 0.0f, 0.0f, 0.8f},   // parkerised dark grey metal
    {{0.12f, 0.12f, 0.125f}, 0.85f, 0.55f, 0.55f, 14, false, {0, 0, 0}, 0, 0, 1},              // black polymer
    {{0.55f, 0.06f, 0.045f}, 0.90f, 0.30f, 0.60f, 30, false, {0, 0, 0}, 0.3f, 0, 1},           // red shell hull
    {{0.02f, 0.04f, 0.07f}, 0.20f, 1.80f, 2.20f, 90, false, {0.01f, 0.02f, 0.04f}, 1.0f, 0, 0},   // lens glass
    {{0.26f, 0.26f, 0.27f}, 0.65f, 0.80f, 0.80f, 25, false, {0, 0, 0}, 0.0f, 0.2f, 0.7f},     // anodised aluminium
    {{0.09f, 0.085f, 0.08f}, 0.95f, 0.10f, 0.15f, 8, false, {0, 0, 0}, 0, 0, 1},               // tactical glove
    {{0.10f, 0.11f, 0.13f}, 0.95f, 0.05f, 0.05f, 6, false, {0, 0, 0}, 0, 0, 1},                // sleeve
    {{0.075f, 0.077f, 0.082f}, 0.85f, 0.75f, 1.0f, 34, false, {0, 0, 0}, 0.25f, 0.15f, 0.45f},   // black nitride slide steel
    {{0.085f, 0.085f, 0.088f}, 0.9f, 0.35f, 0.35f, 12, false, {0, 0, 0}, 0, 0, 1},             // matte black polymer frame
    {{0.34f, 0.17f, 0.085f}, 0.95f, 0.50f, 0.55f, 26, false, {0, 0, 0}, 0.7f, 0, 1},           // lacquered walnut (checkered)
    {{0.026f, 0.032f, 0.050f}, 0.55f, 1.0f, 0.95f, 120, true, {0, 0, 0}, 0.35f, 0.1f, 0.10f},   // deep polished bluing
    {{0.40f, 0.19f, 0.075f}, 0.95f, 0.45f, 0.55f, 30, false, {0, 0, 0}, 0.85f, 0, 1},          // smooth oiled walnut
    {{0.40f, 0.36f, 0.33f}, 0.35f, 0.75f, 1.05f, 48, true, {0, 0, 0}, 0.2f, 0.45f, 0.3f},     // case-hardened steel
    {{0.13f, 0.15f, 0.095f}, 0.92f, 0.30f, 0.30f, 12, false, {0, 0, 0}, 0, 0, 1},
    {{0.60f, 0.48f, 0.30f}, 0.90f, 0.40f, 0.45f, 18, false, {0, 0, 0}, 0.12f, 0, 0.8f},        // flat dark earth polymer
    {{0.58f, 0.48f, 0.34f}, 0.82f, 0.65f, 0.85f, 26, false, {0, 0, 0}, 0.22f, 0.12f, 0.55f},  // tan cerakote
    {{0.34f, 0.35f, 0.38f}, 0.50f, 0.95f, 1.15f, 36, true, {0, 0, 0}, 0.0f, 0.35f, 0.40f}};   // bright gunmetal               // olive-drab stippled synthetic stock    // case-hardened steel

// tone curve 1 - e^(-1.25c) from a table (same look, a lot cheaper per vertex)
static float toneLUT[257]; static bool toneInit = false;
FI float tone(float c) {
    if (!toneInit) { for (int i = 0; i <= 256; i++) toneLUT[i] = 1 - expf(-(i / 32.0f) * 1.25f); toneInit = true; }
    if (!(c > 0)) return 0; float f = c * 32.0f; if (f >= 256) return toneLUT[256];
    int i = (int)f; float t = f - i; return toneLUT[i] + (toneLUT[i + 1] - toneLUT[i]) * t;
}
static float expLUT[513]; static bool expInit = false;
FI float expNeg(float x) {   // e^-x for x >= 0, from a table
    if (!(x < 16)) return 0; if (x < 0) x = 0; float f = x * 32.0f; int i = (int)f; float t = f - i; return expLUT[i] + (expLUT[i + 1] - expLUT[i]) * t;
}
// ---------- ray-traced reflection probe: the gun reflects what is really around you ----------
// 16x8 directions are traced into the scene (a few each frame); lamps and the moon are splatted in as bright spots
static const int PRW = 16, PRH = 8;
static V3 probeT[PRH][PRW], probeS[PRH][PRW], probeB[PRH / 2][PRW / 2];
static int probeNext = 0, probeFilled = 0; static bool probeReady = false;
static V3 gTanV = {0, 0, 1};   // brushing direction (the barrel axis) in view space, set per part
FI V3 probeDir(int i, int j) { float ph = (i + 0.5f) / PRW * 2 * PI, el = ((j + 0.5f) / PRH - 0.5f) * PI; return v3(cosf(el) * sinf(ph), sinf(el), cosf(el) * cosf(ph)); }
static V3 sampleProbe(V3 d, float rough) {
    float ph = atan2f(d.x, d.z); if (ph < 0) ph += 2 * PI;
    float el = asinf(clampf(d.y, -1, 1));
    V3 out = v3(0, 0, 0);
    for (int pass = 0; pass < 2; pass++) {
        float wgt = pass ? rough : 1 - rough; if (wgt <= 0.001f) continue;
        int w = pass ? PRW / 2 : PRW, h = pass ? PRH / 2 : PRH;
        float fx = ph / (2 * PI) * w - 0.5f, fy = (el / PI + 0.5f) * h - 0.5f;
        int x0 = (int)floorf(fx), y0 = (int)floorf(fy); float tx = fx - x0, ty = fy - y0;
        int x1 = (x0 + 1) % w; x0 = (x0 + w) % w; int y1 = y0 + 1; if (y0 < 0) y0 = 0; if (y1 > h - 1) y1 = h - 1; if (y0 > h - 1) y0 = h - 1;
        V3 a, b, c, e;
        if (pass) { a = probeB[y0][x0]; b = probeB[y0][x1]; c = probeB[y1][x0]; e = probeB[y1][x1]; }
        else { a = probeS[y0][x0]; b = probeS[y0][x1]; c = probeS[y1][x0]; e = probeS[y1][x1]; }
        out = out + lerp3(lerp3(a, b, tx), lerp3(c, e, tx), ty) * wgt;
    }
    return out;
}
static V3 shadeGun(V3 p, V3 n, int mat, V3 wob, float ao = 1.0f) {
    if (!expInit) { for (int i = 0; i <= 512; i++) expLUT[i] = expf(-i / 32.0f); expInit = true; }
    const GMat& M = GMATS[mat];
    static float specCut[GM_COUNT], anisoCut[GM_COUNT]; static bool cutInit = false;
    if (!cutInit) { for (int i = 0; i < GM_COUNT; i++) { specCut[i] = powf(0.002f, 1.0f / GMATS[i].ex); anisoCut[i] = powf(0.002f, 2.0f / GMATS[i].ex); } cutInit = true; }
    V3 V = norm(-p);
    float ndv = dot(n, V);
    V3 diff = gAmb * (0.6f + 0.4f * dot(n, upVS)), spec = v3(0, 0, 0), coat = v3(0, 0, 0);
    V3 R = norm(n * (2 * ndv) - V + wob);
    for (int i = 0; i < ngl; i++) {
        V3 L = gl[i].point ? norm(gl[i].pos - p) : gl[i].dir;
        V3 col = gl[i].col;
        if (gl[i].point) { float d = len(gl[i].pos - p); col = col * (1.0f / (1 + d * d * 6)); }
        float ndl = dot(n, L);
        if (ndl > 0) diff = diff + col * ndl;
        if (ndl < -0.1f) continue;
        V3 Hh = norm(L + V); float nh = std::max(0.0f, dot(n, Hh));
        if (nh > specCut[mat]) spec = spec + col * powf(nh, M.ex);
        if (M.aniso > 0) {   // brushed / polished streaks running along the barrel
            float th = dot(gTanV, Hh), s2 = 1 - th * th;
            if (s2 > anisoCut[mat]) spec = spec + col * (powf(s2, M.ex * 0.5f) * M.aniso * 0.7f * std::max(0.0f, ndl + 0.2f));
        }
        if (M.clear > 0 && nh > 0.985f) coat = coat + col * (powf(nh, 420) * 2.2f);   // clear-coat glint
        float rl = std::max(0.0f, dot(R, L));
        if (rl > 0.55f) { float r2 = rl * rl, r4 = r2 * r2, r8 = r4 * r4; spec = spec + col * (r8 * r2 * (M.ex > 100 ? 0.1f : 0.35f)); }
    }
    float t = dot(R, upVS), side = dot(R, v3(1, 0, 0));
    V3 floorE = v3(0.05f, 0.045f, 0.04f), ceilE = v3(0.42f, 0.40f, 0.37f), band = v3(1.0f, 0.9f, 0.74f);
    V3 env = (lerp3(floorE, ceilE, smooth(-0.35f, 0.75f, t)) + band * (expNeg(sq(t - 0.08f) * 22) * 1.3f) + band * (expNeg(sq(side - 0.55f) * 30) * 0.35f)) * gEnv;
    V3 envSharp = env;
    if (probeReady) {   // ray-traced surroundings
        V3 Rw = camR * R.x + camU * R.y + camF * R.z;
        V3 pr = sampleProbe(Rw, M.rough) * 1.5f;
        env = env * 0.4f + pr * 0.5f;
        envSharp = M.clear > 0 ? env * 0.4f + sampleProbe(Rw, 0.0f) * 1.2f : env;
    }
    float fr1 = 1 - clampf(ndv, 0, 1), fr2 = fr1 * fr1, fres = fr2 * fr2;
    float aos = 0.35f + 0.65f * ao;
    V3 c;
    if (M.metal) {
        V3 sp = spec * (M.ks * aos); float sm = std::max(sp.x, std::max(sp.y, sp.z)); if (sm > 0.65f) sp = sp * (0.65f / sm);   // keep flat faces from flashing pure white
        c = mulv(M.base, diff * (M.kd * ao) + env * (M.ke * (0.8f + 0.5f * fres) * aos)) + mulv(lerp3(M.base, v3(1, 1, 1), 0.7f), sp);
    }
    else c = mulv(M.base, diff * (M.kd * ao)) + env * (M.ke * (0.2f + 0.8f * fres) * 0.3f * aos) + spec * (M.ks * 0.5f * aos);
    if (M.clear > 0) { float cm = std::max(coat.x, std::max(coat.y, coat.z)); if (cm > 0.6f) coat = coat * (0.6f / cm); c = c + (envSharp * (0.05f + 0.6f * fres) + coat) * (M.clear * aos); }
    c = c + M.emis * (0.5f + gEnv);
    return v3(tone(c.x), tone(c.y), tone(c.z));
}

// draw one part: part-local (Rl,tl) -> gun space -> view space via (Rg, gpos, pivot)
static std::vector<CV> gcv; static std::vector<V3> gvn; static std::vector<PV> gpv;
// first-person gun lighting is re-shaded every other frame (positions move every frame)
static std::vector<V3> gShadeCache[GP_COUNT]; static int gShadeFrame[GP_COUNT]; static int gFrameNo = 0;
// guns lying on tables get their own (slower) shading cache
struct ShadeCache { std::vector<V3> col; int frame; };
static ShadeCache* gExt = nullptr;
static void drawGPart(int part, const M3& Rl, V3 tl, const M3& Rg, V3 gpos, V3 pivot, std::vector<OutTri>& out, float bias, bool revolver = false, bool openCyl = true) {
    const GPart& G = gLOD ? gpL[part] : gp[part];
    size_t nv = G.v.size();
    gcv.resize(nv); gvn.resize(nv); gpv.resize(nv);
    bool fp = &out == &LG;
    bool useC = fp || gExt;
    std::vector<V3>& cache = fp ? gShadeCache[part] : (gExt ? gExt->col : gShadeCache[0]);
    int& cframe = fp ? gShadeFrame[part] : (gExt ? gExt->frame : gShadeFrame[0]);
    int rate = fp ? ((gun.inspecting || gun.aiming) ? 2 : 3) : 5;
    bool reshade = !useC || cache.size() != nv || gFrameNo - cframe >= rate || gFrameNo < cframe;
    if (useC && reshade) { cache.resize(nv); cframe = gFrameNo; }
    M3 RgRl = mmul(Rg, Rl); V3 T0 = gpos + mapply(Rg, tl - pivot); gTanV = v3(RgRl.m[0][2], RgRl.m[1][2], RgRl.m[2][2]);
    const GVert* GV = G.v.data(); CV* C = gcv.data(); V3* N = gvn.data(); PV* P = gpv.data(); V3* CC = useC ? cache.data() : nullptr;
    for (size_t i = 0; i < nv; i++) {
        const GVert& g = GV[i];
        V3 vp = mapply(RgRl, g.p) + T0, nn = mapply(RgRl, g.n);
        V3 col;
        if (reshade) {
            float l2 = nn.x * nn.x + nn.y * nn.y + nn.z * nn.z; if (l2 > 1e-12f) nn = nn * (1.0f / sqrtf(l2));
            int mat = g.mat;
            if (revolver && g.kind && g.kind != 4) {
                int st = gun.ch[g.ch];
                if (g.kind == 1) mat = st == CH_EMPTY ? GM_DARK : GM_BRASS;
                else if (g.kind == 2) mat = st == CH_EMPTY ? GM_DARK : (st == CH_LIVE ? GM_STEEL : GM_BLACK);
                else mat = st == CH_LIVE ? GM_COPPER : GM_DARK;
                if ((part == GP_CYL || part == GP_SWCYL) && gun.reloadState == 4 && g.ch == gun.loadingCh && st == CH_EMPTY) mat = GM_DARK;
            }
            col = shadeGun(vp, nn, mat, (vp - gpos) * 7.0f, g.ao * (1.0f / 255));
            if (CC) CC[i] = col;
        } else col = CC[i];
        C[i] = mkcv(vp, g.u, g.v, col.x, col.y, col.z, 1);
        N[i] = nn;
        projectPV(C[i], sqrtf(vp.x * vp.x + vp.y * vp.y + vp.z * vp.z), P[i]);
    }
    const GTri* GT = G.t.data(); size_t nt = G.t.size();
    for (size_t k = 0; k < nt; k++) {
        const GTri& t = GT[k];
        if (revolver && (part == GP_CYL || part == GP_SWCYL) && !openCyl) { const GVert& gv = GV[t.a]; if (gv.kind == 1 || gv.kind == 2 || gv.kind == 4) continue; }
        const CV& a = C[t.a]; const CV& b = C[t.b]; const CV& c = C[t.c];
        float e1x = b.x - a.x, e1y = b.y - a.y, e1z = b.z - a.z, e2x = c.x - a.x, e2y = c.y - a.y, e2z = c.z - a.z;
        float fx = e1y * e2z - e1z * e2y, fy = e1z * e2x - e1x * e2z, fz = e1x * e2y - e1y * e2x;
        V3 ns = N[t.a] + N[t.b] + N[t.c];
        if (fx * ns.x + fy * ns.y + fz * ns.z < 0) { fx = -fx; fy = -fy; fz = -fz; }
        if (fx * a.x + fy * a.y + fz * a.z >= 0) continue;
        if (t.ownUV) {
            CV a2 = a, b2 = b, c2 = c; a2.u = t.uv[0]; a2.v = t.uv[1]; b2.u = t.uv[2]; b2.v = t.uv[3]; c2.u = t.uv[4]; c2.v = t.uv[5];
            PV pa = P[t.a], pb = P[t.b], pc = P[t.c];
            pa.v.tex_coord.x = t.uv[0]; pa.v.tex_coord.y = t.uv[1]; pb.v.tex_coord.x = t.uv[2]; pb.v.tex_coord.y = t.uv[3]; pc.v.tex_coord.x = t.uv[4]; pc.v.tex_coord.y = t.uv[5];
            emitPV(out, pa, pb, pc, a2, b2, c2, 0, (t.bias < 0 ? std::max(t.bias * 8.0f, -0.04f) : t.bias) + bias);
        } else emitPV(out, P[t.a], P[t.b], P[t.c], a, b, c, 0, (t.bias < 0 ? std::max(t.bias * 8.0f, -0.04f) : t.bias) + bias);
    }
}

// ===================================================================
//  9. OBJECTS: brass, mags, particles, decals
// ===================================================================
struct Casing { V3 p, v, axis, spinAx; float angv; bool rest; float tinkCD; int kind; };
static std::vector<Casing> casings;
struct DMag { V3 p, v; float yaw, yawv, roll; int w; bool rest; };
static std::vector<DMag> mags;
struct Particle { V3 p, v; float life, maxLife, size, rot; int type; V3 col; };
static std::vector<Particle> parts;
struct Decal { V3 p, n; V3 col; float size, rot; int layer; int tile; };
static std::vector<Decal> decals;

static V3 player = v3(6.75f, 0, 1.2f), pvel = v3(0, 0, 0);
static float bobPh = 0, moveAmt = 0, camRoll = 0;
static bool runOn = false, sprinting = false; static float stamina = 1, staminaCD = 0;   // RUN button
static float camPitchKick = 0, camPitchV = 0, shake = 0;
static float hp = 100, hurtFlash = 0, regenT = 0; static bool dead = false; static float deadT = 0;
static int kills = 0;
// ---- stress: kills, close zombies, hits and gunfire raise it; shaky hands fumble reloads ----
static float stress = 0, heartPh = 0, stressVig = 0;
static float fumbleChance() { return clampf((stress - 0.35f) * 1.3f, 0.0f, 0.85f); }
// ---- delivery mission (carry supplies across the map, peacefully) ----
static int mStage = 0, mTrips = 0; static bool mFlip = false; static float mCargo = 1, mTime = 0; static V3 mEnd[2], mCrate; static bool mLost = false;
static V3 mRelayP[3]; static bool mRelayDone[3];
static bool missionUse(); static void drawMission(); static void updateMission(float dt); static void drawMissionHUD(float u); static bool missionNearSrc();
static size_t basePickups = 0;

static void play3D(int id, V3 p, float vol) {
    V3 d = p - camPos; float dist = len(d); float pan = dist > 0.01f ? dot(d * (1 / dist), camR) * 0.75f : 0;
    float occl = blocked2D(camPos, p) ? 0.45f : 1.0f;
    play(id, vol * occl / (1 + dist * 0.45f), pan);
}
static void spawnParticle(int type, V3 p, V3 v, float life, float size, V3 col) {
    if (parts.size() > 350) parts.erase(parts.begin());
    Particle q = {p, v, life, life, size, frand() * 6.28f, type, col}; parts.push_back(q);
}
static void addDecal(V3 p, V3 n, V3 col, float size, int tile) {
    if (decals.size() > 90) decals.erase(decals.begin());
    Decal d = {p + n * 0.004f, n, col, size, frand() * 6.28f, fabsf(n.y) > 0.9f && n.y > 0 ? 1 : 2, tile}; decals.push_back(d);
}
static void spawnCasing(int kind, V3 p, V3 v, V3 axis) {
    if (casings.size() > 60) casings.erase(casings.begin());
    Casing c; c.p = p; c.v = v; c.axis = norm(axis); c.spinAx = norm(v3(frand2(), frand2(), frand2())); c.angv = 10 + frand() * 14; c.rest = false; c.tinkCD = 0; c.kind = kind;
    casings.push_back(c);
}

static void bodyStep(V3& p, V3& v, float r, float hh, float dt, float bounce, bool& grounded, float& impact) {
    v.y -= 9.8f * dt; p = p + v * dt; grounded = false; impact = 0;
    { float gy = terrainH(p.x, p.z); if (p.y - hh < gy) { p.y = gy + hh; if (v.y < 0) { impact = -v.y; v.y = -v.y * bounce; if (fabsf(v.y) < 0.35f) v.y = 0; v.x *= 0.72f; v.z *= 0.72f; } grounded = true; } }
    bool gr = grounded; float im = impact;
    forBoxesIn(p.x - r, p.z - r, p.x + r, p.z + r, [&](int i) {
        const Box& b = boxes[i];
        if (!(b.flags & F_SOLID)) return;
        if (p.x < b.x0 - r || p.x > b.x1 + r || p.z < b.z0 - r || p.z > b.z1 + r || p.y < b.y0 - hh || p.y > b.y1 + hh) return;
        float pen[6] = {p.x - (b.x0 - r), (b.x1 + r) - p.x, p.y - (b.y0 - hh), (b.y1 + hh) - p.y, p.z - (b.z0 - r), (b.z1 + r) - p.z};
        int k = 0; for (int j = 1; j < 6; j++) if (pen[j] < pen[k]) k = j;
        if (k == 3 && v.y > 1.5f) { k = 0; for (int j = 1; j < 6; j++) if (j != 3 && pen[j] < pen[k]) k = j; }
        switch (k) {
            case 0: p.x = b.x0 - r; if (v.x > 0) { im = std::max(im, v.x); v.x = -v.x * bounce; } break;
            case 1: p.x = b.x1 + r; if (v.x < 0) { im = std::max(im, -v.x); v.x = -v.x * bounce; } break;
            case 2: p.y = b.y0 - hh; if (v.y > 0) v.y = -v.y * bounce; break;
            case 3: p.y = b.y1 + hh; if (v.y < 0) { im = std::max(im, -v.y); v.y = -v.y * bounce; if (fabsf(v.y) < 0.35f) v.y = 0; v.x *= 0.72f; v.z *= 0.72f; } gr = true; break;
            case 4: p.z = b.z0 - r; if (v.z > 0) { im = std::max(im, v.z); v.z = -v.z * bounce; } break;
            case 5: p.z = b.z1 + r; if (v.z < 0) { im = std::max(im, -v.z); v.z = -v.z * bounce; } break;
        }
    });
    grounded = gr; impact = im;
}

// ===================================================================
//  10. ZOMBIES
// ===================================================================
struct XF { M3 R; V3 t; };
static XF xf(const M3& R, V3 t) { XF x; x.R = R; x.t = t; return x; }
static XF operator*(const XF& a, const XF& b) { return xf(mmul(a.R, b.R), a.t + mapply(a.R, b.t)); }
static V3 col0(const M3& m) { return v3(m.m[0][0], m.m[1][0], m.m[2][0]); }
static V3 col1(const M3& m) { return v3(m.m[0][1], m.m[1][1], m.m[2][1]); }
static V3 col2(const M3& m) { return v3(m.m[0][2], m.m[1][2], m.m[2][2]); }

static void showMsg(const char* s);
enum { ZJ_HIP, ZJ_SPINE, ZJ_CHEST, ZJ_NECK, ZJ_HEAD, ZJ_SHL, ZJ_ELL, ZJ_WRL, ZJ_SHR, ZJ_ELR, ZJ_WRR, ZJ_THL, ZJ_KNL, ZJ_ANL, ZJ_THR, ZJ_KNR, ZJ_ANR, ZJ_COUNT };
struct Zombie {
    V3 p, vel; float yaw, hp, maxHp; int state;            // 0 chase, 1 attack, 2 dead
    float phase, speed, attackT, deadT, fallDir, groanT, stun, limp, armOff, headTilt;
    Spring kick; float kickSide;
    bool headless, runner, struck, seen, sniper, helmet;
    float aimT, cool, flashT; V3 aimDir;
    V3 shirt, pants, skin;
    V3 headPos, chestPos;
    float twT, twY, twR, twP, twYT, twRT, twPT, gaunt, reach;
    bool soldier; int sq; float crouch, aim, hurtT, coverT, burst, shotCD, rlT, sT, strafeDir; int mag; V3 goal, rO, rF;
    XF J[ZJ_COUNT];
};
static std::vector<Zombie> zombies;
static float hordeT = 3, herdT = 5, squadT = 45; static int squadId = 0;

// navigation: flow field over the whole map (50 cm cells), refreshed when you move
static const int GW = 1400, GH = 1400; static const float GC = 0.5f;
static uint8_t navBlock[GW * GH]; static int navDist[GW * GH]; static int navPX = -1, navPZ = -1;
static const int NAV_INF = 1 << 20;
FI int navCX(float x) { return (int)clampf(floorf((x - MX0) / GC), 0, GW - 1); }
FI int navCZ(float z) { return (int)clampf(floorf((z - MZ0) / GC), 0, GH - 1); }
static void buildNav() {
    memset(navBlock, 0, sizeof navBlock);
    for (const Box& b : boxes) {
        if (!(b.flags & F_COL) || b.y0 > 1.2f) continue;
        int x0 = navCX(b.x0 - 0.22f), x1 = navCX(b.x1 + 0.22f), z0 = navCZ(b.z0 - 0.22f), z1 = navCZ(b.z1 + 0.22f);
        for (int z = z0; z <= z1; z++) for (int x = x0; x <= x1; x++) {
            float cx = MX0 + (x + 0.5f) * GC, cz = MZ0 + (z + 0.5f) * GC;
            if (cx > b.x0 - 0.22f && cx < b.x1 + 0.22f && cz > b.z0 - 0.22f && cz < b.z1 + 0.22f) navBlock[z * GW + x] = 1;
        }
    }
}
static void updateFlow() {
    int px = navCX(player.x), pz = navCZ(player.z);
    if (px == navPX && pz == navPZ) return;
    navPX = px; navPZ = pz;
    static int q[GW * GH]; static int lastQ = -1; int qh = 0, qt = 0;
    if (lastQ < 0) { for (int i = 0; i < GW * GH; i++) navDist[i] = NAV_INF; }
    else for (int i = 0; i < lastQ; i++) navDist[q[i]] = NAV_INF;
    navDist[pz * GW + px] = 0; q[qt++] = pz * GW + px;
    while (qh < qt) {
        int c = q[qh++], cx = c % GW, cz = c / GW; if (navDist[c] > 150) continue;   // 75 m is plenty
        const int dx[4] = {1, -1, 0, 0}, dz[4] = {0, 0, 1, -1};
        for (int k = 0; k < 4; k++) {
            int nx = cx + dx[k], nz = cz + dz[k]; if (nx < 0 || nz < 0 || nx >= GW || nz >= GH) continue;
            int n = nz * GW + nx; if (navBlock[n] || navDist[n] <= navDist[c] + 1) continue;
            navDist[n] = navDist[c] + 1; q[qt++] = n;
        }
    }
    lastQ = qt;
}
static V3 navDir(V3 p) {
    int cx = navCX(p.x), cz = navCZ(p.z);
    int best = navDist[cz * GW + cx]; int bx = cx, bz = cz;
    for (int dz = -1; dz <= 1; dz++) for (int dx = -1; dx <= 1; dx++) {
        if (!dx && !dz) continue;
        int nx = cx + dx, nz = cz + dz; if (nx < 0 || nz < 0 || nx >= GW || nz >= GH) continue;
        if (dx && dz && (navBlock[cz * GW + nx] || navBlock[nz * GW + cx])) continue;
        int d = navDist[nz * GW + nx]; if (navBlock[nz * GW + nx]) continue;
        if (d < best) { best = d; bx = nx; bz = nz; }
    }
    if (bx == cx && bz == cz) return norm(v3(player.x - p.x, 0, player.z - p.z));
    return norm(v3(MX0 + (bx + 0.5f) * GC - p.x, 0, MZ0 + (bz + 0.5f) * GC - p.z));
}
static void collideCircle(V3& p, float R) {
    forBoxesIn(p.x - R, p.z - R, p.x + R, p.z + R, [&](int i) {
        const Box& b = boxes[i];
        if (!(b.flags & F_COL)) return;
        float cx = clampf(p.x, b.x0, b.x1), cz = clampf(p.z, b.z0, b.z1), dx = p.x - cx, dz = p.z - cz, d2 = dx * dx + dz * dz;
        if (d2 >= R * R) return;
        if (d2 < 1e-8f) {
            float pen[4] = {p.x - b.x0, b.x1 - p.x, p.z - b.z0, b.z1 - p.z}; int k = 0; for (int j = 1; j < 4; j++) if (pen[j] < pen[k]) k = j;
            if (k == 0) p.x = b.x0 - R; else if (k == 1) p.x = b.x1 + R; else if (k == 2) p.z = b.z0 - R; else p.z = b.z1 + R;
        } else { float d = sqrtf(d2); p.x = cx + dx / d * R; p.z = cz + dz / d * R; }
    });
}
static bool inForest(V3 p) { return !(p.x > -9 && p.x < 34 && p.z > -3 && p.z < 147); }
static bool farFromRange(V3 p) { return !(p.x > -50 && p.x < 75 && p.z > -45 && p.z < 190); }   // spawns keep well away from the range   // the open field (the range is the safe zone)

// they come out of the dark between the trees, out of your view if they can
static Zombie makeZombie(V3 p) {
    Zombie z; memset(&z, 0, sizeof z);
    z.p = p; z.p.y = terrainH(p.x, p.z); z.yaw = atan2f(player.x - z.p.x, player.z - z.p.z);
    z.maxHp = z.hp = 110 + frand() * 30;
    z.runner = frand() < (hordeOn ? 0.3f : 0.18f);
    z.speed = z.runner ? 2.4f + frand() * 0.5f : 0.8f + frand() * 0.4f;
    z.phase = frand() * 6; z.groanT = 1 + frand() * 4; z.limp = 0.55f + frand() * 0.6f; z.armOff = frand2() * 0.25f; z.headTilt = frand2() * 0.4f;
    z.twT = frand() * 2; z.gaunt = 0.85f + frand() * 0.25f; z.reach = frand();
    const V3 shirts[6] = {{0.30f, 0.34f, 0.2f}, {0.36f, 0.34f, 0.24f}, {0.24f, 0.28f, 0.18f}, {0.42f, 0.38f, 0.27f}, {0.28f, 0.3f, 0.22f}, {0.2f, 0.24f, 0.16f}};
    const V3 pants[3] = {{0.26f, 0.28f, 0.19f}, {0.32f, 0.3f, 0.21f}, {0.2f, 0.22f, 0.16f}};
    z.shirt = shirts[(int)(frand() * 6) % 6]; z.pants = pants[(int)(frand() * 3) % 3];
    float pale = frand(); z.skin = lerp3(v3(0.7f, 0.74f, 0.66f), v3(0.56f, 0.6f, 0.55f), pale);
    z.helmet = frand() < 0.8f;
    return z;
}
static bool spawnZombie() {
    updateFlow();
    float bestS = -1; V3 bestP = v3(0, 0, 0);
    for (int tries = 0; tries < 48; tries++) {
        float a = frand() * 2 * PI, d = 17 + frand() * 11;
        V3 sp = v3(player.x + sinf(a) * d, 0, player.z + cosf(a) * d);
        if (sp.x < MX0 + 3 || sp.x > MX1 - 3 || sp.z < MZ0 + 3 || sp.z > MZ1 - 3) continue;
        if (!farFromRange(sp)) continue;
        int c = navCZ(sp.z) * GW + navCX(sp.x); if (navBlock[c] || navDist[c] >= NAV_INF) continue;
        float fr = dot(norm(v3(sp.x, 1.5f, sp.z) - camPos), camF);
        float sc = (fr < 0.3f ? 2.0f : 0.0f) + frand();
        if (sc > bestS) { bestS = sc; bestP = sp; }
    }
    if (bestS < 0) return false;
    zombies.push_back(makeZombie(bestP));
    return true;
}
// a herd: nine or ten soldiers marching in ranks, coming straight for you
static void spawnHerd(float minD, float maxD) {
    for (int tries = 0; tries < 80; tries++) {
        float a = frand() * 2 * PI, d = minD + frand() * (maxD - minD);
        V3 c = v3(player.x + sinf(a) * d, 0, player.z + cosf(a) * d);
        if (c.x < MX0 + 14 || c.x > MX1 - 14 || c.z < MZ0 + 14 || c.z > MZ1 - 14 || !inForest(c)) continue;
        float heading = atan2f(player.x - c.x, player.z - c.z); V3 fw = v3(sinf(heading), 0, cosf(heading)), rt = v3(fw.z, 0, -fw.x);
        int n = 9 + (int)(frand() * 3); float hs = 1.05f + frand() * 0.45f;
        for (int i = 0; i < n; i++) {
            int row = i / 6, col = i % 6;
            V3 p = c + rt * ((col - 2.5f) * 1.9f + frand2() * 0.5f) - fw * (row * 2.0f + frand2() * 0.5f);
            if (!farFromRange(p) || navBlock[navCZ(p.z) * GW + navCX(p.x)]) continue;
            Zombie z = makeZombie(p); z.yaw = heading; z.seen = true;
            if (i % 5 == 4) { z.runner = true; z.speed = 2.0f + frand() * 0.4f; } else { z.runner = false; z.speed = hs * (0.92f + frand() * 0.16f); }
            zombies.push_back(z);
        }
        return;
    }
}
static Zombie makeSoldier(V3 p, int sq) {
    Zombie z = makeZombie(p); z.soldier = true; z.sq = sq; z.helmet = true; z.runner = false; z.speed = 0; z.seen = true; z.maxHp = z.hp = 100; z.gaunt = 1.22f;
    const V3 cam[4] = {{0.15f, 0.21f, 0.10f}, {0.2f, 0.21f, 0.12f}, {0.13f, 0.18f, 0.11f}, {0.21f, 0.22f, 0.14f}};
    z.shirt = cam[(int)(frand() * 4) % 4]; z.pants = z.shirt * 0.92f;
    z.skin = lerp3(v3(0.74f, 0.55f, 0.44f), v3(0.5f, 0.35f, 0.27f), frand());
    z.mag = 30; z.strafeDir = frand() < 0.5f ? 1.0f : -1.0f; z.sT = 1 + frand() * 2; z.cool = 1.0f + frand() * 2.0f; z.aimDir = v3(sinf(z.yaw), 0, cosf(z.yaw));
    return z;
}
// a fire team: three or four soldiers in a loose wedge
static void spawnSquad(float minD, float maxD) {
    for (int tries = 0; tries < 80; tries++) {
        float a = frand() * 2 * PI, d = minD + frand() * (maxD - minD);
        V3 c = v3(player.x + sinf(a) * d, 0, player.z + cosf(a) * d);
        if (c.x < MX0 + 14 || c.x > MX1 - 14 || c.z < MZ0 + 14 || c.z > MZ1 - 14 || !inForest(c) || !farFromRange(c)) continue;
        float heading = atan2f(player.x - c.x, player.z - c.z); V3 fw = v3(sinf(heading), 0, cosf(heading)), rt = v3(fw.z, 0, -fw.x);
        int n = 3 + (int)(frand() * 2); int id = ++squadId;
        for (int i = 0; i < n; i++) {
            float o = (i - (n - 1) * 0.5f); V3 q = c + rt * (o * 3.2f) - fw * (fabsf(o) * 2.2f);
            if (!farFromRange(q) || navBlock[navCZ(q.z) * GW + navCX(q.x)]) continue;
            Zombie z = makeSoldier(q, id * 4 + i); z.yaw = heading; zombies.push_back(z);
        }
        return;
    }
}
static void spawnSnipers(int count) {
    std::vector<V3> sites;
    for (int tries = 0; tries < 900 && (int)sites.size() < count; tries++) {
        float a = frand() * 2 * PI, d = 75 + frand() * 160; V3 p = v3(10 + sinf(a) * d, 0, 60 + cosf(a) * d);
        if (p.x < MX0 + 15 || p.x > MX1 - 15 || p.z < MZ0 + 15 || p.z > MZ1 - 15 || !inForest(p)) continue;
        p.y = terrainH(p.x, p.z);
        bool ok = true; for (const V3& q : sites) if (sq(q.x - p.x) + sq(q.z - p.z) < 60 * 60) ok = false;
        if (!ok || terrainN(p.x, p.z).y < 0.9f) continue;
        if (tries < 500 && p.y < 3.0f) continue;   // prefer the high ground
        sites.push_back(p);
    }
    for (const V3& p : sites) {
        Zombie z = makeZombie(p); z.sniper = true; z.helmet = true; z.runner = false; z.speed = 0; z.seen = true; z.maxHp = z.hp = 70; z.gaunt = 1.05f;
        z.cool = 2.0f + frand() * 3.0f; z.yaw = atan2f(10 - p.x, 30 - p.z); z.aimDir = norm(v3(10 - p.x, 1, 30 - p.z));
        z.shirt = v3(0.22f, 0.27f, 0.16f); z.pants = v3(0.2f, 0.24f, 0.15f); zombies.push_back(z);
    }
}


static M3 fromCols(V3 x, V3 y, V3 zz) { M3 m; m.m[0][0] = x.x; m.m[1][0] = x.y; m.m[2][0] = x.z; m.m[0][1] = y.x; m.m[1][1] = y.y; m.m[2][1] = y.z; m.m[0][2] = zz.x; m.m[1][2] = zz.y; m.m[2][2] = zz.z; return m; }
static void arm2(V3 S, V3 T, V3 pole, float L1, float L2, V3& E, V3& Tout) {
    V3 d = T - S; float D = len(d), mx = L1 + L2 - 0.005f; if (D > mx) { T = S + d * (mx / D); d = T - S; D = mx; } if (D < 0.12f) D = 0.12f;
    V3 u = norm(d); float a = (L1 * L1 - L2 * L2 + D * D) / (2 * D), h = sqrtf(std::max(0.0f, L1 * L1 - a * a));
    V3 pp = pole - u * dot(pole, u); pp = len(pp) < 1e-4f ? v3(0, -1, 0) : norm(pp); E = S + u * a + pp * h; Tout = T;
}
// a trained rifleman: upright stride, rifle shouldered on the aim line, crouching to fire, two-handed IK grip
static void animateSoldier(Zombie& z, float dt) {
    float mv = len(z.vel), ph = z.phase, run = clampf(mv / 2.2f, 0, 1), cr = z.crouch, aim = z.aim;
    float stride = 0.18f + 0.42f * run, lean = 0.05f + 0.1f * run + 0.1f * aim;
    float bob = fabsf(cosf(ph)) * 0.03f * run;
    float gk = 1 - cr * 0.7f, legL = sinf(ph) * stride * gk + 0.9f * cr, legR = -sinf(ph) * stride * gk + 0.9f * cr;
    float kneeL = 0.12f + 0.8f * std::max(0.0f, sinf(ph + 1.3f)) * run * (1 - cr) + 1.7f * cr, kneeR = 0.12f + 0.8f * std::max(0.0f, sinf(ph + 1.3f + PI)) * run * (1 - cr) + 1.7f * cr;
    XF root = xf(rotY(z.yaw), z.p); XF* J = z.J;
    J[ZJ_HIP] = root * xf(rotZ(0.02f * sinf(ph)), v3(0, 0.92f + bob - 0.30f * cr, 0));
    J[ZJ_SPINE] = J[ZJ_HIP] * xf(rotX(lean), v3(0, 0.07f, 0));
    J[ZJ_CHEST] = J[ZJ_SPINE] * xf(mmul(rotX(lean * 0.7f), rotY(-0.18f * aim)), v3(0, 0.25f, 0));
    J[ZJ_NECK] = J[ZJ_CHEST] * xf(rotX(-0.15f), v3(0, 0.31f, 0.05f));
    J[ZJ_HEAD] = J[ZJ_NECK] * xf(mmul(rotY(0.18f * aim), rotX(-(lean * 1.5f) + 0.12f - 0.05f * aim)), v3(0, 0.1f, 0.01f));
    z.chestPos = J[ZJ_CHEST].t + mapply(J[ZJ_CHEST].R, v3(0, 0.12f, 0));
    z.headPos = J[ZJ_HEAD].t + mapply(J[ZJ_HEAD].R, v3(0, 0.12f, 0.02f));
    // legs
    for (int sd = -1; sd <= 1; sd += 2) {
        float lp = sd < 0 ? legL : legR, kb = sd < 0 ? kneeL : kneeR;
        XF th = J[ZJ_HIP] * xf(mmul(rotX(-lp), rotZ(sd * 0.05f)), v3(sd * 0.095f, -0.05f, 0));
        XF kn = th * xf(rotX(kb), v3(0, -0.44f, 0));
        XF an = kn * xf(rotX(-kb * 0.4f - 0.1f), v3(0, -0.43f, 0));
        J[sd < 0 ? ZJ_THL : ZJ_THR] = th; J[sd < 0 ? ZJ_KNL : ZJ_KNR] = kn; J[sd < 0 ? ZJ_ANL : ZJ_ANR] = an;
    }
    // rifle on the aim line: shouldered when firing, low ready when moving
    V3 fwdH = v3(sinf(z.yaw), 0, cosf(z.yaw)); V3 low = norm(fwdH + v3(0, -0.75f, 0)); V3 F = norm(lerp3(low, norm(z.aimDir), aim));
    if (z.rlT > 0) F = norm(lerp3(F, norm(fwdH + v3(0, -1.0f, 0)), 0.6f));
    V3 up = v3(0, 1, 0), Lw = norm(cross(up, F)); if (len(Lw) < 0.3f) Lw = col0(J[ZJ_CHEST].R); V3 Uw = cross(F, Lw);
    XF shR = J[ZJ_CHEST] * xf(mident(), v3(-0.205f, 0.25f, -0.01f)), shL = J[ZJ_CHEST] * xf(mident(), v3(0.205f, 0.25f, -0.01f));
    V3 o = shR.t + F * lerpf(0.16f, 0.21f, aim) + Lw * 0.075f + Uw * lerpf(-0.02f, 0.05f, aim);
    z.rO = o; z.rF = F;
    V3 gripT = o - Uw * 0.12f - F * 0.02f, foreT = o + F * 0.3f - Uw * 0.065f + Lw * 0.01f;
    if (z.rlT > 0) { float k = z.rlT; float dip = sinf(clampf((2.3f - k) / 2.3f, 0, 1) * PI); foreT = lerp3(foreT, o - Uw * 0.28f + F * 0.02f - Lw * 0.04f, dip); }
    V3 eR, wR, eL, wL;
    arm2(shR.t, gripT, norm(-Uw * 0.9f - Lw * 0.55f), 0.34f, 0.33f, eR, wR);
    arm2(shL.t, foreT, norm(-Uw * 0.9f + Lw * 0.25f), 0.34f, 0.33f, eL, wL);
    auto hand = [&](V3 elbow, V3 wrist, V3 dn) { V3 y = -dn; V3 zz2 = norm(F - y * dot(F, y)); V3 x = cross(y, zz2); return xf(fromCols(x, y, zz2), wrist); };
    J[ZJ_SHR] = xf(shL.R, shL.t); J[ZJ_ELR] = xf(shL.R, eL); J[ZJ_WRR] = hand(eL, wL, norm(-Lw * 0.7f + Uw * 0.3f));
    J[ZJ_SHL] = xf(shR.R, shR.t); J[ZJ_ELL] = xf(shR.R, eR); J[ZJ_WRL] = hand(eR, wR, norm(-Uw * 0.85f + F * 0.3f));
}
// procedural animation: a hunched, long-armed, twitching skeleton
static void animateZombie(Zombie& z, float dt) {
    if (z.soldier && z.state != 2) { animateSoldier(z, dt); return; }
    float ph = z.phase, runK = z.runner ? 1.0f : 0.0f;
    // twitches: the head and shoulders snap to a new angle now and then
    z.twT -= dt;
    if (z.twT <= 0 && z.state != 2) {
        bool big = frand() < 0.3f;
        z.twYT = frand2() * (big ? 0.9f : 0.35f); z.twRT = frand2() * (big ? 0.7f : 0.25f); z.twPT = frand2() * 0.3f;
        z.twT = big ? 0.15f + frand() * 0.3f : 0.4f + frand() * 1.6f;
        if (!big && frand() < 0.5f) { z.twYT *= 0.2f; z.twRT *= 0.2f; }
    }
    float tk = std::min(1.0f, dt * 28);
    z.twY += (z.twYT - z.twY) * tk; z.twR += (z.twRT - z.twR) * tk; z.twP += (z.twPT - z.twP) * tk;
    float lean = 0.42f + 0.06f * sinf(ph * 2) + runK * 0.3f - z.kick.x * 0.35f;
    float sway = 0.09f * sinf(ph) + z.kickSide * z.kick.x * 0.4f;
    float armBase = z.runner ? -0.2f - lean * 0.8f : -1.35f - 0.3f * z.reach + z.armOff - lean * 1.45f, armSwing = z.runner ? 0.95f : 0.14f;
    float atkArm = 0, atkLean = 0;
    if (z.state == 1) { float t = z.attackT; if (t < 0.45f) { float k = t / 0.45f; atkArm = -1.1f * k; atkLean = -0.2f * k; } else if (t < 0.7f) { float k = (t - 0.45f) / 0.25f; atkArm = -1.1f + 1.8f * k; atkLean = -0.2f + 0.6f * k; } else { float k = std::min(1.0f, (t - 0.7f) / 0.4f); atkArm = 0.7f * (1 - k); atkLean = 0.4f * (1 - k); } }
    float bob = fabsf(cosf(ph)) * 0.035f;
    float stride = z.runner ? 0.62f : 0.38f;
    float legL = sinf(ph) * stride, legR = -sinf(ph) * stride * z.limp;
    float kneeL = 0.2f + 0.7f * std::max(0.0f, sinf(ph + 1.3f)), kneeR = 0.2f + 0.7f * std::max(0.0f, sinf(ph + 1.3f + PI));
    if (z.sniper && z.state != 2) { lean = 0.05f; sway = 0; armBase = -1.28f; armSwing = 0; legL = legR = 0.0f; kneeL = kneeR = 0.1f; bob = 0; z.twY = z.twR = z.twP = 0; atkArm = atkLean = 0; }
    M3 fall = mident(); float slump = 0;
    if (z.state == 2) {
        float k = std::min(1.0f, z.deadT / 0.75f); float a = k * k * (PI / 2 - 0.12f);
        if (z.deadT > 0.75f) a += sinf(std::min(1.0f, (z.deadT - 0.75f) / 0.25f) * PI) * 0.05f;
        fall = rotX(z.fallDir * a); slump = k;
        kneeL += 0.8f * k; kneeR += 0.6f * k; legL = -0.3f * k; legR = 0.2f * k; armBase = lerpf(armBase, -0.4f + z.fallDir * 0.9f, k); lean = lerpf(lean, 0.1f, k);
        z.twY *= 0.9f; z.twR *= 0.9f;
    }
    XF root = xf(mmul(rotY(z.yaw), fall), z.p);
    XF* J = z.J;
    J[ZJ_HIP] = root * xf(rotZ(sway * 0.5f), v3(0, 0.92f + bob - slump * 0.12f, 0));
    J[ZJ_SPINE] = J[ZJ_HIP] * xf(mmul(rotX(lean + atkLean), rotZ(sway)), v3(0, 0.07f, 0));
    J[ZJ_CHEST] = J[ZJ_SPINE] * xf(mmul(rotX(lean * 0.7f), rotZ(z.twR * 0.25f)), v3(0, 0.25f, 0));
    J[ZJ_NECK] = J[ZJ_CHEST] * xf(rotX(-0.15f), v3(0, 0.31f, 0.05f));
    float headPitch = -(lean * 1.5f + atkLean) + 0.25f + z.twP + 0.08f * sinf(ph * 0.5f);
    J[ZJ_HEAD] = J[ZJ_NECK] * xf(mmul(rotY(z.twY), mmul(rotX(headPitch), rotZ(z.headTilt + z.twR))), v3(0, 0.1f, 0.01f));
    z.chestPos = J[ZJ_CHEST].t + mapply(J[ZJ_CHEST].R, v3(0, 0.12f, 0));
    z.headPos = J[ZJ_HEAD].t + mapply(J[ZJ_HEAD].R, v3(0, 0.12f, 0.02f));
    for (int s = -1; s <= 1; s += 2) {
        float swing = armSwing * sinf(ph + (s > 0 ? 0 : PI)) + atkArm + (s > 0 ? z.twY * 0.3f : -z.twY * 0.2f);
        XF sh = J[ZJ_CHEST] * xf(mmul(rotX(armBase + swing + (s > 0 ? 0.1f : -0.06f)), rotZ(s * (0.16f + 0.1f * z.reach))), v3(s * 0.205f, 0.25f, -0.01f));
        XF el = sh * xf(rotX(-0.3f - 0.12f * sinf(ph + s) - (z.runner ? 0.9f : 0.0f)), v3(0, -0.34f, 0));
        XF wr = el * xf(rotX(-0.15f), v3(0, -0.33f, 0));
        J[s < 0 ? ZJ_SHL : ZJ_SHR] = sh; J[s < 0 ? ZJ_ELL : ZJ_ELR] = el; J[s < 0 ? ZJ_WRL : ZJ_WRR] = wr;
    }
    for (int s = -1; s <= 1; s += 2) {
        float lp = s < 0 ? legL : legR, kb = s < 0 ? kneeL : kneeR;
        XF th = J[ZJ_HIP] * xf(mmul(rotX(-lp), rotZ(s * 0.04f)), v3(s * 0.095f, -0.05f, 0));
        XF kn = th * xf(rotX(kb), v3(0, -0.44f, 0));
        XF an = kn * xf(rotX(-kb * 0.4f - 0.1f), v3(0, -0.43f, 0));
        J[s < 0 ? ZJ_THL : ZJ_THR] = th; J[s < 0 ? ZJ_KNL : ZJ_KNR] = kn; J[s < 0 ? ZJ_ANL : ZJ_ANR] = an;
    }
}
static void killZombie(Zombie& z, V3 dir, bool head) {
    z.state = 2; z.deadT = 0; kills++; stress = std::min(1.0f, stress + (z.soldier ? 0.09f : 0.045f));
    V3 fw = v3(sinf(z.yaw), 0, cosf(z.yaw));
    z.fallDir = dot(dir, fw) > 0 ? 1.0f : -1.0f;
    V3 base = z.p + v3(0, 1.0f, 0);   // don't fall through a wall: flip if there's no room
    if (blocked2D(base, base + fw * (1.7f * z.fallDir))) z.fallDir = -z.fallDir;
    play3D(S_ZDIE, z.headPos, 0.8f);
    if (head) showMsg("HEADSHOT");
}
static void damageZombie(Zombie& z, float dmg, bool head, V3 dir, V3 hitP) {
    if (z.state == 2) return;
    z.hp -= dmg; z.seen = true; if (z.soldier) z.hurtT = 4.0f;
    float force = std::min(3.0f, dmg * 0.012f);
    z.kick.v += 4 + force * 3; z.kickSide = dot(dir, v3(cosf(z.yaw), 0, -sinf(z.yaw))) > 0 ? 1.0f : -1.0f;
    z.vel = z.vel + v3(dir.x, 0, dir.z) * force; z.stun = std::max(z.stun, 0.12f + force * 0.15f);
    z.twYT = frand2() * 0.8f; z.twRT = frand2() * 0.6f; z.twT = 0.25f;
    play3D(S_FLESH, hitP, 0.9f);
    int nb = head ? 22 : 12;
    for (int i = 0; i < nb; i++) spawnParticle(3, hitP, (dir * (1.0f + frand() * 2.5f) + v3(frand2(), frand2() * 0.6f + 0.4f, frand2()) * 1.4f), 0.6f + frand() * 0.7f, 0.008f + frand() * 0.012f, v3(0.35f, 0.02f, 0.02f));
    for (int i = 0; i < 3; i++) spawnParticle(1, hitP, dir * 0.3f + v3(frand2(), frand2(), frand2()) * 0.2f, 0.5f, 0.05f + frand() * 0.05f, v3(0.25f, 0.02f, 0.02f));
    if (z.hp <= 0) {
        if (head && dmg >= 60 && !z.headless) {
            z.headless = true; play3D(S_HEADSHOT, z.headPos, 1.0f);
            for (int i = 0; i < 40; i++) spawnParticle(3, z.headPos, v3(frand2(), frand() * 1.5f, frand2()) * 3.0f + dir * 2.0f, 0.8f + frand() * 0.6f, 0.01f + frand() * 0.02f, v3(0.3f, 0.02f, 0.02f));
        }
        killZombie(z, dir, head);
    }
}
static void damagePlayer(float d, V3 from) {
    if (dead) return;
    hp -= d; hurtFlash = 1; shake = 0.5f; regenT = 4.5f;
    if (mStage == 1) mCargo = std::max(0.0f, mCargo - d * 0.004f);
    stress = std::min(1.0f, stress + d * 0.006f);
    V3 dir = norm(v3(from.x - player.x, 0, from.z - player.z));
    lookYawKick += dot(dir, camR) * 0.06f; camPitchV -= 2.5f;
    play(S_HURT, 0.9f);
    if (hp <= 0) { hp = 0; dead = true; deadT = 0; gun.aiming = false; }
}
struct Tracer { V3 a, b; float t; };
static std::vector<Tracer> tracers;
static void playFar(int id, V3 p, float vol);
static float sniperWarnT = 0;
static void updateSniper(Zombie& z, float dt) {
    V3 eye = z.p + v3(0, 1.55f, 0), tp = camPos + v3(0, -0.15f, 0), to = tp - eye; float dist = len(to);
    z.cool = std::max(0.0f, z.cool - dt); z.flashT = std::max(0.0f, z.flashT - dt);
    bool see = !dead && dist < 240 && inForest(player) && !terrainBlocks(eye, tp) && !blocked2D(eye, tp);
    V3 want = see ? norm(to) : norm(v3(sinf(z.yaw), -0.05f, cosf(z.yaw)));
    z.aimDir = norm(z.aimDir + (want - z.aimDir) * std::min(1.0f, dt * (see ? 3.0f : 1.0f)));
    float ty = atan2f(want.x, want.z), dy = ty - z.yaw; while (dy > PI) dy -= 2 * PI; while (dy < -PI) dy += 2 * PI; z.yaw += dy * std::min(1.0f, dt * 4);
    if (see && z.cool <= 0) z.aimT += dt; else z.aimT = std::max(0.0f, z.aimT - dt * 1.5f);
    sniperWarnT = std::max(0.0f, sniperWarnT - dt);
    if (z.aimT > 0.9f && sniperWarnT <= 0 && see) { showMsg("SNIPER ON YOU - MOVE"); sniperWarnT = 9; }
    if (z.aimT > 1.9f + z.phase * 0.1f) {
        V3 muz = eye + z.aimDir * 0.9f + v3(0, -0.1f, 0);
        float ph = clampf(0.62f - dist * 0.0022f, 0.16f, 0.55f) * (1 - 0.4f * clampf(moveAmt, 0, 1)) * (gun.ads.x > 0.5f ? 0.9f : 1.0f);
        bool hit = frand() < ph; V3 end = hit ? tp : tp + v3(frand2() * 1.6f, frand2() * 1.0f, frand2() * 1.6f) * (0.6f + dist * 0.01f);
        Tracer tr = {muz, end, 0.45f}; tracers.push_back(tr); if (tracers.size() > 28) tracers.erase(tracers.begin());
        z.flashT = 0.12f; playFar(S_SNIPER, muz, 1.0f);
        for (int i = 0; i < 4; i++) spawnParticle(1, muz + z.aimDir * (0.1f * i), z.aimDir * 0.4f + v3(frand2() * 0.2f, 0.2f, frand2() * 0.2f), 0.9f, 0.1f + 0.03f * i, v3(0.7f, 0.6f, 0.5f));
        if (hit) damagePlayer(24.0f, z.p); else shake = std::max(shake, 0.18f);
        z.aimT = 0; z.cool = 2.6f + frand() * 3.5f;
    }
    animateZombie(z, dt);
}
// the soldiers: they advance in bounding overwatch, hold at a good range, strafe, fall back when you close in, duck behind the ridges when hit, fire in controlled bursts and reload
static void updateSoldier(Zombie& z, float dt) {
    z.cool = std::max(0.0f, z.cool - dt); z.flashT = std::max(0.0f, z.flashT - dt); z.hurtT = std::max(0.0f, z.hurtT - dt); z.rlT = std::max(0.0f, z.rlT - dt);
    V3 eye = z.p + v3(0, 1.5f - 0.5f * z.crouch, 0), tp = camPos + v3(0, -0.15f, 0), to3 = tp - eye; float dist = len(to3);
    bool field = !dead && inForest(player);
    bool see = field && dist < 230 && !terrainBlocks(eye, tp) && !blocked2D(eye, tp);
    V3 toP = v3(player.x - z.p.x, 0, player.z - z.p.z); float d2 = std::max(0.01f, len(toP)); V3 dirP = toP * (1 / d2);
    z.sT -= dt; if (z.sT <= 0) { z.strafeDir = -z.strafeDir; z.sT = 1.6f + frand() * 2.4f; }
    V3 sideV = v3(dirP.z, 0, -dirP.x) * z.strafeDir;
    bool mover = (((z.sq & 3) + (int)(tNow / 5.0f)) & 1) == 0;
    // took a hit: look for a ridge or dip that hides you from the player and run for it
    if (z.hurtT > 3.4f && z.coverT <= 0 && field && frand() < 0.75f) {
        float best = 1e9f; V3 bp = z.p;
        for (int k = 0; k < 12; k++) {
            float a = (k + frand()) * (2 * PI / 12), r = 5 + frand() * 9; V3 c = z.p + v3(sinf(a) * r, 0, cosf(a) * r);
            if (!farFromRange(c) || c.x < MX0 + 6 || c.x > MX1 - 6 || c.z < MZ0 + 6 || c.z > MZ1 - 6) continue; c.y = terrainH(c.x, c.z);
            if (!terrainBlocks(c + v3(0, 0.9f, 0), tp) || navBlock[navCZ(c.z) * GW + navCX(c.x)]) continue;
            if (r < best) { best = r; bp = c; }
        }
        if (best < 1e8f) { z.goal = bp; z.coverT = 5.0f; }
        else { z.strafeDir = -z.strafeDir; z.sT = 2; }
    }
    V3 wantDir = v3(0, 0, 0); float spd = 0, crT = 0; bool moving = true;
    if (z.coverT > 0) {
        V3 tc = v3(z.goal.x - z.p.x, 0, z.goal.z - z.p.z); float l = len(tc);
        if (l > 0.9f) { wantDir = tc * (1 / l); spd = 3.4f; } else { spd = 0; crT = 1; z.coverT -= dt * 1.5f; }
        z.coverT -= dt * 0.5f; if (see && l <= 0.9f) z.coverT -= dt * 2.0f;   // spotted in cover: pop out and fight
    } else if (!see) { wantDir = navDir(z.p); spd = d2 > 70 ? 2.5f : 1.9f; }
    else if (dist < 22) { wantDir = norm(-dirP + sideV * 0.6f); spd = 2.2f; }
    else if (dist > 58) { wantDir = dirP; spd = 2.3f; }
    else if (mover) { wantDir = norm(dirP * 0.35f + sideV * 0.95f); spd = 1.7f; }
    else { spd = 0; crT = 0.9f; moving = false; }
    if (z.burst > 0) spd *= 0.5f;
    z.vel = z.vel + (wantDir * spd - z.vel) * std::min(1.0f, dt * 4.5f);
    z.p = z.p + z.vel * dt;
    {   // the range is a safe zone
        const float M = 7;
        if (z.p.x > -9 - M && z.p.x < 34 + M && z.p.z > -3 - M && z.p.z < 147 + M) {
            float dl = z.p.x - (-9 - M), dr = (34 + M) - z.p.x, db = z.p.z - (-3 - M), df = (147 + M) - z.p.z, m = std::min(std::min(dl, dr), std::min(db, df));
            if (m == dl) z.p.x = -9 - M; else if (m == dr) z.p.x = 34 + M; else if (m == db) z.p.z = -3 - M; else z.p.z = 147 + M;
        }
    }
    for (size_t j = 0; j < zombies.size(); j++) { Zombie& o = zombies[j]; if (&o == &z || o.state == 2 || o.sniper) continue; V3 d = v3(z.p.x - o.p.x, 0, z.p.z - o.p.z); float l = len(d); if (l < 1.0f && l > 1e-4f) z.p = z.p + d * ((1.0f - l) / l * 0.5f * std::min(1.0f, dt * 6)); }
    collideCircle(z.p, 0.26f); z.p.y = terrainH(z.p.x, z.p.z);
    z.crouch += (crT - z.crouch) * std::min(1.0f, dt * 5);
    float mvs = len(z.vel); z.phase += dt * (mvs * 3.3f + 0.3f);
    float ty = (see || z.coverT > 0) && mvs < 2.6f ? atan2f(toP.x, toP.z) : (mvs > 0.1f ? atan2f(z.vel.x, z.vel.z) : z.yaw);
    float dy = ty - z.yaw; while (dy > PI) dy -= 2 * PI; while (dy < -PI) dy += 2 * PI; z.yaw += dy * std::min(1.0f, dt * 6);
    // aiming and firing
    bool inCover = z.coverT > 0 && z.crouch > 0.8f;
    float wantAim = (see && !inCover && z.rlT <= 0) ? 1.0f : (z.rlT > 0 ? 0.2f : 0.0f);
    z.aim += (wantAim - z.aim) * std::min(1.0f, dt * 5);
    V3 want = see ? norm(to3) : norm(v3(sinf(z.yaw), -0.1f, cosf(z.yaw)));
    z.aimDir = norm(z.aimDir + (want - z.aimDir) * std::min(1.0f, dt * 7));
    if (see && z.aim > 0.8f && z.rlT <= 0 && z.coverT <= 0) z.aimT += dt; else z.aimT = std::max(0.0f, z.aimT - dt * 2);
    int firing = 0; for (const Zombie& o : zombies) if (o.soldier && o.burst > 0 && o.state != 2) firing++;
    if (z.aimT > 0.9f && z.cool <= 0 && z.burst <= 0 && (!mover || !moving || frand() < 0.4f)) { if (firing < 2) { z.burst = 3 + (int)(frand() * 3); z.shotCD = 0; } else z.cool = 0.5f; }
    if (z.burst > 0) {
        z.shotCD -= dt;
        if (z.shotCD <= 0 && see) {
            z.shotCD = 0.1f; z.burst--; z.mag--; z.flashT = 0.06f;
            V3 muz = z.rO + z.rF * 0.62f;
            float ph = clampf(0.34f - dist * 0.0032f, 0.04f, 0.3f) * (1 - 0.45f * clampf(moveAmt, 0, 1)) * (gun.ads.x > 0.5f ? 0.85f : 1.0f) * (z.crouch > 0.5f ? 1.15f : 1.0f);
            bool hit = frand() < ph; float sp = 0.7f + dist * 0.012f;
            V3 end = hit ? tp : tp + v3(frand2() * sp, frand2() * sp * 0.6f, frand2() * sp);
            Tracer tr = {muz, end, 0.3f}; tracers.push_back(tr); if (tracers.size() > 28) tracers.erase(tracers.begin());
            playFar(S_M4, muz, 0.8f);
            spawnParticle(1, muz, z.rF * 0.5f + v3(frand2() * 0.2f, 0.2f, frand2() * 0.2f), 0.8f, 0.08f, v3(0.7f, 0.6f, 0.5f));
            if (hit) damagePlayer(4.5f, z.p);
            else { float dd = len(end - tp); if (dd < 2.5f) { shake = std::max(shake, 0.12f); stress = std::min(1.0f, stress + 0.015f); } }
            if (z.burst <= 0) z.cool = 1.3f + frand() * 1.9f;
            if (z.mag <= 0) { z.rlT = 2.4f; z.mag = 30; z.burst = 0; z.cool = 0.5f; }
        } else if (!see) z.burst = 0;
    }
    animateZombie(z, dt);
}
static bool hordeActive() { return ZOMBIES && !dead && (hordeOn || inForest(player)); }
static void updateZombies(float dt) {
    if (!ZOMBIES) return;
    updateFlow();
    int alive = 0;
    for (size_t i = 0; i < zombies.size(); i++) {
        Zombie& z = zombies[i];
        z.kick.step(0, 120, 10, dt);
        if (z.state == 2) { z.deadT += dt; animateZombie(z, dt); continue; }
        if (z.sniper) { updateSniper(z, dt); continue; }
        if (z.soldier) { updateSoldier(z, dt); continue; }
        alive++;
        V3 to = v3(player.x - z.p.x, 0, player.z - z.p.z); float dist = len(to);
        V3 eye = z.p + v3(0, 1.5f, 0);
        bool los = dist < 14 && !blocked2D(eye, camPos);
        if (los && !z.seen && dist < 11) { z.seen = true; play3D(S_SCREAM, eye, 0.8f); }
        V3 dir = (los && dist < 3.0f) ? to * (1 / std::max(0.01f, dist)) : navDir(z.p);
        float spd = z.speed * (z.state == 1 ? 0.15f : 1.0f) * (z.stun > 0 ? 0.1f : 1.0f);
        if (!z.runner && z.seen && dist < 9) spd *= 1.35f;   // they lurch faster once they've seen you
        z.stun = std::max(0.0f, z.stun - dt);
        V3 want = dir * spd;
        z.vel = z.vel + (want - z.vel) * std::min(1.0f, dt * (z.runner ? 5.0f : 3.0f));
        for (size_t j = 0; j < zombies.size(); j++) {
            if (j == i || zombies[j].state == 2) continue;
            V3 d = v3(z.p.x - zombies[j].p.x, 0, z.p.z - zombies[j].p.z); float l = len(d);
            if (l < 0.55f && l > 1e-4f) z.vel = z.vel + d * ((0.55f - l) / l * 4.0f * dt * 10);
        }
        z.p = z.p + z.vel * dt;
        {   // the range is a safe zone: zombies are stopped at its edge
            const float M = 7;
            if (z.p.x > -9 - M && z.p.x < 34 + M && z.p.z > -3 - M && z.p.z < 147 + M) {
                float dl = z.p.x - (-9 - M), dr = (34 + M) - z.p.x, db = z.p.z - (-3 - M), df = (147 + M) - z.p.z, m = std::min(std::min(dl, dr), std::min(db, df));
                if (m == dl) { z.p.x = -9 - M; z.vel.x = std::min(z.vel.x, 0.0f); } else if (m == dr) { z.p.x = 34 + M; z.vel.x = std::max(z.vel.x, 0.0f); }
                else if (m == db) { z.p.z = -3 - M; z.vel.z = std::min(z.vel.z, 0.0f); } else { z.p.z = 147 + M; z.vel.z = std::max(z.vel.z, 0.0f); }
            }
        }
        collideCircle(z.p, 0.24f); z.p.y = terrainH(z.p.x, z.p.z);
        { V3 d = v3(player.x - z.p.x, 0, player.z - z.p.z); float l = len(d);
          if (l < 0.5f && l > 1e-4f) { V3 push = d * ((0.5f - l) / l * 0.5f); player = player + push; z.p = z.p - push; } }
        float mv = len(z.vel);
        float targetYaw = (z.state == 1 || dist < 1.5f) ? atan2f(to.x, to.z) : (mv > 0.05f ? atan2f(z.vel.x, z.vel.z) : z.yaw);
        float dy = targetYaw - z.yaw; while (dy > PI) dy -= 2 * PI; while (dy < -PI) dy += 2 * PI;
        z.yaw += dy * std::min(1.0f, dt * 5);
        z.phase += dt * (mv * (z.runner ? 3.4f : 4.4f) + 0.4f);
        if (z.state == 0 && dist < 0.95f && !dead) { z.state = 1; z.attackT = 0; z.struck = false; play3D(frand() < 0.5f ? S_GROAN2 : S_SCREAM, eye, 0.8f); }
        if (z.state == 1) {
            z.attackT += dt;
            if (z.attackT > 0.55f && !z.struck) { z.struck = true; if (dist < 1.3f) damagePlayer(z.runner ? 12.0f : 17.0f, z.p); }
            if (z.attackT > 1.1f) z.state = 0;
        }
        z.groanT -= dt;
        if (z.groanT < 0) { z.groanT = 2.5f + frand() * 5; play3D(frand() < 0.5f ? S_GROAN1 : S_GROAN2, eye, 0.85f); }
        animateZombie(z, dt);
    }
    // tidy up: old bodies, and ones that got left far behind
    int deadCount = 0;
    for (int i = (int)zombies.size() - 1; i >= 0; i--) {
        Zombie& z = zombies[i];
        if (z.state == 2) { deadCount++; if (z.deadT > 45 || deadCount > 12) zombies.erase(zombies.begin() + i); }
        else if (!z.sniper && len(v3(z.p.x - player.x, 0, z.p.z - player.z)) > 200.0f) zombies.erase(zombies.begin() + i);
    }
    if (hordeActive()) {
        herdT -= dt;
        bool peace = mStage == 1 && !hordeOn;   // while hauling supplies the field stays quiet: rare, far-off herds
        if (herdT <= 0 && alive < (peace ? 8 : 12)) { if (peace) spawnHerd(115, 150); else spawnHerd(85, 130); herdT = (hordeOn ? 14.0f + frand() * 8.0f : 28.0f + frand() * 16.0f) * (peace ? 2.4f : 1.0f); }
        if (hordeOn) {   // the HORDE button also trickles single ones in close
            hordeT -= dt;
            if (hordeT <= 0 && alive < MAX_ZOMBIES + 18) { if (spawnZombie()) hordeT = 2.0f + frand() * 3.0f; else hordeT = 1; }
        }
        squadT -= dt; int sol = 0; for (auto& z : zombies) if (z.soldier && z.state != 2) sol++;
        if (squadT <= 0) { if (sol <= 3) spawnSquad(105, 145); squadT = (mStage == 1 ? 110.0f : 70.0f) + frand() * 50.0f; }
    } else { herdT = std::max(herdT, 3.0f); hordeT = std::max(hordeT, 2.0f); }
}

// ---------- smooth zombie bodies: lofted rings with real normals ----------
struct ZRing { V3 c, ax, az; float rx, rz, v; int tile; V3 tint; };
struct ZLit { V3 amb; int n; V3 dir[5], col[5]; float fogd; };
static ZLit zl;
static V3 zP[12][16], zN[12][16];
static CV zC[12][16];
FI CV zShade(V3 p, V3 n, V3 tint) {
    V3 c = zl.amb * (0.65f + 0.35f * n.y);
    for (int k = 0; k < zl.n; k++) { float d = dot(n, zl.dir[k]); if (d > -0.25f) c = c + zl.col[k] * ((d + 0.25f) * 0.8f); }
    float r = 0, g = 0, b = 0; dynLight(p, n, r, g, b); c = c + v3(r, g, b) * 0.9f;
    c = mulv(c, tint);
    V3 vp = toView(p); float f = 1.0f / (1.0f + dot(vp, vp) * zl.fogd);
    return mkcv(vp, 0, 0, c.x * f + FOGC.x * (1 - f), c.y * f + FOGC.y * (1 - f), c.z * f + FOGC.z * (1 - f), 1);
}
FI void zEmit(CV a, CV b, CV c, int tile, float ua, float va, float ub, float vb, float uc, float vc) {
    a.u = atU(tile, ua); a.v = atV(tile, va); b.u = atU(tile, ub); b.v = atV(tile, vb); c.u = atU(tile, uc); c.v = atV(tile, vc);
    emit(L2, a, b, c, 0, 0);
}
// rings around an axis; mod (optional) scales each ring vertex's radius; caps close the ends to a point
static float zClipY = -1e9f;   // parts of a zombie below this world height are hidden behind a hill
static void zLoft(const ZRing* R, int nr, int sides, const float* mod, bool capA, V3 tipA, bool capB, V3 tipB) {
    for (int r = 0; r < nr; r++) for (int s = 0; s < sides; s++) {
        float a = 2 * PI * s / sides, m = mod ? mod[r * sides + s] : 1.0f;
        zP[r][s] = R[r].c + R[r].ax * (sinf(a) * R[r].rx * m) - R[r].az * (cosf(a) * R[r].rz * m);
    }
    for (int r = 0; r < nr; r++) for (int s = 0; s < sides; s++) {
        V3 t1 = zP[r][(s + 1) % sides] - zP[r][(s + sides - 1) % sides];
        V3 t2 = r == 0 ? zP[1][s] - zP[0][s] : (r == nr - 1 ? zP[r][s] - zP[r - 1][s] : zP[r + 1][s] - zP[r - 1][s]);
        V3 n = norm(cross(t1, t2)); if (dot(n, zP[r][s] - R[r].c) < 0) n = -n;
        if (r == 0 && capA) n = norm(n + norm(R[0].c - tipA) * -0.6f);
        if (r == nr - 1 && capB) n = norm(n + norm(tipB - R[r].c) * 0.6f);
        zN[r][s] = n; zC[r][s] = zShade(zP[r][s], n, R[r].tint);
    }
    for (int r = 0; r + 1 < nr; r++) {
        int tile = R[r].tile; float v0 = R[r].v, v1 = R[r + 1].v;
        for (int s = 0; s < sides; s++) {
            int s2 = (s + 1) % sides; float u0 = (float)s / sides, u1 = (float)(s + 1) / sides;
            V3 fn = cross(zP[r + 1][s] - zP[r][s], zP[r][s2] - zP[r][s]);
            if (dot(fn, zN[r][s] + zN[r + 1][s2]) < 0) fn = -fn;
            if (dot(fn, camPos - zP[r][s]) <= 0 && dot(fn, camPos - zP[r + 1][s2]) <= 0) continue;
            if (zClipY > -1e8f && std::max(std::max(zP[r][s].y, zP[r + 1][s].y), std::max(zP[r][s2].y, zP[r + 1][s2].y)) < zClipY) continue;
            zEmit(zC[r][s], zC[r][s2], zC[r + 1][s2], tile, u0, v0, u1, v0, u1, v1);
            zEmit(zC[r][s], zC[r + 1][s2], zC[r + 1][s], tile, u0, v0, u1, v1, u0, v1);
        }
    }
    for (int e = 0; e < 2; e++) {
        if (!(e ? capB : capA)) continue;
        int r = e ? nr - 1 : 0; V3 tip = e ? tipB : tipA;
        V3 tn = norm(tip - R[r].c); CV tc = zShade(tip, tn, R[r].tint);
        for (int s = 0; s < sides; s++) {
            int s2 = (s + 1) % sides;
            V3 fn = cross(zP[r][s2] - zP[r][s], tip - zP[r][s]); if (dot(fn, tn) < 0) fn = -fn;
            if (dot(fn, camPos - tip) <= 0) continue;
            if (zClipY > -1e8f && tip.y < zClipY) continue;
            float u0 = (float)s / sides, u1 = (float)(s + 1) / sides;
            zEmit(zC[r][s], zC[r][s2], tc, R[r].tile, u0, R[r].v, u1, R[r].v, (u0 + u1) * 0.5f, e ? R[r].v - 0.03f : R[r].v + 0.03f);
        }
    }
}
static ZRing zr(const XF& j, V3 off, float rx, float rz, float v, int tile, V3 tint) {
    ZRing r; r.c = j.t + mapply(j.R, off); r.ax = col0(j.R); r.az = col2(j.R); r.rx = rx; r.rz = rz; r.v = v; r.tile = tile; r.tint = tint; return r;
}
// a ring around the segment a->b at point p, oriented with 'side'
static ZRing zrAxis(V3 p, V3 axis, V3 side, float rx, float rz, float v, int tile, V3 tint) {
    ZRing r; r.c = p; V3 a = norm(axis); r.ax = norm(side - a * dot(side, a)); r.az = cross(r.ax, a); r.rx = rx; r.rz = rz; r.v = v; r.tile = tile; r.tint = tint; return r;
}
static void drawLimb(V3 a, V3 b, V3 c, V3 side, const float* rad, int sides, int tile0, V3 tint0, int tile1, V3 tint1, bool capEnd) {
    ZRing R[5]; V3 ab = b - a, bc = c - b;
    R[0] = zrAxis(a, ab, side, rad[0], rad[0], 0, tile0, tint0);
    R[1] = zrAxis(lerp3(a, b, 0.5f), ab, side, rad[1], rad[1] * 0.92f, 0.5f, tile0, tint0);
    R[2] = zrAxis(b, ab + bc, side, rad[2], rad[2], 1.0f, tile1, tint1);
    R[3] = zrAxis(lerp3(b, c, 0.5f), bc, side, rad[3], rad[3] * 0.9f, 0.5f, tile1, tint1);
    R[4] = zrAxis(c, bc, side, rad[4], rad[4], 1.0f, tile1, tint1);
    R[2].v = 0; R[2].tile = tile1;
    zLoft(R, 5, sides, nullptr, false, a, capEnd, c + norm(bc) * rad[4]);
}
static void drawHand(const XF& wr, V3 side, V3 tint, int sides) {
    V3 dn = norm(mapply(wr.R, v3(0, -1, 0))), fw = norm(mapply(wr.R, v3(0, 0, 1)));
    V3 s = norm(side - dn * dot(side, dn));
    V3 w = wr.t, k = w + dn * 0.085f + fw * 0.01f;
    ZRing R[3] = {zrAxis(w, dn, s, 0.026f, 0.018f, 0, T_SKIN, tint), zrAxis(lerp3(w, k, 0.55f), dn, s, 0.038f, 0.016f, 0.5f, T_SKIN, tint), zrAxis(k, dn, s, 0.036f, 0.013f, 1, T_SKIN, tint)};
    zLoft(R, 3, sides, nullptr, false, w, false, k);
    if (sides < 6) return;
    for (int f = 0; f < 4; f++) {   // long bony fingers that curl into claws
        float o = -0.027f + f * 0.018f, L = 0.055f + (f == 1 || f == 2 ? 0.012f : 0.0f);
        V3 p0 = k + s * o, d = dn; V3 pts[4] = {p0, p0, p0, p0};
        for (int j = 1; j < 4; j++) { float curl = 0.35f + 0.3f * j; d = norm(dn * cosf(curl) + fw * sinf(curl)); pts[j] = pts[j - 1] + d * (L * (j == 3 ? 0.7f : 1.0f)); }
        ZRing F[3] = {zrAxis(pts[0], pts[1] - pts[0], s, 0.009f, 0.008f, 0, T_SKIN, tint), zrAxis(pts[1], pts[2] - pts[0], s, 0.008f, 0.007f, 0.5f, T_SKIN, tint), zrAxis(pts[2], pts[3] - pts[1], s, 0.006f, 0.005f, 1, T_SKIN, tint * 0.8f)};
        zLoft(F, 3, 4, nullptr, false, pts[0], true, pts[3]);
    }
}
static void drawZombie(const Zombie& z) {
    V3 c0 = z.state == 2 ? z.p + v3(0, 0.3f, 0) : z.chestPos;
    float dist = len(c0 - camPos);
    { V3 v = toView(c0); if (v.z < -1.2f) return; float m = 1.3f * FOC; if (fabsf(v.x) * FOC > W * 0.5f * v.z + m || fabsf(v.y) * FOC > H * 0.5f * v.z + m) { if (v.z > 1.2f) return; } }
    if (dist > (z.sniper || z.soldier ? 260.0f : 190.0f)) return;
    if (dist > 30 && terrainBlocks(camPos, z.headPos) && terrainBlocks(camPos, z.chestPos)) return;
    bool lod = dist > 14, far_ = dist > 28, vfar = dist > 70;
    {   // hills hide the legs of zombies behind them: find the sight line that just grazes the ridge and cut the body below it
        zClipY = -1e9f; float hx = z.p.x - camPos.x, hz = z.p.z - camPos.z, hd = sqrtf(hx * hx + hz * hz);
        if (hd > 5) {
            float smax = -1e9f;
            for (float t = 2; t < hd - 0.8f; t += std::max(1.0f, hd * 0.03f)) { float k = t / hd; float sl = (terrainH(camPos.x + hx * k, camPos.z + hz * k) - camPos.y) / t; if (sl > smax) smax = sl; }
            float gy = camPos.y + smax * hd - 0.06f;
            if (gy > z.p.y + 0.02f) zClipY = gy;
        }
    }
    // light set for this body: moon + nearest lamps, sampled at the chest
    float mvis = clampf((groundAmb(c0.x, c0.z) - AMBIENT * 0.7f) / (MOON * MOONDIR.y * 0.85f), 0, 1);
    zl.amb = AMBC * (AMBIENT * 2.8f); zl.n = 0; zl.fogd = fogDensAt(c0);
    zl.dir[0] = MOONDIR; zl.col[0] = AMBC * (MOON * (0.15f + 0.85f * mvis) * 1.1f); zl.n = 1;
    for (int k = 0; k < nLights && zl.n < 5; k++) {
        const Light& L = lights[k]; V3 d = L.p - c0; float dd = len(d); if (dd > L.range || dd < 0.01f) continue;
        if (blocked2D(c0, L.p)) continue;
        float att = 1.0f / (1.0f + dd * dd * L.fall) * sq(std::max(0.0f, 1 - sq(dd / L.range)));
        zl.dir[zl.n] = d * (1 / dd); zl.col[zl.n] = lcol[k] * (LIGHT_GAIN * L.inten * att); zl.n++;
    }
    const XF* J = z.J;
    V3 side = col0(J[ZJ_CHEST].R), hipSide = col0(J[ZJ_HIP].R);
    const bool sd = z.soldier && z.state != 2;
    V3 skin = z.skin, dirt = mulv(z.skin, v3(0.55f, 0.5f, 0.45f));
    int S = vfar ? 4 : (far_ ? 6 : (lod ? 7 : 10));
    // torso: pelvis -> waist -> ribs -> shoulders -> neck
    { float g = z.gaunt;
      ZRing R[9] = {zr(J[ZJ_HIP], v3(0, -0.09f, 0), 0.135f, 0.095f, 0, T_FABRIC, z.pants),
                    zr(J[ZJ_HIP], v3(0, 0.03f, 0), 0.15f, 0.1f, 0.6f, T_ZSHIRT, z.pants),
                    zr(J[ZJ_SPINE], v3(0, 0.06f, 0.0f), 0.125f * g, 0.08f * g, 0.0f, T_ZSHIRT, z.shirt),
                    zr(J[ZJ_SPINE], v3(0, 0.2f, 0.0f), 0.14f * g, 0.092f, 0.3f, T_ZSHIRT, z.shirt),
                    zr(J[ZJ_CHEST], v3(0, 0.1f, 0.005f), 0.17f, 0.108f, 0.55f, T_ZSHIRT, z.shirt),
                    zr(J[ZJ_CHEST], v3(0, 0.22f, 0.0f), 0.195f, 0.1f, 0.8f, T_ZSHIRT, z.shirt),
                    zr(J[ZJ_CHEST], v3(0, 0.29f, 0.01f), 0.115f, 0.08f, 1.0f, T_SKIN, z.shirt),
                    zr(J[ZJ_NECK], v3(0, 0.0f, 0), 0.052f, 0.058f, 0.3f, T_SKIN, skin),
                    zr(J[ZJ_NECK], v3(0, 0.1f, 0.0f), 0.048f, 0.052f, 0.7f, T_SKIN, skin)};
      R[6].tile = T_SKIN; R[6].tint = mulv(skin, v3(0.9f, 0.88f, 0.86f));
      if (z.soldier) { for (int i = 0; i < 7; i++) R[i].tile = T_FABRIC; R[6].tint = z.shirt; R[0].tint = R[1].tint = z.pants; }
      zLoft(R, 9, S, nullptr, true, J[ZJ_HIP].t + mapply(J[ZJ_HIP].R, v3(0, -0.15f, 0)), z.headless, J[ZJ_NECK].t + mapply(J[ZJ_NECK].R, v3(0, 0.13f, 0))); }
    if (z.soldier) {   // plate carrier, belt and mag pouches
        V3 vt = v3(0.2f, 0.18f, 0.12f), bt = v3(0.12f, 0.115f, 0.1f);
        ZRing V[4] = {zr(J[ZJ_CHEST], v3(0, 0.03f, 0.0f), 0.182f, 0.122f, 0.0f, T_FABRIC, vt), zr(J[ZJ_CHEST], v3(0, 0.11f, 0.0f), 0.2f, 0.13f, 0.3f, T_FABRIC, vt),
                      zr(J[ZJ_CHEST], v3(0, 0.2f, 0.0f), 0.212f, 0.123f, 0.6f, T_FABRIC, vt), zr(J[ZJ_CHEST], v3(0, 0.265f, 0.0f), 0.16f, 0.1f, 1.0f, T_FABRIC, vt)};
        zLoft(V, 4, far_ ? 5 : 8, nullptr, true, J[ZJ_CHEST].t + mapply(J[ZJ_CHEST].R, v3(0, 0.0f, 0)), true, J[ZJ_CHEST].t + mapply(J[ZJ_CHEST].R, v3(0, 0.29f, 0)));
        ZRing Bt[2] = {zr(J[ZJ_HIP], v3(0, 0.0f, 0), 0.158f, 0.108f, 0.0f, T_FABRIC, bt), zr(J[ZJ_HIP], v3(0, 0.07f, 0), 0.158f, 0.108f, 1.0f, T_FABRIC, bt)};
        zLoft(Bt, 2, far_ ? 5 : 8, nullptr, false, v3(0, 0, 0), false, v3(0, 0, 0));
        if (!far_) for (int k = -1; k <= 1; k++) {
            ZRing P[3] = {zr(J[ZJ_CHEST], v3(k * 0.065f, 0.05f, 0.128f), 0.03f, 0.022f, 0.0f, T_FABRIC, bt * 1.3f), zr(J[ZJ_CHEST], v3(k * 0.065f, 0.12f, 0.132f), 0.032f, 0.024f, 0.5f, T_FABRIC, bt * 1.3f), zr(J[ZJ_CHEST], v3(k * 0.065f, 0.18f, 0.128f), 0.03f, 0.022f, 1.0f, T_FABRIC, bt * 1.3f)};
            zLoft(P, 3, 5, nullptr, true, P[0].c - col1(J[ZJ_CHEST].R) * 0.01f, true, P[2].c + col1(J[ZJ_CHEST].R) * 0.01f);
        }
    }
    // head: skull-like profile, sunken eyes, open jaw, wrapped face texture
    if (!z.headless) {
        static const float HY[10] = {-0.01f, 0.025f, 0.062f, 0.1f, 0.135f, 0.168f, 0.2f, 0.228f, 0.25f, 0.264f};
        static const float HX[10] = {0.036f, 0.063f, 0.071f, 0.077f, 0.082f, 0.086f, 0.083f, 0.071f, 0.05f, 0.026f};
        static const float HZ[10] = {0.045f, 0.08f, 0.092f, 0.098f, 0.1f, 0.104f, 0.099f, 0.086f, 0.062f, 0.032f};
        static const float HO[10] = {0.055f, 0.032f, 0.016f, 0.01f, 0.0f, 0.0f, -0.005f, -0.01f, -0.013f, -0.014f};
        static const float HV[10] = {0.98f, 0.86f, 0.745f, 0.6f, 0.43f, 0.33f, 0.24f, 0.15f, 0.08f, 0.03f};
        const int HS = vfar ? 6 : (far_ ? 8 : (lod ? 10 : 14)); ZRing R[10]; float mod[10 * 14];
        for (int r = 0; r < 10; r++) {
            R[r] = zr(J[ZJ_HEAD], v3(0, HY[r], HO[r]), HX[r], HZ[r], HV[r], T_ZHEAD, skin);
            if (z.soldier) { R[r].tile = r <= 3 ? T_FABRIC : T_SKIN; R[r].tint = r <= 3 ? v3(0.10f, 0.1f, 0.095f) : skin; }
            for (int s = 0; s < HS; s++) {
                float a = 2 * PI * s / HS, fwd = -cosf(a), sd = sinf(a), m = 1;   // fwd = 1 at the face
                if (z.soldier) { if (r == 3) m += 0.08f * smooth(0.93f, 1.0f, fwd); if (r == 5) m += 0.03f * smooth(0.6f, 0.95f, fwd); mod[r * HS + s] = m; continue; }
                if (r == 4) m -= 0.17f * smooth(0.55f, 0.9f, fwd) * smooth(0.12f, 0.4f, fabsf(sd));   // eye sockets
                if (r == 5) m += 0.05f * smooth(0.6f, 0.95f, fwd);                                    // brow ridge
                if (r == 3) m += 0.1f * smooth(0.93f, 1.0f, fwd) - 0.08f * smooth(0.3f, 0.6f, fabsf(sd)) * smooth(0.2f, 0.7f, fwd);   // nose, hollow cheeks
                if (r == 2) m -= 0.09f * smooth(0.85f, 1.0f, fwd);                                    // open mouth
                if (r == 1 || r == 0) m -= 0.06f * smooth(0.4f, 0.8f, fabsf(sd));                     // narrow jaw
                mod[r * HS + s] = m;
            }
        }
        zLoft(R, 10, HS, mod, false, v3(0, 0, 0), true, J[ZJ_HEAD].t + mapply(J[ZJ_HEAD].R, v3(0, 0.27f, -0.012f)));
        if (z.soldier) {   // tactical goggles
            ZRing G[3] = {zr(J[ZJ_HEAD], v3(0, 0.118f, 0.0f), 0.092f, 0.108f, 0.0f, T_FABRIC, v3(0.05f, 0.055f, 0.06f)), zr(J[ZJ_HEAD], v3(0, 0.136f, 0.004f), 0.095f, 0.112f, 0.5f, T_FABRIC, v3(0.07f, 0.075f, 0.09f)), zr(J[ZJ_HEAD], v3(0, 0.158f, 0.0f), 0.09f, 0.106f, 1.0f, T_FABRIC, v3(0.05f, 0.055f, 0.06f))};
            zLoft(G, 3, far_ ? 6 : 10, nullptr, false, v3(0, 0, 0), false, v3(0, 0, 0));
            V3 hf2 = col2(J[ZJ_HEAD].R); if (!far_ && dot(hf2, camPos - z.headPos) > 0) { V3 gp = J[ZJ_HEAD].t + mapply(J[ZJ_HEAD].R, v3(0, 0.138f, 0.112f)); emitSprite(gp, 0.05f, T_GLOW, v3(1.0f, 0.55f, 0.28f), 0.18f, 1, -0.03f); }
        }
        // eyes: a dull, wet glint in the dark sockets
        V3 hf = col2(J[ZJ_HEAD].R);
        if (dot(hf, camPos - z.headPos) > 0 && z.state != 2 && dist < 30 && !z.soldier) {
            for (int e = -1; e <= 1; e += 2) {
                V3 ep = J[ZJ_HEAD].t + mapply(J[ZJ_HEAD].R, v3(e * 0.031f, 0.136f, 0.078f));
                float a = 0.55f * fogAt(dist, fogDensAt(ep)) * (0.7f + 0.3f * sinf(tNow * 3 + e));
                emitSprite(ep, 0.012f, T_GLOW, v3(0.95f, 0.88f, 0.6f), a, 1, -0.02f);
                emitSprite(ep, 0.004f, T_GLOW, v3(1, 1, 0.9f), a, 1, -0.03f);
            }
        }
    } else emitSprite(J[ZJ_NECK].t + mapply(J[ZJ_NECK].R, v3(0, 0.1f, 0)), 0.06f, T_BLOOD, v3(0.5f, 0.5f, 0.5f), 1, 0, -0.02f);
    if (z.helmet && !z.headless) {   // olive combat helmet
        V3 ol = z.soldier ? v3(0.30f, 0.29f, 0.2f) : v3(0.2f, 0.24f, 0.15f);
        ZRing R[5] = {zr(J[ZJ_HEAD], v3(0, 0.085f, 0.004f), 0.086f, 0.104f, 0.3f, T_FABRIC, ol), zr(J[ZJ_HEAD], v3(0, 0.15f, 0.004f), 0.1f, 0.116f, 0.5f, T_FABRIC, ol),
                      zr(J[ZJ_HEAD], v3(0, 0.215f, 0.0f), 0.098f, 0.112f, 0.7f, T_FABRIC, ol), zr(J[ZJ_HEAD], v3(0, 0.262f, 0.0f), 0.072f, 0.086f, 0.85f, T_FABRIC, ol),
                      zr(J[ZJ_HEAD], v3(0, 0.29f, 0.0f), 0.03f, 0.04f, 1.0f, T_FABRIC, ol)};
        zLoft(R, 5, far_ ? 6 : 9, nullptr, false, v3(0, 0, 0), true, J[ZJ_HEAD].t + mapply(J[ZJ_HEAD].R, v3(0, 0.305f, 0)));
    }
    // arms: long, thin, torn sleeves, clawed hands
    int LS = lod ? 4 : 6;
    if (far_) LS = 3;
    for (int s = 0; s < 2; s++) {
        int sh = s ? ZJ_SHR : ZJ_SHL, el = s ? ZJ_ELR : ZJ_ELL, wr = s ? ZJ_WRR : ZJ_WRL;
        if (z.soldier) {
            const float rad[5] = {0.058f, 0.052f, 0.046f, 0.042f, 0.034f};
            drawLimb(J[sh].t, J[el].t, J[wr].t, side, rad, LS, T_FABRIC, z.shirt, T_FABRIC, z.shirt * 0.95f, false);
            if (!far_) drawHand(J[wr], side, v3(0.1f, 0.095f, 0.09f), std::min(LS, 5));
            continue;
        }
        const float rad[5] = {0.052f, 0.042f, 0.034f, 0.032f, 0.024f};
        drawLimb(J[sh].t, J[el].t, J[wr].t, side, rad, LS, T_ZSHIRT, z.shirt, T_SKIN, skin, false);
        if (!far_) drawHand(J[wr], side, mulv(skin, v3(0.85f, 0.83f, 0.8f)), LS);
    }
    if (sd) {   // assault rifle in the soldier's hands
        V3 F = z.rF, Lw = norm(cross(v3(0, 1, 0), F)); if (len(Lw) < 0.3f) Lw = col0(J[ZJ_CHEST].R); V3 Uw = cross(F, Lw), o = z.rO, dk = v3(0.1f, 0.1f, 0.11f), tn = v3(0.2f, 0.18f, 0.13f); int sdn = far_ ? 4 : 6;
        ZRing Rc[5] = {zrAxis(o - F * 0.32f, F, Lw, 0.024f, 0.05f, 0.0f, T_FABRIC, dk), zrAxis(o - F * 0.18f, F, Lw, 0.02f, 0.046f, 0.3f, T_FABRIC, dk), zrAxis(o - F * 0.04f, F, Lw, 0.026f, 0.05f, 0.5f, T_FABRIC, dk),
                       zrAxis(o + F * 0.1f, F, Lw, 0.028f, 0.048f, 0.7f, T_FABRIC, dk), zrAxis(o + F * 0.16f, F, Lw, 0.026f, 0.036f, 1.0f, T_FABRIC, tn)};
        zLoft(Rc, 5, sdn, nullptr, true, o - F * 0.34f, false, o);
        ZRing Hg[3] = {zrAxis(o + F * 0.14f, F, Lw, 0.03f, 0.034f, 0.0f, T_FABRIC, tn), zrAxis(o + F * 0.3f, F, Lw, 0.029f, 0.031f, 0.5f, T_FABRIC, tn), zrAxis(o + F * 0.42f, F, Lw, 0.016f, 0.016f, 1.0f, T_FABRIC, dk)};
        zLoft(Hg, 3, sdn, nullptr, false, o, true, o + F * 0.64f);
        if (!far_) {
            V3 mo = o - Uw * 0.04f + F * 0.02f, me = o - Uw * 0.17f + F * 0.045f; V3 ma = me - mo;
            ZRing Mg[2] = {zrAxis(mo, ma, Lw, 0.014f, 0.024f, 0.0f, T_FABRIC, dk * 1.4f), zrAxis(me, ma, Lw, 0.014f, 0.024f, 1.0f, T_FABRIC, dk * 1.4f)};
            zLoft(Mg, 2, 5, nullptr, false, mo, true, me + norm(ma) * 0.01f);
            V3 so = o + Uw * 0.06f; ZRing Sc[2] = {zrAxis(so - F * 0.04f, F, Lw, 0.016f, 0.016f, 0.0f, T_FABRIC, dk), zrAxis(so + F * 0.09f, F, Lw, 0.018f, 0.018f, 1.0f, T_FABRIC, dk)};
            zLoft(Sc, 2, 5, nullptr, true, so - F * 0.05f, true, so + F * 0.1f);
        }
        if (z.flashT > 0) { V3 muz = o + F * 0.66f; float k = z.flashT / 0.06f; emitSprite(muz, 0.22f + dist * 0.0025f, T_GLOW, v3(1.0f, 0.75f, 0.4f), k, 1, -0.12f); emitSprite(muz, 0.07f, T_GLOW, v3(1, 1, 0.9f), k, 1, -0.13f); }
    }
    if (z.sniper && z.state != 2) {   // the long rifle, aimed at you, with a scope that glints
        V3 fwd = z.aimDir, o = z.chestPos + fwd * 0.22f + v3(0, -0.05f, 0) + side * 0.07f, up = v3(0, 1, 0), dk = v3(0.12f, 0.12f, 0.13f);
        V3 sd = norm(cross(up, fwd));
        ZRing R[5] = {zrAxis(o - fwd * 0.5f, fwd, sd, 0.03f, 0.055f, 0.1f, T_FABRIC, dk), zrAxis(o - fwd * 0.25f, fwd, sd, 0.028f, 0.05f, 0.3f, T_FABRIC, dk), zrAxis(o + fwd * 0.1f, fwd, sd, 0.03f, 0.04f, 0.5f, T_FABRIC, dk),
                      zrAxis(o + fwd * 0.4f, fwd, sd, 0.016f, 0.016f, 0.7f, T_FABRIC, dk), zrAxis(o + fwd * 0.78f, fwd, sd, 0.013f, 0.013f, 0.9f, T_FABRIC, dk)};
        zLoft(R, 5, far_ ? 4 : 6, nullptr, true, o - fwd * 0.52f, true, o + fwd * 0.8f);
        V3 so = o + up * 0.065f;
        ZRing Sc[3] = {zrAxis(so - fwd * 0.08f, fwd, sd, 0.02f, 0.02f, 0.2f, T_FABRIC, dk), zrAxis(so + fwd * 0.08f, fwd, sd, 0.017f, 0.017f, 0.5f, T_FABRIC, dk), zrAxis(so + fwd * 0.24f, fwd, sd, 0.024f, 0.024f, 0.8f, T_FABRIC, dk)};
        zLoft(Sc, 3, 5, nullptr, true, so - fwd * 0.1f, true, so + fwd * 0.26f);
        V3 muz = o + fwd * 0.82f; float cf = dot(fwd, norm(camPos - muz));
        if (z.aimT > 0.15f && cf > 0.55f) { float k = smooth(0.15f, 1.9f, z.aimT) * (0.5f + 0.5f * sinf(tNow * 22)); emitSprite(so + fwd * 0.26f, 0.03f + dist * 0.0012f * (0.4f + k), T_GLOW, v3(1.0f, 0.9f, 0.7f), 0.35f + 0.65f * k, 1, -0.1f); }
        if (z.flashT > 0) { float k = z.flashT / 0.12f; emitSprite(muz, 0.25f + dist * 0.003f, T_GLOW, v3(1.0f, 0.75f, 0.4f), k, 1, -0.12f); emitSprite(muz, 0.08f, T_GLOW, v3(1, 1, 0.9f), k, 1, -0.13f); }
    }
    // legs + bare, filthy feet
    for (int s = 0; s < 2; s++) {
        int th = s ? ZJ_THR : ZJ_THL, kn = s ? ZJ_KNR : ZJ_KNL, an = s ? ZJ_ANR : ZJ_ANL;
        float lk = z.soldier ? 1.18f : 1.0f; const float rad[5] = {0.086f * lk, 0.072f * lk, 0.052f * lk, 0.047f * lk, 0.034f * lk};
        drawLimb(J[th].t, J[kn].t, J[an].t, hipSide, rad, LS, T_FABRIC, z.pants, T_FABRIC, z.pants * 0.9f, false);
        if (far_) continue;
        V3 fw = col2(J[an].R), dn = col1(J[an].R) * -1.0f; V3 a = J[an].t;
        if (z.soldier) {
            V3 bk = v3(0.07f, 0.065f, 0.06f);
            ZRing B[4] = {zrAxis(a + col1(J[an].R) * 0.1f, -col1(J[an].R), hipSide, 0.055f, 0.055f, 0, T_FABRIC, bk), zrAxis(a, fw, hipSide, 0.05f, 0.05f, 0.4f, T_FABRIC, bk), zrAxis(a + fw * 0.09f + dn * 0.04f, fw, hipSide, 0.052f, 0.034f, 0.7f, T_FABRIC, bk), zrAxis(a + fw * 0.2f + dn * 0.055f, fw, hipSide, 0.044f, 0.022f, 1, T_FABRIC, bk)};
            zLoft(B, 4, LS, nullptr, true, a - fw * 0.05f, true, a + fw * 0.23f + dn * 0.055f); continue;
        }
        ZRing R[3] = {zrAxis(a, fw, hipSide, 0.036f, 0.034f, 0, T_SKIN, dirt), zrAxis(a + fw * 0.08f + dn * 0.04f, fw, hipSide, 0.042f, 0.026f, 0.5f, T_SKIN, dirt), zrAxis(a + fw * 0.17f + dn * 0.05f, fw, hipSide, 0.036f, 0.018f, 1, T_SKIN, dirt)};
        zLoft(R, 3, LS, nullptr, true, a - fw * 0.04f, true, a + fw * 0.21f + dn * 0.05f);
    }
}

// ===================================================================
//  11. RAYS + SHOOTING
// ===================================================================
struct Hit { float t; V3 p, n; int kind; int idx; };
static bool rayBox(V3 o, V3 d, const Box& b, float& t, V3& n) {
    float t0 = 0, t1 = 1e9f; int ax = -1; float sgn = 0;
    const float lo[3] = {b.x0, b.y0, b.z0}, hi[3] = {b.x1, b.y1, b.z1}, oo[3] = {o.x, o.y, o.z}, dd[3] = {d.x, d.y, d.z};
    for (int k = 0; k < 3; k++) {
        if (fabsf(dd[k]) < 1e-9f) { if (oo[k] < lo[k] || oo[k] > hi[k]) return false; continue; }
        float ta = (lo[k] - oo[k]) / dd[k], tb = (hi[k] - oo[k]) / dd[k]; float s = -1;
        if (ta > tb) { std::swap(ta, tb); s = 1; }
        if (ta > t0) { t0 = ta; ax = k; sgn = s; }
        t1 = std::min(t1, tb); if (t0 > t1) return false;
    }
    if (ax < 0) return false;
    t = t0; n = v3(ax == 0 ? sgn : 0, ax == 1 ? sgn : 0, ax == 2 ? sgn : 0);
    return true;
}
// range target geometry: centre, plate normal (towards the shooter) and plate 'up'
static void rtFrame(const RTarget& t, V3& c, V3& n, V3& up) {
    if (t.type == RT_GONG) { up = v3(0, cosf(t.ang), -sinf(t.ang)); c = t.home - up * t.L; n = v3(0, -sinf(t.ang), -cosf(t.ang)); }
    else if (t.type == RT_POPPER) { up = v3(0, cosf(t.ang), sinf(t.ang)); n = v3(0, sinf(t.ang), -cosf(t.ang)); c = t.home + up * 0.3f; }
    else { c = t.pos + v3(0, 0, 0); up = v3(0, cosf(t.flutter), sinf(t.flutter)); n = v3(0, sinf(t.flutter), -cosf(t.flutter)); }
}
static bool rayTarget(V3 o, V3 d, const RTarget& t, float& tt, float& lu, float& lv) {
    V3 c, n, up; rtFrame(t, c, n, up);
    float den = dot(d, n); if (fabsf(den) < 1e-6f) return false;
    tt = dot(c - o, n) / den; if (tt <= 0.001f) return false;
    V3 q = o + d * tt - c; lu = q.x; lv = dot(q, up);
    if (t.type == RT_GONG) return lu * lu + lv * lv < t.r * t.r;
    if (t.type == RT_POPPER) return (fabsf(lu) < 0.1f && lv > -0.3f && lv < 0.12f) || (lu * lu + sq(lv - 0.24f) < 0.15f * 0.15f);
    return fabsf(lu) < t.w * 0.5f && fabsf(lv) < t.h * 0.5f;
}
static bool rayCan(V3 o, V3 d, const Can& c, float& tt) {
    V3 oc = o - c.p; float b = dot(oc, d), cc = dot(oc, oc) - 0.045f * 0.045f, disc = b * b - cc;
    if (disc < 0) return false; tt = -b - sqrtf(disc); return tt > 0.001f;
}
static Hit castRay(V3 o, V3 d, float maxT, bool pickupsToo);
static Hit castRay(V3 o, V3 d, float maxT, bool pickupsToo) {
    Hit h; h.t = maxT; h.kind = 0; h.idx = -1; h.n = v3(0, 1, 0);
    { float t; if (terrainRay(o, d, h.t, t) && t < h.t) { h.t = t; V3 pp = o + d * t; h.n = terrainN(pp.x, pp.z); h.kind = 1; } }
    // walk the box grid along the ray in short pieces
    float step = 6.0f;
    for (float t0 = 0; t0 < h.t; t0 += step) {
        float t1 = std::min(h.t, t0 + step); V3 a = o + d * t0, b = o + d * t1;
        forBoxesIn(std::min(a.x, b.x) - 0.01f, std::min(a.z, b.z) - 0.01f, std::max(a.x, b.x) + 0.01f, std::max(a.z, b.z) + 0.01f, [&](int i) {
            const Box& bx = boxes[i]; if (!(bx.flags & F_SOLID)) return;
            float t; V3 n; if (rayBox(o, d, bx, t, n) && t < h.t && t > 0.001f) { h.t = t; h.n = n; h.kind = 1; h.idx = i; } });
    }
    for (size_t i = 0; i < rtargets.size(); i++) {
        float t, lu, lv; if (rayTarget(o, d, rtargets[i], t, lu, lv) && t < h.t) { V3 c, n, up; rtFrame(rtargets[i], c, n, up); h.t = t; h.kind = 4; h.idx = (int)i; h.n = dot(n, d) < 0 ? n : -n; }
    }
    for (size_t i = 0; i < cans.size(); i++) { float t; if (rayCan(o, d, cans[i], t) && t < h.t) { h.t = t; h.kind = 5; h.idx = (int)i; h.n = -d; } }
    if (pickupsToo) for (size_t i = 0; i < pickups.size(); i++) {
        if (pickups[i].taken) continue;
        V3 oc = pickups[i].p - o; float tc = dot(oc, d); if (tc < 0 || tc > h.t) continue;
        float d2 = dot(oc, oc) - tc * tc; if (d2 < 0.06f * 0.06f) { h.t = tc; h.kind = 3; h.idx = (int)i; h.n = -d; }
    }
    h.p = o + d * h.t;
    return h;
}
// fills the flashlight depth map: half the rays each frame in a checker pattern
static void updateFlashShadow() {
    if (!RT_SHADOWS || !flashOn) { fsReady = false; return; }
    static int par = 0; bool full = !fsReady; par ^= 1;
    fsO = flashPos; fsF = flashDir; fsR = norm(cross(v3(0, 1, 0), fsF)); if (len(fsR) < 0.5f) fsR = v3(1, 0, 0); fsU = cross(fsF, fsR);
    // zombies close enough to matter, as three spheres each (legs, chest, head)
    struct Sph { V3 c; float r2; }; Sph S[48]; int ns = 0;
    for (auto& z : zombies) {
        if (z.state == 2 || ns > 44) continue; V3 dz = z.p - fsO; if (dot(dz, dz) > 26 * 26) continue;
        S[ns++] = {z.p + v3(0, 0.5f, 0), 0.22f * 0.22f}; S[ns++] = {z.chestPos, 0.3f * 0.3f}; S[ns++] = {z.headPos, 0.15f * 0.15f};
    }
    for (int y = 0; y < FSN; y++) for (int x = 0; x < FSN; x++) {
        if (!full && ((x + y) & 1) != par) continue;
        float tu = ((x + 0.5f) / FSN * 2 - 1) * FSR, tv = ((y + 0.5f) / FSN * 2 - 1) * FSR;
        V3 d = norm(fsF + fsR * tu + fsU * tv);
        Hit h = castRay(fsO, d, 26, false); float t = h.kind ? h.t : 1e4f;
        for (int k = 0; k < ns; k++) { V3 oc = S[k].c - fsO; float tc = dot(oc, d); if (tc < 0 || tc > t) continue; if (dot(oc, oc) - tc * tc < S[k].r2) t = tc; }
        fsDepth[y * FSN + x] = t;
    }
    fsReady = true;
}
// probe tracing (needs castRay)
static V3 probeTrace(V3 o, V3 d) {
    Hit h = castRay(o, d, 45, false);
    if (h.kind) {
        V3 p = h.p + h.n * 0.05f; V3 lc = lightAt(p, h.n, true);
        float alb = 0.42f;
        if (h.n.y > 0.9f && h.p.y < 0.02f) { int m = groundMat(p.x, p.z); alb = m == 2 ? 0.5f : (m == 1 ? 0.3f : 0.26f); }
        float f = fogAt(h.t, fogDensAt(h.p)); return lc * (alb * f) + FOGC * (1 - f);
    }
    if (d.y < 0) return FOGC;
    return lerp3(FOGC * 1.1f, v3(0.012f, 0.016f, 0.03f), smooth(0.0f, 0.5f, d.y));
}
static void updateProbe(V3 eye, int rays) {
    if (!RT_REFLECTIONS) return;
    for (int k = 0; k < rays; k++) {
        int i = probeNext % PRW, j = probeNext / PRW; probeNext = (probeNext + 1) % (PRW * PRH);
        probeT[j][i] = probeTrace(eye, probeDir(i, j));
        if (probeFilled < PRW * PRH) probeFilled++;
    }
    if (probeFilled < PRW * PRH) return;
    // splat the lamps you can actually see (shadow-tested with a ray) and the moon
    for (int j = 0; j < PRH; j++) for (int i = 0; i < PRW; i++) probeS[j][i] = probeT[j][i];
    auto splat = [&](V3 dir, V3 col, float sigma) {
        for (int j = 0; j < PRH; j++) for (int i = 0; i < PRW; i++) {
            float c = dot(probeDir(i, j), dir); if (c < 0.6f) continue;
            float a = acosf(clampf(c, -1, 1)); probeS[j][i] = probeS[j][i] + col * expNeg(sq(a / sigma));
        }
    };
    static int lampVis[NL]; static int lampTick = 0; lampTick++;
    for (int k = 0; k < nLights; k++) {
        const Light& L = lights[k]; V3 dv = L.p - eye; float dist = len(dv); if (dist > L.range * 2.2f || dist < 0.05f) continue;
        V3 dir = dv * (1 / dist);
        if ((lampTick + k) % 6 == 0 || lampTick < 3) { Hit hh = castRay(eye, dir, std::max(0.0f, dist - 0.4f), false); lampVis[k] = hh.kind == 0; }
        if (!lampVis[k]) continue;
        float I = LIGHT_GAIN * L.inten * L.flick * 3.0f / (1 + dist * 0.12f);
        splat(dir, lcol[k] * I, 0.22f);
    }
    splat(norm(MOONDIR), v3(0.55f, 0.6f, 0.75f), 0.12f);
    for (int j = 0; j < PRH / 2; j++) for (int i = 0; i < PRW / 2; i++) {   // blurred copy for rough finishes
        V3 s = v3(0, 0, 0); float w = 0;
        for (int dj = -1; dj <= 2; dj++) for (int di = -1; di <= 2; di++) {
            int y = j * 2 + dj, x = ((i * 2 + di) % PRW + PRW) % PRW; if (y < 0 || y >= PRH) continue;
            float ww = (dj == 0 || dj == 1) && (di == 0 || di == 1) ? 2.0f : 1.0f; s = s + probeS[y][x] * ww; w += ww;
        }
        probeB[j][i] = s * (1 / w);
    }
    probeReady = true;
}
static bool raySphere(V3 o, V3 d, V3 c, float r, float& t) {
    V3 oc = o - c; float b = dot(oc, d), cc = dot(oc, oc) - r * r, disc = b * b - cc;
    if (disc < 0) return false; float s = sqrtf(disc); t = -b - s; if (t < 0) t = -b + s; return t > 0;
}
static bool rayZombie(V3 o, V3 d, const Zombie& z, float& t, bool& head) {
    if (z.state == 2) return false;
    float best = 1e9f, tt; head = false;
    if (!z.headless && raySphere(o, d, z.headPos, 0.13f, tt) && tt < best) { best = tt; head = true; }
    for (int k = 0; k < 5; k++) {
        V3 c = lerp3(z.p + v3(0, 0.25f, 0), z.chestPos, k / 4.0f);
        if (raySphere(o, d, c, k < 2 ? 0.17f : 0.21f, tt) && tt < best) { best = tt; head = false; }
    }
    t = best; return best < 1e8f;
}
static void impactFX(const Hit& h, V3 dir, bool big) {
    V3 lc = lightAt(h.p + h.n * 0.05f, h.n, false);
    int ns = big ? 16 : 8;
    for (int i = 0; i < ns; i++) { V3 rv = norm(h.n * 1.2f + v3(frand2(), frand2(), frand2())); spawnParticle(0, h.p + h.n * 0.01f, rv * (2.0f + frand() * 4.0f), 0.2f + frand() * 0.3f, 0.01f + frand() * 0.01f, v3(1.0f, 0.65f, 0.3f)); }
    for (int i = 0; i < (big ? 7 : 3); i++) spawnParticle(1, h.p + h.n * 0.03f, (h.n + v3(frand2(), frand2() * 0.5f + 0.3f, frand2()) * 0.5f) * (0.3f + frand() * 0.5f), 0.9f + frand() * 0.8f, 0.04f + frand() * 0.05f, lc * 2.2f + v3(0.05f, 0.05f, 0.05f));
    for (int i = 0; i < (big ? 6 : 3); i++) spawnParticle(2, h.p + h.n * 0.01f, (h.n * 1.5f + v3(frand2(), frand2(), frand2())) * (1.0f + frand() * 1.5f), 1.2f, 0.005f + frand() * 0.006f, lc * 1.5f);
    play3D(S_IMPACT, h.p, big ? 0.9f : 0.5f);
    if (h.kind == 1) addDecal(h.p, h.n, lc, (big ? 0.04f : 0.03f) + frand() * 0.012f, T_HOLE);
    else if (h.kind == 2) { Door& d = doors[h.idx]; if (!d.locked) { float side = dot(dir, v3(-sinf(doorAngle(d)), 0, cosf(doorAngle(d)))) * d.dir; d.vel += side * (big ? 2.5f : 1.0f); d.anim = false; } }
    else if (h.kind == 3) { Pickup& pk = pickups[h.idx]; pk.v = pk.v + dir * 3.2f + v3(0, 2.6f, 0); pk.yawv += frand2() * 18; }
}
// ---------- shooting range: hits, physics, drawing ----------
static char hitTxt[64] = ""; static float hitT = 0;
struct DSnd { float t; int id; V3 p; float vol; };
static std::vector<DSnd> dsnds;
// far sounds arrive late (343 m/s) and carry well outdoors
static void playFar(int id, V3 p, float vol) { DSnd d = {len(p - camPos) / 343.0f, id, p, vol}; dsnds.push_back(d); }
static void updateFarSounds(float dt) {
    for (size_t i = 0; i < dsnds.size();) {
        DSnd& d = dsnds[i]; d.t -= dt;
        if (d.t <= 0) { V3 dd = d.p - camPos; float dist = len(dd); float pan = dist > 0.01f ? dot(dd * (1 / dist), camR) * 0.7f : 0; play(d.id, d.vol / (1 + dist * 0.035f), pan); dsnds.erase(dsnds.begin() + i); continue; }
        i++;
    }
}
static const float MUZZLE_V[9] = {450, 910, 400, 640, 375, 600, 450, 380, 255};   // m/s (the two rifles are game-tuned so the drop is visible)
static const float ZERO_D[9] = {25, 50, 20, 50, 15, 50, 25, 20, 23};          // sights zeroed at (m)
static const float BULLET_G[9] = {1, 1, 1, 2.5f, 1, 2.5f, 1, 1, 1};            // gravity multiplier: the sniper rifles drop like a heavy round
static const float SLOWMO = 0.22f;                                              // sniper rounds are shown in bullet-time so you can watch them fly
static float lastDrop = 0;
static void hitTarget(int i, V3 p, V3 dir, float dmg, float dist) {
    RTarget& t = rtargets[i]; V3 c, n, up; rtFrame(t, c, n, up);
    float lu = p.x - c.x, lv = dot(p - c, up);
    char extra[24] = ""; if (dist > 30 && fabsf(lastDrop) > 0.005f) snprintf(extra, sizeof extra, "  %s %d CM", lastDrop > 0 ? "DROP" : "RISE", (int)(fabsf(lastDrop) * 100 + 0.5f));
    if (t.type == RT_GONG) {
        t.angV += (0.8f + dmg * 0.012f) / (t.r * 3.0f);
        if (t.nh < 40) t.nh++; t.hu[t.hh] = lu; t.hv[t.hh] = lv; t.hh = (t.hh + 1) % 40;
        playFar(t.r > 0.33f ? S_GONG2 : S_GONG, c, 1.0f);
        for (int k = 0; k < 10; k++) spawnParticle(0, p - dir * 0.02f, norm(n * 1.2f + v3(frand2(), frand2(), frand2())) * (2 + frand() * 4), 0.2f + frand() * 0.25f, 0.012f, v3(1, 0.85f, 0.6f));
        snprintf(hitTxt, sizeof hitTxt, "STEEL %d M%s", (int)(t.dist + 0.5f), extra); hitT = 2.2f;
    } else if (t.type == RT_POPPER) {
        if (t.downT <= 0) { t.downT = 3.0f; t.angV = 2.5f + dmg * 0.02f; }
        playFar(S_POPPER, c, 1.0f);
        for (int k = 0; k < 8; k++) spawnParticle(0, p - dir * 0.02f, norm(n * 1.2f + v3(frand2(), frand2(), frand2())) * (2 + frand() * 3), 0.2f, 0.01f, v3(1, 0.85f, 0.6f));
        snprintf(hitTxt, sizeof hitTxt, "POPPER DOWN %d M%s", (int)(t.dist + 0.5f), extra); hitT = 2.2f;
    } else {
        float u = 0.5f + lu / t.w, v = 0.5f - lv / t.h;
        if (t.nh < 40) t.nh++; t.hu[t.hh] = u; t.hv[t.hh] = v; t.hh = (t.hh + 1) % 40;
        t.angV += (dot(dir, v3(0, 0, 1)) > 0 ? 1 : -1) * (0.5f + dmg * 0.006f);
        playFar(S_PAPER, p, 0.8f);
        for (int k = 0; k < 4; k++) spawnParticle(2, p - n * 0.01f, (dir * 1.5f + v3(frand2(), frand2(), frand2())) * (0.5f + frand()), 1.0f, 0.006f, v3(0.4f, 0.37f, 0.3f));
        // score from the printed rings
        float dx = (u - 0.5f) * 0.6f, dy = (v - 0.52f) * 0.9f, rr = sqrtf(dx * dx + dy * dy);
        float hx = (u - 0.5f) / 0.15f, hy = (v - 0.17f) / 0.10f; bool head = hx * hx + hy * hy < 1;
        float neckW = 0.07f, sh = smooth(0.27f, 0.36f, v), bodyW = lerpf(neckW, 0.36f, sh) - 0.04f * smooth(0.6f, 1.0f, v);
        bool body = v > 0.25f && v < 0.99f && fabsf(u - 0.5f) < bodyW;
        const char* nm = t.type == RT_MOVER ? "MOVER" : "PAPER";
        if (head) snprintf(hitTxt, sizeof hitTxt, "%s %d M  HEAD%s", nm, (int)(t.dist + 0.5f), extra);
        else if (body && rr < 0.21f) snprintf(hitTxt, sizeof hitTxt, "%s %d M  RING %d%s", nm, (int)(t.dist + 0.5f), 10 - (int)(rr / 0.035f), extra);
        else if (body) snprintf(hitTxt, sizeof hitTxt, "%s %d M  BODY%s", nm, (int)(t.dist + 0.5f), extra);
        else snprintf(hitTxt, sizeof hitTxt, "%s %d M  MISS%s", nm, (int)(t.dist + 0.5f), extra);
        hitT = 2.2f;
    }
}
static void hitCan(int i, V3 dir, float dmg) {
    Can& c = cans[i]; c.rest = false;
    c.v = c.v + dir * (3.5f + dmg * 0.04f) + v3(frand2() * 0.8f, 2.2f + frand() * 1.5f, frand2() * 0.8f);
    c.spinAx = norm(v3(frand2(), frand2() * 0.4f, frand2())); c.angv = 12 + frand() * 20;
    play3D(S_CAN, c.p, 1.0f);
    snprintf(hitTxt, sizeof hitTxt, "CAN  %d M", (int)(len(c.p - camPos) + 0.5f)); hitT = 1.6f;
}
static void resetTargets() {
    for (RTarget& t : rtargets) { t.nh = 0; t.hh = 0; t.ang = t.angV = t.downT = t.flutter = 0; }
    for (Can& c : cans) { c.p = c.home; c.v = v3(0, 0, 0); c.up = v3(0, 1, 0); c.rest = true; c.angv = 0; }
    for (Decal& d : decals) d.size = 0;
    decals.clear();
}
static float restockT = 30;
static void updateRange(float dt) {
    static const float MS[3] = {0, 0.32f, 0.75f};
    moverPh += MS[moverMode] * dt;
    for (RTarget& t : rtargets) {
        if (t.type == RT_MOVER) t.pos.x = t.home.x + 10.0f * sinf(moverPh);
        if (t.type == RT_GONG) { t.angV += (-(9.8f / t.L) * sinf(t.ang) - 0.45f * t.angV) * dt; t.ang += t.angV * dt; }
        else if (t.type == RT_POPPER) {
            if (t.downT > 0) {
                t.downT -= dt; t.angV += (6.0f + 8.0f * sinf(t.ang)) * dt; t.ang += t.angV * dt;
                if (t.ang > 1.45f) { t.ang = 1.45f; if (t.angV > 1.5f) playFar(S_STEP3, t.home, 0.6f); t.angV = -t.angV * 0.2f; }
                if (t.downT <= 0) playFar(S_CLICK, t.home, 0.8f);
            } else { t.ang = std::max(0.0f, t.ang - dt * 2.2f); t.angV = 0; }
        } else { t.angV += (-60 * t.flutter - 3.5f * t.angV) * dt; t.flutter = clampf(t.flutter + t.angV * dt, -0.35f, 0.35f); }
    }
    for (Can& c : cans) {
        if (c.rest) continue;
        bool g; float imp; float hh = fabsf(c.up.y) * 0.061f + (1 - fabsf(c.up.y)) * 0.034f;
        bodyStep(c.p, c.v, 0.035f, hh, dt, 0.35f, g, imp);
        V3 k = c.spinAx; float th = c.angv * dt, cs = cosf(th), sn = sinf(th);
        c.up = norm(c.up * cs + cross(k, c.up) * sn + k * (dot(k, c.up) * (1 - cs)));
        c.cd -= dt; if (imp > 0.8f && c.cd <= 0) { play3D(S_CAN, c.p, std::min(0.6f, imp * 0.15f)); c.cd = 0.08f; }
        if (g) { c.angv *= powf(0.02f, dt); if (len(c.v) < 0.06f && c.angv < 1.5f) { c.rest = true; c.v = v3(0, 0, 0); if (fabsf(c.up.y) > 0.7f) c.up = v3(0, 1, 0); else { c.up.y = 0; c.up = norm(c.up); } } }
    }
    // supplies come back
    restockT -= dt;
    if (restockT <= 0) { restockT = 25;
        for (size_t i = 0; i < basePickups; i++) if (pickups[i].taken) { Pickup& p = pickups[i]; p.taken = false; p.amount = p.type < 10 ? AMMO_BOX[p.type] : 0; p.p = p.home; p.v = v3(0, 0, 0); p.yaw = p.homeYaw; p.yawv = 0; } }
    hitT = std::max(0.0f, hitT - dt);
}
static void emitDisc(V3 c, V3 ax, V3 ay, float r, int N, V3 col, float bias, V3 n) {
    if (dot(n, camPos - c) <= 0) return;
    float f = fogAt(len(c - camPos), fogDensAt(c));
    V3 cc = col * f + FOGC * (1 - f);
    CV m = mkcv(toView(c), atU(T_WHITE, 0.5f), atV(T_WHITE, 0.5f), cc.x, cc.y, cc.z, 1);
    for (int i = 0; i < N; i++) {
        float a0 = 2 * PI * i / N, a1 = 2 * PI * (i + 1) / N;
        float k0 = 0.8f + 0.2f * sinf(a0 + 0.7f), k1 = 0.8f + 0.2f * sinf(a1 + 0.7f);
        CV p = mkcv(toView(c + ax * (cosf(a0) * r) + ay * (sinf(a0) * r)), m.u, m.v, cc.x * k0, cc.y * k0, cc.z * k0, 1);
        CV q = mkcv(toView(c + ax * (cosf(a1) * r) + ay * (sinf(a1) * r)), m.u, m.v, cc.x * k1, cc.y * k1, cc.z * k1, 1);
        emit(L2, m, p, q, 0, bias);
    }
}
static void drawRange() {
    for (const RTarget& t : rtargets) {
        V3 c, n, up; rtFrame(t, c, n, up);
        if (len(c - camPos) > 140) continue;
        V3 rt = v3(1, 0, 0);
        bool front = dot(n, camPos - c) > 0;
        V3 lc = lightAt(c + n * (front ? 0.05f : -0.05f), front ? n : -n, true);
        if (t.type == RT_PAPER || t.type == RT_MOVER) {
            V3 A = c - rt * (t.w * 0.5f) + up * (t.h * 0.5f), B = c + rt * (t.w * 0.5f) + up * (t.h * 0.5f), C = c + rt * (t.w * 0.5f) - up * (t.h * 0.5f), D = c - rt * (t.w * 0.5f) - up * (t.h * 0.5f);
            if (front) {
                emitQuadW(A, B, C, D, T_TARGET, 0, 0, 1, 1, lc * 1.1f, 1, 0, 0, n, false);
                for (int k = 0; k < t.nh; k++) {
                    V3 q = c + rt * ((t.hu[k] - 0.5f) * t.w) + up * ((0.5f - t.hv[k]) * t.h) + n * 0.002f; float s = 0.0075f;
                    emitQuadW(q - rt * s + up * s, q + rt * s + up * s, q + rt * s - up * s, q - rt * s - up * s, T_HOLE, 0, 0, 1, 1, v3(0.05f, 0.05f, 0.05f), 1, 0, -0.03f, n, false);
                }
            } else emitQuadW(B, A, D, C, T_WHITE, 0, 0, 1, 1, mulv(lc, v3(0.5f, 0.42f, 0.3f)), 1, 0, 0, -n, false);
            if (t.type == RT_MOVER) emitOBoxDyn(v3(t.pos.x, 0.42f, t.pos.z), v3(1, 0, 0), v3(0, 1, 0), v3(0, 0, 1), 0.2f, 0.25f, 0.06f, T_BRUSH, T_BRUSH, v3(0.35f, 0.35f, 0.37f), 0);
        } else if (t.type == RT_GONG) {
            V3 paint = v3(0.85f, 0.85f, 0.8f);
            emitDisc(c, rt, up, t.r, 14, mulv(lc, paint), 0, n);
            emitDisc(c, rt * -1.0f, up, t.r, 14, mulv(lightAt(c - n * 0.05f, -n, true), paint * 0.8f), 0, -n);
            if (front) for (int k = 0; k < t.nh; k++) { V3 q = c + rt * t.hu[k] + up * t.hv[k] + n * 0.003f; emitDisc(q, rt, up, 0.018f, 6, mulv(lc, v3(0.32f, 0.32f, 0.33f)), -0.02f, n); }
            for (int s = -1; s <= 1; s += 2) {   // chains
                V3 top = t.home + v3(s * t.r * 0.5f, 0, 0), bot = c + up * (t.r * 0.85f) + rt * (s * t.r * 0.5f), w = v3(0.006f, 0, 0);
                emitQuadW(top - w, top + w, bot + w, bot - w, T_WHITE, 0, 0, 1, 1, lc * 0.25f, 1, 0, 0.01f, v3(0, 0, -1), false);
                emitQuadW(top + w, top - w, bot - w, bot + w, T_WHITE, 0, 0, 1, 1, lc * 0.25f, 1, 0, 0.01f, v3(0, 0, 1), false);
            }
        } else {
            V3 paint = v3(0.9f, 0.42f, 0.1f), lb = mulv(lightAt(c - n * 0.05f, -n, true), paint * 0.7f), lf = mulv(lc, paint);
            for (int sd = 0; sd < 2; sd++) {
                V3 nn = sd ? -n : n; V3 col = sd ? lb : lf; if (dot(nn, camPos - c) <= 0) continue;
                V3 b0 = t.home + nn * 0.004f, b1 = c + up * 0.12f + nn * 0.004f, w = rt * (sd ? -0.09f : 0.09f);
                emitQuadW(b1 - w, b1 + w, b0 + w * 1.3f, b0 - w * 1.3f, T_WHITE, 0, 0, 1, 1, col, 1, 0, 0, nn, false);
                emitDisc(c + up * 0.24f + nn * 0.004f, sd ? rt * -1.0f : rt, up, 0.15f, 12, col, 0, nn);
            }
        }
    }
    for (const Can& cn : cans) {
        if (len(cn.p - camPos) > 40) continue;
        V3 ax = cn.up, t1 = norm(fabsf(ax.y) < 0.9f ? cross(ax, v3(0, 1, 0)) : cross(ax, v3(1, 0, 0))), t2 = cross(ax, t1);
        V3 lc = lightAt(cn.p, v3(0, 1, 0), true); const float r = 0.033f, hl = 0.061f; const int N = 10;
        for (int i = 0; i < N; i++) {
            float a0 = 2 * PI * i / N, a1 = 2 * PI * (i + 1) / N, am = (a0 + a1) * 0.5f;
            V3 d0 = t1 * cosf(a0) + t2 * sinf(a0), d1 = t1 * cosf(a1) + t2 * sinf(a1), nm = t1 * cosf(am) + t2 * sinf(am);
            if (dot(nm, camPos - cn.p) <= 0) continue;
            float sh = 0.7f + 0.5f * std::max(0.0f, dot(nm, norm(camPos - cn.p)));
            emitQuadW(cn.p + d0 * r + ax * hl, cn.p + d1 * r + ax * hl, cn.p + d1 * r - ax * hl, cn.p + d0 * r - ax * hl, T_CAN, (float)i / N, 0, (float)(i + 1) / N, 1, lc * (sh * 1.3f), 1, 0, -0.005f, nm, true);
        }
        emitDisc(cn.p + ax * hl, t1, t2, r, 8, lc * 0.9f, -0.006f, ax);
        emitDisc(cn.p - ax * hl, t2, t1, r, 8, lc * 0.6f, -0.006f, -ax);
    }
    // control panel lamps
    for (const Inter& in : inters) {
        if (in.act == ACT_HORDE && hordeOn) emitSprite(in.p + v3(0, 0, 0.02f), 0.07f + 0.02f * sinf(tNow * 8), T_GLOW, v3(1, 0.15f, 0.1f), 0.8f, 1, -0.05f);
        if (in.act == ACT_MOVER && moverMode) emitSprite(in.p + v3(0, 0, 0.02f), 0.035f * moverMode + 0.02f, T_GLOW, v3(0.3f, 1, 0.3f), 0.6f, 1, -0.05f);
    }
}
// ---- ballistic projectile: used instantly for most guns, flown in slow motion (visible, with gravity) for the sniper rifles ----
struct Bullet { V3 p, vel, o; float tf, dmg, lift, g; int pen, hits, w, segs; bool bigFX; V3 tr[16]; int nt; float age; };
static std::vector<Bullet> bullets;
// advances one segment; returns true when the bullet is finished
static bool bulletSeg(Bullet& b, float dt) {
    const float g = b.g; V3 p0 = b.p;
    V3 p1 = p0 + b.vel * dt + v3(0, -0.5f * g * dt * dt, 0); b.vel.y -= g * dt; b.tf += dt;
    V3 sd = p1 - p0; float sl = len(sd); if (sl < 1e-5f) return false; sd = sd * (1 / sl);
    Hit h = castRay(p0, sd, sl, true);
    struct ZH { float t; int i; bool head; } zh[24]; int n = 0;
    for (size_t i = 0; i < zombies.size() && n < 24; i++) { float t; bool hd; if (rayZombie(p0, sd, zombies[i], t, hd) && t < h.t) { zh[n].t = t; zh[n].i = (int)i; zh[n].head = hd; n++; } }
    std::sort(zh, zh + n, [](const ZH& a, const ZH& c) { return a.t < c.t; });
    for (int k = 0; k < n && b.hits < b.pen; k++) {
        Zombie& z = zombies[zh[k].i]; V3 hp_ = p0 + sd * zh[k].t;
        damageZombie(z, b.dmg * (zh[k].head ? 3.0f : 1.0f) * (b.hits ? 0.7f : 1.0f), zh[k].head, sd, hp_);
        Hit hb = castRay(hp_ + sd * 0.25f, sd, 2.8f, false);
        if (hb.kind == 1) addDecal(hb.p, hb.n, v3(1, 1, 1), 0.18f + frand() * 0.18f, T_BLOOD);
        b.hits++;
    }
    if (b.hits >= b.pen && n) { b.p = p0 + sd * zh[n - 1].t; return true; }
    if (h.kind) {
        float tt = b.tf - dt + h.t / len(b.vel); lastDrop = 0.5f * g * tt * tt - b.lift * tt;
        float dist = len(h.p - b.o);
        if (h.kind == 4) hitTarget(h.idx, h.p, sd, b.dmg, dist);
        else if (h.kind == 5) hitCan(h.idx, sd, b.dmg);
        else impactFX(h, sd, b.bigFX);
        b.p = h.p; return true;
    }
    b.p = p1; return false;
}
static void shootRay(V3 o, V3 dir, float dmg, int pen, bool bigFX) {
    // a real bullet: muzzle velocity, gravity and the sight's zero
    float v0 = MUZZLE_V[curW], g = 9.8f * BULLET_G[curW], lift = 0.5f * g * ZERO_D[curW] / v0;
    Bullet b; memset(&b, 0, sizeof b);
    b.o = o; b.p = o; b.vel = dir * v0 + v3(0, lift, 0); b.dmg = dmg; b.pen = pen; b.bigFX = bigFX; b.w = curW; b.lift = lift; b.g = g;
    if (isScoped(curW)) { b.tr[0] = o; b.nt = 1; bullets.push_back(b); return; }   // flown frame by frame, in slow motion
    for (int seg = 0; seg < 16; seg++) if (bulletSeg(b, 11.0f / v0)) return;
}
static void updateBullets(float dt) {
    for (size_t i = 0; i < bullets.size();) {
        Bullet& b = bullets[i]; float budget = dt * SLOWMO; bool done = false;
        while (budget > 0 && !done) {
            float sp = std::max(len(b.vel), 1.0f), seg = std::min(budget, 1.2f / sp);
            done = bulletSeg(b, seg); budget -= seg; b.age += seg;
            if (b.nt == 0 || len(b.p - b.tr[(b.nt - 1) & 15]) > 0.9f) { b.tr[b.nt & 15] = b.p; b.nt++; }
            if (++b.segs > 900 || b.age > 0.6f || b.p.y < -0.5f) done = true;
        }
        if (done) bullets.erase(bullets.begin() + i); else i++;
    }
}

// ===================================================================
//  12. UI
// ===================================================================
enum { B_FIRE, B_AIM, B_RELOAD, B_SWAP, B_INSPECT, B_USE, B_LIGHT, B_RUN, B_COUNT };
struct Btn { float x, y, r; float press; const char* label; };
static Btn btns[B_COUNT];
struct Touch { SDL_FingerID id; int role, btn; float x, y, ox, oy; bool on; };
static Touch touches[10];
static float stickX = 0, stickY = 0; static bool stickOn = false; static float stickOX, stickOY, stickCX, stickCY;
static char msg[64] = ""; static float msgT = 0;
static char prompt[64] = "";
static float uiScale = 1;
static float stickBX = 0, stickBY = 0, stickR = 170;                 // joystick base + size (customisable)
static float ctlX[B_COUNT + 1], ctlY[B_COUNT + 1], ctlS[B_COUNT + 1];   // per-control saved position (fraction of screen, <0 = default) and size multiplier
static bool settingsOpen = false; static int selItem = -1;
static void ctlReset() { for (int i = 0; i <= B_COUNT; i++) { ctlX[i] = ctlY[i] = -1; ctlS[i] = 1; } }
static const char* ctlFile() {
    static char p[700]; static bool done = false;
    if (!done) { done = true; p[0] = 0; char* b = SDL_GetPrefPath("rangewoods", "game"); if (b) { snprintf(p, sizeof p, "%scontrols.cfg", b); SDL_free(b); } }
    return p;
}
static void ctlSave() { const char* fn = ctlFile(); if (!fn[0]) return; FILE* fp = fopen(fn, "w"); if (!fp) return; for (int i = 0; i <= B_COUNT; i++) fprintf(fp, "%d %f %f %f\n", i, ctlX[i], ctlY[i], ctlS[i]); fclose(fp); }
static void ctlLoad() {
    ctlReset(); const char* fn = ctlFile(); if (!fn[0]) return; FILE* fp = fopen(fn, "r"); if (!fp) return;
    int i; float a, b, c; while (fscanf(fp, "%d %f %f %f", &i, &a, &b, &c) == 4) if (i >= 0 && i <= B_COUNT && c >= 0.4f && c <= 2.5f && a < 1.2f && b < 1.2f) { ctlX[i] = a; ctlY[i] = b; ctlS[i] = c; }
    fclose(fp);
}

static void layoutButtons() {
    float u = H / 1080.0f; uiScale = u;
    btns[B_FIRE] = {W - 235 * u, H - 255 * u, 122 * u, 0, "FIRE"};
    btns[B_AIM] = {W - 470 * u, H - 135 * u, 70 * u, 0, "AIM"};
    btns[B_RELOAD] = {W - 480 * u, H - 335 * u, 66 * u, 0, "RELOAD"};
    btns[B_USE] = {W - 650 * u, H - 195 * u, 62 * u, 0, "USE"};
    btns[B_SWAP] = {W - 235 * u, H - 505 * u, 66 * u, 0, "SWAP"};
    btns[B_INSPECT] = {W - 430 * u, H - 520 * u, 56 * u, 0, "INSPECT"};
    btns[B_LIGHT] = {W - 105 * u, H - 660 * u, 52 * u, 0, "LIGHT"};
    btns[B_RUN] = {150 * u, H - 560 * u, 64 * u, 0, "RUN"};
    for (int b = 0; b < B_COUNT; b++) { if (ctlX[b] >= 0) { btns[b].x = ctlX[b] * W; btns[b].y = ctlY[b] * H; } btns[b].r *= ctlS[b]; }
    stickBX = ctlX[B_COUNT] >= 0 ? ctlX[B_COUNT] * W : 245 * u; stickBY = ctlX[B_COUNT] >= 0 ? ctlY[B_COUNT] * H : H - 255 * u; stickR = 170 * u * ctlS[B_COUNT];
}
static void ctlPin(int i) { if (ctlX[i] >= 0) return; if (i < B_COUNT) { ctlX[i] = btns[i].x / W; ctlY[i] = btns[i].y / H; } else { ctlX[i] = stickBX / W; ctlY[i] = stickBY / H; } }
static void fillCircle(float cx, float cy, float r, Uint8 R, Uint8 G, Uint8 B, Uint8 A) {
    static Vtx v[3 * 48]; int n = 0;
    for (int i = 0; i < 48; i++) {
        float a0 = 2 * PI * i / 48, a1 = 2 * PI * (i + 1) / 48;
        Vtx c; c.color = {R, G, B, A}; c.tex_coord = {0, 0};
        c.position = {cx, cy}; v[n++] = c;
        c.position = {cx + r * cosf(a0), cy + r * sinf(a0)}; v[n++] = c;
        c.position = {cx + r * cosf(a1), cy + r * sinf(a1)}; v[n++] = c;
    }
    drawTris(NULL, v, n);
}
static void ringCircle(float cx, float cy, float r, float th, Uint8 R, Uint8 G, Uint8 B, Uint8 A, int segs = 48) {
    static Vtx v[6 * 96]; int n = 0; segs = std::min(segs, 96);
    for (int i = 0; i < segs; i++) {
        float a0 = 2 * PI * i / segs, a1 = 2 * PI * (i + 1) / segs;
        SDL_FPoint p0 = {cx + r * cosf(a0), cy + r * sinf(a0)}, p1 = {cx + r * cosf(a1), cy + r * sinf(a1)};
        SDL_FPoint q0 = {cx + (r - th) * cosf(a0), cy + (r - th) * sinf(a0)}, q1 = {cx + (r - th) * cosf(a1), cy + (r - th) * sinf(a1)};
        Vtx c; c.color = {R, G, B, A}; c.tex_coord = {0, 0};
        c.position = p0; v[n++] = c; c.position = p1; v[n++] = c; c.position = q1; v[n++] = c;
        c.position = p0; v[n++] = c; c.position = q1; v[n++] = c; c.position = q0; v[n++] = c;
    }
    drawTris(NULL, v, n);
}
static void drawText(const char* s, float x, float y, float sc, Uint8 r, Uint8 g, Uint8 b, Uint8 a, int align) {
    int n = (int)strlen(s); float w = n * 6 * sc - sc;
    if (align == 1) x -= w / 2; else if (align == 2) x -= w;
    static std::vector<SDL_Rect> rc;
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    for (int pass = 0; pass < 2; pass++) {
        rc.clear(); float off = pass == 0 ? std::max(1.0f, sc * 0.5f) : 0;
        for (int i = 0; i < n; i++) {
            int gi = glyphIndex(s[i]); if (gi < 0) continue;
            for (int row = 0; row < 7; row++) for (int col = 0; col < 5; col++)
                if (FONT[gi][row] & (0x10 >> col)) { SDL_Rect q = {(int)(x + (i * 6 + col) * sc + off), (int)(y + row * sc + off), (int)ceilf(sc), (int)ceilf(sc)}; rc.push_back(q); }
        }
        if (pass == 0) SDL_SetRenderDrawColor(ren, 0, 0, 0, (Uint8)(a * 0.6f)); else SDL_SetRenderDrawColor(ren, r, g, b, a);
        if (!rc.empty()) SDL_RenderFillRects(ren, rc.data(), (int)rc.size());
    }
}
static void showMsg(const char* s) { snprintf(msg, sizeof msg, "%s", s); msgT = 2.6f; }
static void fillRect(float x, float y, float w, float h, Uint8 r, Uint8 g, Uint8 b, Uint8 a) {
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND); SDL_SetRenderDrawColor(ren, r, g, b, a);
    SDL_Rect rc = {(int)x, (int)y, (int)ceilf(w), (int)ceilf(h)}; SDL_RenderFillRect(ren, &rc);
}

// ===================================================================
//  13. WEAPON LOGIC
// ===================================================================
static bool busy() { return gun.act != 0 || gun.reloadState != 0; }
static void ejectCasing(int kind, float speed) {
    M3 R = poseRot(curPose);
    V3 port = gunToView(WD[curW].eject, curPose, R);
    V3 rightW = norm(viewToWorld(mapply(R, v3(1, 0, 0))) - camPos), upW = norm(viewToWorld(mapply(R, v3(0, 1, 0))) - camPos), backW = norm(viewToWorld(mapply(R, v3(0, 0, -1))) - camPos);
    V3 v = rightW * (speed * (0.8f + frand() * 0.4f)) + upW * (speed * (0.5f + frand() * 0.4f)) + backW * (0.3f * frand()) + pvel;
    spawnCasing(kind, viewToWorld(port), v, rightW * 0.2f + backW);
}
static void dropMag(int w) {
    M3 R = poseRot(curPose);
    V3 c = viewToWorld(gunToView(MAGC[w], curPose, R));
    DMag m; m.p = c; m.v = v3(0, -0.6f, 0) + pvel * 0.6f + camR * 0.1f; m.yaw = yaw + 0.3f; m.yawv = frand2() * 3; m.roll = 0; m.w = w; m.rest = false;
    if (mags.size() > 12) mags.erase(mags.begin());
    mags.push_back(m);
}
static void fumbleDropMag(int w) {
    M3 R = poseRot(curPose); V3 c = viewToWorld(gunToView(v3(-0.1f, -0.22f, 0.0f), curPose, R));
    DMag m; m.p = c; m.v = v3(0, -0.4f, 0) + pvel * 0.5f - camR * 0.25f; m.yaw = yaw + 0.5f; m.yawv = frand2() * 5; m.roll = 0; m.w = w; m.rest = false;
    if (mags.size() > 12) mags.erase(mags.begin()); mags.push_back(m);
    play(S_TINK, 0.7f); shake = std::max(shake, 0.2f); showMsg("FUMBLED THE MAG");
}
static void startCycle(float delay) { gun.act = 2; gun.actT = -delay; gun.flagA = gun.flagB = gun.flagC = false; }
static void startReload() {
    if (busy() || dead) return;
    WState& W = ws[curW];
    if (W.reserve <= 0) { char b[48]; snprintf(b, sizeof b, "NO %s LEFT", WD[curW].ammo); showMsg(b); return; }
    gun.inspecting = false;
    if (isRevolver(curW)) {
        bool need = false; for (int i = 0; i < 6; i++) if (gun.ch[i] != CH_LIVE) need = true;
        if (!need) return;
        gun.reloadState = 1; gun.reloadT = 0; gun.ejected = false; gun.loadingCh = -1; play(S_OPEN, 0.7f);
        return;
    }
    if (curW == W_SG || curW == W_M24) { if (W.mag >= WD[curW].magSize) return; }
    else if (isPistol(curW)) { if (W.mag >= WD[curW].magSize) return; }
    else if (W.mag >= WD[curW].magSize && W.chambered) return;
    gun.act = 1; gun.actT = 0; gun.actStage = 0; gun.flagA = gun.flagB = gun.flagC = false; gun.stopReload = false; gun.fumbleT = 0; gun.fumbled = false; gun.willFumble = frand() < fumbleChance(); gun.fumbleKind = frand() < 0.5f ? 0 : 1;
    gun.emptyReload = (curW == W_M4 || isPistol(curW)) ? (W.mag == 0) : !W.chambered;
    runOn = false;
}
static void startSwap(int w) {
    if (w == curW || dead || !ws[w].owned) return;
    if (gun.reloadState) return;
    gun.act = 3; gun.actT = 0; nextW = w; gun.flagA = false; gun.inspecting = false; gun.aiming = false;
    play(S_SWAP, 0.6f);
}
static void cycleWeapon() {
    if (busy()) return;
    for (int k = 1; k < W_COUNT; k++) { int w = (curW + k) % W_COUNT; if (ws[w].owned) { startSwap(w); return; } }
}
static void fireRevolver() {
    if (gun.reloadState || gun.fireCD > 0) return;
    gun.fireCD = WD[curW].rof;
    gun.hammer.x = 1.0f; gun.hammer.v = 0; gun.trig.x = 1.0f; gun.trig.v = 0;
    int c = ((gun.cur % 6) + 6) % 6;
    if (gun.ch[c] != CH_LIVE) {
        play(S_DRY, 0.8f);
        gun.cur++; gun.cylTarget = gun.cur * PI / 3;
        bool any = false; for (int i = 0; i < 6; i++) if (gun.ch[i] == CH_LIVE) any = true;
        if (!any && ws[curW].reserve > 0) startReload();
        return;
    }
    gun.ch[c] = CH_SPENT; gun.cur++; gun.cylTarget = gun.cur * PI / 3;
    const WDef& D = WD[curW]; float a = gun.ads.x;
    play(D.snd, 1.0f);
    gun.recoilP.v += D.kickP * (1 - 0.35f * a); gun.recoilZ.v += D.kickZ; gun.roll.v += frand2() * D.kickRoll; gun.swayX.v += frand2() * 0.3f;
    camPitchV += D.camKick; shake = 0.35f; lookPitchKick += D.climb; lookYawKick += frand2() * 0.01f;
    gun.flash = 1; gun.flashRot = frand() * 6.28f; muzzleT = 1.0f;
    float sp = lerpf(D.spreadHip, D.spreadAds, a);
    shootRay(camPos, norm(camF + camR * (frand2() * sp) + camU * (frand2() * sp)), D.dmg, D.pen, true);
    for (int i = 0; i < 5; i++) spawnParticle(1, muzzleW, camF * (0.3f + frand() * 0.4f) + v3(frand2() * 0.1f, 0.12f + frand() * 0.15f, frand2() * 0.1f), 1.4f + frand(), 0.05f + frand() * 0.05f, v3(0.25f, 0.23f, 0.21f));
}
static void fireWeapon() {
    if (dead) return;
    if (gun.inspecting) { gun.inspecting = false; return; }
    if (isRevolver(curW)) { fireRevolver(); return; }
    if (gun.act == 1 && (curW == W_SG || curW == W_M24)) { gun.stopReload = true; return; }
    if (busy() || gun.fireCD > 0) return;
    if (gun.sprint.x > 0.25f) { runOn = false; gun.fireCD = 0.12f; return; }   // bring the gun up first
    WState& W = ws[curW]; const WDef& D = WD[curW];
    bool magFed = curW == W_M4 || isPistol(curW);
    bool has = magFed ? W.mag > 0 : W.chambered;
    if (!has) {
        play(S_DRY, 0.7f); gun.fireCD = 0.3f; gun.trig.x = 1; gun.fireHeld = false;
        if (curW == W_SG && W.mag > 0) startCycle(0.05f);
        else if (isBolt(curW) && W.mag > 0) startCycle(0.05f);
        else if (W.reserve > 0) startReload();
        return;
    }
    if (magFed) W.mag--; else { W.chambered = false; gun.spentInChamber = true; }
    gun.fireCD = D.rof; gun.trig.x = 1;
    float a = gun.ads.x;
    play(D.snd, curW == W_M4 ? 0.75f + frand() * 0.1f : (is9mm(curW) ? 0.7f + frand() * 0.1f : 1.0f));
    gun.recoilP.v += D.kickP * (1 - 0.45f * a) * (0.85f + frand() * 0.3f);
    gun.recoilZ.v += D.kickZ; gun.roll.v += frand2() * D.kickRoll; gun.recoilX.v += frand2() * D.kickP * 0.25f;
    camPitchV += D.camKick * 0.8f * (1 - 0.3f * a); shake = std::max(shake, curW == W_SN ? 0.5f : (curW == W_SG || curW == W_DE || curW == W_M24 ? 0.4f : 0.24f)); mbKick = std::max(mbKick, curW == W_M4 || is9mm(curW) ? 0.16f : 0.34f);
    lookPitchKick += D.climb * (0.8f + frand() * 0.4f); lookYawKick += frand2() * D.climb * 0.45f;
    {   // harder hitting: an extra punch up through the gun, back into the shoulder and through the camera
        float hard = (curW == W_M4 || is9mm(curW)) ? 0.85f : 0.65f;
        gun.recoilP.v += D.kickP * hard * (1 - 0.4f * a); gun.recoilZ.v += D.kickZ * 0.9f; gun.roll.v += frand2() * D.kickRoll * 1.3f; camRoll += frand2() * 0.014f;
        camPitchV += D.camKick * 1.3f; lookPitchKick += D.climb * 0.6f; gun.swayY.v -= 0.9f * (1 - 0.6f * a); }
    gun.flash = 1; gun.flashRot = frand() * 6.28f; muzzleT = (curW == W_M4 || is9mm(curW)) ? 0.7f : 1.2f;
    float sp = lerpf(D.spreadHip, D.spreadAds, a) * (1 + moveAmt * 0.8f);
    for (int i = 0; i < D.pellets; i++) {
        float ang = frand() * 2 * PI, r = sqrtf(frand()) * sp;
        shootRay(camPos, norm(camF + camR * (cosf(ang) * r) + camU * (sinf(ang) * r)), D.dmg, D.pen, curW != W_M4 && !is9mm(curW));
    }
    int smoke = (curW == W_M4 || is9mm(curW)) ? 1 : 5;
    for (int i = 0; i < smoke; i++) spawnParticle(1, muzzleW, camF * (0.3f + frand() * 0.4f) + v3(frand2() * 0.1f, 0.12f + frand() * 0.15f, frand2() * 0.1f), 1.2f + frand(), 0.05f + frand() * 0.06f, v3(0.25f, 0.23f, 0.21f));
    if (curW == W_M4) { ejectCasing(1, 2.2f); if (W.mag == 0) play(S_DRY, 0.4f); }
    if (curW == W_SG) startCycle(0.22f);
    if (isBolt(curW)) startCycle(curW == W_M24 ? 0.3f : 0.35f);
    if (isPistol(curW)) {   // slide flies back, throws the case, locks open on the last round
        gun.slide.x = 1; gun.slide.v = 0; ejectCasing(is9mm(curW) ? 5 : 0, is9mm(curW) ? 1.9f : 2.3f);
        if (W.mag == 0) { gun.slideLocked = true; play(S_CLICK, 0.4f); }
    }
}
static void updateRevolverReload(float dt) {
    if (!gun.reloadState) return;
    gun.reloadT += dt;
    int& reserve = ws[curW].reserve;
    switch (gun.reloadState) {
        case 1: if (gun.reloadT > 0.35f) { gun.reloadState = 2; gun.reloadT = 0; } break;
        case 2:
            if (!gun.ejected && gun.reloadT > 0.28f) {
                gun.ejected = true; int n = 0; M3 R = poseRot(curPose);
                for (int k = 0; k < 6; k++) if (gun.ch[k] == CH_SPENT) {
                    float a = PI / 2 + k * PI / 3; M3 Rl; V3 tl; revolverXF(GP_CYL, curPose, Rl, tl);
                    V3 lp = mapply(Rl, v3(CRAD * cosf(a), CY + CRAD * sinf(a), CYL_Z0 - 0.01f)) + tl;
                    V3 wp = viewToWorld(gunToView(lp, curPose, R));
                    V3 back = norm(viewToWorld(mapply(R, v3(0, 0, -1))) - camPos);
                    spawnCasing(0, wp, back * (0.2f + frand() * 0.25f) + norm(v3(camF.x, 0, camF.z)) * (0.35f + frand() * 0.3f) + v3(frand2() * 0.25f, -0.3f, frand2() * 0.25f), back);
                    gun.ch[k] = CH_EMPTY; n++;
                }
                if (n) play(S_EJECT, 0.6f);
            }
            if (gun.reloadT > 0.65f) { gun.reloadState = 3; gun.reloadT = 0; }
            break;
        case 3: if (gun.reloadT > 0.45f) { gun.reloadState = 4; gun.reloadT = 0; gun.loadingCh = -1; } break;
        case 4: {
            if (gun.loadingCh < 0) {
                int found = -1;
                for (int i = 0; i < 6; i++) { int k = ((gun.cur + i) % 6 + 6) % 6; if (gun.ch[k] != CH_LIVE) { found = k; break; } }
                if (found < 0 || reserve <= 0) { gun.reloadState = 5; gun.reloadT = 0; play(S_CLOSE, 0.8f); break; }
                gun.loadingCh = found; gun.loadAnim = 0;
                float want = found * PI / 3 + PI / 3, diff = want - gun.cylTarget;
                while (diff > PI) diff -= 2 * PI; while (diff < -PI) diff += 2 * PI;
                gun.cylTarget += diff;
            }
            gun.loadAnim += dt / 0.2f;
            if (gun.loadAnim >= 1 && frand() < fumbleChance() * 0.5f) { reserve = std::max(0, reserve - 1); spawnCasing(0, viewToWorld(gunToView(v3(-0.03f, -0.05f, 0.0f), curPose, poseRot(curPose))), v3(frand2() * 0.3f, -0.2f, frand2() * 0.3f), v3(1, 0, 0)); gun.loadAnim = -1.6f; shake = std::max(shake, 0.15f); showMsg("DROPPED A ROUND"); }
            else if (gun.loadAnim >= 1) { gun.ch[gun.loadingCh] = CH_LIVE; reserve--; gun.loadingCh = -1; play(S_INSERT, 0.6f); gun.reloadT = 0; }
            break;
        }
        case 5: if (gun.reloadT > 0.45f) { gun.reloadState = 0; gun.reloadT = 0; gun.cylTarget = gun.cur * PI / 3; } break;
    }
}
// reloads, pump / bolt cycling, weapon swap for the long guns
static void updateAction(float dt) {
    gun.actT += dt; if (gun.fumbleT > 0) { gun.fumbleT -= dt; gun.actT -= dt; } float T = gun.actT;
    WState& W = ws[curW];
    gun.pump = 0; gun.bolt = 0; gun.boltRot = 0; gun.charge = 0; gun.shellK = -1; gun.magOff = v3(0, 0, 0); gun.magRot = 0;
    if (gun.act == 0) { gun.magVis = true; return; }
    if (gun.act == 3) {   // swap
        if (T > 0.28f && !gun.flagA) { gun.flagA = true;
            if (isRevolver(curW)) { for (int i = 0; i < 6; i++) revSave[curW][i] = gun.ch[i]; revCur[curW] = gun.cur; }
            if (isRevolver(nextW)) { for (int i = 0; i < 6; i++) gun.ch[i] = revSave[nextW][i]; gun.cur = revCur[nextW]; gun.cylTarget = gun.cur * PI / 3; gun.cyl.x = gun.cylTarget; gun.cyl.v = 0; }
            curW = nextW; gun.magVis = true; gun.reloadState = 0;
            gun.slideLocked = isPistol(curW) && ws[curW].mag == 0; gun.slide.x = gun.slideLocked ? 1.0f : 0.0f; gun.slide.v = 0; }
        if (T > 0.62f) gun.act = 0;
        return;
    }
    if (gun.act == 2) {   // pump or bolt
        if (T < 0) return;
        if (curW == W_SG) {
            if (!gun.flagC) { gun.flagC = true; play(S_PUMP, 0.8f); }
            gun.pump = T < 0.16f ? smooth(0, 0.16f, T) : 1 - smooth(0.18f, 0.34f, T);
            if (T > 0.13f && !gun.flagA) { gun.flagA = true; if (gun.spentInChamber) { ejectCasing(2, 2.0f); gun.spentInChamber = false; } }
            if (T > 0.32f && !gun.flagB) { gun.flagB = true; if (W.mag > 0 && !W.chambered) { W.mag--; W.chambered = true; } }
            if (T > 0.4f) gun.act = 0;
        } else if (isBolt(curW)) {
            if (!gun.flagC) { gun.flagC = true; play(S_BOLT, 0.8f); }
            gun.boltRot = T < 0.15f ? smooth(0, 0.15f, T) : (T < 0.62f ? 1 : 1 - smooth(0.62f, 0.78f, T));
            gun.bolt = T < 0.15f ? 0 : (T < 0.35f ? smooth(0.15f, 0.35f, T) : 1 - smooth(0.45f, 0.62f, T));
            if (T > 0.3f && !gun.flagA) { gun.flagA = true; if (gun.spentInChamber) { ejectCasing(curW == W_M24 ? 4 : 3, 1.6f); gun.spentInChamber = false; } }
            if (T > 0.6f && !gun.flagB) { gun.flagB = true; if (W.mag > 0 && !W.chambered) { W.mag--; W.chambered = true; } }
            if (T > 0.85f) gun.act = 0;
        } else gun.act = 0;
        return;
    }
    // reload
    if (isPistol(curW)) {
        float sc = curW == W_DE ? 1.15f : 1.0f;
        float tRel = 0.2f * sc, tIn0 = 0.55f * sc, tSeat = 0.95f * sc, tRack = 1.13f * sc, end = gun.emptyReload ? 1.45f * sc : 1.25f * sc;
        V3 T3 = norm(pGB(curW) - pGT(curW));
        if (T < tRel) gun.magOff = T3 * (0.012f * smooth(tRel - 0.08f, tRel, T));
        if (T > tRel && !gun.flagA) { gun.flagA = true; play(S_MAGOUT, 0.8f); dropMag(curW); gun.magVis = false; W.reserve += W.mag; W.mag = 0; }
        if (gun.willFumble && !gun.fumbled && T > tIn0 - 0.03f) { gun.fumbled = true; gun.fumbleT = 1.0f; fumbleDropMag(curW); }
        if (T > tIn0) { gun.magVis = !gun.flagB || true; float k = smooth(tIn0, tSeat - 0.03f, T); gun.magOff = T3 * (0.11f * (1 - k)) + v3(-0.05f * (1 - k) * (1 - k), 0, 0); gun.magRot = -0.3f * (1 - k) * (1 - k); }
        else if (gun.flagA) gun.magVis = false;
        if (T > tSeat && !gun.flagB) { gun.flagB = true; play(S_MAGIN, 0.9f); int take = std::min(WD[curW].magSize, W.reserve); W.mag = take; W.reserve -= take; gun.recoilP.v -= 2.4f; gun.magOff = v3(0, 0, 0); gun.magRot = 0; }
        if (gun.flagB) { gun.magOff = v3(0, 0, 0); gun.magRot = 0; gun.magVis = true; }
        if (gun.emptyReload) {   // overhand slingshot: pull back, let it fly
            gun.slideHold = 0;
            if (T > tRack && !gun.flagC) { gun.flagC = true; gun.slideLocked = false; gun.slide.v = -6; play(S_SLIDE, 0.95f); gun.recoilZ.v -= 1.5f; }
        } else if (T > tSeat + 0.05f && !gun.flagC) { gun.flagC = true; play(S_CLICK, 0.4f); }
        if (T > end) { gun.act = 0; gun.slideHold = 0; gun.slideLocked = false; }
        return;
    }
    if (curW == W_M24) {   // top-loaded one round at a time through the open action
        if (gun.actStage == 0) {
            gun.boltRot = smooth(0, 0.14f, T); gun.bolt = smooth(0.14f, 0.38f, T);
            if (!gun.flagA && T > 0.02f) { gun.flagA = true; play(S_OPEN, 0.8f); }
            if (!gun.flagB && T > 0.32f) { gun.flagB = true;
                if (gun.spentInChamber) { ejectCasing(4, 1.4f); gun.spentInChamber = false; }
                else if (W.chambered) { ejectCasing(4, 1.0f); W.chambered = false; W.reserve++; } }
            if (T > 0.42f) { gun.actStage = 1; gun.stageT = T; }
        } else if (gun.actStage == 1) {
            gun.boltRot = 1; gun.bolt = 1;
            if (W.mag >= WD[W_M24].magSize || W.reserve <= 0 || gun.stopReload) { gun.actStage = 2; gun.stageT = T; gun.shellK = -1; gun.flagA = gun.flagB = false; }
            else {
                float k = (T - gun.stageT) / 0.4f; gun.shellK = clampf(k, 0, 1);
                if (k >= 1 && frand() < fumbleChance() * 0.55f) { W.reserve = std::max(0, W.reserve - 1); spawnCasing(4, viewToWorld(gunToView(v3(0.05f, -0.1f, 0.0f), curPose, poseRot(curPose))), v3(frand2() * 0.3f, -0.2f, frand2() * 0.3f), v3(1, 0, 0)); gun.stageT = T; gun.fumbleT = 0.5f; shake = std::max(shake, 0.15f); showMsg("DROPPED A ROUND"); }
                else if (k >= 1) { W.mag++; W.reserve--; play(S_INSERT, 0.8f); gun.recoilP.v -= 0.8f; gun.stageT = T; }
            }
        } else {
            float t = T - gun.stageT;
            gun.bolt = 1 - smooth(0.02f, 0.22f, t); gun.boltRot = 1 - smooth(0.24f, 0.36f, t);
            if (t > 0.18f && !gun.flagA) { gun.flagA = true; if (!W.chambered && W.mag > 0) { W.mag--; W.chambered = true; } play(S_CLOSE, 0.8f); }
            if (t > 0.5f) gun.act = 0;
        }
        return;
    }
    if (curW == W_M4 || curW == W_SN) {
        bool sn = curW == W_SN; float sc = sn ? 1.25f : 1.0f;
        float tOut = 0.32f * sc, tIn0 = 0.62f * sc, tSeat = 1.12f * sc;
        if (T > tOut && !gun.flagA) { gun.flagA = true; play(S_MAGOUT, 0.8f); dropMag(curW); gun.magVis = false; W.reserve += W.mag; W.mag = 0; }
        if (gun.willFumble && !gun.fumbled) {
            if (gun.fumbleKind == 0 && T > tIn0 - 0.03f) { gun.fumbled = true; gun.fumbleT = 1.1f; fumbleDropMag(curW); }
            else if (gun.fumbleKind == 1 && T > tSeat - 0.2f * sc) { gun.fumbled = true; gun.fumbleT = 1.0f; showMsg("MISSED THE MAG WELL"); play(S_TINK, 0.55f); shake = std::max(shake, 0.15f); }
        }
        if (T > tIn0) { gun.magVis = true; float k = smooth(tIn0, tSeat - 0.04f, T); gun.magOff = v3(0, -0.25f * (1 - k), -0.06f * (1 - k)); gun.magRot = 0.35f * (1 - k);
            if (gun.fumbleT > 0 && gun.fumbleKind == 1) {   // the mag skids around the well instead of going in
                float w = tNow * 12.0f; gun.magOff = gun.magOff + v3(0.02f * sinf(w) + 0.012f, 0.012f * sinf(w * 1.7f) - 0.01f, -0.02f + 0.012f * cosf(w * 1.3f)); gun.magRot += 0.22f * sinf(w * 0.9f);
                if (fmodf(tNow, 0.3f) < dt) play(S_TINK, 0.25f); } }
        if (T > tSeat && !gun.flagB) { gun.flagB = true; play(S_MAGIN, 0.9f); int take = std::min(WD[curW].magSize, W.reserve); W.mag = take; W.reserve -= take; gun.recoilP.v -= 2.0f; }
        if (!sn && gun.emptyReload) {
            if (T > 1.35f && !gun.flagC) { gun.flagC = true; play(S_CHARGE, 0.9f); }
            gun.charge = T < 1.35f ? 0 : (T < 1.5f ? smooth(1.35f, 1.5f, T) : 1 - smooth(1.52f, 1.6f, T));
        }
        float end = sn ? 1.75f : (gun.emptyReload ? 1.95f : 1.55f);
        if (T > end) { gun.act = 0; if (sn && !W.chambered && W.mag > 0) { gun.spentInChamber = false; startCycle(0.0f); } }
        return;
    }
    if (curW == W_SG) {
        if (gun.actStage == 0) { if (T > 0.35f) { gun.actStage = 1; gun.stageT = T; } }
        else if (gun.actStage == 1) {
            float k = (T - gun.stageT) / 0.42f; gun.shellK = clampf(k, 0, 1);
            if (k >= 1 && frand() < fumbleChance() * 0.55f) { W.reserve = std::max(0, W.reserve - 1); spawnCasing(2, viewToWorld(gunToView(v3(-0.05f, -0.1f, 0.03f), curPose, poseRot(curPose))), v3(frand2() * 0.3f, -0.2f, frand2() * 0.3f), v3(1, 0, 0)); gun.stageT = T; gun.fumbleT = 0.5f; shake = std::max(shake, 0.15f); showMsg("DROPPED A SHELL"); }
            else if (k >= 1) {
                W.mag++; W.reserve--; play(S_SHELLIN, 0.8f); gun.recoilP.v -= 1.2f; gun.stageT = T;
                if (W.mag >= WD[W_SG].magSize || W.reserve <= 0 || gun.stopReload) { gun.actStage = 2; gun.stageT = T; gun.shellK = -1; }
            }
            if (gun.stopReload && k < 0.4f) { gun.actStage = 2; gun.stageT = T; gun.shellK = -1; }
        } else if (T - gun.stageT > 0.3f) { gun.act = 0; if (!W.chambered && W.mag > 0) startCycle(0.0f); }
    }
}
static GunPose computePose() {
    const WDef& D = WD[curW];
    float a = smooth(0, 1, gun.ads.x), s = smooth(0, 1, gun.inspect.x);
    GunPose P;
    V3 hp = D.hipPos; float hyaw = D.hipYaw, hpit = D.hipPitch, hroll = D.hipRoll;
    P.pos = lerp3(hp, v3(0, 0, D.adsDist), a); P.yaw = lerpf(hyaw, 0, a); P.pitch = lerpf(hpit, 0, a); P.roll = lerpf(hroll, 0, a);
    P.pivot = lerp3(D.pivot, D.sight, a); P.swing = 0;
    { float arc = sinf(PI * clampf(a, 0, 1)); P.roll += arc * 0.07f; P.pos.y -= arc * 0.016f; P.pos.x += arc * 0.012f; P.pitch += arc * 0.03f; }   // the gun swings in on an arc, like a body-cam scope-in
    V3 ip = v3(0, -0.005f, D.inspDist);
    P.pos = lerp3(P.pos, ip, s); P.yaw = lerpf(P.yaw, -PI / 2 + gun.inspYaw, s); P.pitch = lerpf(P.pitch, gun.inspPitch, s); P.pivot = lerp3(P.pivot, D.centre, s);
    float sw = 0, rp = 0, rr = 0, ry = 0; V3 ro = v3(0, 0, 0);
    if (isRevolver(curW)) {
        const V3 LOADPOS = v3(-0.065f, 0.15f, -0.02f); const float LPITCH = -0.93f, LROLL = 1.45f, LYAW = 0.12f;
        float t = gun.reloadT;
        switch (gun.reloadState) {
            case 1: { float k = smooth(0, 0.35f, t); sw = k; rr = -0.55f * k; ro = v3(-0.05f, 0.02f, 0.0f) * k; rp = 0.1f * k; break; }
            case 2: { float k = smooth(0, 0.3f, t); sw = 1; rr = -0.55f; ro = v3(-0.05f, 0.02f + 0.03f * k, -0.02f * k); rp = 0.1f + 1.1f * k; if (t > 0.25f && t < 0.45f) rp += sinf((t - 0.25f) / 0.2f * PI) * 0.12f; break; }
            case 3: { float k = smooth(0, 0.4f, t); sw = 1; rr = lerpf(-0.55f, LROLL, k); ro = lerp3(v3(-0.05f, 0.05f, -0.02f), LOADPOS, k); rp = lerpf(1.2f, LPITCH, k); ry = LYAW * k; break; }
            case 4: { sw = 1; rr = LROLL; ro = LOADPOS + v3(0, 0.003f * sinf(tNow * 2.2f), 0); rp = LPITCH + 0.02f * sinf(tNow * 3); ry = LYAW; break; }
            case 5: { float k = smooth(0, 0.5f, t); sw = 1 - smooth(0, 0.14f, t); rr = lerpf(LROLL, 0, k); ro = lerp3(LOADPOS, v3(0, 0, 0), k); rp = lerpf(LPITCH, 0, k) - 0.15f * sinf(k * PI); ry = lerpf(LYAW, 0, k); break; }
        }
    } else if (gun.act == 1 && isPistol(curW)) {
        float T = gun.actT, sc = curW == W_DE ? 1.15f : 1.0f, end = gun.emptyReload ? 1.45f * sc : 1.25f * sc;
        float k = std::min(smooth(0, 0.22f * sc, T), 1 - smooth(end - 0.3f * sc, end, T));
        { float a0 = -0.95f, a1 = 0.36f, a2 = 0.05f; V3 o = v3(-0.05f, 0.035f, -0.05f);
          rr = a0 * k; rp = a1 * k; ry = a2 * k; ro = o * k; }
        float rel = T - 0.2f * sc; if (rel > 0 && rel < 0.12f) { rp -= sinf(rel / 0.12f * PI) * 0.05f; ro.y += sinf(rel / 0.12f * PI) * 0.006f; }   // flick the old mag out
        float seat = T - 0.95f * sc; if (seat > 0 && seat < 0.16f) { rp += sinf(seat / 0.16f * PI) * 0.09f; ro.y += sinf(seat / 0.16f * PI) * 0.01f; }   // slap it home
        if (gun.emptyReload) {   // thumb drops the slide stop: the whole gun jumps as the slide slams home
            float r1 = 1.13f * sc, kk = smooth(r1 - 0.12f, r1, T) * (1 - smooth(r1, r1 + 0.2f, T));
            rr -= 0.15f * kk;
            float snap = T - r1; if (snap > 0 && snap < 0.14f) { rp += sinf(snap / 0.14f * PI) * 0.07f; ro.z -= sinf(snap / 0.14f * PI) * 0.008f; }
        }
    } else if (gun.act == 1 && curW == W_M24) {
        float T = gun.actT, end = gun.actStage == 2 ? 1 - smooth(gun.stageT + 0.25f, gun.stageT + 0.5f, T) : 1.0f;
        float k = std::min(smooth(0, 0.3f, T), end);
        rr = 0.45f * k; rp = 0.12f * k; ry = 0.14f * k; ro = v3(-0.05f, 0.03f, -0.04f) * k;
        if (gun.shellK > 0.75f) rp -= (gun.shellK - 0.75f) * 0.12f;
    } else if (gun.act == 1) {
        float T = gun.actT;
        if (curW == W_SG) {
            float end = gun.actStage == 2 ? 1 - smooth(gun.stageT, gun.stageT + 0.3f, T) : 1.0f;
            float k = std::min(smooth(0, 0.35f, T), end);
            rr = -0.75f * k; rp = 0.22f * k; ry = 0.2f * k; ro = v3(-0.03f, 0.05f, -0.03f) * k;
            if (gun.shellK > 0.8f) rp += (gun.shellK - 0.8f) * 0.25f;
        } else {
            float sc = curW == W_SN ? 1.25f : 1.0f, end = curW == W_SN ? 1.75f : (gun.emptyReload ? 1.95f : 1.55f);
            float k = std::min(smooth(0, 0.3f, T), 1 - smooth(end - 0.35f, end, T));
            rr = 0.5f * k; rp = 0.14f * k; ry = 0.16f * k; ro = v3(-0.045f, 0.035f, -0.03f) * k;
            float seat = T - 1.12f * sc; if (seat > 0 && seat < 0.15f) rp += sinf(seat / 0.15f * PI) * 0.06f;
            if (gun.charge > 0) { rr -= 0.15f * gun.charge; ro.z -= 0.01f * gun.charge; }
        }
    } else if (gun.act == 2 && gun.actT > 0) {
        if (curW == W_SG) { ro.z -= 0.012f * gun.pump; rp += 0.03f * gun.pump; rr -= 0.05f * gun.pump; }
        if (isBolt(curW)) { float k = gun.boltRot; rr += 0.18f * k * (1 - a * 0.6f); ry += 0.05f * k; ro.y += 0.01f * gun.bolt; }
    }
    if (gun.act == 1) { float an = clampf(gun.actT / 0.4f, 0.0f, 1.0f), dp = sinf(an * PI); ro.y -= 0.014f * dp; rp -= 0.05f * dp; rr += 0.04f * dp; }   // dip the gun as you start the reload
    P.swing = sw * 1.32f; P.pitch += rp; P.roll += rr; P.yaw += ry; P.pos = P.pos + ro;
    // physics springs: sway, recoil, bob, breathing, near-wall lowering, swapping
    float notIns = 1 - s, adsK = 1 - 0.8f * a;
    P.yaw += (gun.swayX.x + gun.recoilX.x * 0.02f) * notIns * adsK; P.pitch += gun.swayY.x * notIns * adsK;
    P.roll -= gun.swayX.x * 0.7f * notIns * adsK; P.pos.x += gun.swayX.x * 0.06f * notIns * adsK; P.pos.y += gun.swayY.x * 0.05f * notIns * adsK;
    P.pitch += gun.recoilP.x * (isHandgun(curW) ? 1.1f : 0.8f); P.pos.z -= gun.recoilZ.x * 0.085f; P.pos.y += gun.recoilZ.x * 0.012f; P.roll += gun.roll.x;
    { float fl = gun.flash * notIns * (1 - a * 0.4f); P.roll += sinf(tNow * 93) * 0.014f * fl; P.pitch += sinf(tNow * 71 + 1) * 0.008f * fl; P.pos.x += sinf(tNow * 83) * 0.0022f * fl; P.pos.y += sinf(tNow * 67) * 0.0018f * fl; }   // the gun rattles in the hands while it fires
    P.pos.x += sinf(bobPh) * 0.009f * moveAmt * notIns * adsK; P.pos.y -= fabsf(cosf(bobPh)) * 0.011f * moveAmt * notIns * adsK;
    P.roll += sinf(bobPh) * 0.02f * moveAmt * notIns * adsK;
    P.pitch += (sinf(tNow * 1.3f) * 0.006f + sinf(tNow * 0.7f) * 0.004f) * adsK;
    { float st = stress * stress;   // shaky hands under stress, worse while a fumble is happening
      float sh = st * (0.6f + (gun.fumbleT > 0 ? 1.6f : 0.0f));
      P.pos.x += sinf(tNow * 21.0f) * 0.0016f * sh; P.pos.y += sinf(tNow * 17.0f + 2) * 0.0016f * sh; P.roll += sinf(tNow * 14.0f) * 0.012f * sh; P.pitch += sinf(tNow * 19.0f + 1) * 0.01f * sh; }
    P.yaw += sinf(tNow * 0.9f) * 0.004f * adsK;
    P.pitch -= gun.lower.x * 0.55f * notIns; P.pos.y -= gun.lower.x * 0.035f; P.pos.z -= gun.lower.x * 0.06f;
    P.pitch -= gun.swap.x * 1.1f; P.pos.y -= gun.swap.x * 0.22f; P.pos.x -= gun.swap.x * 0.09f; P.yaw -= gun.swap.x * 0.5f; P.roll -= gun.swap.x * 0.65f;   // whips in diagonally from low left
    { float sp = gun.sprint.x * notIns;   // running: gun dropped to low ready and bouncing with the stride
      if (isHandgun(curW)) { P.pitch -= 0.62f * sp; P.roll += 0.4f * sp; P.yaw += 0.18f * sp; P.pos = P.pos + v3(-0.025f, -0.075f, -0.06f) * sp; }
      else { P.yaw += 0.8f * sp; P.pitch -= 0.3f * sp; P.roll += 0.55f * sp; P.pos = P.pos + v3(-0.06f, -0.05f, -0.07f) * sp; }
      P.pos.x += sinf(bobPh) * 0.03f * sp; P.pos.y -= fabsf(cosf(bobPh)) * 0.032f * sp; P.roll += sinf(bobPh) * 0.07f * sp; P.pitch += cosf(bobPh * 2) * 0.03f * sp; }
    return P;
}
static void updateGun(float dt, float lookDX, float lookDY) {
    gun.fireCD = std::max(0.0f, gun.fireCD - dt);
    gun.cyl.step(gun.cylTarget, 900, 32, dt);
    gun.hammer.step(0, 1400, 30, dt);
    gun.trig.step(0, 600, 35, dt);
    bool fastGun = curW == W_M4 || curW == W_GL;
    gun.recoilP.step(0, fastGun ? 260.0f : 160.0f, fastGun ? 22.0f : 15.0f, dt);
    gun.slide.step(gun.slideLocked ? 1.0f + 0.1f * gun.slideHold : 0.0f, 2600, 95, dt);
    if (!gun.slideLocked && gun.slide.x < 0) { gun.slide.x = 0; gun.slide.v = 0; }
    gun.recoilZ.step(0, 240, 18, dt);
    gun.recoilX.step(0, 200, 18, dt);
    gun.roll.step(0, 120, 12, dt);
    gun.swayX.v += -lookDX * 2.4f; gun.swayY.v += lookDY * 2.4f;   // heavy, floaty weapon lag like a chest cam
    gun.swayX.step(0, 55, 8.5f, dt); gun.swayY.step(0, 55, 8.5f, dt);
    gun.swayX.x = clampf(gun.swayX.x, -0.2f, 0.2f); gun.swayY.x = clampf(gun.swayY.x, -0.16f, 0.16f);
    gun.inspect.step(gun.inspecting ? 1.0f : 0.0f, 60, 13, dt);
    gun.sprint.step(sprinting ? 1.0f : 0.0f, 70, 15, dt);
    bool canAim = gun.aiming && !busy() && !gun.inspecting && !dead;
    if (isBolt(curW) && gun.act == 2) canAim = gun.aiming;
    if (gun.aiming) runOn = false;
    gun.ads.step(canAim ? 1.0f : 0.0f, 190, 17, dt);   // a touch of overshoot: the gun snaps up to the eye
    gun.swap.step(gun.act == 3 && gun.actT < 0.28f ? 1.0f : 0.0f, 260, 30, dt);
    bool away = (gun.act == 1 && !isPistol(curW)) || gun.reloadState || (curW == W_M4 && gun.act == 3);
    gun.leftAway.step(away ? 1.0f : 0.0f, 120, 20, dt);
    gun.toBolt.step(isBolt(curW) && ((gun.act == 2 && gun.actT > -0.05f) || (curW == W_M24 && gun.act == 1)) ? 1.0f : 0.0f, 300, 32, dt);
    if (gun.inspecting) { gun.inspIdle += dt; if (gun.inspIdle > 2.5f) gun.inspYaw += dt * 0.35f; }
    else { gun.inspYaw *= powf(0.01f, dt); gun.inspPitch *= powf(0.01f, dt); }
    Hit h = castRay(camPos, camF, 1.2f, false);
    float reach = isHandgun(curW) ? 0.55f : (isBolt(curW) ? 1.1f : 0.85f);
    gun.lower.step((h.kind && h.t < reach && !gun.inspecting && gun.ads.x < 0.5f) ? 1.0f : 0.0f, 80, 14, dt);
    gun.flash = std::max(0.0f, gun.flash - dt * 14);
    muzzleT = std::max(0.0f, muzzleT - dt * 9);
    updateRevolverReload(dt);
    updateAction(dt);
    if (gun.fireHeld && WD[curW].autoFire && !dead) fireWeapon();
    curPose = computePose();
    muzzleW = viewToWorld(gunToView(WD[curW].muzzle, curPose, poseRot(curPose)));
}

// first-person weapon + hands
static void renderWeapon() {
    const GunPose& P = curPose; M3 R = poseRot(P);
    prepLightsAt(camPos, true);
    LG.clear();
    NEARZ = (isHandgun(curW) || gun.inspecting) ? 0.02f : lerpf(0.11f, 0.04f, gun.ads.x);   // the stock leaves the frame cleanly
    M3 I = mident(); V3 Z = v3(0, 0, 0);
    M3 Rl; V3 tl;
    float handK = 1 - smooth(0.2f, 0.6f, gun.inspect.x); gCarryOn = false;
    if (isRevolver(curW)) {
        bool open = P.swing > 0.25f, sw = curW == W_SW;
        int ps[5] = {GP_FRAME, GP_CYL, GP_CRANE, GP_HAMMER, GP_TRIGGER}, ds[5] = {GP_SWFRAME, GP_SWCYL, GP_SWCRANE, GP_SWHAM, GP_SWTRIG};
        for (int i = 0; i < 5; i++) { revolverXF(ps[i], P, Rl, tl); drawGPart(sw ? ds[i] : ps[i], Rl, tl, R, P.pos, P.pivot, LG, 0, true, open); }
        if (gun.reloadState == 4 && gun.loadingCh >= 0) { revolverXF(GP_ROUND, P, Rl, tl, -0.055f * (1 - smooth(0, 1, gun.loadAnim)), gun.loadingCh); drawGPart(sw ? GP_SWROUND : GP_ROUND, Rl, tl, R, P.pos, P.pivot, LG, 0); }
    } else if (curW == W_M4) {
        drawGPart(GP_M4, I, Z, R, P.pos, P.pivot, LG, 0);
        if (gun.magVis) { V3 top = v3(0, -0.005f, 0.056f); M3 mr = rotX(gun.magRot); drawGPart(GP_M4MAG, mr, top - mapply(mr, top) + gun.magOff, R, P.pos, P.pivot, LG, 0); }
        drawGPart(GP_M4CH, I, v3(0, 0, -0.075f * gun.charge), R, P.pos, P.pivot, LG, 0);
    } else if (curW == W_SG) {
        drawGPart(GP_SG, I, Z, R, P.pos, P.pivot, LG, 0);
        drawGPart(GP_SGPUMP, I, v3(0, 0, -0.078f * gun.pump), R, P.pos, P.pivot, LG, 0);
        if (gun.shellK >= 0 && gun.shellK < 0.95f) {
            float k = gun.shellK; V3 pos;
            if (k < 0.5f) pos = lerp3(v3(-0.01f, -0.10f, 0.01f), v3(0, -0.03f, 0.03f), smooth(0, 0.5f, k));
            else pos = lerp3(v3(0, -0.03f, 0.03f), v3(0, 0.004f, 0.11f), smooth(0.5f, 0.95f, k));
            pos = pos + v3(-0.085f, -0.13f, -0.02f) * (1 - smooth(0, 0.28f, k));   // fetched from the pouch, carried up in the left hand
            gCarryOn = true; gCarryPos = pos;
            M3 sr = rotX(-0.4f * (1 - smooth(0.3f, 0.6f, k)));
            drawGPart(GP_SGSHELL, sr, pos, R, P.pos, P.pivot, LG, -0.002f);
        }
    } else if (isPistol(curW)) {
        bool gl = curW == W_GL, pt = curW == W_PT;
        drawGPart(gl ? GP_GLOCK : (pt ? GP_PT : GP_DEAGLE), I, Z, R, P.pos, P.pivot, LG, 0);
        float travel = gl ? 0.05f : (pt ? PT_TRAVEL : 0.058f), sl = gun.slide.x;
        drawGPart(gl ? GP_GLSLIDE : (pt ? GP_PTSLIDE : GP_DESLIDE), I, v3(0, 0, -travel * sl), R, P.pos, P.pivot, LG, 0);
        if (gl && sl > 0.06f) { M3 tb = rotX(-0.06f * sl); drawGPart(GP_GLBARREL, tb, v3(0, -0.002f * sl, -0.004f * sl), R, P.pos, P.pivot, LG, 0.0005f); }
        if (pt) {   // the slide cocks the hammer and the trigger follows the finger
            M3 hr; V3 ht; rotAbout(rotX(-0.9f * clampf(sl, 0, 1.1f)), v3(0, -0.002f, -0.074f), hr, ht); drawGPart(GP_PTHAM, hr, ht, R, P.pos, P.pivot, LG, 0);
            M3 tr; V3 tt; rotAbout(rotX(0.30f * clampf(gun.trig.x, 0, 1.2f)), v3(0, -0.009f, 0.0045f), tr, tt); drawGPart(GP_PTTRIG, tr, tt, R, P.pos, P.pivot, LG, 0);
        }
        if (gun.magVis) {
            V3 top = pGT(curW); M3 mr = rotZ(gun.magRot);
            drawGPart(gl ? GP_GLMAG : (pt ? GP_PTMAG : GP_DEMAG), mr, top - mapply(mr, top) + gun.magOff, R, P.pos, P.pivot, LG, 0);
        }
    } else if (curW == W_M24) {
        drawGPart(GP_M24, I, Z, R, P.pos, P.pivot, LG, 0);
        M3 br; V3 bt; rotAbout(rotZ(1.2f * gun.boltRot), v3(0, M24_BB, 0), br, bt); bt.z -= 0.095f * gun.bolt;
        drawGPart(GP_M24BOLT, br, bt, R, P.pos, P.pivot, LG, 0);
        if (gun.shellK >= 0 && gun.shellK < 0.97f) {   // a round thumbed down into the open action
            float k = gun.shellK; V3 pos;
            if (k < 0.55f) pos = lerp3(v3(0.075f, M24_BB + 0.05f, -0.03f), v3(0.006f, M24_BB + 0.016f, 0.005f), smooth(0, 0.55f, k));
            else pos = lerp3(v3(0.006f, M24_BB + 0.016f, 0.005f), v3(0, M24_BB - 0.004f, 0.008f), smooth(0.55f, 0.95f, k));
            pos = pos + v3(0.07f, -0.12f, -0.02f) * (1 - smooth(0, 0.3f, k));   // from the ammo pouch
            gCarryOn = true; gCarryPos = pos;
            M3 rr2 = mmul(rotZ(0.6f * (1 - smooth(0.3f, 0.6f, k))), rotX(0.15f * (1 - k)));
            drawGPart(GP_M24ROUND, rr2, pos, R, P.pos, P.pivot, LG, -0.002f);
        }
    } else {
        drawGPart(GP_SN, I, Z, R, P.pos, P.pivot, LG, 0);
        M3 br; V3 bt; rotAbout(rotZ(1.15f * gun.boltRot), v3(0, 0.05f, 0), br, bt); bt.z -= 0.13f * gun.bolt;
        drawGPart(GP_SNBOLT, br, bt, R, P.pos, P.pivot, LG, 0);
        if (gun.magVis) { V3 top = v3(0, -0.006f, 0.075f); M3 mr = rotX(gun.magRot); drawGPart(GP_SNMAG, mr, top - mapply(mr, top) + gun.magOff, R, P.pos, P.pivot, LG, 0); }
    }
    if (handK > 0.01f) {
        // right hand on the grip (moves to the bolt on the sniper)
        static const V3 RH[W_COUNT] = {{0, -0.083f, -0.088f}, {0, -0.062f, -0.057f}, {0, -0.045f, -0.1f}, {0, -0.063f, -0.072f}, {0, -0.063f, -0.06f}, {0, -0.072f, -0.105f}, {0, -0.074f, -0.093f}, {0, -0.050f, -0.060f}, {0, -0.083f, -0.089f}};
        static const V3 RU[W_COUNT] = {{0, 0.95f, 0.3f}, {0, 1, 0.38f}, {0, 1, 0.7f}, {0, 1, 0.22f}, {0, 0.96f, 0.28f}, {0, 1, 0.3f}, {0, 0.976f, 0.217f}, {0, 0.977f, 0.213f}, {0, 0.95f, 0.3f}};
        V3 rp = RH[curW]; M3 rb = basisUp(RU[curW]);
        if (curW == W_SN && gun.toBolt.x > 0.01f) {
            M3 br; V3 bt; rotAbout(rotZ(1.15f * gun.boltRot), v3(0, 0.05f, 0), br, bt); bt.z -= 0.13f * gun.bolt;
            V3 knob = mapply(br, v3(0.058f, 0.025f, -0.07f)) + bt + v3(0.01f, -0.02f, -0.03f);
            rp = lerp3(rp, knob, gun.toBolt.x);
        }
        if (curW == W_M24 && gun.toBolt.x > 0.01f) {
            M3 br; V3 bt; rotAbout(rotZ(1.2f * gun.boltRot), v3(0, M24_BB, 0), br, bt); bt.z -= 0.095f * gun.bolt;
            V3 knob = mapply(br, v3(0.05f, M24_BB - 0.03f, -0.094f)) + bt + v3(0.012f, -0.02f, -0.03f);
            if (gun.act == 1 && gun.actStage == 1) { if (gCarryOn) knob = gCarryPos + v3(0.012f, -0.03f, -0.035f); else knob = v3(0.07f, M24_BB + 0.0f, -0.05f); }
            rp = lerp3(rp, knob, gun.toBolt.x);
        }
        rp.y -= (1 - handK) * 0.3f;
        drawGPart(GP_HANDR, rb, rp, R, P.pos, P.pivot, LG, 0);
        static const V3 LH[W_COUNT] = {{-0.004f, -0.118f, -0.088f}, {-0.012f, 0.05f, 0.27f}, {0, 0.03f, 0.34f}, {0, 0.036f, 0.36f}, {-0.004f, -0.112f, -0.066f}, {0, 0.013f, 0.22f}, {-0.004f, -0.124f, -0.096f}, {-0.004f, -0.098f, -0.072f}, {-0.004f, -0.12f, -0.09f}};
        static const V3 LU[W_COUNT] = {{0, 1, 0.3f}, {0, 1, 0}, {0, 1, 0}, {0, 1, 0}, {0, 1, 0.3f}, {0, 1, 0}, {0, 1, 0.25f}, {0, 1, 0.22f}, {0, 1, 0.3f}};
        V3 lp = LH[curW]; V3 lu = LU[curW]; if (curW == W_SG) lp.z -= 0.078f * gun.pump;
        if (isPistol(curW) && gun.act == 1) {   // support hand: drop away, fetch a fresh mag, feed it, rack the slide
            float T = gun.actT, sc = curW == W_DE ? 1.15f : 1.0f;
            V3 Tg = norm(pGB(curW) - pGT(curW)), top = pGT(curW);
            float magLen = curW == W_GL ? 0.176f : (curW == W_PT ? 0.112f : 0.126f);
            V3 holdMag = top + Tg * magLen + gun.magOff - Tg * 0.043f;   // palm under the base plate
            V3 off = LH[curW] + v3(-0.09f, -0.2f, -0.08f);
            float tIn0 = 0.55f * sc, tSeat = 0.95f * sc;
            if (T < tIn0 - 0.12f * sc) { float k = smooth(0, 0.22f * sc, T); lp = lerp3(LH[curW], off, k); }
            else if (T < tIn0) { float k = smooth(tIn0 - 0.12f * sc, tIn0, T); lp = lerp3(off, holdMag, k); lu = -Tg; }
            else if (T < tSeat + 0.08f * sc) { lp = holdMag; lu = -Tg; }
            else { float k = smooth(tSeat + 0.08f * sc, tSeat + 0.3f * sc, T); lp = lerp3(holdMag, LH[curW], k); lu = lerp3(-Tg, LU[curW], k); }
        }
        if (gun.fumbleT > 0) lp = lp + v3(sinf(tNow * 38) * 0.012f, cosf(tNow * 31) * 0.014f - 0.025f, sinf(tNow * 27) * 0.008f);
        lp = lp + v3(-0.08f, -0.22f, -0.15f) * gun.leftAway.x; lp.y -= (1 - handK) * 0.4f;
        if (curW == W_SG && gun.act == 1 && gCarryOn) lp = gCarryPos + v3(-0.02f, -0.03f, -0.012f);   // fingers around the shell
        if ((curW == W_M4 || curW == W_SN) && gun.act == 1) {   // support hand: pull the old mag, fetch a fresh one, drive it home, (charge)
            bool sn = curW == W_SN; float sc = sn ? 1.25f : 1.0f, T = gun.actT, tOut = 0.32f * sc, tIn0 = 0.62f * sc, tSeat = 1.12f * sc;
            V3 top = sn ? v3(0, -0.006f, 0.075f) : v3(0, -0.005f, 0.056f), base0 = top + v3(0, -0.125f, 0.0f), pouch = v3(-0.12f, -0.27f, 0.0f), h;
            if (T < tOut - 0.1f * sc) h = lerp3(LH[curW], base0, smooth(0, tOut - 0.1f * sc, T));
            else if (T < tOut) h = base0;
            else if (T < tIn0 - 0.1f * sc) h = lerp3(base0, pouch, smooth(tOut, tIn0 - 0.1f * sc, T));
            else if (T < tIn0) h = pouch;
            else if (T < tSeat + 0.08f * sc) h = top + v3(0, -0.125f, 0) + gun.magOff;
            else h = lerp3(top + v3(0, -0.125f, 0), LH[curW], smooth(tSeat + 0.08f * sc, tSeat + 0.3f * sc, T));
            if (!sn && gun.emptyReload && T > 1.2f) {   // reach over and slap the charging handle
                V3 chp = v3(0, 0.1f, -0.06f - 0.075f * gun.charge); float kk = smooth(1.2f, 1.34f, T) * (1 - smooth(1.6f, 1.72f, T));
                h = lerp3(h, chp, kk);
            }
            lp = h;
        }
        drawGPart(GP_HANDL, basisUp(lu), lp, R, P.pos, P.pivot, LG, 0);
    }
    NEARZ = 0.05f;
    sortScale = 30000.0f; sortOff = 0.1f;   // 0.03 mm steps: screws, decals and engravings now sit on top of their surface
    sortFlush(LG);
    sortScale = 150.0f; sortOff = 5.0f;
}
// a gun or mag drawn as an object in the room
static void drawWorldGPart(int part, V3 worldP, const M3& Rw, V3 centre, std::vector<OutTri>& out, float bias) {
    M3 Rg = mmul(viewMat(), Rw);
    drawGPart(part, mident(), v3(0, 0, 0), Rg, toView(worldP), centre, out, bias);
}
static std::vector<ShadeCache> pickCache;
static void drawWorldGPartC(int part, V3 worldP, const M3& Rw, V3 centre, int slot) {
    if (slot >= 0) { if ((int)pickCache.size() <= slot) pickCache.resize(slot + 1); gExt = &pickCache[slot]; }
    drawWorldGPart(part, worldP, Rw, centre, L2, -0.06f);
    gExt = nullptr;
}
static void drawWeaponWorld(int w, V3 pos, float yw, int cacheId = -1) {
    prepLightsAt(pos + v3(0, 0.15f, 0), false);
    M3 Rw = mmul(rotY(yw), rotZ(PI / 2));
    const WDef& D = WD[w];
    gLOD = len(pos - camPos) > 0.45f;   // full detail only when you lean right over it
    int b = cacheId >= 0 ? cacheId * 5 : -1000;
    if (w == W_REV) { int ps[5] = {GP_FRAME, GP_CYL, GP_CRANE, GP_HAMMER, GP_TRIGGER}; for (int i = 0; i < 5; i++) drawWorldGPartC(ps[i], pos, Rw, D.centre, b + i); }
    else if (w == W_SW) { int ps[5] = {GP_SWFRAME, GP_SWCYL, GP_SWCRANE, GP_SWHAM, GP_SWTRIG}; for (int i = 0; i < 5; i++) drawWorldGPartC(ps[i], pos, Rw, D.centre, b + i); }
    else if (w == W_M4) { drawWorldGPartC(GP_M4, pos, Rw, D.centre, b); drawWorldGPartC(GP_M4MAG, pos, Rw, D.centre, b + 1); drawWorldGPartC(GP_M4CH, pos, Rw, D.centre, b + 2); }
    else if (w == W_SG) { drawWorldGPartC(GP_SG, pos, Rw, D.centre, b); drawWorldGPartC(GP_SGPUMP, pos, Rw, D.centre, b + 1); }
    else if (w == W_SN) { drawWorldGPartC(GP_SN, pos, Rw, D.centre, b); drawWorldGPartC(GP_SNBOLT, pos, Rw, D.centre, b + 1); drawWorldGPartC(GP_SNMAG, pos, Rw, D.centre, b + 2); }
    else if (w == W_GL) { drawWorldGPartC(GP_GLOCK, pos, Rw, D.centre, b); drawWorldGPartC(GP_GLSLIDE, pos, Rw, D.centre, b + 1); drawWorldGPartC(GP_GLMAG, pos, Rw, D.centre, b + 2); }
    else if (w == W_PT) { drawWorldGPartC(GP_PT, pos, Rw, D.centre, b); drawWorldGPartC(GP_PTSLIDE, pos, Rw, D.centre, b + 1); drawWorldGPartC(GP_PTMAG, pos, Rw, D.centre, b + 2); }
    else if (w == W_DE) { drawWorldGPartC(GP_DEAGLE, pos, Rw, D.centre, b); drawWorldGPartC(GP_DESLIDE, pos, Rw, D.centre, b + 1); drawWorldGPartC(GP_DEMAG, pos, Rw, D.centre, b + 2); }
    else { drawWorldGPartC(GP_M24, pos, Rw, D.centre, b); drawWorldGPartC(GP_M24BOLT, pos, Rw, D.centre, b + 1); }
    gLOD = false;
}

// ===================================================================
//  14. PICKUPS, DOORS, PLAYER
// ===================================================================
static int useTarget(int& kind) {
    kind = 0; int best = -1; float bestS = 1e9f;
    for (size_t i = 0; i < pickups.size(); i++) {
        if (pickups[i].taken) continue;
        V3 d = pickups[i].p - camPos; float dist = len(d); if (dist > 1.9f) continue;
        float f = dot(d * (1 / dist), camF); if (f < 0.72f && dist > 1.0f) continue;
        if (blocked2D(camPos, pickups[i].p)) continue;
        float s = dist * (2 - f); if (s < bestS) { bestS = s; best = (int)i; kind = 1; }
    }
    if (best >= 0) return best;
    for (size_t i = 0; i < inters.size(); i++) {
        V3 d = inters[i].p - camPos; float dist = len(d); if (dist > (inters[i].act == ACT_AMMO ? 1.9f : 1.4f)) continue;
        float f = dot(d * (1 / dist), camF); if (f < 0.6f) continue;
        float s = dist * (2 - f) * (inters[i].act == ACT_AMMO ? 1.0f : 0.7f); if (s < bestS) { bestS = s; best = (int)i; kind = 3; }
    }
    if (best >= 0) return best;
    for (size_t i = 0; i < doors.size(); i++) {
        const Door& d = doors[i]; float a = doorAngle(d);
        V3 mid = v3(d.hx + cosf(a) * d.w * 0.5f, 1.2f, d.hz + sinf(a) * d.w * 0.5f);
        V3 dv = mid - camPos; float dist = len(dv); if (dist > 1.7f) continue;
        float f = dot(dv * (1 / dist), camF); if (f < 0.45f) continue;
        float s = dist * (2 - f); if (s < bestS) { bestS = s; best = (int)i; kind = 2; }
    }
    return best;
}
static void doUse() {
    if (dead) return;
    if (missionUse()) return;
    int kind; int i = useTarget(kind);
    if (kind == 1) {
        Pickup& p = pickups[i];
        if (p.type >= 10) {
            int w = p.type - 10; p.taken = true;
            if (!ws[w].owned) { ws[w].owned = true; ws[w].mag = WD[w].magSize; ws[w].chambered = true; }
            else ws[w].reserve = std::min(WD[w].maxRes, ws[w].reserve + WD[w].magSize);
            char b[64]; snprintf(b, sizeof b, "PICKED UP %s", WD[w].name); showMsg(b);
            play(S_SWAP, 0.9f); play(S_CHARGE, 0.5f);
            if (!busy()) startSwap(w);
            return;
        }
        int w = p.type; WState& W = ws[w];
        if (W.reserve >= WD[w].maxRes) { showMsg("CAN'T CARRY MORE"); return; }
        int take = std::min(p.amount, WD[w].maxRes - W.reserve);
        W.reserve += take; p.amount -= take; if (p.amount <= 0) p.taken = true;
        char b[64]; snprintf(b, sizeof b, "PICKED UP %s X%d", WD[w].ammo, take); showMsg(b);
        play(S_PICKUP, 0.8f);
    } else if (kind == 3) {
        switch (inters[i].act) {
            case ACT_AMMO: { bool any = false;
                for (int w = 0; w < W_COUNT; w++) if (ws[w].owned && ws[w].reserve < WD[w].maxRes) { ws[w].reserve = WD[w].maxRes; any = true; }
                showMsg(any ? "AMMO RESTOCKED" : "ALREADY FULL"); play(S_PICKUP, 0.9f); break; }
            case ACT_RESET: resetTargets(); showMsg("TARGETS RESET"); play(S_BUTTON, 0.8f); play(S_CLICK, 0.5f); break;
            case ACT_MOVER: { moverMode = (moverMode + 1) % 3; const char* m[3] = {"MOVING TARGET STOPPED", "MOVING TARGET SLOW", "MOVING TARGET FAST"}; showMsg(m[moverMode]); play(S_BUTTON, 0.8f); break; }
            case ACT_HORDE: hordeOn = !hordeOn; showMsg(hordeOn ? "HORDE ON - THEY'RE COMING OUT OF THE TREES" : "HORDE OFF"); play(S_BUTTON, 0.8f); if (hordeOn) { hordeT = 2.5f; play(S_SCREAM, 0.25f, -0.6f); } break;
        }
    } else if (kind == 2) {
        Door& d = doors[i];
        if (d.locked) { showMsg("IT'S LOCKED."); play(S_LOCKED, 0.8f); d.vel += 0.6f; return; }
        d.target = d.open > 0.5f ? 0.0f : 1.0f; d.anim = true;
        V3 mid = v3(d.hx, 1.2f, d.hz);
        if (d.target > 0.5f) play3D(S_DOOR, mid, 0.7f); else play3D(S_CREAK, mid, 0.5f);
    }
}
static void collidePlayer() {
    const float R = 0.26f;
    for (int it = 0; it < 3; it++) {
        collideCircle(player, R);
        for (Door& dr : doors) {
            float a = doorAngle(dr); V3 h = v3(dr.hx, 0, dr.hz), dir = v3(cosf(a), 0, sinf(a));
            V3 rel = v3(player.x, 0, player.z) - h; float t = clampf(dot(rel, dir), 0, dr.w);
            V3 c = h + dir * t; float dx = player.x - c.x, dz = player.z - c.z, d2 = dx * dx + dz * dz, rr = R + 0.03f;
            if (d2 < rr * rr && d2 > 1e-8f) { float d = sqrtf(d2); player.x = c.x + dx / d * rr; player.z = c.z + dz / d * rr; }
        }
    }
}
static void updateDoors(float dt) {
    for (Door& d : doors) {
        if (d.locked) { d.vel += (-d.open * 300 - d.vel * 20) * dt; d.open += d.vel * dt; d.open = clampf(d.open, -0.01f, 0.01f); continue; }
        if (d.anim) { float a = (d.target - d.open) * 10.0f - d.vel * 4.5f; d.vel += a * dt; if (fabsf(d.target - d.open) < 0.01f && fabsf(d.vel) < 0.05f) d.anim = false; }
        else d.vel *= powf(0.25f, dt);
        d.open += d.vel * dt;
        if (d.open < 0) { d.open = 0; if (d.vel < -0.35f) play3D(S_DOORSHUT, v3(d.hx, 1, d.hz), 0.5f); d.vel = 0; }
        if (d.open > 1.02f) { d.open = 1.02f; d.vel = -fabsf(d.vel) * 0.3f; }
    }
}
static void updatePhysics(float dt) {
    for (Casing& c : casings) {
        if (c.rest) continue;
        bool g; float imp; float r = c.kind == 2 ? 0.011f : (c.kind == 3 ? 0.011f : (c.kind == 4 ? 0.007f : 0.006f));
        bodyStep(c.p, c.v, r, r, dt, c.kind == 2 ? 0.25f : 0.42f, g, imp);
        V3 k = c.spinAx; float th = c.angv * dt, cs = cosf(th), sn = sinf(th);
        c.axis = norm(c.axis * cs + cross(k, c.axis) * sn + k * (dot(k, c.axis) * (1 - cs)));
        c.tinkCD -= dt;
        if (imp > 0.4f && c.tinkCD <= 0) { play3D(c.kind == 2 ? S_STEP3 : S_TINK, c.p, std::min(1.0f, imp * (c.kind == 3 ? 0.6f : 0.35f))); c.tinkCD = 0.06f; }
        if (g) {
            c.angv *= 0.9f; c.spinAx = norm(v3(c.spinAx.x * 0.8f, 1.0f, c.spinAx.z * 0.8f));
            c.axis = norm(v3(c.axis.x, c.axis.y * 0.7f, c.axis.z));
            if (len(c.v) < 0.05f && fabsf(c.axis.y) < 0.12f) { c.rest = true; c.axis.y = 0; c.axis = norm(c.axis); }
        }
    }
    for (DMag& m : mags) {
        if (m.rest) continue;
        bool g; float imp; bodyStep(m.p, m.v, 0.03f, 0.02f, dt, 0.3f, g, imp);
        m.yaw += m.yawv * dt;
        if (imp > 0.5f) play3D(S_TINK, m.p, 0.4f);
        if (g) { m.roll += (PI / 2 - m.roll) * std::min(1.0f, dt * 10); m.yawv *= powf(0.05f, dt); if (len(m.v) < 0.05f && fabsf(PI / 2 - m.roll) < 0.02f) m.rest = true; }
    }
    for (Pickup& p : pickups) {
        if (p.taken) continue;
        if (len(p.v) < 1e-4f && fabsf(p.yawv) < 1e-4f) continue;
        bool g; float imp; bodyStep(p.p, p.v, 0.05f, 0.026f, dt, 0.25f, g, imp);
        p.yaw += p.yawv * dt; if (g) { p.yawv *= powf(0.02f, dt); if (len(p.v) < 0.05f) { p.v = v3(0, 0, 0); if (fabsf(p.yawv) < 0.2f) p.yawv = 0; } }
        if (imp > 0.8f) play3D(S_STEP3, p.p, 0.3f);
    }
    for (size_t i = 0; i < parts.size();) {
        Particle& q = parts[i];
        q.life -= dt; if (q.life <= 0) { parts.erase(parts.begin() + i); continue; }
        if (q.type == 0) { q.v.y -= 9.8f * dt; q.p = q.p + q.v * dt; { float gy_ = terrainH(q.p.x, q.p.z); if (q.p.y < gy_ + 0.005f) { q.p.y = gy_ + 0.005f; q.v.y = -q.v.y * 0.3f; q.v.x *= 0.6f; q.v.z *= 0.6f; } } }
        else if (q.type == 1) { q.v = q.v * powf(0.3f, dt); q.v.y += 0.06f * dt; q.p = q.p + q.v * dt; q.size += dt * 0.12f; }
        else if (q.type == 3) {   // blood drops leave stains where they land
            q.v.y -= 9.8f * dt; q.p = q.p + q.v * dt;
            if (q.p.y < terrainH(q.p.x, q.p.z) + 0.01f) { if (frand() < 0.25f) addDecal(v3(q.p.x, terrainH(q.p.x, q.p.z), q.p.z), v3(0, 1, 0), v3(1, 1, 1), 0.04f + frand() * 0.08f, T_BLOOD); parts.erase(parts.begin() + i); continue; }
        }
        else { q.v.y -= 9.8f * dt; q.p = q.p + q.v * dt; { float gy_ = terrainH(q.p.x, q.p.z); if (q.p.y < gy_ + 0.004f) { q.p.y = gy_ + 0.004f; q.v = v3(0, 0, 0); } } }
        i++;
    }
}
static void updateLights(float dt) {
    for (int k = 0; k < nLights; k++) {
        Light& L = lights[k]; float t = tNow + L.seed * 10;
        switch (L.type) {
            case 0: L.flick = 0.975f + 0.025f * sinf(t * 6.0f) * sinf(t * 2.3f); break;
            case 1:
                if (L.burst > 0) { L.burst -= dt; L.flick = frand() < 0.45f ? 0.12f + frand() * 0.2f : 0.9f + frand() * 0.1f; }
                else { L.flick = 0.98f + 0.02f * sinf(t * 5); if (frand() < dt * 0.09f) { L.burst = 0.15f + frand() * 0.6f; play3D(S_BUZZ, L.p, 0.6f); } }
                break;
            case 2: L.flick = 0.72f + 0.14f * sinf(t * 8.7f) + 0.08f * sinf(t * 21.3f + 1) + 0.06f * frand(); break;
            case 3: { static float acc = 0; acc += dt; if (acc > 0.06f) { acc = 0; L.flick = 0.5f + 0.5f * frand(); } break; }
            case 4:
                if (L.burst > 0) { L.burst -= dt; L.flick = frand() < 0.55f ? frand() * 0.15f : 0.75f + frand() * 0.25f; }
                else { L.flick = 0.88f + 0.06f * sinf(t * 30) * frand(); if (frand() < dt * 0.35f) { L.burst = 0.1f + frand() * 0.9f; play3D(S_BUZZ, L.p, 0.8f); } }
                break;
        }
        lcol[k] = L.col * L.flick;
    }
}

// ===================================================================
//  15. DRAW THE WORLD
// ===================================================================
static void drawCasing(const Casing& c) {
    V3 lc = lightAt(c.p, v3(0, 1, 0), true);
    V3 ax = c.axis, t1 = norm(fabsf(ax.y) < 0.9f ? cross(ax, v3(0, 1, 0)) : cross(ax, v3(1, 0, 0))), t2 = cross(ax, t1);
    float r = 0.0058f, hl = 0.0165f; V3 colA = v3(0.95f, 0.7f, 0.34f), colB = colA; float split = 1.0f;
    if (c.kind == 1) { r = 0.0048f; hl = 0.022f; }
    if (c.kind == 2) { r = 0.0106f; hl = 0.034f; colA = v3(0.95f, 0.7f, 0.34f); colB = v3(0.65f, 0.07f, 0.05f); split = -0.6f; }
    if (c.kind == 3) { r = 0.0105f; hl = 0.05f; }
    if (c.kind == 4) { r = 0.006f; hl = 0.026f; }
    if (c.kind == 5) { r = 0.0049f; hl = 0.0096f; }
    const int N = 8;
    for (int seg = 0; seg < 2; seg++) {
        float s0 = seg == 0 ? -1.0f : split, s1 = seg == 0 ? split : 1.0f; if (s1 <= s0) continue;
        V3 colr = seg == 0 ? colA : colB;
        for (int i = 0; i < N; i++) {
            float a0 = 2 * PI * i / N, a1 = 2 * PI * (i + 1) / N, am = (a0 + a1) * 0.5f;
            V3 d0 = t1 * cosf(a0) + t2 * sinf(a0), d1 = t1 * cosf(a1) + t2 * sinf(a1), nm = t1 * cosf(am) + t2 * sinf(am);
            if (dot(nm, camPos - c.p) <= 0) continue;
            float sh = 0.55f + 0.6f * std::max(0.0f, nm.y) + 0.5f * powf(std::max(0.0f, dot(nm, norm(camPos - c.p))), 6);
            V3 col = mulv(lc, colr) * (sh * 1.6f);
            emitQuadW(c.p + d0 * r + ax * (hl * s0), c.p + d1 * r + ax * (hl * s0), c.p + d1 * r + ax * (hl * s1), c.p + d0 * r + ax * (hl * s1), T_WHITE, 0.5f, 0.5f, 0.5f, 0.5f, col, 1, 0, -0.005f, nm, false);
        }
    }
}
static std::vector<CV> wcv; static std::vector<PV> wpv;
// ---------- culling: bounding spheres against the view frustum + per-object draw distance ----------
static float cullTX = 1, cullTY = 1, cullNX = 0.7f, cullNY = 0.7f;
static void prepCull() {
    cullTX = (W * 0.5f) / FOC * 1.04f; cullTY = (H * 0.5f) / FOC * 1.04f;
    cullNX = 1 / sqrtf(1 + cullTX * cullTX); cullNY = 1 / sqrtf(1 + cullTY * cullTY);
}
FI bool sphereVis(V3 c, float r, float maxD) {
    V3 v = toView(c);
    if (v.z < -r) return false;
    if (dot(v, v) > sq(maxD + r)) return false;
    if ((fabsf(v.x) - v.z * cullTX) * cullNX > r) return false;
    if ((fabsf(v.y) - v.z * cullTY) * cullNY > r) return false;
    return true;
}
static void finishObjects() {
    for (Obj& o : objs) {
        if (o.v1 <= o.v0) { o.rad = -1; continue; }
        o.c = v3((o.x0 + o.x1) * 0.5f, (o.y0 + o.y1) * 0.5f, (o.z0 + o.z1) * 0.5f);
        o.rad = 0.5f * sqrtf(sq(o.x1 - o.x0) + sq(o.y1 - o.y0) + sq(o.z1 - o.z0)) + 0.05f;
    }
}
static int visObjs = 0;
static void updateObjVis() {
    visObjs = 0;
    // trees fade into the mist, so the deeper in the woods you are, the shorter they are drawn
    float fk = forestness(camPos.x, camPos.z), treeK = lerpf(0.85f, 0.5f, fk);
    for (Obj& o : objs) { o.vis = o.rad > 0 && sphereVis(o.c, o.rad, o.maxD < 1e8f ? o.maxD * treeK : o.maxD); visObjs += o.vis; }
    // castles and farm buildings only exist when you are close to them
    for (const Site& S : sites) {
        float d = sqrtf(sq(camPos.x - S.x) + sq(camPos.z - S.z)), lim = S.type >= 100 ? 150.0f : 90.0f;
        if (d < lim) continue;
        for (int i = S.o0; i < S.o1; i++) if (objs[i].vis) { objs[i].vis = false; visObjs--; }
    }
}
// ---------- ground ----------
static const V3 GTINT[4] = {{0.62f, 0.6f, 0.56f}, {1.2f, 1.1f, 0.9f}, {0.82f, 0.81f, 0.79f}, {0.72f, 0.66f, 0.58f}};
static const int GTILE[4] = {T_FOREST, T_GRASS, T_CONCRETE, T_DIRT};
struct GCV { CV c; float f; };
FI GCV groundCV(int ix, int iz) {
    const GSamp& g = gsAt(ix, iz); float x = MX0 + ix * GSP, z = MZ0 + iz * GSP; int hx = ix < 0 ? 0 : (ix >= GNX ? GNX - 1 : ix), hz = iz < 0 ? 0 : (iz >= GNZ ? GNZ - 1 : iz);
    V3 p = v3(x, hgrid[(size_t)hz * GNX + hx], z);
    V3 l0 = lcol[g.l[0]] * g.w[0], l1 = lcol[g.l[1]] * g.w[1];
    float r = g.amb * AMBC.x + l0.x + l1.x, gg = g.amb * AMBC.y + l0.y + l1.y, b = g.amb * AMBC.z + l0.z + l1.z;
    dynLight(p, v3(0, 1, 0), r, gg, b);
    V3 vp = toView(p); GCV o; o.c = mkcv(vp, 0, 0, r, gg, b, 1); o.f = fogAt(len(vp), fogDens(x, z) * 0.6f + camFog * 0.4f); return o;
}
static float gBias = 0;
static void groundCell(float x0, float z0, float sz, const GCV& a, const GCV& b, const GCV& c, const GCV& d) {
    int m = groundMat(x0 + sz * 0.5f, z0 + sz * 0.5f); float rep = m == 2 ? 2.0f : (m == 1 ? 3.0f : 4.0f);
    int ti = (int)floorf(x0 / rep + 1e-4f), tj = (int)floorf(z0 / rep + 1e-4f);
    float u0 = (x0 - ti * rep) / rep, v0 = (z0 - tj * rep) / rep, u1 = u0 + sz / rep, v1 = v0 + sz / rep;
    if (hash2(ti, tj, 77) > 0.5f) { u0 = 1 - u0; u1 = 1 - u1; }
    if (hash2(ti, tj, 78) > 0.5f) { v0 = 1 - v0; v1 = 1 - v1; }
    float k = 0.92f + 0.16f * hash2(ti, tj, 79 + m); V3 t = GTINT[m] * k; int tile = GTILE[m];
    if (m == 1) {   // big soft patches: lush green, sun-dried straw, darker clover
        float cx = x0 + sz * 0.5f, cz = z0 + sz * 0.5f;
        float pv = 0.5f + 0.5f * sinf(cx * 0.031f + 1.1f) * sinf(cz * 0.027f + 0.3f);
        float dry = smooth(0.52f, 0.82f, 0.5f + 0.5f * sinf(cx * 0.0123f + cz * 0.0191f + 2.0f) * sinf(cz * 0.0071f - cx * 0.0043f + 1.0f));
        k *= 0.82f + 0.36f * pv; t.x *= 1 + 0.45f * dry; t.y *= 1 + 0.12f * dry; t.z *= 1 - 0.3f * dry;
    }
    const GCV* q[4] = {&a, &b, &c, &d}; const float U[4] = {u0, u1, u1, u0}, Vv[4] = {v0, v0, v1, v1}; CV o[4];
    for (int i = 0; i < 4; i++) { const GCV& g = *q[i]; o[i] = g.c; float f = g.f;
        o[i].r = g.c.r * t.x * f + FOGC.x * (1 - f); o[i].g = g.c.g * t.y * f + FOGC.y * (1 - f); o[i].b = g.c.b * t.z * f + FOGC.z * (1 - f);
        o[i].u = atU(tile, U[i]); o[i].v = atV(tile, Vv[i]); }
    emit(L0, o[0], o[1], o[2], 0, gBias); emit(L0, o[0], o[2], o[3], 0, gBias);
}
static void groundBlock(float x0, float z0, float sz) {   // one cell with its own corners
    int ix = (int)lroundf((x0 - MX0) / GSP), iz = (int)lroundf((z0 - MZ0) / GSP), st = (int)lroundf(sz / GSP);
    GCV a = groundCV(ix, iz), b = groundCV(ix + st, iz), c = groundCV(ix + st, iz + st), d = groundCV(ix, iz + st);
    groundCell(x0, z0, sz, a, b, c, d);
}
static const int GNB = 6;   // near ring: +-6 two-metre blocks (24 m square) at 50 cm
static GCV gNear[(GNB * 8 + 1) * (GNB * 8 + 1)]; static int gNearStamp[(GNB * 8 + 1) * (GNB * 8 + 1)]; static int gStamp = 0;
static void drawGround() {
    float cx = camPos.x, cz = camPos.z;
    int bx = (int)floorf(cx / 2), bz = (int)floorf(cz / 2);
    // horizon ring: 16 m cells out to ~480 m, so the field really does go on and on
    { int fx = (int)floorf(cx / 16), fz = (int)floorf(cz / 16);
      for (int j = -30; j < 30; j++) for (int i = -30; i < 30; i++) {
          if (abs(i) < 11 && abs(j) < 11) continue;
          float x0 = (fx + i) * 16.0f, z0 = (fz + j) * 16.0f;
          if (!sphereVis(v3(x0 + 8, terrainH(x0 + 8, z0 + 8) , z0 + 8), 17.0f, 1e9f)) continue;
          gBias = 6.0f; groundBlock(x0, z0, 16); gBias = 0;
      } }
    // far ring: 4 m cells out to ~184 m (drawn first, finer rings go on top)
    { int fx = (int)floorf(cx / 4), fz = (int)floorf(cz / 4);
      int FR = 46;
      for (int j = -FR; j < FR; j++) for (int i = -FR; i < FR; i++) {
          float x0 = (fx + i) * 4.0f, z0 = (fz + j) * 4.0f;
          if (x0 < MX0 || z0 < MZ0 || x0 + 4 > MX1 || z0 + 4 > MZ1) continue;
          if (sq(i + 0.5f) + sq(j + 0.5f) > (FR + 1) * (FR + 1)) continue;
          if (abs(i) < 6 && abs(j) < 6) continue;   // the mid ring covers this (with overlap, so no gaps)
          if (!sphereVis(v3(x0 + 2, terrainH(x0 + 2, z0 + 2), z0 + 2), 3.4f, 1e9f)) continue;
          bool same = true; int m0 = groundMat(x0 + 1, z0 + 1);
          for (int k = 1; k < 4 && same; k++) if (groundMat(x0 + 1 + (k & 1) * 2, z0 + 1 + (k >> 1) * 2) != m0) same = false;
          if (same && m0 != 2) groundBlock(x0, z0, 4);
          else for (int k = 0; k < 4; k++) groundBlock(x0 + (k & 1) * 2, z0 + (k >> 1) * 2, 2);
      } }
    // mid ring: 2 m cells in a 52 m square
    for (int j = -13; j < 13; j++) for (int i = -13; i < 13; i++) {
        float x0 = (bx + i) * 2.0f, z0 = (bz + j) * 2.0f;
        if (x0 < MX0 || z0 < MZ0 || x0 + 2 > MX1 || z0 + 2 > MZ1) continue;
        if (i >= -GNB + 1 && i < GNB - 1 && j >= -GNB + 1 && j < GNB - 1) continue;
        if (!sphereVis(v3(x0 + 1, terrainH(x0 + 1, z0 + 1), z0 + 1), 2.0f, 1e9f)) continue;
        groundBlock(x0, z0, 2);
    }
    // near ring: 50 cm cells with shared, cached corners
    gStamp++; const int NW = GNB * 8 + 1; int ox = (int)lroundf(((bx - GNB) * 2.0f - MX0) / GSP), oz = (int)lroundf(((bz - GNB) * 2.0f - MZ0) / GSP);
    auto corner = [&](int i, int j) -> const GCV& { int k = j * NW + i; if (gNearStamp[k] != gStamp) { gNearStamp[k] = gStamp; gNear[k] = groundCV(ox + i, oz + j); } return gNear[k]; };
    for (int j = 0; j < GNB * 2; j++) for (int i = 0; i < GNB * 2; i++) {
        float x0 = (bx - GNB + i) * 2.0f, z0 = (bz - GNB + j) * 2.0f;
        if (x0 < MX0 || z0 < MZ0 || x0 + 2 > MX1 || z0 + 2 > MZ1) continue;
        if (!sphereVis(v3(x0 + 1, terrainH(x0 + 1, z0 + 1), z0 + 1), 2.0f, 1e9f)) continue;
        for (int b = 0; b < 4; b++) for (int a = 0; a < 4; a++) {
            int ci = i * 4 + a, cj = j * 4 + b;
            groundCell(x0 + a * 0.5f, z0 + b * 0.5f, 0.5f, corner(ci, cj), corner(ci + 1, cj), corner(ci + 1, cj + 1), corner(ci, cj + 1));
        }
    }
}
// ---------- tall grass: crossed blade cards scattered round you (they go in the sorted ground list, so hills hide them properly) ----------
static void drawTufts() {
    const V3 sunH = norm(v3(MOONDIR.x, 0, MOONDIR.z));
    struct Tier { float R, cell, scale; int skip; };
    static const Tier T[2] = {{24.0f, 1.15f, 1.0f, 0}, {70.0f, 3.2f, 2.6f, 22}};
    for (int tr = 0; tr < 2; tr++) {
        const float R = T[tr].R, C = T[tr].cell; int n = (int)(R / C) + 1; int ci = (int)floorf(camPos.x / C), cj = (int)floorf(camPos.z / C);
        for (int j = -n; j <= n; j++) for (int i = -n; i <= n; i++) {
            int gi = ci + i, gj = cj + j; float h1 = hash2(gi, gj, 901 + tr);
            if (h1 > 0.86f) continue;
            float x = (gi + hash2(gi, gj, 902 + tr)) * C, z = (gj + hash2(gi, gj, 903 + tr)) * C;
            float dx = x - camPos.x, dz = z - camPos.z, d2 = dx * dx + dz * dz; if (d2 > R * R) continue;
            if (tr && d2 < T[tr].skip * T[tr].skip) continue;
            if (x > -10 && x < 36 && z > -4 && z < 150) continue;   // the mown range lane has no tall grass
            if (x < MX0 + 2 || x > MX1 - 2 || z < MZ0 + 2 || z > MZ1 - 2) continue;
            { bool inS = false; for (const Site& p : sites) { float rr = p.type >= 100 ? p.r * 0.75f : p.r * 0.5f; if (sq(x - p.x) + sq(z - p.z) < rr * rr) { inS = true; break; } } if (inS) continue; }
            float vz = dx * camF.x + dz * camF.z; if (vz < -3.0f && d2 > 16) continue;   // behind you
            if (vz > 0 && d2 > 36) { float cr = fabsf(dx * camR.x + dz * camR.z); if (cr > vz * 1.9f + 4) continue; }
            float d = sqrtf(d2), y = terrainH(x, z);
            float s = T[tr].scale * (0.75f + 0.65f * hash2(gi, gj, 904 + tr)), hw = 0.42f * s, hh = 0.62f * s;
            float fade = d > R * 0.78f ? 1 - (d - R * 0.78f) / (R * 0.22f) : 1.0f;
            float amb = groundAmb(x, z); V3 lc = AMBC * (amb * 0.95f);
            float cx0 = x / 3.0f, cz0 = z / 3.0f; float dry = smooth(0.52f, 0.82f, 0.5f + 0.5f * sinf(x * 0.0123f + z * 0.0191f + 2.0f) * sinf(z * 0.0071f - x * 0.0043f + 1.0f)); (void)cx0; (void)cz0;
            V3 tint = v3(1.0f + 0.35f * dry, 1.0f + 0.08f * dry, 1.0f - 0.3f * dry) * (0.85f + 0.3f * hash2(gi, gj, 905 + tr));
            float f = fogAt(d, FOG_RANGE * 0.7f + camFog * 0.2f);
            float a0 = hash2(gi, gj, 906 + tr) * PI;
            // golden-hour look: lush/golden variation, sun glowing through the blades when you face the sun, base shadow, wind sway
            float hv = hash2(gi, gj, 907 + tr);
            tint = mulv(tint, v3(1.0f + 0.10f * (hv - 0.5f), 1.0f + 0.14f * (0.5f - hv), 1.0f - 0.10f * hv));
            float sunA = std::max(0.0f, camF.x * sunH.x + camF.z * sunH.z); sunA = sunA * sunA * sunA;
            float toSun = std::max(0.0f, (dx * sunH.x + dz * sunH.z) / std::max(d, 0.5f)); toSun = 0.35f + 0.65f * toSun;   // blades between you and the sun glow
            float glow = (0.22f + 0.95f * sunA * toSun) * (0.7f + 0.6f * hash2(gi, gj, 908 + tr));
            float sw = (sinf(tNow * 1.7f + x * 0.31f + z * 0.23f) * 0.07f + sinf(tNow * 3.3f + x * 0.9f - z * 0.6f) * 0.025f) * s;
            if (tr == 0 && hv > 0.93f && d < 18.0f) {   // wildflowers
                float fh = hash2(gi, gj, 909); V3 fc = fh < 0.3f ? v3(1.0f, 0.93f, 0.8f) : fh < 0.6f ? v3(1.0f, 0.78f, 0.2f) : fh < 0.85f ? v3(1.0f, 0.5f, 0.66f) : v3(0.7f, 0.55f, 1.0f);
                V3 fp = v3(x + sw * 0.9f, y + hh * 0.82f, z + sw * 0.5f); V3 vc = toView(fp); float fsz = 0.065f * s;
                if (vc.z > 0.3f) { V3 cc = fc * (0.55f + amb * 0.9f + glow * 0.25f); CV q[4]; V3 axx = v3(fsz, 0, 0), ayy = v3(0, fsz, 0);
                    float ff = f; auto mc = [&](V3 p, float u_, float v_) { return mkcv(p, atU(T_GLOW, u_), atV(T_GLOW, v_), cc.x * ff + FOGC.x * (1 - ff), cc.y * ff + FOGC.y * (1 - ff), cc.z * ff + FOGC.z * (1 - ff), fade); };
                    q[0] = mc(vc - axx - ayy, 0, 1); q[1] = mc(vc + axx - ayy, 1, 1); q[2] = mc(vc + axx + ayy, 1, 0); q[3] = mc(vc - axx + ayy, 0, 0);
                    emit(L0, q[0], q[1], q[2], 0, -1.2f); emit(L0, q[0], q[2], q[3], 0, -1.2f); }
            }
            int nq = (tr == 0 && d < 13.0f) ? 3 : 2;
            for (int q = 0; q < nq; q++) {
                float a = a0 + q * (nq == 3 ? 1.0472f : 1.5708f); V3 ax = v3(cosf(a), 0, sinf(a)) * hw;
                V3 sv_ = v3(sw, 0, sw * 0.6f);
                V3 pa = v3(x, y - 0.03f, z) - ax, pb = v3(x, y - 0.03f, z) + ax, pc = pb + v3(0, hh, 0) + sv_, pd = pa + v3(0, hh, 0) + sv_;
                V3 lt_ = mulv(lc, tint); V3 cb = lt_ * 0.30f, ct = lt_ * 1.12f + v3(1.0f, 0.55f, 0.18f) * (glow * 0.34f * amb * 1.6f);
                V3 cm = lerp3(cb, ct, 0.55f) ;
                auto vtx = [&](V3 p, V3 c, float u, float v) { V3 vp = toView(p); return mkcv(vp, atU(T_FOREST, u), atV(T_FOREST, v), c.x * f + FOGC.x * (1 - f), c.y * f + FOGC.y * (1 - f), c.z * f + FOGC.z * (1 - f), fade); };
                V3 pm0 = (pa + pd) * 0.5f + v3(sv_.x * 0.3f, 0, sv_.z * 0.3f), pm1 = (pb + pc) * 0.5f + v3(sv_.x * 0.3f, 0, sv_.z * 0.3f);
                CV c0 = vtx(pa, cb, 0, 1), c1 = vtx(pb, cb, 1, 1), m0 = vtx(pm0, cm, 0, 0.5f), m1 = vtx(pm1, cm, 1, 0.5f), c2 = vtx(pc, ct, 1, 0), c3 = vtx(pd, ct, 0, 0);
                emit(L0, c0, c1, m1, 0, -1.2f); emit(L0, c0, m1, m0, 0, -1.2f);
                emit(L0, m0, m1, c2, 0, -1.2f); emit(L0, m0, c2, c3, 0, -1.2f);
            }
        }
    }
}
// ---------- sky ----------
static std::vector<OutTri> LS;
static V3 stars[140]; static float starB[140];
static void initSky() { sr_ = 99; for (int i = 0; i < 140; i++) { V3 d; do { d = v3(wn(), wn() * 0.5f + 0.5f, wn()); } while (len(d) > 1 || d.y < 0.06f); stars[i] = norm(d); starB[i] = 0.25f + 0.75f * sq(wn() * 0.5f + 0.5f); } }
static void spriteTo(std::vector<OutTri>& out, V3 vc, float size, int tile, V3 col, float alpha, int mode) {
    if (vc.z < 0.05f) return; V3 ax = v3(size, 0, 0), ay = v3(0, size, 0);
    CV q[4] = {mkcv(vc - ax - ay, atU(tile, 0), atV(tile, 1), col.x, col.y, col.z, alpha), mkcv(vc + ax - ay, atU(tile, 1), atV(tile, 1), col.x, col.y, col.z, alpha),
               mkcv(vc + ax + ay, atU(tile, 1), atV(tile, 0), col.x, col.y, col.z, alpha), mkcv(vc - ax + ay, atU(tile, 0), atV(tile, 0), col.x, col.y, col.z, alpha)};
    emit(out, q[0], q[1], q[2], mode, 0); emit(out, q[0], q[2], q[3], mode, 0);
}
static void spriteTo2(std::vector<OutTri>& out, V3 vc, float sx, float sy, int tile, V3 col, float alpha, int mode) {
    if (vc.z < 0.05f) return; V3 ax = v3(sx, 0, 0), ay = v3(0, sy, 0);
    CV q[4] = {mkcv(vc - ax - ay, atU(tile, 0), atV(tile, 1), col.x, col.y, col.z, alpha), mkcv(vc + ax - ay, atU(tile, 1), atV(tile, 1), col.x, col.y, col.z, alpha),
               mkcv(vc + ax + ay, atU(tile, 1), atV(tile, 0), col.x, col.y, col.z, alpha), mkcv(vc - ax + ay, atU(tile, 0), atV(tile, 0), col.x, col.y, col.z, alpha)};
    emit(out, q[0], q[1], q[2], mode, 0); emit(out, q[0], q[2], q[3], mode, 0);
}
static void drawSky() {
    LS.clear();
    // a sunset dome: hot orange at the horizon, rose, violet, then deep blue overhead; extra warmth round the sun
    const float R = 700; const int N = 36; const int NB = 7;
    const float HY[NB] = {-160, 0, 38, 105, 230, 470, 60000};
    const V3 HC[NB] = {FOGC * 0.9f, FOGC, v3(1.0f, 0.62f, 0.34f), v3(0.86f, 0.43f, 0.44f), v3(0.42f, 0.30f, 0.58f), v3(0.13f, 0.17f, 0.42f), v3(0.04f, 0.07f, 0.24f)};
    const float GW_[NB] = {0.0f, 0.5f, 1.0f, 0.55f, 0.18f, 0.0f, 0.0f};
    float sa = atan2f(MOONDIR.z, MOONDIR.x);
    for (int i = 0; i < N; i++) {
        float a0 = 2 * PI * i / N, a1 = 2 * PI * (i + 1) / N;
        V3 d0 = v3(cosf(a0), 0, sinf(a0)) * R, d1 = v3(cosf(a1), 0, sinf(a1)) * R;
        float g0 = powf(std::max(0.0f, cosf(a0 - sa)), 3.0f), g1 = powf(std::max(0.0f, cosf(a1 - sa)), 3.0f);
        for (int k = 0; k < NB - 1; k++) {
            V3 p[4] = {camPos + d0 + v3(0, HY[k], 0), camPos + d1 + v3(0, HY[k], 0), camPos + d1 + v3(0, HY[k + 1], 0), camPos + d0 + v3(0, HY[k + 1], 0)};
            CV c[4]; for (int j = 0; j < 4; j++) { int kk = k + (j >= 2); V3 cc = HC[kk] + v3(0.55f, 0.28f, 0.05f) * (GW_[kk] * (j == 0 || j == 3 ? g0 : g1)); c[j] = mkcv(toView(p[j]), atU(T_WHITE, 0.5f), atV(T_WHITE, 0.5f), cc.x, cc.y, cc.z, 1); }
            emit(LS, c[0], c[1], c[2], 0, 0); emit(LS, c[0], c[2], c[3], 0, 0);
        }
    }
    V3 sv = dirToView(norm(MOONDIR)) * 600.0f;
    spriteTo(LS, sv, 330, T_GLOW, v3(1.0f, 0.42f, 0.14f) * 0.55f, 1, 1);
    spriteTo(LS, sv, 120, T_GLOW, v3(1.0f, 0.62f, 0.28f) * 0.8f, 1, 1);
    spriteTo(LS, sv, 40, T_GLOW, v3(1.0f, 0.85f, 0.55f), 1, 1);
    spriteTo(LS, sv, 15, T_GLOW, v3(1.0f, 0.97f, 0.88f), 1, 1);
    // volumetric sun shafts: soft additive streaks fanning out from the sun, drifting slowly, plus a low horizon haze
    if (sv.z > 1) {
        for (int i = 0; i < 16; i++) {
            float ang = (i + hash2(i, 3, 811) * 0.8f) * (2 * PI / 16), len = 260 + 420 * hash2(i, 4, 812), wd = 5 + 16 * hash2(i, 5, 813);
            float pl = 0.55f + 0.45f * sinf(tNow * 0.35f + i * 1.7f), al = (0.10f + 0.12f * hash2(i, 6, 814)) * pl;
            V3 dd = v3(cosf(ang), sinf(ang), 0), pp = v3(-sinf(ang), cosf(ang), 0), cen = sv + dd * (len * 0.5f); V3 col = lerp3(v3(1.0f, 0.62f, 0.28f), v3(1.0f, 0.8f, 0.5f), hash2(i, 7, 815)) * al;
            CV q[4] = {mkcv(cen - dd * (len * 0.5f) - pp * wd, atU(T_GLOW, 0), atV(T_GLOW, 1), col.x, col.y, col.z, 1), mkcv(cen + dd * (len * 0.5f) - pp * (wd * 2.5f), atU(T_GLOW, 1), atV(T_GLOW, 1), col.x, col.y, col.z, 1),
                       mkcv(cen + dd * (len * 0.5f) + pp * (wd * 2.5f), atU(T_GLOW, 1), atV(T_GLOW, 0), col.x, col.y, col.z, 1), mkcv(cen - dd * (len * 0.5f) + pp * wd, atU(T_GLOW, 0), atV(T_GLOW, 0), col.x, col.y, col.z, 1)};
            emit(LS, q[0], q[1], q[2], 1, 0); emit(LS, q[0], q[2], q[3], 1, 0);
        }
        spriteTo2(LS, sv + v3(0, -50, 0), 900, 70, T_GLOW, v3(1.0f, 0.5f, 0.2f) * 0.35f, 1, 1);
    }
    // long streaky clouds catching the light from below
    for (int i = 0; i < 22; i++) {
        float az = hash2(i, 5, 801) * 2 * PI, el = 0.07f + 0.5f * hash2(i, 6, 802) * hash2(i, 6, 802) + 0.03f * i / 22.0f;
        V3 d = norm(v3(cosf(az) * cosf(el), sinf(el), sinf(az) * cosf(el)));
        V3 vc = dirToView(d) * 600.0f; if (vc.z < 1) continue;
        float nearSun = std::max(0.0f, dot(d, norm(MOONDIR)));
        V3 col = lerp3(v3(0.55f, 0.32f, 0.5f), v3(1.0f, 0.55f, 0.3f), 0.25f + 0.75f * nearSun) * (0.3f + 0.4f * hash2(i, 7, 803));
        float w = 70 + 120 * hash2(i, 8, 804);
        spriteTo2(LS, vc, w, w * (0.07f + 0.05f * hash2(i, 9, 805)), T_GLOW, col, 1, 1);
        spriteTo2(LS, vc + v3(w * 0.3f, w * 0.03f, 0), w * 0.6f, w * 0.05f, T_GLOW, col * 0.8f, 1, 1);
    }
    flushList(LS);
}
// ---------- forest mist ----------
struct Mist { V3 p; float s, ph; };
static Mist mist[18];
static void updateMist(float dt) {
    for (int i = 0; i < 18; i++) {
        Mist& m = mist[i]; m.ph += dt;
        m.p = m.p + v3(0.12f + 0.05f * sinf(m.ph * 0.3f + i), 0, 0.05f * cosf(m.ph * 0.23f + i)) * dt;
        float dx = m.p.x - camPos.x, dz = m.p.z - camPos.z;
        if (dx * dx + dz * dz > 16 * 16 || m.s == 0) { float a = frand() * 2 * PI, r = 4 + frand() * 11; m.p = v3(camPos.x + cosf(a) * r, 0.25f + frand() * 1.1f, camPos.z + sinf(a) * r); m.s = 1.4f + frand() * 1.8f; }
    }
}

static void drawWorld() {
    L0.clear(); L1.clear(); L2.clear();
    prepCull();
    camFog = fogDens(camPos.x, camPos.z);
    updateObjVis();
    drawSky();
    { DT0 drawGround(); drawTufts(); DT1(4) }
    DT0
    wcv.resize(wv.size()); wpv.resize(wv.size());
    {
        const WVert* WV = wv.data(); CV* C = wcv.data(); PV* P = wpv.data();
        const bool dyn = flashOn || muzzleT > 0; const float cf = camFog * 0.4f;
        const float cx = camPos.x, cy = camPos.y, cz = camPos.z;
        const float rx = camR.x, ry = camR.y, rz = camR.z, ux = camU.x, uy = camU.y, uz = camU.z, fx = camF.x, fy = camF.y, fz = camF.z;
        const int nObj = (int)objs.size(); const Obj* OB = objs.data();
        for (int oi = 0; oi < nObj; oi++) {
            const Obj& o = OB[oi]; if (!o.vis) continue;
            for (int i = o.v0; i < o.v1; i++) {
                const WVert& w = WV[i];
                float dx = w.p.x - cx, dy = w.p.y - cy, dz = w.p.z - cz;
                float vx = dx * rx + dy * ry + dz * rz, vy = dx * ux + dy * uy + dz * uz, vz = dx * fx + dy * fy + dz * fz;
                float r = w.sr, g = w.sg, b = w.sb;
                if (w.fid != 255) { const V3& lc = lcol[w.fid]; r += w.fw * lc.x; g += w.fw * lc.y; b += w.fw * lc.z; }
                if (w.emitL >= 0) { float e = w.emit * (w.emitL == 99 ? 1.0f : lights[w.emitL].flick); r += e; g += e; b += e; }
                if (dyn) dynLight(w.p, w.n, r, g, b);
                float d2 = vx * vx + vy * vy + vz * vz, f = 1.0f / (1.0f + d2 * (w.fogk * 0.6f + cf)), fo = 1 - f;
                CV& c = C[i]; c.x = vx; c.y = vy; c.z = vz; c.u = w.u; c.v = w.v; c.a = 1;
                c.r = r * w.tr * f + FOGC.x * fo; c.g = g * w.tg * f + FOGC.y * fo; c.b = b * w.tb * f + FOGC.z * fo;
                projectPV(c, sqrtf(d2), P[i]);
            }
        }
        const WTri* WT = wt.data();
        for (int oi = 0; oi < nObj; oi++) {
            const Obj& o = OB[oi]; if (!o.vis) continue;
            for (int ti = o.t0; ti < o.t1; ti++) {
                const WTri& t = WT[ti]; const V3& pa = WV[t.a].p;
                if (t.n.x * (cx - pa.x) + t.n.y * (cy - pa.y) + t.n.z * (cz - pa.z) <= 0) continue;
                std::vector<OutTri>& out = t.layer == 0 ? L0 : (t.layer == 1 ? L1 : L2);
                emitPV(out, P[t.a], P[t.b], P[t.c], C[t.a], C[t.b], C[t.c], t.mode, t.bias);
            }
        }
    }
    DT1(6)
    for (size_t pi = 0; pi < pickups.size(); pi++) {
        const Pickup& p = pickups[pi];
        if (p.taken) continue;
        if (len(p.p - camPos) > 14 || blocked2D(camPos, p.p) || !sphereVis(p.p, 0.5f, 1e9f)) continue;
        float pulse = 0.5f + 0.5f * sinf(tNow * 2.6f + p.bob);
        if (p.type >= 10) {
            drawWeaponWorld(p.type - 10, p.p, p.yaw, (int)pi);
            emitSprite(p.p + v3(0, 0.09f, 0), 0.07f + 0.03f * pulse, T_SPARK, v3(1.0f, 0.8f, 0.45f), 0.2f + 0.3f * pulse, 1, -0.3f, tNow * 0.5f);
            continue;
        }
        V3 ax = v3(cosf(p.yaw), 0, -sinf(p.yaw)), az = v3(sinf(p.yaw), 0, cosf(p.yaw));
        float sz = p.type == 2 ? 1.25f : (p.type == 3 ? 1.15f : 1.0f);
        emitOBoxDyn(p.p, ax, v3(0, 1, 0), az, 0.055f * sz, 0.026f, 0.036f * sz, AMMO_TILE[p.type], AMMO_TILE[p.type], v3(1, 1, 1), -0.01f);
        emitSprite(p.p + v3(0, 0.07f, 0), 0.05f + 0.025f * pulse, T_SPARK, v3(1.0f, 0.8f, 0.45f), 0.15f + 0.3f * pulse, 1, -0.2f, tNow * 0.5f);
    }
    for (const DMag& m : mags) {
        if (!sphereVis(m.p, 0.3f, 25)) continue;
        prepLightsAt(m.p + v3(0, 0.1f, 0), false);
        gLOD = true; drawWorldGPart(MAGPART[m.w] >= 0 ? MAGPART[m.w] : GP_M4MAG, m.p, mmul(rotY(m.yaw), rotZ(m.roll)), MAGC[m.w], L2, -0.01f); gLOD = false;
    }
    drawRange();
    { DT0 for (const Zombie& z : zombies) drawZombie(z); DT1(7) }
    for (const Casing& c : casings) if (len(c.p - camPos) < 9 && sphereVis(c.p, 0.1f, 1e9f)) drawCasing(c);
    for (const Decal& d : decals) {
        if (!sphereVis(d.p, d.size + 0.05f, 40)) continue;
        V3 t1 = norm(fabsf(d.n.y) < 0.9f ? cross(d.n, v3(0, 1, 0)) : cross(d.n, v3(1, 0, 0))), t2 = cross(d.n, t1);
        float cs = cosf(d.rot) * d.size, sn = sinf(d.rot) * d.size; V3 a = t1 * cs + t2 * sn, b = t2 * cs - t1 * sn;
        if (dot(d.n, camPos - d.p) <= 0) continue;
        V3 col = d.tile == T_HOLE ? d.col * 2.0f + v3(0.03f, 0.03f, 0.03f) : lightAt(d.p + d.n * 0.05f, d.n, false) * 1.6f + v3(0.02f, 0.02f, 0.02f);
        emitQuadW(d.p - a - b, d.p + a - b, d.p + a + b, d.p - a + b, d.tile, 0, 0, 1, 1, col, 1, 0, -0.35f, d.n, true, d.layer == 1 ? &L1 : &L2);
    }
    for (const Glow& g : glows) {
        if (!sphereVis(g.p, g.size, 150) || blocked2D(camPos, g.p)) continue;
        float f = lights[g.light].flick, fg = fogAt(len(g.p - camPos), fogDensAt(g.p)) * 0.7f + 0.3f;
        emitSprite(g.p, g.size * (0.85f + 0.15f * f), T_GLOW, g.col * (f * fg), g.alpha * f, 1, -0.05f);
    }
    for (const Particle& q : parts) {
        float k = q.life / q.maxLife;
        if (q.type == 0) emitSprite(q.p, q.size * (0.5f + 0.5f * k), T_SPARK, q.col * (0.5f + k), k, 1, -0.05f, q.rot);
        else if (q.type == 1) emitSprite(q.p, q.size, T_SMOKE, q.col, 0.35f * k * std::min(1.0f, (q.maxLife - q.life) * 6), 0, -0.02f, q.rot + q.life * 0.4f);
        else if (q.type == 3) emitSprite(q.p, q.size, T_GLOW, v3(0.4f, 0.02f, 0.02f), 0.9f, 0, -0.03f, q.rot);
        else emitSprite(q.p, q.size, T_WHITE, q.col, 1, 0, -0.03f, q.rot);
    }
    for (Tracer& tr : tracers) {   // enemy sniper rounds: a hot streak that fades
        tr.t -= 1.0f / 60.0f; if (tr.t <= 0) continue; float k = tr.t / 0.45f; V3 dv = tr.b - tr.a; float L = len(dv);
        int nseg = std::min(40, (int)(L / 4) + 6);
        for (int i = 0; i <= nseg; i++) { V3 q = tr.a + dv * ((float)i / nseg); float d = std::max(len(q - camPos), 0.6f);
            emitSprite(q, 0.02f + d * 0.0016f, T_GLOW, v3(1.0f, 0.78f, 0.4f), 0.5f * k, 1, -0.05f); }
    }
    tracers.erase(std::remove_if(tracers.begin(), tracers.end(), [](const Tracer& t) { return t.t <= 0; }), tracers.end());
    for (const Bullet& bl : bullets) {   // the visible round: a hot tip and a fading tracer that follows its arc
        int cnt = std::min(bl.nt, 16); V3 prev = bl.p;
        for (int k = 0; k <= cnt; k++) {
            V3 pt = k == 0 ? bl.p : bl.tr[(bl.nt - k) & 15]; float fade = 1.0f - (float)k / (cnt + 1);
            for (int m = 0; m < (k ? 3 : 1); m++) {
                V3 q = k ? prev + (pt - prev) * ((m + 1) / 3.0f) : pt; float d = std::max(len(q - camPos), 0.5f);
                float sz = (0.003f + d * 0.0009f) * (k ? 0.5f + 0.5f * fade : 1.3f);
                emitSprite(q, sz, T_GLOW, v3(1.0f, 0.75f + 0.2f * fade, 0.35f + 0.5f * fade * fade) * (0.6f + fade), 0.35f + 0.65f * fade * fade, 1, -0.06f);
            }
            prev = pt;
        }
    }
    if (len(campfire - camPos) < 45 && sphereVis(campfire, 1.5f, 1e9f)) {   // flames
        float fl = campLight >= 0 ? lights[campLight].flick : 1;
        for (int k = 0; k < 5; k++) {
            float ph = tNow * (3.1f + k * 0.7f) + k * 1.7f, h = 0.12f + 0.09f * k + 0.05f * sinf(ph);
            V3 p = campfire + v3(0.08f * sinf(ph * 1.3f + k), h, 0.08f * cosf(ph * 0.9f + k * 2));
            emitSprite(p, (0.22f - 0.03f * k) * (0.8f + 0.3f * fl), T_GLOW, v3(1.0f, 0.55f - 0.06f * k, 0.18f) * fl, 0.9f - 0.12f * k, 1, -0.1f, ph);
        }
        emitSprite(campfire + v3(0, 0.1f, 0), 0.12f, T_GLOW, v3(1, 0.85f, 0.5f), 0.9f, 1, -0.12f);
        if (frand() < 0.15f) spawnParticle(0, campfire + v3(frand2() * 0.15f, 0.25f, frand2() * 0.15f), v3(frand2() * 0.3f, 1.2f + frand(), frand2() * 0.3f), 1.2f, 0.008f, v3(1, 0.5f, 0.15f));
    }
    for (int i = 0; i < 18; i++) {
        const Mist& m = mist[i]; float fk = forestness(m.p.x, m.p.z) * 0.8f;
        V3 lc = lightAt(m.p, norm(camPos - m.p), true); float d = len(m.p - camPos);
        float a = 0.09f * fk * smooth(1.5f, 4.0f, d) * (1 - smooth(11, 16, d));
        if (a < 0.005f) continue;
        emitSprite(m.p, m.s, T_SMOKE, lc * 1.6f + FOGC * 3.0f, a, 0, 0.5f, m.ph * 0.05f + i);
    }
    drawMission();
    { DT0 sortScale = 90.0f; sortOff = 5.0f; sortFlush(L0); sortScale = 150.0f; flushList(L1);
    sortFlush(L2); DT1(5) }
}

// ===================================================================
//  16. MORE SOUNDS: guns, zombies
// ===================================================================
static std::vector<float> voiceSynth(float dur, float f0a, float f0b, float F1a, float F1b, float F2a, float F2b, float noise, float rough) {
    std::vector<float> s((size_t)(dur * SR)); float ph = 0, y1 = 0, y2 = 0, z1 = 0, z2 = 0;
    for (size_t i = 0; i < s.size(); i++) {
        float t = i / (float)SR, k = t / dur;
        float f0 = lerpf(f0a, f0b, k) * (1 + rough * 0.08f * sinf(t * 37) + rough * 0.05f * wn());
        ph += f0 / SR; if (ph > 1) ph -= 1;
        float x = (ph * 2 - 1) * (1 - noise) + wn() * noise;
        float w1 = 2 * PI * lerpf(F1a, F1b, k) / SR, w2 = 2 * PI * lerpf(F2a, F2b, k) / SR, r = 0.985f;
        float a = 2 * r * cosf(w1) * y1 - r * r * y2 + x; y2 = y1; y1 = a;
        float b = 2 * r * cosf(w2) * z1 - r * r * z2 + x; z2 = z1; z1 = b;
        float env = smooth(0, 0.08f, t) * (1 - smooth(dur * 0.6f, dur, t)) * (0.75f + 0.25f * sinf(t * (6 + rough * 9)));
        s[i] = (a * 0.6f + b * 0.4f) * env;
    }
    normalise(s, 0.6f); return s;
}
static std::vector<float> gunshot(float dur, float crackAmt, float bodyCut, float bodyDecay, float boomHz, float boomDecay, float tailDecay, float tailAmt) {
    std::vector<float> s((size_t)(dur * SR)); float l1 = 0, l2 = 0, l3 = 0;
    for (size_t i = 0; i < s.size(); i++) {
        float t = i / (float)SR, n = wn();
        l1 += (n - l1) * bodyCut; l2 += (n - l2) * 0.04f; l3 += (l2 - l3) * 0.2f;
        s[i] = n * expf(-t * 160) * crackAmt + l1 * expf(-t * bodyDecay) * 2.4f + sinf(2 * PI * (boomHz - 10 * t) * t) * expf(-t * boomDecay) * 1.1f + l3 * expf(-t * tailDecay) * tailAmt;
    }
    int D[3] = {(int)(0.031f * SR), (int)(0.047f * SR), (int)(0.083f * SR)};
    for (int k = 0; k < 3; k++) for (size_t i = D[k]; i < s.size(); i++) s[i] += s[i - D[k]] * 0.27f;
    normalise(s, 0.97f); return s;
}
static void buildSounds2() {
    snd[S_M4] = gunshot(0.75f, 1.6f, 0.3f, 30, 85, 22, 4.5f, 1.4f);
    snd[S_SG] = gunshot(1.6f, 1.0f, 0.09f, 11, 45, 7, 2.6f, 2.6f);
    snd[S_SNIPER] = gunshot(2.4f, 1.8f, 0.12f, 9, 36, 4.5f, 1.6f, 3.2f);
    snd[S_G18] = gunshot(0.55f, 1.9f, 0.4f, 38, 110, 28, 5.5f, 1.0f);
    snd[S_DE] = gunshot(1.9f, 1.4f, 0.14f, 13, 50, 7, 2.2f, 2.8f);
    snd[S_PT92] = gunshot(0.7f, 1.8f, 0.3f, 30, 95, 24, 4.6f, 1.25f);
    snd[S_SW] = gunshot(1.5f, 1.25f, 0.22f, 16, 55, 8, 2.6f, 2.4f);
    snd[S_M24] = gunshot(2.1f, 2.0f, 0.18f, 11, 42, 5.5f, 1.8f, 2.9f);
    { std::vector<float> s; std::vector<float> sl((size_t)(0.07f * SR)); float lp = 0;
      for (size_t i = 0; i < sl.size(); i++) { lp += (wn() - lp) * 0.3f; sl[i] = lp * (1 - (float)i / sl.size()) * 0.6f; }
      addAt(s, metalClick(0.04f, 2300, 3600, 150, 0.7f), 0, 0.8f); addAt(s, sl, 0.01f, 1); addAt(s, metalClick(0.07f, 1500, 2500, 75, 1.0f), 0.075f, 1.3f);
      normalise(s, 0.65f); snd[S_SLIDE] = s; }
    { std::vector<float> s; addAt(s, metalClick(0.06f, 1300, 2100, 75, 0.9f), 0, 1); addAt(s, metalClick(0.07f, 1150, 1900, 70, 0.9f), 0.17f, 1.1f); normalise(s, 0.6f); snd[S_PUMP] = s; }
    { std::vector<float> s; addAt(s, metalClick(0.04f, 2400, 3500, 140, 0.6f), 0, 0.8f);
      std::vector<float> sl((size_t)(0.14f * SR)); float lp = 0; for (size_t i = 0; i < sl.size(); i++) { lp += (wn() - lp) * 0.25f; sl[i] = lp * sinf(PI * i / sl.size()) * 0.6f; }
      addAt(s, sl, 0.15f, 1); addAt(s, sl, 0.45f, 1); addAt(s, metalClick(0.05f, 1800, 2900, 110, 0.8f), 0.62f, 1); addAt(s, metalClick(0.04f, 2600, 3900, 150, 0.5f), 0.76f, 0.8f);
      normalise(s, 0.55f); snd[S_BOLT] = s; }
    { std::vector<float> s; addAt(s, metalClick(0.04f, 2600, 3800, 160, 0.6f), 0, 1); std::vector<float> sl((size_t)(0.12f * SR)); float lp = 0;
      for (size_t i = 0; i < sl.size(); i++) { lp += (wn() - lp) * 0.2f; sl[i] = lp * (1 - (float)i / sl.size()) * 0.5f; } addAt(s, sl, 0.03f, 1); normalise(s, 0.45f); snd[S_MAGOUT] = s; }
    { std::vector<float> s; std::vector<float> sl((size_t)(0.1f * SR)); float lp = 0;
      for (size_t i = 0; i < sl.size(); i++) { lp += (wn() - lp) * 0.2f; sl[i] = lp * ((float)i / sl.size()) * 0.5f; }
      addAt(s, sl, 0, 1); addAt(s, metalClick(0.07f, 1400, 2300, 80, 1.0f), 0.1f, 1.3f); normalise(s, 0.6f); snd[S_MAGIN] = s; }
    { std::vector<float> s; std::vector<float> sl((size_t)(0.12f * SR)); float lp = 0;
      for (size_t i = 0; i < sl.size(); i++) { lp += (wn() - lp) * 0.35f; sl[i] = lp * 0.6f; }
      addAt(s, sl, 0, 1); addAt(s, metalClick(0.08f, 1600, 2700, 70, 1.0f), 0.14f, 1.3f); normalise(s, 0.6f); snd[S_CHARGE] = s; }
    { std::vector<float> s; addAt(s, metalClick(0.05f, 900, 1700, 90, 0.8f), 0, 1); addAt(s, metalClick(0.04f, 2100, 3000, 140, 0.5f), 0.05f, 0.6f); normalise(s, 0.45f); snd[S_SHELLIN] = s; }
    { std::vector<float> s((size_t)(0.35f * SR)); float lp = 0; for (size_t i = 0; i < s.size(); i++) { float t = i / (float)SR; lp += (wn() - lp) * 0.3f; s[i] = lp * expf(-t * 8) * (0.6f + 0.4f * sinf(t * 70)); }
      addAt(s, metalClick(0.04f, 2200, 3400, 160, 0.5f), 0.2f, 0.7f); normalise(s, 0.35f); snd[S_SWAP] = s; }
    snd[S_GROAN1] = voiceSynth(1.4f, 82, 66, 560, 430, 1100, 880, 0.35f, 1.0f);
    snd[S_GROAN2] = voiceSynth(1.0f, 112, 92, 650, 480, 1300, 980, 0.3f, 1.4f);
    snd[S_SCREAM] = voiceSynth(0.8f, 240, 330, 780, 900, 1500, 1900, 0.55f, 2.0f);
    snd[S_ZDIE] = voiceSynth(1.1f, 95, 45, 520, 350, 1000, 700, 0.45f, 2.2f);
    { std::vector<float> s = voiceSynth(0.32f, 135, 100, 620, 560, 1250, 1150, 0.25f, 0.6f); std::vector<float> th((size_t)(0.2f * SR)); float lp = 0;
      for (size_t i = 0; i < th.size(); i++) { lp += (wn() - lp) * 0.05f; th[i] = lp * expf(-(float)i / SR * 25) * 3; } addAt(s, th, 0, 0.8f); normalise(s, 0.6f); snd[S_HURT] = s; }
    { std::vector<float> s((size_t)(0.3f * SR)); float lp = 0, bp = 0;
      for (size_t i = 0; i < s.size(); i++) { float t = i / (float)SR, n = wn(); lp += (n - lp) * 0.06f; bp += (n - bp) * 0.25f; s[i] = lp * expf(-t * 28) * 2.5f + (bp - lp) * expf(-t * 18) * 0.8f; }
      normalise(s, 0.6f); snd[S_FLESH] = s; }
    { std::vector<float> s((size_t)(0.45f * SR)); float lp = 0;
      for (size_t i = 0; i < s.size(); i++) { float t = i / (float)SR, n = wn(); lp += (n - lp) * 0.2f; s[i] = lp * expf(-t * 12) * (0.7f + 0.3f * sinf(t * 120)); }
      addAt(s, snd[S_FLESH], 0, 1); normalise(s, 0.75f); snd[S_HEADSHOT] = s; }
    { std::vector<float> s((size_t)(0.9f * SR)); float lp = 0;
      for (size_t i = 0; i < s.size(); i++) { float t = i / (float)SR; lp += (wn() - lp) * 0.06f; s[i] = lp * expf(-t * 9) * 3 + (wn() > 0.97f ? wn() * expf(-t * 4) : 0); }
      for (int k = 0; k < 5; k++) addAt(s, metalClick(0.15f, 3500 + k * 900, 5200 + k * 700, 30, 0.4f), 0.02f + k * 0.07f, 0.4f);
      normalise(s, 0.7f); snd[S_BREAK] = s; }
    // range steel: ringing plates with inharmonic partials
    for (int k = 0; k < 2; k++) {
        float f0 = k ? 290.0f : 430.0f; std::vector<float> s((size_t)(2.4f * SR));
        const float pr[5] = {1.0f, 2.32f, 4.25f, 6.63f, 9.4f}, dc[5] = {1.6f, 2.6f, 4.0f, 6.5f, 10}, am[5] = {1.0f, 0.7f, 0.45f, 0.3f, 0.15f};
        for (size_t i = 0; i < s.size(); i++) { float t = i / (float)SR, v = 0;
            for (int j = 0; j < 5; j++) v += sinf(2 * PI * f0 * pr[j] * t * (1 + 0.002f * sinf(t * 5))) * expf(-t * dc[j]) * am[j];
            s[i] = v + wn() * expf(-t * 90) * 1.5f; }
        normalise(s, 0.9f); snd[k ? S_GONG2 : S_GONG] = s;
    }
    { std::vector<float> s((size_t)(0.12f * SR)); float lp = 0;
      for (size_t i = 0; i < s.size(); i++) { float t = i / (float)SR, n = wn(); lp += (n - lp) * 0.5f; s[i] = (n - lp) * expf(-t * 60) * 1.5f + lp * expf(-t * 30) * 0.5f; }
      normalise(s, 0.5f); snd[S_PAPER] = s; }
    { std::vector<float> s((size_t)(0.45f * SR));
      for (size_t i = 0; i < s.size(); i++) { float t = i / (float)SR;
          s[i] = (sinf(2 * PI * 1850 * t) * 0.6f + sinf(2 * PI * 3170 * t) * 0.4f + sinf(2 * PI * 5230 * t) * 0.3f) * expf(-t * 22) + wn() * expf(-t * 70) * 0.8f; }
      normalise(s, 0.6f); snd[S_CAN] = s; }
    { std::vector<float> s((size_t)(1.0f * SR)); float lp = 0;
      for (size_t i = 0; i < s.size(); i++) { float t = i / (float)SR; lp += (wn() - lp) * 0.05f;
          s[i] = (sinf(2 * PI * 640 * t) + 0.6f * sinf(2 * PI * 1530 * t) + 0.4f * sinf(2 * PI * 2710 * t)) * expf(-t * 6) + lp * expf(-t * 18) * 2.5f; }
      normalise(s, 0.85f); snd[S_POPPER] = s; }
    { std::vector<float> s; addAt(s, metalClick(0.03f, 2600, 3900, 300, 0.5f), 0, 1);
      std::vector<float> bp((size_t)(0.09f * SR)); for (size_t i = 0; i < bp.size(); i++) { float t = i / (float)SR; bp[i] = sinf(2 * PI * 1180 * t) * sinf(PI * t / 0.09f) * 0.5f; }
      addAt(s, bp, 0.03f, 1); normalise(s, 0.4f); snd[S_BUTTON] = s; }
    { std::vector<float> s;   // owl: hoo ... hoo-hoo
      const float st[3] = {0, 0.55f, 0.8f}, du[3] = {0.42f, 0.2f, 0.36f};
      for (int k = 0; k < 3; k++) { std::vector<float> h((size_t)(du[k] * SR)); float ph = 0;
          for (size_t i = 0; i < h.size(); i++) { float t = i / (float)SR, f = 395 - 30 * t / du[k] + 6 * sinf(t * 40); ph += f / SR;
              h[i] = (sinf(2 * PI * ph) + 0.15f * sinf(4 * PI * ph) + wn() * 0.03f) * sinf(PI * t / du[k]); }
          addAt(s, h, st[k], 1); }
      normalise(s, 0.5f); snd[S_OWL] = s; }
}


// ===================================================================
//  16b. SUPPLY RUN - carry the crate from one end of the map to the other (no rush, no shooting needed)
// ===================================================================
static float d2D(V3 a, V3 b) { return sqrtf(sq(a.x - b.x) + sq(a.z - b.z)); }
static V3 mDst() { return mEnd[mFlip ? 0 : 1]; }
static bool missionNearSrc() { return mStage == 0 && !dead && d2D(player, mCrate) < 4.0f; }
static bool missionUse() {
    if (!missionNearSrc()) return false;
    mStage = 1; mTime = 0; mCargo = mLost ? 0.6f : 1.0f; mLost = false;
    V3 a = mCrate, b = mDst(); V3 dl = v3(b.x - a.x, 0, b.z - a.z); float L = len(dl); V3 pr = v3(-dl.z, 0, dl.x) * (1.0f / std::max(L, 1.0f));
    for (int i = 0; i < 3; i++) { float t = 0.25f * (i + 1); float off = (hash2(i, mTrips, 951) - 0.5f) * 60.0f; V3 p = a + dl * t + pr * off; p.x = clampf(p.x, MX0 + 20, MX1 - 20); p.z = clampf(p.z, MZ0 + 20, MZ1 - 20); p.y = terrainH(p.x, p.z); mRelayP[i] = p; mRelayDone[i] = false; }
    showMsg("SUPPLIES LOADED. WALK IT TO THE OUTPOST. NO NEED TO FIGHT."); play(S_SWAP, 0.9f); play(S_CHARGE, 0.5f);
    return true;
}
static void updateMission(float dt) {
    if (dead || settingsOpen) return;
    if (mStage != 1) return;
    mTime += dt;
    if (sprinting) mCargo -= 0.004f * dt;   // running with a heavy load shakes the cargo
    for (int r = 0; r < 3; r++) if (!mRelayDone[r] && d2D(player, mRelayP[r]) < 6.0f) {
        mRelayDone[r] = true; mCargo = std::min(1.0f, mCargo + 0.4f); hp = std::min(100.0f, hp + 35.0f); stress = std::max(0.0f, stress - 0.5f); showMsg("RELAY POST. CARGO RECHECKED, YOU CAN BREATHE."); play(S_SWAP, 0.6f);
    }
    if (mCargo <= 0) { mCargo = 0; mStage = 0; mLost = true; mCrate = player; mCrate.y = terrainH(mCrate.x, mCrate.z); showMsg("CARGO DESTROYED. SALVAGE WHAT IS LEFT."); return; }
    V3 d = mDst();
    if (d2D(player, d) < 5.0f) {
        int pct = (int)(mCargo * 100 + 0.5f), mm = (int)mTime / 60, ss = (int)mTime % 60; char b[64];
        snprintf(b, sizeof b, "DELIVERED  CARGO %d%%  TIME %d:%02d", pct, mm, ss); showMsg(b);
        mTrips++; mStage = 0; mFlip = !mFlip; mCrate = d; mCrate.y = terrainH(d.x, d.z); hp = 100; play(S_CHARGE, 0.8f);
        for (int w = 0; w < W_COUNT; w++) if (ws[w].owned) ws[w].reserve = std::min(WD[w].maxRes, ws[w].reserve + WD[w].magSize);
    }
}
static void beaconAt(V3 p, V3 col, float k) {
    float d = len(p - camPos); if (d < 1.5f) return;
    for (int i = 0; i < 26; i++) {
        float y = p.y + 0.7f * powf((float)i, 1.45f); float sz = 0.6f + i * 0.1f + d * 0.0045f;
        emitSprite(v3(p.x, y, p.z), sz, T_GLOW, col * (0.42f * k * (1.0f - i / 28.0f)), 1, 1, 0.0f);
    }
}
static void groundRing(V3 p, float r, V3 col) {
    for (int i = 0; i < 18; i++) { float a = i * (2 * PI / 18) + tNow * 0.2f; float x = p.x + cosf(a) * r, z = p.z + sinf(a) * r;
        emitSprite(v3(x, terrainH(x, z) + 0.25f, z), 0.5f, T_GLOW, col * (0.5f + 0.2f * sinf(tNow * 2 + i)), 1, 1, 0.0f); }
}
static void drawMission() {
    // dust motes floating in the low sun (cheap volumetric feel)
    {
        const V3 sunH = norm(v3(MOONDIR.x, 0, MOONDIR.z)); float sa = std::max(0.0f, camF.x * sunH.x + camF.z * sunH.z);
        for (int i = 0; i < 44; i++) {
            float h1 = hash2(i, 1, 971), h2 = hash2(i, 2, 972), h3 = hash2(i, 3, 973), h4 = hash2(i, 4, 974);
            auto wr = [](float v) { return v - 14.0f * floorf(v / 14.0f + 0.5f); };
            float rx = wr(h1 * 14 + tNow * 0.35f - camPos.x), rz = wr(h3 * 14 + tNow * 0.12f - camPos.z); float ry = 0.1f + h2 * 4.0f + 0.15f * sinf(tNow * 0.7f + i);
            V3 p = camPos + v3(rx, ry - 1.5f, rz); float tw = 0.5f + 0.5f * sinf(tNow * (0.8f + h4) + i * 7.0f);
            float al = (0.12f + 0.55f * sa * sa) * tw; if (al < 0.03f) continue;
            emitSprite(p, 0.018f + 0.022f * h4, T_GLOW, v3(1.0f, 0.78f, 0.45f), al, 1, -0.02f);
        }
    }
    if (mStage == 0) {
        V3 c = mCrate; float d = d2D(camPos, c);
        beaconAt(c, v3(1.0f, 0.62f, 0.22f), 1.0f);
        if (d < 160) {
            groundRing(c, 2.6f, v3(1.0f, 0.65f, 0.25f));
            float y = terrainH(c.x, c.z);
            V3 ax = v3(cosf(0.4f), 0, sinf(0.4f)), az = v3(-sinf(0.4f), 0, cosf(0.4f));
            emitOBoxDyn(v3(c.x, y + 0.6f, c.z), ax, v3(0, 1, 0), az, 0.8f, 0.6f, 0.55f, T_WOOD, T_WOOD, v3(0.9f, 0.85f, 0.7f), -0.02f);
            emitOBoxDyn(v3(c.x + ax.x * 1.6f, y + 0.45f, c.z + ax.z * 1.6f), ax, v3(0, 1, 0), az, 0.55f, 0.45f, 0.55f, T_SHEET, T_SHEET, v3(0.55f, 0.65f, 0.45f), -0.02f);
            emitOBoxDyn(v3(c.x + 0.05f, y + 1.48f, c.z), ax, v3(0, 1, 0), az, 0.5f, 0.28f, 0.4f, T_SHEET, T_SHEET, v3(0.6f, 0.6f, 0.5f), -0.03f);
        }
    } else {
        V3 e = mDst(); float d = d2D(camPos, e);
        beaconAt(e, v3(1.0f, 0.9f, 0.5f), 1.2f);
        if (d < 180) {
            groundRing(e, 5.0f, v3(1.0f, 0.85f, 0.4f));
            float y = std::max(std::max(terrainH(e.x, e.z), terrainH(e.x + 2, e.z + 2)), std::max(terrainH(e.x - 2, e.z - 2), std::max(terrainH(e.x + 2, e.z - 2), terrainH(e.x - 2, e.z + 2))));
            V3 ax = v3(1, 0, 0), az = v3(0, 0, 1);
            emitOBoxDyn(v3(e.x, y + 0.08f, e.z), ax, v3(0, 1, 0), az, 2.4f, 0.1f, 2.4f, T_CONCRETE, T_CONCRETE, v3(0.8f, 0.78f, 0.74f), -0.02f);
            for (int k = 0; k < 4; k++) { float px = (k & 1 ? 2.1f : -2.1f), pz = (k & 2 ? 2.1f : -2.1f);
                emitOBoxDyn(v3(e.x + px, y + 1.2f, e.z + pz), ax, v3(0, 1, 0), az, 0.13f, 1.2f, 0.13f, T_SHEET, T_SHEET, v3(0.5f, 0.52f, 0.5f), -0.02f);
                emitSprite(v3(e.x + px, y + 2.5f, e.z + pz), 0.35f, T_GLOW, v3(1.0f, 0.75f, 0.35f), 0.8f + 0.2f * sinf(tNow * 3 + k), 1, -0.03f); }
            emitOBoxDyn(v3(e.x, y + 0.55f, e.z), ax, v3(0, 1, 0), az, 0.8f, 0.45f, 0.8f, T_SHEET, T_SHEET, v3(0.5f, 0.6f, 0.45f), -0.03f);
        }
        for (int r = 0; r < 3; r++) if (!mRelayDone[r]) {
            V3 p = mRelayP[r]; beaconAt(p, v3(0.35f, 0.9f, 1.0f), 0.8f);
            if (d2D(camPos, p) < 120) { groundRing(p, 3.2f, v3(0.4f, 0.9f, 1.0f)); emitOBoxDyn(v3(p.x, p.y + 0.9f, p.z), v3(1, 0, 0), v3(0, 1, 0), v3(0, 0, 1), 0.15f, 0.9f, 0.15f, T_SHEET, T_SHEET, v3(0.45f, 0.55f, 0.6f), -0.02f);
                emitSprite(v3(p.x, p.y + 1.95f, p.z), 0.3f, T_GLOW, v3(0.4f, 0.9f, 1.0f), 1, 1, -0.03f); }
        }
    }
}
static void updateStress(float dt) {
    if (dead) { stress = std::max(0.0f, stress - dt * 0.2f); return; }
    int near8 = 0, near3 = 0; float nearest = 1e9f;
    for (const Zombie& z : zombies) {
        if (z.state == 2) continue; float d = d2D(z.p, player);
        if (z.soldier || z.sniper) { if (d < nearest && d < 60) nearest = d; continue; }
        nearest = std::min(nearest, d); if (d < 8) near8++; if (d < 3) near3++;
    }
    stress += dt * (0.035f * std::min(near8, 6) + 0.1f * std::min(near3, 3));
    if (nearest > 22) stress -= dt * 0.07f; else if (nearest > 10) stress -= dt * 0.025f;
    if (mStage == 1 && !sprinting) stress -= dt * 0.01f;
    stress = clampf(stress, 0.0f, 1.0f);
    heartPh += dt * (1.0f + stress * 2.6f); if (heartPh > 1.0f) { heartPh -= 1.0f; if (stress > 0.5f) play(S_STEP1, 0.18f + 0.3f * stress, -0.6f); }
}
static void drawMissionHUD(float u) {
    V3 tgt = mStage == 0 ? mCrate : mDst(); float dist = d2D(player, tgt); char b[96];
    if (mStage == 0) snprintf(b, sizeof b, "%s  %d M", mLost ? "SALVAGE THE CARGO" : "COLLECT SUPPLIES AT THE DEPOT", (int)dist);
    else snprintf(b, sizeof b, "DELIVER TO THE %s  %d M", mFlip ? "HOME DEPOT" : "FAR OUTPOST", (int)dist);
    drawText(b, W * 0.5f, 60 * u, 2.6f * u, 255, 215, 140, 230, 1);
    if (mStage == 1) {
        float bw = 300 * u, bx = W * 0.5f - bw * 0.5f, by = 84 * u;
        fillRect(bx, by, bw, 8 * u, 0, 0, 0, 140);
        fillRect(bx, by, bw * mCargo, 8 * u, (Uint8)(mCargo < 0.35f ? 230 : 220), (Uint8)(mCargo < 0.35f ? 80 : 190), (Uint8)(mCargo < 0.35f ? 50 : 110), 220);
        char c[32]; snprintf(c, sizeof c, "CARGO %d%%", (int)(mCargo * 100 + 0.5f)); drawText(c, W * 0.5f, 108 * u, 2.0f * u, 230, 220, 190, 200, 1);
    }
    if (mTrips > 0) { char c[32]; snprintf(c, sizeof c, "DELIVERIES %d", mTrips); drawText(c, W * 0.5f, 130 * u, 2.0f * u, 200, 200, 190, 170, 1); }
    // waypoint marker
    V3 v = toView(tgt + v3(0, 4, 0)); float sx, sy; bool edge = false;
    if (v.z > 0.3f) { sx = W * 0.5f + v.x * FOC / v.z; sy = H * 0.5f - v.y * FOC / v.z; } else { sx = W * 0.5f - v.x * 1000; sy = H * 0.5f; edge = true; }
    float mxg = 70 * u, myg = 150 * u; if (sx < mxg || sx > W - mxg || sy < myg || sy > H - myg) edge = true;
    sx = clampf(sx, mxg, W - mxg); sy = clampf(sy, myg, H - myg);
    float rr = (edge ? 12 : 16) * u; ringCircle(sx, sy, rr, 2.5f * u, 255, 215, 140, 230); fillCircle(sx, sy, rr * 0.3f, 255, 225, 160, 230);
    char c[16]; snprintf(c, sizeof c, "%dM", (int)dist); drawText(c, sx, sy + rr + 14 * u, 2.0f * u, 255, 225, 170, 220, 1);
}

// ===================================================================
//  17. GAME START / RESET
// ===================================================================
static void resetGame() {
    resetWeapons();
    player = v3(10.0f, 0, 6.4f); pvel = v3(0, 0, 0); yaw = 0; pitch = 0;
    hp = 100; dead = false; deadT = 0; hurtFlash = 0;
    squadT = 40; stress = 0; zombies.clear(); casings.clear(); mags.clear(); parts.clear(); dsnds.clear();
    kills = 0; hordeOn = false; hordeT = 3; herdT = 6; moverMode = 1; tracers.clear(); sniperWarnT = 0;
    resetTargets();
    while (pickups.size() > basePickups) pickups.pop_back();
    for (Pickup& p : pickups) { p.taken = false; p.p = p.home; p.v = v3(0, 0, 0); p.yaw = p.homeYaw; p.yawv = 0; if (p.type < 10) p.amount = AMMO_BOX[p.type]; }
    navPX = navPZ = -1;
    mEnd[0] = v3(60, 0, -30); mEnd[1] = v3(400, 0, 395); mStage = 0; mFlip = false; mCargo = 1; mTime = 0; mTrips = 0; mLost = false; mCrate = mEnd[0]; mCrate.y = terrainH(mCrate.x, mCrate.z);
    spawnHerd(100, 130);
    showMsg("SUPPLY RUN: TAKE THE CRATE AT THE DEPOT TO THE FAR OUTPOST.");
}

// ===================================================================
//  18. MAIN
// ===================================================================

int main(int argc, char* argv[]) {
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "1");
    SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_EVENTS);
    SDL_Window* win = SDL_CreateWindow("Range Prototype", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1280, 600, SDL_WINDOW_FULLSCREEN_DESKTOP);
    ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!ren) ren = SDL_CreateRenderer(win, -1, 0);
    SDL_GetRendererOutputSize(ren, &W, &H);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255); SDL_RenderClear(ren);
    drawText("BUILDING THE RANGE AND THE WOODS...", W / 2.0f, H / 2.0f, H / 200.0f, 200, 170, 120, 255, 1);
    SDL_RenderPresent(ren);

    buildAtlas();
    buildMap();
    buildBoxGrid();
    bakeLighting();
    initTerrain();
    bakeGround();
    finishObjects();
    initSky();
    buildGun();
    buildWeapons();
    buildNav();
    buildSounds();
    buildSounds2();
    basePickups = pickups.size();
    resetGame();

    SDL_AudioSpec want, have; SDL_zero(want);
    want.freq = SR; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = 1024; want.callback = audioCB;
    audioDev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (audioDev) SDL_PauseAudioDevice(audioDev, 0);

    float ambT = 6 + frand() * 8;
    Uint64 pfreq = SDL_GetPerformanceFrequency(), lastPC = SDL_GetPerformanceCounter();
    bool capOn = FPS_CAP > 0;   // hard 60 fps limit on every screen (90/120/144 Hz included)
    int fpsFrames = 0; float fpsAcc = 0, fpsShow = 0, msAcc = 0, msShow = 0;
    bool running = true;
    float keyLookX = 0, keyLookY = 0;
    bool keys[8] = {false};
    float yawT = yaw, pitchT = pitch;   // where your thumb wants to look (camera eases toward it)
    time_t startClock = time(nullptr);

    (void)argc; (void)argv;
    ctlLoad();
#ifdef TESTSET
    settingsOpen = true; selItem = B_FIRE;
#endif

    while (running) {
        Uint64 framePC = SDL_GetPerformanceCounter();
        float dt = (float)std::min((double)(framePC - lastPC) / (double)pfreq, 0.05); lastPC = framePC;
        fpsFrames++; fpsAcc += dt; if (fpsAcc >= 0.5f) { fpsShow = fpsFrames / fpsAcc; msShow = msAcc / fpsFrames * 1000; fpsFrames = 0; fpsAcc = 0; msAcc = 0; }
        if (settingsOpen) dt = 1e-4f;   // the game holds still while you edit the controls
        tNow += dt;
        int ow = W, oh = H;
        SDL_GetRendererOutputSize(ren, &W, &H);
        if (W != ow || H != oh || btns[0].r == 0) layoutButtons();

        // ---------- INPUT ----------
        float lookDX = 0, lookDY = 0;
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) running = false;
            else if (e.type == SDL_RENDER_TARGETS_RESET || e.type == SDL_RENDER_DEVICE_RESET) mbAccValid = false;
            else if (e.type == SDL_KEYDOWN || e.type == SDL_KEYUP) {
                bool dn = e.type == SDL_KEYDOWN; SDL_Keycode k = e.key.keysym.sym;
                if (k == SDLK_AC_BACK || k == SDLK_ESCAPE) { if (dn && settingsOpen) { settingsOpen = false; selItem = -1; ctlSave(); } else if (dn) running = false; }
                if (k == SDLK_w) keys[0] = dn; if (k == SDLK_s) keys[1] = dn; if (k == SDLK_a) keys[2] = dn; if (k == SDLK_d) keys[3] = dn;
                if (k == SDLK_LEFT) keyLookX = dn ? -1.0f : 0.0f; if (k == SDLK_RIGHT) keyLookX = dn ? 1.0f : 0.0f;
                if (k == SDLK_UP) keyLookY = dn ? 1.0f : 0.0f; if (k == SDLK_DOWN) keyLookY = dn ? -1.0f : 0.0f;
                if (k == SDLK_SPACE) { gun.fireHeld = dn; if (dn && !e.key.repeat) fireWeapon(); }
                if (dn && !e.key.repeat) {
                    if (dead && deadT > 1.5f) resetGame();
                    if (k == SDLK_r) startReload(); if (k == SDLK_e) doUse(); if (k == SDLK_q) cycleWeapon();
                    if (k == SDLK_z) gun.aiming = !gun.aiming;
                    if (k == SDLK_i && !busy()) { gun.inspecting = !gun.inspecting; gun.inspIdle = 0; gun.aiming = false; }
                    if (k == SDLK_f) { flashOn = !flashOn; play(S_FLASH, 0.6f); }
                    if (k == SDLK_LSHIFT) runOn = !runOn && stamina > 0.15f;
                }
            } else if (e.type == SDL_FINGERDOWN) {
                float x = e.tfinger.x * W, y = e.tfinger.y * H;
                if (dead) { if (deadT > 1.5f) resetGame(); continue; }
                if (settingsOpen) {
                    int sl = -1; for (int i = 0; i < 10; i++) if (!touches[i].on) { sl = i; break; }
                    if (sl < 0) continue;
                    Touch& t = touches[sl]; t.on = true; t.id = e.tfinger.fingerId; t.x = t.ox = x; t.y = t.oy = y; t.btn = -1; t.role = 5;
                    float u = uiScale, pw = 200 * u, ph = 66 * u, py = 80 * u; int hit = -1;
                    for (int k = 0; k < 4; k++) { float cx = W * 0.5f + (k - 1.5f) * (pw + 14 * u); if (fabsf(x - cx) < pw * 0.5f && fabsf(y - py) < ph * 0.5f) hit = k; }
                    if (hit >= 0) {
                        if (hit < 2) { if (selItem >= 0) { ctlPin(selItem); ctlS[selItem] = clampf(ctlS[selItem] + (hit ? 0.1f : -0.1f), 0.5f, 2.0f); layoutButtons(); ctlSave(); } }
                        else if (hit == 2) { ctlReset(); layoutButtons(); ctlSave(); selItem = -1; }
                        else { settingsOpen = false; selItem = -1; ctlSave(); }
                    } else {
                        int best = -1; float bd = 1e9f;
                        for (int b = 0; b < B_COUNT; b++) { float d = sqrtf(sq(x - btns[b].x) + sq(y - btns[b].y)); if (d < btns[b].r * 1.1f && d < bd) { best = b; bd = d; } }
                        if (best < 0 && sq(x - stickBX) + sq(y - stickBY) < sq(stickR)) best = B_COUNT;
                        if (best >= 0) { selItem = best; t.role = 4; t.btn = best; ctlPin(best); }
                    }
                    continue;
                }
                if (sq(x - (W - 70 * uiScale)) + sq(y - 150 * uiScale) < sq(48 * uiScale)) {   // settings button
                    settingsOpen = true; selItem = -1; gun.fireHeld = false; stickOn = false; for (int i = 0; i < 10; i++) touches[i].on = false; continue;
                }
                int slot = -1; for (int i = 0; i < 10; i++) if (!touches[i].on) { slot = i; break; }
                if (slot < 0) continue;
                Touch& t = touches[slot]; t.on = true; t.id = e.tfinger.fingerId; t.x = t.ox = x; t.y = t.oy = y; t.btn = -1; t.role = 2;
                for (int b = 0; b < B_COUNT; b++) if (sq(x - btns[b].x) + sq(y - btns[b].y) < sq(btns[b].r * 1.12f)) { t.role = 3; t.btn = b; }
                if (t.role == 3) {
                    btns[t.btn].press = 1;
                    switch (t.btn) {
                        case B_FIRE: gun.fireHeld = true; fireWeapon(); break;
                        case B_AIM: gun.aiming = !gun.aiming; if (gun.aiming) gun.inspecting = false; break;
                        case B_RELOAD: startReload(); break;
                        case B_USE: doUse(); break;
                        case B_SWAP: cycleWeapon(); break;
                        case B_INSPECT: if (!busy()) { gun.inspecting = !gun.inspecting; gun.inspIdle = 0; gun.aiming = false; } break;
                        case B_LIGHT: flashOn = !flashOn; play(S_FLASH, 0.6f); break;
                        case B_RUN: runOn = !runOn && stamina > 0.15f; if (runOn) { gun.aiming = false; gun.inspecting = false; } break;
                    }
                } else if ((x < W * 0.42f || sq(x - stickBX) + sq(y - stickBY) < sq(stickR * 1.3f)) && !stickOn) { t.role = 1; stickOn = true; stickOX = stickBX; stickOY = stickBY; stickCX = x; stickCY = y; }
            } else if (e.type == SDL_FINGERMOTION) {
                for (int i = 0; i < 10; i++) {
                    Touch& t = touches[i]; if (!t.on || t.id != e.tfinger.fingerId) continue;
                    float x = e.tfinger.x * W, y = e.tfinger.y * H, dx = x - t.x, dy = y - t.y; t.x = x; t.y = y;
                    if (t.role == 4 && t.btn >= 0) {
                        int q = t.btn;
                        if (q < B_COUNT) { btns[q].x = clampf(btns[q].x + dx, btns[q].r, W - btns[q].r); btns[q].y = clampf(btns[q].y + dy, btns[q].r, H - btns[q].r); ctlX[q] = btns[q].x / W; ctlY[q] = btns[q].y / H; }
                        else { stickBX = clampf(stickBX + dx, stickR, W - stickR); stickBY = clampf(stickBY + dy, stickR, H - stickR); ctlX[q] = stickBX / W; ctlY[q] = stickBY / H; }
                    }
                    else if (t.role == 5) { }
                    else if (t.role == 1) { stickCX = x; stickCY = y; }
                    else if (t.role == 2 || (t.role == 3 && (t.btn == B_FIRE || t.btn == B_AIM))) {
                        if (gun.inspecting) { gun.inspYaw += dx / W * INSPECT_SENS; gun.inspPitch = clampf(gun.inspPitch - dy / W * INSPECT_SENS, -1.4f, 1.4f); gun.inspIdle = 0; }
                        else { float sens = LOOK_SENS / (1 + (WD[curW].zoom - 1) * gun.ads.x); lookDX += dx / W * sens; lookDY += dy / W * sens; }
                    }
                }
            } else if (e.type == SDL_FINGERUP) {
                for (int i = 0; i < 10; i++) {
                    Touch& t = touches[i]; if (!t.on || t.id != e.tfinger.fingerId) continue;
                    if (t.role == 1) stickOn = false;
                    if (t.role == 4) ctlSave();
                    if (t.role == 3 && t.btn == B_FIRE) gun.fireHeld = false;
                    t.on = false;
                }
            }
        }
        lookDX += keyLookX * dt * 1.8f; lookDY -= keyLookY * dt * 1.3f;
        if (dead) { lookDX = lookDY = 0; }
        yawT += lookDX; pitchT = clampf(pitchT - lookDY, -1.35f, 1.35f);
        // recoil that you have to pull down
        yawT += lookYawKick; pitchT = clampf(pitchT + lookPitchKick, -1.35f, 1.35f); lookYawKick = 0; lookPitchKick = 0;
        float prevYaw = yaw;
        float ease = 1 - expf(-dt * 26);   // smooth, fluid aim
        yaw += (yawT - yaw) * ease; pitch += (pitchT - pitch) * ease;
        float turnRate = (yaw - prevYaw) / std::max(dt, 1e-3f);
        float pitchRate = (pitch - prevPitchMB) / std::max(dt, 1e-3f); prevPitchMB = pitch;

        // ---------- MOVE (with acceleration, so it feels weighty) ----------
        float mx = 0, mz = 0;
        if (stickOn) {
            float maxR = stickR; float dx = stickCX - stickOX, dy = stickCY - stickOY, d = sqrtf(dx * dx + dy * dy);
            if (d > maxR) { stickCX = stickOX + dx / d * maxR; stickCY = stickOY + dy / d * maxR; dx = stickCX - stickOX; dy = stickCY - stickOY; d = maxR; }
            stickX = dx / maxR; stickY = dy / maxR; mx = stickX; mz = -stickY;
        } else { stickX = stickY = 0; }
        if (keys[0]) mz += 1; if (keys[1]) mz -= 1; if (keys[2]) mx -= 1; if (keys[3]) mx += 1;
        if (dead) { mx = mz = 0; }
        float mag = std::min(1.0f, sqrtf(mx * mx + mz * mz));
        bool sprint = mag > 0.92f && mz > 0.5f && gun.ads.x < 0.3f && !busy();
        // RUN: a real sprint while stamina lasts (stops when you stand still, aim, shoot or reload)
        { static float stillT = 0; stillT = mag < 0.15f ? stillT + dt : 0; if (stillT > 0.4f || dead) runOn = false; }
        sprinting = runOn && mz > 0.3f && mag > 0.3f && gun.ads.x < 0.3f && gun.act != 1 && !gun.reloadState && stamina > 0;
        if (sprinting) { stamina = 1.0f; staminaCD = 0.0f; }   // unlimited sprint
        else { staminaCD = std::max(0.0f, staminaCD - dt); if (staminaCD <= 0) stamina = std::min(1.0f, stamina + dt / 5.0f); }
        float speed = (gun.inspecting ? 0.6f : 1.0f) * (sprinting ? SPRINT_SPEED : (sprint ? RUN_SPEED : WALK_SPEED)) * (mStage == 1 ? 0.9f : 1.0f) * lerpf(1.0f, 0.55f, gun.ads.x) * (WD[curW].pellets > 1 || isBolt(curW) ? 0.92f : 1.0f);
        V3 fw = v3(sinf(yaw), 0, cosf(yaw)), rt = v3(cosf(yaw), 0, -sinf(yaw));
        V3 wantV = v3(0, 0, 0);
        if (mag > 0.08f) { float l = std::max(1.0f, sqrtf(mx * mx + mz * mz)); wantV = (fw * (mz / l) + rt * (mx / l)) * (speed * std::min(1.0f, mag * 1.15f)); }
        pvel = pvel + (wantV - pvel) * std::min(1.0f, dt * (mag > 0.08f ? 9.0f : 12.0f));
        V3 before = player;
        player = player + pvel * dt;
        collidePlayer();
        float realSpeed = len(player - before) / std::max(dt, 1e-3f);
        moveAmt = lerpf(moveAmt, std::min(1.0f, realSpeed / RUN_SPEED * 1.4f) * (1 + 0.7f * gun.sprint.x), std::min(1.0f, dt * 8));
        if (realSpeed > 0.15f) {
            float prev = bobPh; bobPh += dt * (std::min(realSpeed, 3.2f) * 3.3f + 1.0f + gun.sprint.x * 3.0f);
            if (floorf(prev / PI) != floorf(bobPh / PI)) { int gm = groundMat(player.x, player.z); int s = gm == 2 ? S_STEP1 : (gm == 0 && frand() < 0.3f ? S_STEP3 : S_STEP2); play(s, (gm == 2 ? 0.3f : 0.22f) + 0.25f * std::min(1.0f, realSpeed / RUN_SPEED), frand2() * 0.15f); }
        }

        // ---------- CAMERA (chest-mounted bodycam) ----------
        camPitchV += (-camPitchKick * 120 - camPitchV * 14) * dt; camPitchKick += camPitchV * dt;
        shake = std::max(0.0f, shake - dt);
        float strafe = dot(pvel, rt) / RUN_SPEED;
        camRoll += (-strafe * 0.03f - clampf(turnRate, -4, 4) * 0.018f + sinf(bobPh) * 0.012f * moveAmt - camRoll) * std::min(1.0f, dt * 7);
        float scopeSway = (isScoped(curW) ? gun.ads.x : 0) * 1.0f;
        float st2 = stress * stress; float sp = pitch - 0.03f * gun.leftAway.x + st2 * (0.0045f * sinf(tNow * 13.7f) + 0.0025f * sinf(tNow * 23.1f)) + camPitchKick * 0.035f + shake * 0.03f * sinf(tNow * 70) + scopeSway * 0.004f * sinf(tNow * 1.1f);
        float sy = yaw + st2 * 0.004f * sinf(tNow * 11.3f + 1) + shake * 0.022f * sinf(tNow * 53) + scopeSway * 0.005f * sinf(tNow * 0.8f + 1);
        float deadDrop = dead ? smooth(0, 1.2f, deadT) : 0;
        camPos = v3(player.x + sinf(bobPh) * 0.022f * moveAmt * cosf(yaw), terrainH(player.x, player.z) + 1.66f - fabsf(cosf(bobPh)) * 0.035f * moveAmt - deadDrop * 1.2f, player.z - sinf(bobPh) * 0.022f * moveAmt * sinf(yaw));
        camF = v3(sinf(sy) * cosf(sp), sinf(sp), cosf(sy) * cosf(sp));
        V3 r0 = v3(cosf(sy), 0, -sinf(sy)), u0 = v3(-sinf(sy) * sinf(sp), cosf(sp), -cosf(sy) * sinf(sp));
        float rl = camRoll + deadDrop * 1.2f;
        camR = r0 * cosf(rl) + u0 * sinf(rl); camU = u0 * cosf(rl) - r0 * sinf(rl);
        flashPos = camPos + camR * 0.14f - camU * 0.3f; flashDir = norm(camF + camU * 0.03f - camR * 0.02f);
        float zoom = 1 + (WD[curW].zoom - 1) * smooth(0, 1, gun.ads.x);
        bool scoped = isScoped(curW) && gun.ads.x > 0.85f;
        if (isScoped(curW) && !scoped) zoom = 1 + 0.2f * gun.ads.x;
        FOC = (H * 0.5f) / tanf((FOV_DEG + 7.0f * gun.sprint.x) * 0.5f * PI / 180.0f) * zoom * (1.0f + gun.flash * 0.035f * (1 - gun.ads.x));

        // ---------- UPDATE ----------
        DTU0
        updateLights(dt); updateBullets(dt);
        updateDoors(dt);
        updateGun(dt, lookDX, lookDY);
        updateZombies(dt);
        updateMission(dt);
        updateStress(dt);
        updateRange(dt);
        updateFarSounds(dt);
        updatePhysics(dt);
        updateMist(dt);
        DTU1(0)
        if (dead) deadT += dt;
        else { regenT -= dt; if (regenT <= 0) hp = std::min(100.0f, hp + 9 * dt); }
        hurtFlash = std::max(0.0f, hurtFlash - dt * 1.6f);
        GRADE_SAT = 0.78f * (0.35f + 0.65f * smooth(10, 60, hp)) * (1.0f - 0.3f * stress);
        for (int b = 0; b < B_COUNT; b++) btns[b].press = std::max(0.0f, btns[b].press - dt * 4);
        msgT = std::max(0.0f, msgT - dt);
        ambT -= dt;   // the woods at night: owls, snapping branches, and things screaming far away
        if (ambT < 0) {
            float k = forestness(player.x, player.z); ambT = 7 + frand() * 12 - k * 4;
            float a = frand() * 2 * PI, d = 25 + frand() * 40; V3 ap = v3(player.x + sinf(a) * d, 2, player.z + cosf(a) * d);
            float r = frand();
            if (r < 0.4f) playFar(S_OWL, ap, 0.9f);
            else if (r < 0.7f) playFar(S_STEP3, v3(player.x + sinf(a) * 9, 0.5f, player.z + cosf(a) * 9), 1.6f);
            else playFar(frand() < 0.5f ? S_SCREAM : S_GROAN1, ap, 0.5f + k * 0.4f);
        }
        {
            int kind; int i = useTarget(kind); prompt[0] = 0;
            if (missionNearSrc()) snprintf(prompt, sizeof prompt, "PICK UP SUPPLIES");
            else            if (kind == 1) { const Pickup& p = pickups[i]; snprintf(prompt, sizeof prompt, p.type >= 10 ? "TAKE %s" : "%s AMMO", p.type >= 10 ? WD[p.type - 10].name : WD[p.type].ammo); }
            else if (kind == 3) { const char* mm[3] = {"OFF", "SLOW", "FAST"};
                switch (inters[i].act) { case ACT_AMMO: snprintf(prompt, sizeof prompt, "AMMO CRATE - REFILL ALL"); break; case ACT_RESET: snprintf(prompt, sizeof prompt, "RESET TARGETS"); break;
                    case ACT_MOVER: snprintf(prompt, sizeof prompt, "MOVING TARGET: %s", mm[moverMode]); break; case ACT_HORDE: snprintf(prompt, sizeof prompt, "HORDE: %s", hordeOn ? "ON" : "OFF"); break; } }
            else if (kind == 2) snprintf(prompt, sizeof prompt, "%s", doors[i].locked ? "FRONT DOOR" : (doors[i].open > 0.5f ? "CLOSE DOOR" : "OPEN DOOR"));
        }

        // ---------- DRAW ----------
        if (!mbTried) { mbTried = true;
            mbScene = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, W, H);
            mbAcc = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, W, H);
            mbOK = mbScene && mbAcc && SDL_SetRenderTarget(ren, NULL) == 0;
            if (mbOK) { SDL_SetTextureBlendMode(mbScene, SDL_BLENDMODE_BLEND); SDL_SetTextureBlendMode(mbAcc, SDL_BLENDMODE_NONE); } }
        {   // how smeared the picture is: fast turns, whipping the gun up or away, and every shot
            float swapMB = fabsf(gun.swap.v) * 0.05f + fabsf(gun.lower.v) * 0.03f + fabsf(gun.ads.v) * 0.035f + (gun.act == 3 ? 0.25f : 0.0f);
            float tgt = clampf(fabsf(turnRate) * 0.08f + fabsf(pitchRate) * 0.09f + swapMB + mbKick, 0, 0.8f);
            mbKick = std::max(0.0f, mbKick - dt * 5.0f);
            mbAmt = std::max(tgt, mbAmt * expf(-dt * 14)); }
        bool mbOn = mbOK && !dead;
        if (mbOn) SDL_SetRenderTarget(ren, mbScene);
        SDL_SetRenderDrawColor(ren, 2, 2, 4, 255);
        SDL_RenderClear(ren);
        gFrameNo++;
        { DTU0 updateProbe(camPos + camF * 0.3f - camU * 0.1f, 32); updateFlashShadow(); DTU1(0) }
        { DT0 drawWorld(); DT1(1) }
        if (!scoped) {
            { DT0 renderWeapon(); DT1(2) }
            if (gun.flash > 0) {
                M3 R = poseRot(curPose);
                V3 m = gunToView(WD[curW].muzzle + v3(0, 0, 0.01f), curPose, R), md = norm(mapply(R, v3(0, 0, 1)));
                LG.clear(); float fs = WD[curW].flashSize;
                for (int i = 0; i < 4; i++) {
                    V3 c = m + md * ((0.025f + i * 0.04f) * fs); float s = (0.10f - i * 0.018f) * (0.7f + 0.6f * gun.flash) * fs;
                    float rot = gun.flashRot + i * 0.8f, cs = cosf(rot) * s, sn = sinf(rot) * s;
                    V3 ax = v3(cs, sn, 0), ay = v3(-sn, cs, 0); V3 col = v3(1.0f, 0.75f - i * 0.1f, 0.4f - i * 0.08f);
                    CV q[4] = {mkcv(c - ax - ay, atU(T_SPARK, 0), atV(T_SPARK, 1), col.x, col.y, col.z, gun.flash), mkcv(c + ax - ay, atU(T_SPARK, 1), atV(T_SPARK, 1), col.x, col.y, col.z, gun.flash),
                               mkcv(c + ax + ay, atU(T_SPARK, 1), atV(T_SPARK, 0), col.x, col.y, col.z, gun.flash), mkcv(c - ax + ay, atU(T_SPARK, 0), atV(T_SPARK, 0), col.x, col.y, col.z, gun.flash)};
                    emit(LG, q[0], q[1], q[2], 1, 0); emit(LG, q[0], q[2], q[3], 1, 0);
                }
                flushList(LG);
            }
        }
        if (gun.flash > 0) { SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_ADD); SDL_SetRenderDrawColor(ren, 255, 190, 120, (Uint8)(gun.flash * 95 * WD[curW].flashSize)); SDL_RenderFillRect(ren, NULL); }
        if (scoped) {   // scope picture: black tube, reticle, lens shading
            float cx = W * 0.5f, cy = H * 0.5f, R0 = H * 0.46f, big = sqrtf((float)W * W + (float)H * H);
            ringCircle(cx, cy, big, big - R0, 0, 0, 0, 255, 96);
            ringCircle(cx, cy, R0 + 2, H * 0.06f, 0, 0, 0, 120, 96);
            fillRect(cx - R0, cy - 1, R0 * 2, 2, 0, 0, 0, 230); fillRect(cx - 1, cy - R0, 2, R0 * 2, 0, 0, 0, 230);
            fillRect(cx - R0, cy - 3, R0 * 0.55f, 6, 0, 0, 0, 255); fillRect(cx + R0 * 0.45f, cy - 3, R0 * 0.55f, 6, 0, 0, 0, 255);
            fillRect(cx - 3, cy + R0 * 0.45f, 6, R0 * 0.55f, 0, 0, 0, 255);
            for (int k = 1; k <= 5; k++) { float o = k * R0 * 0.08f; fillRect(cx + o - 2, cy - 2, 4, 4, 0, 0, 0, 255); fillRect(cx - o - 2, cy - 2, 4, 4, 0, 0, 0, 255); fillRect(cx - 2, cy + o - 2, 4, 4, 0, 0, 0, 255); fillRect(cx - 2, cy - o - 2, 4, 4, 0, 0, 0, 255); }
            fillCircle(cx, cy, 2.5f, 255, 30, 20, 255);
        }
        if (mbOn) {   // resolve: blend this frame into the running accumulation, then put it on screen through the lens
            SDL_Texture* src = mbScene;
            if (mbAmt > 0.03f && mbAccValid) {
                SDL_SetRenderTarget(ren, mbAcc); SDL_SetTextureAlphaMod(mbScene, (Uint8)(255 * (1.0f - mbAmt))); SDL_RenderCopy(ren, mbScene, NULL, NULL); SDL_SetTextureAlphaMod(mbScene, 255);
                src = mbAcc;
            } else if (mbAmt > 0.01f) {
                SDL_SetRenderTarget(ren, mbAcc); SDL_SetTextureBlendMode(mbScene, SDL_BLENDMODE_NONE); SDL_RenderCopy(ren, mbScene, NULL, NULL); SDL_SetTextureBlendMode(mbScene, SDL_BLENDMODE_BLEND); mbAccValid = true;
            } else mbAccValid = false;
            SDL_SetRenderTarget(ren, NULL);
            float fish = scoped ? 0.0f : 0.26f * (1 - 0.5f * gun.ads.x);
            if (fish > 0.01f) drawFisheye(src, fish); else SDL_RenderCopy(ren, src, NULL, NULL);
        }
        SDL_RenderCopy(ren, vignetteTex, NULL, NULL);
        if (hurtFlash > 0 || hp < 60) {
            float a = std::max(hurtFlash, (60 - hp) / 60.0f * 0.7f);
            SDL_SetTextureColorMod(vignetteTex, 160, 0, 0); SDL_SetTextureAlphaMod(vignetteTex, (Uint8)(255 * clampf(a, 0, 1)));
            SDL_RenderCopy(ren, vignetteTex, NULL, NULL); SDL_RenderCopy(ren, vignetteTex, NULL, NULL);
            SDL_SetTextureColorMod(vignetteTex, 255, 255, 255); SDL_SetTextureAlphaMod(vignetteTex, 255);
        }
        if (FILM_GRAIN) {
            int ox = (int)(frand() * 256), oy = (int)(frand() * 256); int ts = (int)(256 * std::max(1.0f, uiScale * 1.5f));
            for (int y = -oy; y < H; y += ts) for (int x = -ox; x < W; x += ts) { SDL_Rect r = {x, y, ts, ts}; SDL_RenderCopy(ren, grainTex, NULL, &r); }
        }

        DT0
        // ---------- UI ----------
        float u = uiScale;
        SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
        // bodycam burn-in
        {
            time_t tt = startClock + (time_t)tNow; struct tm* lt = localtime(&tt); char b[64];
            if (lt) snprintf(b, sizeof b, "%04d-%02d-%02d  %02d:%02d:%02d", lt->tm_year + 1900, lt->tm_mon + 1, lt->tm_mday, lt->tm_hour, lt->tm_min, lt->tm_sec); else snprintf(b, sizeof b, "0000-00-00");
            drawText(b, W - 30 * u, 28 * u, 3.0f * u, 235, 235, 225, 200, 2);
            drawText("BODY CAM  X7  0451", W - 30 * u, 58 * u, 2.4f * u, 235, 235, 225, 170, 2);
            if (fmodf(tNow, 1.0f) < 0.6f) fillCircle(W - 30 * u - 20 * 6 * 2.4f * u - 22 * u, 66 * u, 8 * u, 230, 20, 20, 220);
        }
        if (!gun.inspecting && !scoped && gun.ads.x < 0.3f) fillCircle(W * 0.5f, H * 0.5f, 2.6f * u, 230, 225, 215, 110);
        if (!dead) for (int b = 0; b < B_COUNT; b++) {
            Btn& B = btns[b]; float p = B.press;
            bool active = (b == B_LIGHT && flashOn) || (b == B_INSPECT && gun.inspecting) || (b == B_USE && prompt[0]) || (b == B_AIM && gun.aiming) || (b == B_RUN && runOn);
            fillCircle(B.x, B.y, B.r, (Uint8)(18 + 60 * p), (Uint8)(18 + 45 * p), (Uint8)(18 + 25 * p), (Uint8)(80 + 60 * p));
            ringCircle(B.x, B.y, B.r, std::max(2.0f, 3.5f * u), 220, 215, 200, (Uint8)(active ? 230 : 110));
            float ts = (b == B_FIRE ? 5.0f : 3.2f) * u; if (strlen(B.label) > 5) ts *= 0.78f;
            drawText(B.label, B.x, B.y - ts * 3.5f, ts, 235, 230, 215, (Uint8)(active ? 255 : 180), 1);
        }
        if (!dead) {
            float bx = stickBX, by = stickBY;
            fillCircle(bx, by, stickR, 20, 20, 20, 70); ringCircle(bx, by, stickR, 3.5f * u, 220, 215, 200, stickOn ? 120 : 70);
            fillCircle(stickOn ? stickCX : bx, stickOn ? stickCY : by, stickR * 0.42f, 210, 205, 190, stickOn ? 130 : 70);
        }
        if (!dead && !settingsOpen) {   // settings button
            float gx = W - 70 * u, gy = 150 * u;
            fillCircle(gx, gy, 38 * u, 18, 18, 18, 90); ringCircle(gx, gy, 38 * u, std::max(2.0f, 3.0f * u), 220, 215, 200, 110);
            drawText("SET", gx, gy - 3.0f * 2.6f * u, 2.6f * u, 235, 230, 215, 190, 1);
        }
        if (settingsOpen) {
            fillRect(0, 0, (float)W, (float)H, 0, 0, 0, 150);
            for (int b = 0; b < B_COUNT; b++) {
                Btn& B = btns[b]; bool sel = selItem == b;
                fillCircle(B.x, B.y, B.r, 40, 40, 40, 190); ringCircle(B.x, B.y, B.r, std::max(3.0f, 5.0f * u), sel ? 255 : 220, sel ? 200 : 215, sel ? 60 : 200, sel ? 255 : 160);
                float ts = (b == B_FIRE ? 5.0f : 3.2f) * u; if (strlen(B.label) > 5) ts *= 0.78f;
                drawText(B.label, B.x, B.y - ts * 3.5f, ts, 240, 235, 220, 230, 1);
            }
            { bool sel = selItem == B_COUNT; fillCircle(stickBX, stickBY, stickR, 40, 40, 40, 150); ringCircle(stickBX, stickBY, stickR, std::max(3.0f, 5.0f * u), sel ? 255 : 220, sel ? 200 : 215, sel ? 60 : 200, sel ? 255 : 160);
              fillCircle(stickBX, stickBY, stickR * 0.42f, 210, 205, 190, 150); drawText("MOVE", stickBX, stickBY - 3.0f * 3.2f * u, 3.2f * u, 20, 20, 20, 220, 1); }
            const char* lab[4] = {"SIZE -", "SIZE +", "RESET", "DONE"}; float pw = 200 * u, ph = 66 * u, py = 80 * u;
            for (int k = 0; k < 4; k++) {
                float cx = W * 0.5f + (k - 1.5f) * (pw + 14 * u);
                fillRect(cx - pw * 0.5f, py - ph * 0.5f, pw, ph, k == 3 ? 40 : 70, k == 3 ? 120 : 70, k == 3 ? 50 : 70, 230);
                drawText(lab[k], cx, py - 3.5f * 3.6f * u, 3.6f * u, 245, 240, 225, 255, 1);
            }
            char sb[64];
            if (selItem >= 0) snprintf(sb, sizeof sb, "%s   SIZE %d PERCENT", selItem < B_COUNT ? btns[selItem].label : "JOYSTICK", (int)(ctlS[selItem] * 100 + 0.5f)); else snprintf(sb, sizeof sb, "TAP A CONTROL TO SELECT IT");
            drawText(sb, W * 0.5f, py + ph * 0.5f + 22 * u, 3.0f * u, 255, 215, 90, 240, 1);
            drawText("DRAG ANY BUTTON OR THE JOYSTICK TO MOVE IT", W * 0.5f, py + ph * 0.5f + 64 * u, 2.6f * u, 225, 220, 205, 200, 1);
        }
        // ammo + health
        {
            float cx = 110 * u, cy = 110 * u, rr = 50 * u;
            if (isRevolver(curW)) {
                fillCircle(cx, cy, rr + 12 * u, 10, 9, 8, 120); ringCircle(cx, cy, rr + 12 * u, 3 * u, 190, 190, 195, 150);
                for (int k = 0; k < 6; k++) {
                    float a = -PI / 2 + k * PI / 3; int ci = ((gun.cur + k) % 6 + 6) % 6;
                    float x = cx + rr * 0.62f * cosf(a), y = cy + rr * 0.62f * sinf(a), r = rr * 0.27f;
                    if (gun.ch[ci] == CH_LIVE) { fillCircle(x, y, r, 205, 150, 70, 240); fillCircle(x, y, r * 0.35f, 220, 220, 215, 240); }
                    else if (gun.ch[ci] == CH_SPENT) { fillCircle(x, y, r, 90, 65, 35, 200); fillCircle(x, y, r * 0.35f, 30, 30, 30, 220); }
                    else { fillCircle(x, y, r, 8, 8, 8, 230); ringCircle(x, y, r, 2 * u, 120, 120, 120, 160); }
                }
            } else {
                char b[16]; int m = ws[curW].mag + (((curW == W_SG || isBolt(curW)) && ws[curW].chambered) ? 1 : 0);
                snprintf(b, sizeof b, "%d", m); drawText(b, cx + rr + 12 * u, cy - 40 * u, 9.0f * u, 240, 235, 220, 235, 2);
            }
            char b[32]; snprintf(b, sizeof b, "/ %d", ws[curW].reserve);
            drawText(b, cx + rr + 30 * u, cy - 26 * u, 6.0f * u, 225, 220, 205, 220, 0);
            drawText(WD[curW].name, cx + rr + 32 * u, cy + 26 * u, 2.6f * u, 200, 195, 180, 200, 0);
            fillRect(40 * u, cy + rr + 40 * u, 260 * u, 10 * u, 0, 0, 0, 140);
            fillRect(40 * u, cy + rr + 40 * u, 260 * u * hp / 100, 10 * u, (Uint8)(hp < 35 ? 220 : 210), (Uint8)(hp < 35 ? 40 : 200), (Uint8)(hp < 35 ? 30 : 190), 200);
            if (stamina < 0.999f) { fillRect(40 * u, cy + rr + 56 * u, 260 * u, 6 * u, 0, 0, 0, 120); fillRect(40 * u, cy + rr + 56 * u, 260 * u * stamina, 6 * u, 150, 190, 230, 190); }
            if (stress > 0.03f) {
                fillRect(40 * u, cy + rr + 70 * u, 260 * u, 6 * u, 0, 0, 0, 120);
                fillRect(40 * u, cy + rr + 70 * u, 260 * u * stress, 6 * u, (Uint8)(190 + 60 * stress), (Uint8)(190 - 120 * stress), (Uint8)(110 - 70 * stress), 210);
                drawText("STRESS", 40 * u + 270 * u, cy + rr + 68 * u, 1.6f * u, 215, 190, 170, 180, 0);
            }
        }
        if (ZOMBIES) {
            char b[72]; int alive = 0, snp = 0, sol = 0; for (auto& z : zombies) if (z.state != 2) { if (z.sniper) snp++; else if (z.soldier) sol++; else alive++; }
            if (hordeOn) snprintf(b, sizeof b, "HORDE ON   %d CLOSE   KILLS %d", alive, kills);
            else if (inForest(player)) snprintf(b, sizeof b, "OUT IN THE FIELD   KILLS %d", kills);
            else if (alive) snprintf(b, sizeof b, "%d STILL COMING   KILLS %d", alive, kills);
            else snprintf(b, sizeof b, "RANGE IS HOT   KILLS %d", kills);
            drawText(b, W * 0.5f, 24 * u, 2.8f * u, 225, 215, 200, 200, 1);
            if (sol > 0) { char c[40]; snprintf(c, sizeof c, "HOSTILE SOLDIERS %d", sol); drawText(c, W * 0.5f, 152 * u, 2.2f * u, 255, 120, 90, 210, 1); }
        }
        if (!dead && !settingsOpen) drawMissionHUD(u);
        if (stress > 0.4f && !dead) {   // tunnel vision, pulsing with the heartbeat
            float k = (stress - 0.4f) / 0.6f, pul = 0.65f + 0.35f * sinf(heartPh * 6.2832f);
            for (int i = 0; i < 6; i++) { float t = (30 + i * 26) * u, a = 255 * k * 0.5f * pul * (1.0f - i / 6.0f);
                fillRect(0, 0, (float)W, t, 10, 0, 0, (Uint8)(a * 0.7f)); fillRect(0, H - t, (float)W, t, 10, 0, 0, (Uint8)(a * 0.7f));
                fillRect(0, 0, t * 1.6f, (float)H, 10, 0, 0, (Uint8)a); fillRect(W - t * 1.6f, 0, t * 1.6f, (float)H, 10, 0, 0, (Uint8)a); }
        }
        if (hitT > 0 && !dead) drawText(hitTxt, W * 0.5f, H * 0.56f, 3.2f * u, 255, 225, 160, (Uint8)(255 * std::min(1.0f, hitT * 1.5f)), 1);
        if (gun.ads.x > 0.6f && !dead && !gun.inspecting) {   // rangefinder while aiming
            Hit rh = castRay(camPos, camF, 160, false); char b[32];
            if (rh.kind) snprintf(b, sizeof b, "%.1f M", rh.t); else snprintf(b, sizeof b, "---.- M");
            drawText(b, W * 0.5f + (scoped ? H * 0.2f : 190 * u), H * 0.5f + (scoped ? H * 0.2f : -12 * u), 2.6f * u, scoped ? 255 : 230, scoped ? 60 : 225, scoped ? 40 : 210, 210, scoped ? 1 : 0);
        }
        if (SHOW_FPS) { char b[32]; snprintf(b, sizeof b, "%d FPS  %.1f MS  %s", (int)(fpsShow + 0.5f), msShow, mbOK ? "FX" : "NOFX"); drawText(b, 30 * u, H - 30 * u, 2.2f * u, 200, 200, 190, 150, 0); }
        if (prompt[0] && !dead) drawText(prompt, W * 0.5f, H * 0.62f, 3.6f * u, 240, 235, 220, 220, 1);
        if (msgT > 0 && !settingsOpen) drawText(msg, W * 0.5f, H * 0.18f, 3.6f * u, 240, 230, 210, (Uint8)(255 * std::min(1.0f, msgT)), 1);
        if (gun.inspecting) drawText("DRAG TO TURN THE GUN", W * 0.5f, H - 60 * u, 2.8f * u, 220, 210, 190, 170, 1);
        if (dead) {
            float a = smooth(0.3f, 2.0f, deadT);
            fillRect(0, 0, (float)W, (float)H, 20, 0, 0, (Uint8)(200 * a));
            drawText("YOU DIED", W * 0.5f, H * 0.38f, 10 * u, 230, 40, 30, (Uint8)(255 * a), 1);
            char b[64]; snprintf(b, sizeof b, "KILLS %d", kills);
            drawText(b, W * 0.5f, H * 0.52f, 4 * u, 230, 220, 210, (Uint8)(255 * a), 1);
            if (deadT > 1.5f) drawText("TAP TO TRY AGAIN", W * 0.5f, H * 0.64f, 3.5f * u, 230, 220, 210, (Uint8)(200 * a), 1);
        }

        DT1(3)
        msAcc += (float)((double)(SDL_GetPerformanceCounter() - framePC) / (double)pfreq);
        SDL_RenderPresent(ren);
        if (capOn) {   // hold a steady 60 on high-refresh screens instead of bouncing between 60 and 120
            double el = (double)(SDL_GetPerformanceCounter() - framePC) / (double)pfreq, rem = 1.0 / FPS_CAP - el - 0.0015;
            if (rem > 0.001) SDL_Delay((Uint32)(rem * 1000));
        }
    }
    if (audioDev) SDL_CloseAudioDevice(audioDev);
    SDL_Quit();
    return 0;
}
