/* NYC Flight - offline native Windows game (Win32 + OpenGL 1.1). No NPCs, no vehicles.
   Stylised five-borough map: Manhattan, Brooklyn, Queens, Bronx, Staten Island.
   Controls: W/A/S/D move, Space up, C down, Shift boost, F cruise, mouse drag or arrow keys look, Esc quit.
   Gamepad (XInput): left stick move, right stick look, A/RB up, B/LB down, RT boost. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <GL/gl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PI 3.14159265f
#define TS 128

/* ---------- growable float buffers ---------- */
typedef struct { float *d; int n, c; } Buf;
static Buf FL, SD[3]; /* FL: x y z r g b   SD[style]: x y z r g b u v (3 facade styles) */
static int cursty;     /* facade style used by the next textured building */
static void bp(Buf *b, const float *v, int k) {
    while (b->n + k > b->c) { b->c = b->c ? b->c * 2 : (1 << 20); b->d = (float *)realloc(b->d, (size_t)b->c * sizeof(float)); }
    memcpy(b->d + b->n, v, (size_t)k * sizeof(float));
    b->n += k;
}

/* ---------- collision boxes (local frame) ---------- */
typedef struct { float x0, x1, y1, z0, z1; } Bx;
static Bx *BXs; static int nb, cb;

/* ---------- endless-city chunks (streamed around the player) ---------- */
#define CHS 800.f
#define CKR 3
typedef struct { int i, j, used; GLuint base; Bx *bx; int n; } Chunk;
static Chunk CK[100];
static int ckvis[100];

/* ---------- world generation ---------- */
static float cA, sA;
static unsigned int rs = 7;
static float R(void) { rs = (unsigned int)(((unsigned long long)rs * 16807ULL) % 2147483647ULL); return (float)rs / 2147483647.0f; }
static void rotp(float x, float z, float *ox, float *oz) { *ox = x * cA - z * sA; *oz = x * sA + z * cA; }
static void fv(float x, float y, float z, const float *c, float l) {
    float rx, rz; rotp(x, z, &rx, &rz);
    float v[6] = { rx, y, rz, c[0] * l, c[1] * l, c[2] * l }; bp(&FL, v, 6);
}
static void sv(float x, float y, float z, const float *c, float l, float u, float t) {
    float rx, rz; rotp(x, z, &rx, &rz);
    float v[8] = { rx, y, rz, c[0] * l, c[1] * l, c[2] * l, u, t }; bp(&SD[cursty], v, 8);
}
static void fraw(float x, float y, float z, const float *c) { float v[6] = { x, y, z, c[0], c[1], c[2] }; bp(&FL, v, 6); }
static void fquad(float x0, float z0, float x1, float z1, float y, const float *c, float l) {
    fv(x0, y, z0, c, l); fv(x1, y, z0, c, l); fv(x1, y, z1, c, l);
    fv(x0, y, z0, c, l); fv(x1, y, z1, c, l); fv(x0, y, z1, c, l);
}
static void addbox(float x0, float z0, float x1, float z1, float y0, float y1, const float *c, int win, int hit, float uo, float vo) {
    float px[4] = { x0, x1, x1, x0 }, pz[4] = { z0, z0, z1, z1 };
    float nx[4] = { 0, 1, 0, -1 }, nz[4] = { -1, 0, 1, 0 };
    for (int i = 0; i < 4; i++) {
        int j = (i + 1) & 3; float rx, rz; rotp(nx[i], nz[i], &rx, &rz);
        float d = rx * .424f + rz * .318f, l = .6f + .7f * (d > 0 ? d : 0);
        float len = fabsf((px[j] - px[i]) + (pz[j] - pz[i]));
        float u0 = uo, u1 = uo + len / 28.f, v0 = vo + y0 / 30.4f, v1 = vo + y1 / 30.4f;
        float lo = l * (.5f + .5f * fminf(y0 / 100.f, 1.f)), lh = l * (.5f + .5f * fminf(y1 / 100.f, 1.f)); /* darker near the ground = fake ambient occlusion */
        if (win) {
            sv(px[i], y0, pz[i], c, lo, u0, v0); sv(px[j], y0, pz[j], c, lo, u1, v0); sv(px[j], y1, pz[j], c, lh, u1, v1);
            sv(px[i], y0, pz[i], c, lo, u0, v0); sv(px[j], y1, pz[j], c, lh, u1, v1); sv(px[i], y1, pz[i], c, lh, u0, v1);
        } else {
            fv(px[i], y0, pz[i], c, lo); fv(px[j], y0, pz[j], c, lo); fv(px[j], y1, pz[j], c, lh);
            fv(px[i], y0, pz[i], c, lo); fv(px[j], y1, pz[j], c, lh); fv(px[i], y1, pz[i], c, lh);
        }
    }
    fquad(x0, z0, x1, z1, y1, c, .9f);
    if (hit) {
        if (nb >= cb) { cb = cb ? cb * 2 : 4096; BXs = (Bx *)realloc(BXs, (size_t)cb * sizeof(Bx)); }
        Bx b = { x0 - 3, x1 + 3, y1, z0 - 3, z1 + 3 }; BXs[nb++] = b;
    }
}
static void tower(float cx, float cz, const float *t, int n, const float *col) {
    float y = 1;
    float uo = R() * 8, vo = R();
    for (int i = 0; i < n; i++) { addbox(cx - t[i * 3], cz - t[i * 3 + 1], cx + t[i * 3], cz + t[i * 3 + 1], y, t[i * 3 + 2], col, 1, 1, uo, vo); y = t[i * 3 + 2]; }
}
static void bcol(float *c) {
    float r = R();
    if (r < .35f) { cursty = 2; c[0] = .55f + R() * .15f; c[1] = .3f + R() * .06f; c[2] = .24f; }              /* brick */
    else if (r < .55f) { cursty = 1; float g = .4f + .3f * R(); c[0] = g * .75f; c[1] = g * .95f; c[2] = g + .15f; } /* glass */
    else if (r < .7f) { cursty = 2; float g = .62f + .2f * R(); c[0] = g; c[1] = g * .95f; c[2] = g * .82f; }     /* limestone */
    else { cursty = 0; float g = .3f + .35f * R(); c[0] = g; c[1] = g + .03f; c[2] = g + .08f; }                   /* concrete */
}
/* rooftop mechanical box / water-tank block */
static void roof(float cx, float cz, float h) {
    const float rc[3] = { .55f, .52f, .47f };
    float ox = (R() - .5f) * 20, oz = (R() - .5f) * 14;
    addbox(cx + ox - 9, cz + oz - 6, cx + ox + 9, cz + oz + 6, h, h + 5 + R() * 7, rc, 0, 0, 0, 0);
}
/* round tower (14-sided prism) */
static void cyl(float cx, float cz, float r, float y0, float y1, const float *c, float uo, float vo) {
    const int N = 14;
    for (int i = 0; i < N; i++) {
        float a0 = i * 2.f * PI / N, a1 = (i + 1) * 2.f * PI / N, am = (a0 + a1) * .5f;
        float x0 = cx + r * cosf(a0), z0 = cz + r * sinf(a0), x1 = cx + r * cosf(a1), z1 = cz + r * sinf(a1), rx, rz;
        rotp(cosf(am), sinf(am), &rx, &rz);
        float d = rx * .424f + rz * .318f, l = .6f + .7f * (d > 0 ? d : 0), len = r * (a1 - a0);
        float u0 = uo + i * len / 28.f, u1 = u0 + len / 28.f, v0 = vo + y0 / 30.4f, v1 = vo + y1 / 30.4f;
        float lo = l * (.5f + .5f * fminf(y0 / 100.f, 1.f)), lh = l * (.5f + .5f * fminf(y1 / 100.f, 1.f));
        sv(x0, y0, z0, c, lo, u0, v0); sv(x1, y0, z1, c, lo, u1, v0); sv(x1, y1, z1, c, lh, u1, v1);
        sv(x0, y0, z0, c, lo, u0, v0); sv(x1, y1, z1, c, lh, u1, v1); sv(x0, y1, z0, c, lh, u0, v1);
        fv(cx, y1, cz, c, .9f); fv(x0, y1, z0, c, .9f); fv(x1, y1, z1, c, .9f);
    }
}
/* one textured box with random window offset */
static void tier(float cx, float cz, float hx, float hz, float y0, float y1, const float *c) {
    addbox(cx - hx, cz - hz, cx + hx, cz + hz, y0, y1, c, 1, 1, R() * 8, R());
}
/* many different building models, picked at random by height class */
static void bld(float cx, float cz, float h, const float *c) {
    float k = R(), fx = .6f + .4f * R(), fz = .6f + .4f * R(), hx = 34 * fx, hz = 31 * fz;
    if (h < 60) {
        if (k < .5f) { tier(cx, cz, hx, hz, 1, h, c); roof(cx, cz, h); }
        else if (k < .75f) { /* L-shape */
            tier(cx, cz - 17, 34, 14, 1, h, c); tier(cx - 19, cz + 14, 15, 17, 1, h * .7f, c); roof(cx, cz - 17, h);
        } else cyl(cx, cz, 26 + 8 * fx, 1, h, c, R() * 8, R());
    } else if (h < 200) {
        if (k < .2f) { float t[6] = { 34, 31, h * .7f, 24, 22, h }; tower(cx, cz, t, 2, c); roof(cx, cz, h); }
        else if (k < .4f) { tier(cx, cz, 34, 31, 1, 26, c); tier(cx, cz, hx * .6f, hz * .6f, 26, h, c); roof(cx, cz, h); }
        else if (k < .58f) { cyl(cx, cz, 30, 1, h, c, R() * 8, R()); cyl(cx, cz, 17, h, h + 22, c, R() * 8, R()); }
        else if (k < .78f) { tier(cx - 18, cz, 16, 31, 1, h, c); tier(cx + 18, cz, 16, 31, 1, h * (.45f + .4f * R()), c); roof(cx - 18, cz, h); }
        else { tier(cx, cz, hx, hz, 1, h, c); roof(cx, cz, h); }
    } else {
        if (k < .2f) { float t[12] = { 34, 31, h * .5f, 27, 24, h * .75f, 17, 15, h * .93f, 4, 4, h }; tower(cx, cz, t, 4, c); }
        else if (k < .4f) { tier(cx, cz, 34, 31, 1, 38, c); tier(cx, cz, 17 + 5 * fx, 15 + 5 * fz, 38, h * .97f, c); tier(cx, cz, 2.5f, 2.5f, h * .97f, h * 1.08f, c); }
        else if (k < .58f) { tier(cx, cz, 34, 31, 1, 32, c); tier(cx - 19, cz, 14, 24, 32, h, c); tier(cx + 19, cz, 14, 24, 32, h * .85f, c); }
        else if (k < .76f) { cyl(cx, cz, 30, 1, h * .7f, c, R() * 8, R()); cyl(cx, cz, 22, h * .7f, h * .92f, c, R() * 8, R()); cyl(cx, cz, 3.5f, h * .92f, h * 1.05f, c, 0, 0); }
        else { tier(cx, cz, 28, 26, 1, h * .78f, c); tier(cx, cz, 22, 20, h * .78f, h * .88f, c); tier(cx, cz, 15, 13, h * .88f, h * .94f, c); tier(cx, cz, 8, 7, h * .94f, h * .98f, c); tier(cx, cz, 2, 2, h * .98f, h * 1.06f, c); }
    }
}
static float lowmul = 1.f; /* height multiplier for outer-borough / Jersey City blocks */
static float hgt(float x, float z, int low) {
    (void)x;
    if (low) return lowmul * (50 + R() * 90 + R() * R() * 160 + (R() < .1f ? R() * 250 : 0));
    float a = (z - 200) / 650, b = (z + 3500) / 500;
    float m = expf(-a * a), d = expf(-b * b);
    float h = 90 + R() * 110 + (0.3f + R()) * (650 * m + 600 * d) + (R() < .15f ? R() * 150 : 0);
    return h > 900 ? 900 : h;
}
static const float SPOTS[3][2] = { { 20, 0 }, { 60, 130 }, { -10, -3500 } };
static int nearspot(float x, float z) {
    for (int i = 0; i < 3; i++) if (fabsf(SPOTS[i][0] - x) < 70 && fabsf(SPOTS[i][1] - z) < 70) return 1;
    return 0;
}
static const float GR[3] = { .13f, .13f, .15f }, PK[3] = { .18f, .42f, .2f }, SW[3] = { .55f, .54f, .5f };
/* one city block: dark asphalt streets around a lighter sidewalk lot (no overlapping quads) */
static void lot(float cx, float cz) {
    fquad(cx - 40, cz - 40, cx + 40, cz - 36, 1, GR, 1);
    fquad(cx - 40, cz + 36, cx + 40, cz + 40, 1, GR, 1);
    fquad(cx - 40, cz - 36, cx - 36, cz + 36, 1, GR, 1);
    fquad(cx + 36, cz - 36, cx + 40, cz + 36, 1, GR, 1);
    fquad(cx - 36, cz - 36, cx + 36, cz + 36, 1, SW, 1);
}

/* outer-borough low-rise grid with a wobbly coastline */
static void region(float x0, float x1, float z0, float z1, float dens, float wob) {
    for (float cx = ceilf(x0 / 80) * 80 + 40; cx < x1; cx += 80)
        for (float cz = ceilf(z0 / 80) * 80 + 40; cz < z1; cz += 80) {
            float de = fminf(fminf(cx - x0, x1 - cx), fminf(cz - z0, z1 - cz));
            float ins = wob * (.6f + .4f * sinf(cz * .0021f + cx * .0007f)) + wob * .5f * sinf(cx * .0031f + 1.7f);
            if (de < ins) continue;
            lot(cx, cz);
            if (R() > dens) continue;
            float c[3]; bcol(c);
            bld(cx, cz, hgt(cx, cz, 1), c);
        }
}
static void bridge(float xa, float xb, float z, float dy, const float *tx, int n, float th) {
    const float dk[3] = { .5f, .45f, .4f }, st[3] = { .6f, .55f, .5f };
    addbox(xa, z - 8, xb, z + 8, dy, dy + 2, dk, 0, 0, 0, 0);
    for (int i = 0; i < n; i++) addbox(tx[i] - 5, z - 9, tx[i] + 5, z + 9, 0, th, st, 0, 1, 0, 0);
}
static void build_world(void) {
    cA = cosf(.506f); sA = sinf(.506f);
    const float water[3] = { .1f, .24f, .4f };
    fraw(-15000, 0, 15000, water); fraw(15000, 0, 15000, water); fraw(15000, 0, -15000, water);
    fraw(-15000, 0, 15000, water); fraw(15000, 0, -15000, water); fraw(-15000, 0, -15000, water);
    /* Manhattan: 800 x 8000 */
    for (int i = -6; i < 6; i++) for (int j = -51; j < 51; j++) {
        float cx = i * 80 + 40.f, cz = j * 80 + 40.f;
        float hw = cz < -3200 ? 400 * (.45f + .55f * (cz + 4000) / 800) : 400;
        if (fabsf(cx) > hw - 10) continue;
        int park = cz > 520 && cz < 1500 && fabsf(cx) < 150;
        if (park) {
            fquad(cx - 40, cz - 40, cx + 40, cz + 40, 2.f, PK, 1);
            for (int k = 0; k < 3; k++) { /* park trees */
                float tx = cx - 32 + R() * 64, tz = cz - 32 + R() * 64, tc[3] = { .08f + R() * .1f, .3f + R() * .2f, .1f };
                addbox(tx - 3, tz - 3, tx + 3, tz + 3, 2, 10 + R() * 10, tc, 0, 0, 0, 0);
            }
        } else lot(cx, cz);
        if (park || nearspot(cx, cz)) continue;
        float c[3]; bcol(c);
        bld(cx, cz, hgt(cx, cz, 0), c);
    }
    lowmul = 1.f;
    region(600, 2500, -3900, -300, .92f, 120);    /* Brooklyn */
    region(600, 3200, -300, 3800, .9f, 140);      /* Queens */
    region(-500, 1400, 4300, 6000, .9f, 110);     /* The Bronx */
    region(-2100, -600, -4700, -3300, .85f, 100); /* Staten Island */
    lowmul = 2.4f;
    region(-1800, -600, -1500, 3000, .92f, 100);  /* Jersey City / New Jersey (taller) */
    lowmul = 1.f;
    /* landmarks */
    const float esb[12] = { 32, 26, 250, 21, 16, 800, 10, 8, 1000, 2.5f, 2.5f, 1180 };
    const float chr[12] = { 22, 22, 450, 14, 14, 700, 7, 7, 820, 1.5f, 1.5f, 920 };
    const float wtc[6] = { 28, 28, 1100, 2.5f, 2.5f, 1500 };
    const float cesb[3] = { .78f, .76f, .7f }, cchr[3] = { .82f, .84f, .88f }, cwtc[3] = { .65f, .78f, .9f };
    cursty = 0;
    tower(20, 0, esb, 4, cesb); tower(60, 130, chr, 4, cchr); tower(-10, -3500, wtc, 2, cwtc);
    const float bb[2] = { 400, 530 }, mb[2] = { 440, 550 }, qb[2] = { 430, 520 };
    bridge(330, 600, -3400, 24, bb, 2, 75);   /* Brooklyn Bridge */
    bridge(390, 600, -3200, 26, mb, 2, 70);   /* Manhattan Bridge */
    bridge(390, 600, 300, 28, qb, 2, 55);     /* Queensboro Bridge */
    /* Statue of Liberty */
    const float sb[3] = { .5f, .5f, .45f }, sp[3] = { .75f, .72f, .65f }, sg[3] = { .4f, .7f, .6f }, st[3] = { .95f, .8f, .3f };
    addbox(-480, -4000, -440, -3960, 0, 3, sb, 0, 0, 0, 0);
    addbox(-465, -3985, -455, -3975, 3, 30, sp, 0, 1, 0, 0);
    addbox(-462, -3982, -458, -3978, 30, 56, sg, 0, 1, 0, 0);
    addbox(-461, -3981, -459, -3979, 56, 64, st, 0, 0, 0, 0);
}
#define COLLISION 0 /* set to 1 to make buildings solid again */
static int hit(float x, float y, float z) {
    if (!COLLISION) { (void)x; (void)y; (void)z; return 0; }
    float lx = x * cA + z * sA, lz = -x * sA + z * cA;
    if (lx > -2300 && lx < 3400 && lz > -5100 && lz < 6200)
        for (int i = 0; i < nb; i++) { const Bx *b = &BXs[i]; if (y < b->y1 && lx > b->x0 && lx < b->x1 && lz > b->z0 && lz < b->z1) return 1; }
    int ci = (int)floorf(lx / CHS), cj = (int)floorf(lz / CHS);
    for (int k = 0; k < 100; k++) if (CK[k].used && CK[k].i == ci && CK[k].j == cj) {
        for (int i = 0; i < CK[k].n; i++) { const Bx *b = &CK[k].bx[i]; if (y < b->y1 && lx > b->x0 && lx < b->x1 && lz > b->z0 && lz < b->z1) return 1; }
        break;
    }
    return 0;
}
static const char *zone(float x, float z) {
    float lx = x * cA + z * sA, lz = -x * sA + z * cA;
    float hw = lz < -3200 ? 400 * (.45f + .55f * (lz + 4000) / 800) : 400;
    if (lz > -4000 && lz < 4000 && fabsf(lx) < hw) return "Manhattan";
    if (lx > 600 && lz > -3900 && lz < -300) return "Brooklyn";
    if (lx > 600 && lz >= -300 && lz < 3800) return "Queens";
    if (lx > -500 && lx < 1400 && lz > 4300 && lz < 6000) return "The Bronx";
    if (lx < -600 && lx > -2100 && lz > -4700 && lz < -3300) return "Staten Island";
    if (lx < -600 && lx > -1800 && lz > -1500 && lz < 3000) return "New Jersey";
    if (lx < -2300 || lx > 3400 || lz < -5100 || lz > 6200) return "The Endless City";
    return "Over the water";
}

/* ---------- window textures ---------- */
static GLuint mkgl(const unsigned char *base) {
    GLuint t; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t);
    int sz = TS, lv = 0; unsigned char *cur = (unsigned char *)malloc((size_t)sz * sz * 4); memcpy(cur, base, (size_t)sz * sz * 4);
    for (;;) {
        glTexImage2D(GL_TEXTURE_2D, lv, GL_RGBA, sz, sz, 0, GL_RGBA, GL_UNSIGNED_BYTE, cur);
        if (sz == 1) break;
        int n = sz / 2; unsigned char *nx = (unsigned char *)malloc((size_t)n * n * 4);
        for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) for (int k = 0; k < 4; k++)
            nx[(y * n + x) * 4 + k] = (unsigned char)((cur[((2 * y) * sz + 2 * x) * 4 + k] + cur[((2 * y) * sz + 2 * x + 1) * 4 + k] +
                                                       cur[((2 * y + 1) * sz + 2 * x) * 4 + k] + cur[((2 * y + 1) * sz + 2 * x + 1) * 4 + k]) / 4);
        free(cur); cur = nx; sz = n; lv++;
    }
    free(cur);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    return t;
}
/* three facade styles: 0 = office grid, 1 = blue glass curtain wall, 2 = brick / stone with small windows */
static void make_textures(GLuint *ta, GLuint *tb) {
    static unsigned char A[TS * TS * 4], B[TS * TS * 4]; int lit[32][32];
    static const int CS[3] = { 16, 8, 16 }, X0[3] = { 4, 1, 5 }, X1[3] = { 12, 7, 11 }, Y0[3] = { 3, 1, 4 }, Y1[3] = { 13, 7, 12 }, LP[3] = { 45, 30, 35 };
    srand(12345);
    for (int s = 0; s < 3; s++) {
        int cs = CS[s], n = TS / cs;
        for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) lit[y][x] = (rand() % 100) < LP[s];
        for (int y = 0; y < TS; y++) for (int x = 0; x < TS; x++) {
            int lx = x % cs, ly = y % cs, win = lx >= X0[s] && lx < X1[s] && ly >= Y0[s] && ly < Y1[s], on = lit[y / cs][x / cs];
            unsigned char *a = &A[(y * TS + x) * 4], *b = &B[(y * TS + x) * 4];
            int w0, w1, w2, l0, l1, l2, u0, u1, u2;
            if (s == 0) { w0 = 235; w1 = 235; w2 = 240; u0 = 70; u1 = 80; u2 = 100; l0 = 235; l1 = 205; l2 = 150; }
            else if (s == 1) { w0 = 150; w1 = 160; w2 = 175; u0 = 70 + ly * 3; u1 = 110 + ly * 3; u2 = 160 + ly * 2; l0 = 225; l1 = 225; l2 = 190; }
            else { int nz = ((x * 7 + y * 13) % 5) * 5, mortar = (y % 4 == 0); w0 = (mortar ? 190 : 225) + nz / 2; w1 = (mortar ? 185 : 220) + nz / 2; w2 = (mortar ? 175 : 210) + nz / 2; u0 = 55; u1 = 62; u2 = 75; l0 = 235; l1 = 200; l2 = 140; }
            int fr = win && ((s == 2 && (lx == X0[s] || lx == X1[s] - 1 || ly == Y0[s] || ly == Y1[s] - 1 || ly == (Y0[s] + Y1[s]) / 2)) || (s == 0 && lx == 8));
            if (fr) { a[0] = 232; a[1] = 230; a[2] = 224; b[0] = b[1] = b[2] = 0; }
            else if (!win) { a[0] = (unsigned char)w0; a[1] = (unsigned char)w1; a[2] = (unsigned char)w2; b[0] = b[1] = b[2] = 0; }
            else if (on) { a[0] = (unsigned char)l0; a[1] = (unsigned char)l1; a[2] = (unsigned char)l2; b[0] = (unsigned char)(l0 * 2 / 5); b[1] = (unsigned char)(l1 * 2 / 5); b[2] = (unsigned char)(l2 * 2 / 5); }
            else { a[0] = (unsigned char)u0; a[1] = (unsigned char)u1; a[2] = (unsigned char)u2; b[0] = b[1] = b[2] = 0; }
            a[3] = b[3] = 255;
        }
        ta[s] = mkgl(A); tb[s] = mkgl(B);
    }
}

/* compile the current FL / SD[] buffers into 4 display lists (base = untextured, base+1..3 = facade styles), then reuse the buffers */
static void compile_lists(GLuint base) {
    glEnableClientState(GL_VERTEX_ARRAY); glEnableClientState(GL_COLOR_ARRAY);
    glVertexPointer(3, GL_FLOAT, 24, FL.d); glColorPointer(3, GL_FLOAT, 24, FL.d + 3);
    glNewList(base, GL_COMPILE); if (FL.n) glDrawArrays(GL_TRIANGLES, 0, FL.n / 6); glEndList();
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    for (int s = 0; s < 3; s++) {
        glVertexPointer(3, GL_FLOAT, 32, SD[s].d); glColorPointer(3, GL_FLOAT, 32, SD[s].d + 3); glTexCoordPointer(2, GL_FLOAT, 32, SD[s].d + 6);
        glNewList(base + 1 + s, GL_COMPILE); if (SD[s].n) glDrawArrays(GL_TRIANGLES, 0, SD[s].n / 8); glEndList();
    }
    glDisableClientState(GL_TEXTURE_COORD_ARRAY); glDisableClientState(GL_VERTEX_ARRAY); glDisableClientState(GL_COLOR_ARRAY);
    FL.n = 0; SD[0].n = SD[1].n = SD[2].n = 0;
}
static void gen_chunk(int ci, int cj) {
    unsigned int h = (unsigned)ci * 73856093u ^ (unsigned)cj * 19349663u ^ 0x9E3779B9u; h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
    rs = h % 2147483646u + 1;
    for (int a = 0; a < 10; a++) for (int b = 0; b < 10; b++) {
        float cx = ci * CHS + 40.f + a * 80, cz = cj * CHS + 40.f + b * 80;
        if (sinf(cx * .0041f + 1.f) * sinf(cz * .0047f + .5f) > .9f) { /* park */
            fquad(cx - 40, cz - 40, cx + 40, cz + 40, 2.f, PK, 1);
            if (R() < .6f) { float tc[3] = { .1f, .3f + R() * .2f, .1f }; addbox(cx - 4, cz - 4, cx + 4, cz + 4, 2, 10 + R() * 10, tc, 0, 0, 0, 0); }
            continue;
        }
        lot(cx, cz);
        float c[3]; bcol(c);
        float dn = (sinf(cx * .0013f + .7f) * sinf(cz * .0011f + 2.1f) + 1.f) * .5f;
        float hh = 60 + R() * 100 + (.3f + R()) * 700 * dn * dn + (R() < .12f ? R() * 150 : 0);
        bld(cx, cz, hh > 900 ? 900 : hh, c);
    }
}
static void load_chunk(int ci, int cj) {
    int s; for (s = 0; s < 100; s++) if (!CK[s].used) break;
    if (s == 100) return;
    Bx *sb = BXs; int snb = nb, scb = cb; BXs = NULL; nb = cb = 0;
    gen_chunk(ci, cj);
    Chunk *c = &CK[s]; c->i = ci; c->j = cj; c->used = 1; c->bx = BXs; c->n = nb; c->base = glGenLists(4);
    BXs = sb; nb = snb; cb = scb;
    compile_lists(c->base);
}
static int ck_skip(int i, int j) { /* chunk overlaps the hand-built NYC area */
    float x0 = i * CHS, z0 = j * CHS;
    return x0 < 3400 && x0 + CHS > -2300 && z0 < 6200 && z0 + CHS > -5100;
}
static int ck_has(int i, int j) { for (int k = 0; k < 100; k++) if (CK[k].used && CK[k].i == i && CK[k].j == j) return 1; return 0; }
static void stream_chunks(float px, float pz, int budget) {
    float lx = px * cA + pz * sA, lz = -px * sA + pz * cA;
    int ci = (int)floorf(lx / CHS), cj = (int)floorf(lz / CHS);
    for (int k = 0; k < 100; k++)
        if (CK[k].used && (abs(CK[k].i - ci) > CKR + 1 || abs(CK[k].j - cj) > CKR + 1)) { glDeleteLists(CK[k].base, 4); free(CK[k].bx); CK[k].used = 0; }
    for (int r = 0; r <= CKR; r++) for (int dj = -r; dj <= r; dj++) for (int di = -r; di <= r; di++) {
        if ((abs(di) > abs(dj) ? abs(di) : abs(dj)) != r) continue;
        if (ck_skip(ci + di, cj + dj) || ck_has(ci + di, cj + dj)) continue;
        load_chunk(ci + di, cj + dj);
        if (--budget <= 0) return;
    }
}
static void cull_chunks(float px, float pz, float yaw) {
    float fx = sinf(yaw), fz = -cosf(yaw);
    for (int k = 0; k < 100; k++) {
        ckvis[k] = 0; if (!CK[k].used) continue;
        float lx = (CK[k].i + .5f) * CHS, lz = (CK[k].j + .5f) * CHS, wx = lx * cA - lz * sA, wz = lx * sA + lz * cA;
        ckvis[k] = ((wx - px) * fx + (wz - pz) * fz) > -650.f;
    }
}
static void draw_sub(int which) { for (int k = 0; k < 100; k++) if (ckvis[k]) glCallList(CK[k].base + which); }

/* ---------- sky dome + sun (drawn around the camera, no depth) ---------- */
static void sky(void) {
    const float hz[3] = { .84f, .8f, .78f }, zn[3] = { .22f, .45f, .82f };
    glDisable(GL_FOG); glDisable(GL_TEXTURE_2D); glDisable(GL_DEPTH_TEST); glDepthMask(GL_FALSE);
    for (int i = 0; i < 9; i++) {
        float e0 = -.4f + i * .2f, e1 = e0 + .2f;
        glBegin(GL_QUAD_STRIP);
        for (int j = 0; j <= 24; j++) {
            float a = j * 2.f * PI / 24.f;
            for (int k = 0; k < 2; k++) {
                float e = k ? e1 : e0, t = e < 0 ? 0 : sqrtf(e / 1.5708f); if (t > 1) t = 1;
                glColor3f(hz[0] + (zn[0] - hz[0]) * t, hz[1] + (zn[1] - hz[1]) * t, hz[2] + (zn[2] - hz[2]) * t);
                glVertex3f(9000 * cosf(e) * sinf(a), 9000 * sinf(e), -9000 * cosf(e) * cosf(a));
            }
        }
        glEnd();
    }
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); /* soft clouds */
    for (int q = 0; q < 28; q++) {
        float az = q * 2.3999f, el = .12f + .55f * (float)((q * 37) % 100) / 100.f, sz = .09f + .07f * (float)((q * 53) % 10) / 10.f;
        for (int b = 0; b < 6; b++) {
            float baz = az + (b - 2.5f) * sz * .9f / cosf(el), bel = el + (float)((b * 7) % 3 - 1) * sz * .25f, r = sz * (.7f + .15f * (float)((b * 5) % 3));
            glBegin(GL_TRIANGLE_FAN);
            glColor4f(1, 1, 1, .8f); glVertex3f(9000 * cosf(bel) * sinf(baz), 9000 * sinf(bel), -9000 * cosf(bel) * cosf(baz));
            glColor4f(1, 1, 1, 0);
            for (int j = 0; j <= 12; j++) {
                float t = j * 2.f * PI / 12.f, ea = baz + r * cosf(t) / cosf(bel), ee = bel + r * sinf(t) * .45f;
                glVertex3f(9000 * cosf(ee) * sinf(ea), 9000 * sinf(ee), -9000 * cosf(ee) * cosf(ea));
            }
            glEnd();
        }
    }
    glDisable(GL_BLEND);
    { /* sun disc */
        const float cx = 5400.f, cy = 4300.f, cz = -5400.f; /* direction (.6,.48,-.6) * 9000 */
        glColor3f(1.f, .97f, .85f);
        glBegin(GL_TRIANGLE_FAN); glVertex3f(cx, cy, cz);
        for (int j = 0; j <= 16; j++) { float a = j * 2.f * PI / 16.f; glVertex3f(cx + 330 * cosf(a) * .8f + 330 * sinf(a) * .0f, cy + 330 * sinf(a) * .8f, cz + 330 * cosf(a) * .6f); }
        glEnd();
    }
    glEnable(GL_DEPTH_TEST); glDepthMask(GL_TRUE);
}

/* ---------- input / state ---------- */
static int key[256], run = 1, drag, mx, my, cruise;
static float yaw, pitch, px, py, pz, vx, vy, vz;
typedef struct { DWORD pk; WORD b; BYTE lt, rt; SHORT lx, ly, rx, ry; } XS;
typedef DWORD(WINAPI *XGS)(DWORD, XS *);
static XGS xget;

static LRESULT CALLBACK wp(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_KEYDOWN:
        if (w < 256) { if (!(l & (1 << 30))) { if (w == 'F') cruise ^= 1; if (w == VK_ESCAPE) run = 0; } key[w] = 1; }
        return 0;
    case WM_KEYUP: if (w < 256) key[w] = 0; return 0;
    case WM_LBUTTONDOWN: drag = 1; mx = (short)LOWORD(l); my = (short)HIWORD(l); SetCapture(h); return 0;
    case WM_LBUTTONUP: drag = 0; ReleaseCapture(); return 0;
    case WM_MOUSEMOVE:
        if (drag) {
            int x = (short)LOWORD(l), y = (short)HIWORD(l);
            yaw += (x - mx) * .005f; pitch -= (y - my) * .005f;
            if (pitch > 1.5f) pitch = 1.5f; if (pitch < -1.5f) pitch = -1.5f;
            mx = x; my = y;
        }
        return 0;
    case WM_CLOSE: case WM_DESTROY: run = 0; PostQuitMessage(0); return 0;
    }
    return DefWindowProcA(h, m, w, l);
}
static GLuint fontBase;
static void text(int x, int y, const char *s) {
    glColor3f(0, 0, 0); glRasterPos2i(x + 1, y - 1); glListBase(fontBase - 32); glCallLists((GLsizei)strlen(s), GL_UNSIGNED_BYTE, s);
    glColor3f(1, 1, 1); glRasterPos2i(x, y); glCallLists((GLsizei)strlen(s), GL_UNSIGNED_BYTE, s);
}

int WINAPI WinMain(HINSTANCE hi, HINSTANCE hp, LPSTR cmd, int show) {
    (void)hp; (void)cmd; (void)show;
    int W = GetSystemMetrics(SM_CXSCREEN), Hh = GetSystemMetrics(SM_CYSCREEN);
    WNDCLASSA wc; memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = wp; wc.hInstance = hi; wc.lpszClassName = "NYCFlight"; wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    RegisterClassA(&wc);
    HWND hw = CreateWindowExA(0, "NYCFlight", "NYC Flight", WS_POPUP | WS_VISIBLE, 0, 0, W, Hh, NULL, NULL, hi, NULL);
    HDC dc = GetDC(hw);
    PIXELFORMATDESCRIPTOR pfd; memset(&pfd, 0, sizeof pfd);
    pfd.nSize = sizeof pfd; pfd.nVersion = 1; pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA; pfd.cColorBits = 32; pfd.cDepthBits = 24; pfd.iLayerType = PFD_MAIN_PLANE;
    int pf = ChoosePixelFormat(dc, &pfd);
    if (!pf || !SetPixelFormat(dc, pf, &pfd)) { MessageBoxA(NULL, "Could not set up OpenGL.", "NYC Flight", MB_OK); return 1; }
    HGLRC rc = wglCreateContext(dc); wglMakeCurrent(dc, rc);

    HFONT f = CreateFontA(-20, 0, 0, 0, FW_BOLD, 0, 0, 0, ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, "Arial");
    SelectObject(dc, f); fontBase = glGenLists(96); wglUseFontBitmaps(dc, 32, 96, fontBase);

    build_world();
    GLuint ta[3], tb[3]; make_textures(ta, tb);
    float fog[4] = { .84f, .8f, .78f, 1 }, blk[4] = { 0, 0, 0, 1 };
    glClearColor(fog[0], fog[1], fog[2], 1); glEnable(GL_DEPTH_TEST);
    GLuint lists = glGenLists(4);
    compile_lists(lists); /* hand-built NYC */
    glFogi(GL_FOG_MODE, GL_EXP2); glFogf(GL_FOG_DENSITY, .0005f);

    { HMODULE h = LoadLibraryA("xinput1_4.dll"); if (!h) h = LoadLibraryA("xinput1_3.dll"); if (!h) h = LoadLibraryA("xinput9_1_0.dll");
      if (h) xget = (XGS)(void *)GetProcAddress(h, "XInputGetState"); }

    rotp(0, -300, &px, &pz); py = 800; yaw = atan2f(-sA, -cA); pitch = -.15f;
    stream_chunks(px, pz, 1000); /* endless city around the player */
    LARGE_INTEGER fq, t0, t1; QueryPerformanceFrequency(&fq); QueryPerformanceCounter(&t0);
    int fr = 0; char l1[128], l2[200];

    while (run) {
        MSG m; while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) { if (m.message == WM_QUIT) run = 0; TranslateMessage(&m); DispatchMessageA(&m); }
        QueryPerformanceCounter(&t1);
        float dt = (float)((double)(t1.QuadPart - t0.QuadPart) / (double)fq.QuadPart); t0 = t1; if (dt > .05f) dt = .05f;

        float fw = (key['W'] ? 1.f : 0) - (key['S'] ? 1.f : 0) + (cruise ? 1.f : 0), st = (key['D'] ? 1.f : 0) - (key['A'] ? 1.f : 0);
        float ud = (key[VK_SPACE] ? 1.f : 0) - ((key['C'] || key[VK_CONTROL]) ? 1.f : 0);
        int fast = key[VK_SHIFT];
        yaw += ((key[VK_RIGHT] ? 1.f : 0) - (key[VK_LEFT] ? 1.f : 0)) * dt * 1.6f;
        pitch += ((key[VK_UP] ? 1.f : 0) - (key[VK_DOWN] ? 1.f : 0)) * dt * 1.2f;
        if (xget) {
            XS s; memset(&s, 0, sizeof s);
            if (xget(0, &s) == 0) {
                float lx = s.lx / 32768.f, ly = s.ly / 32768.f, rx = s.rx / 32768.f, ry = s.ry / 32768.f;
                if (fabsf(lx) > .2f) st += lx; if (fabsf(ly) > .2f) fw += ly;
                if (fabsf(rx) > .2f) yaw += rx * dt * 2.2f; if (fabsf(ry) > .2f) pitch += ry * dt * 1.5f;
                if (s.b & 0x1200) ud += 1; if (s.b & 0x2100) ud -= 1; if (s.rt > 100) { fast = 1; if (fw < 1) fw = 1; }
            }
        }
        if (fast && fw == 0) fw = 1;
        if (fw > 1) fw = 1; if (fw < -1) fw = -1; if (st > 1) st = 1; if (st < -1) st = -1; if (ud > 1) ud = 1; if (ud < -1) ud = -1;
        if (pitch > 1.5f) pitch = 1.5f; if (pitch < -1.5f) pitch = -1.5f;
        float spd = fast ? 600.f : 140.f;
        float sy = sinf(yaw), cy = cosf(yaw), sp = sinf(pitch), cp = cosf(pitch);
        float tx = cp * sy * fw * spd + cy * st * spd, ty = sp * fw * spd + ud * spd * .7f, tz = -cp * cy * fw * spd + sy * st * spd;
        float k = dt * 2.5f; if (k > 1) k = 1;
        vx += (tx - vx) * k; vy += (ty - vy) * k; vz += (tz - vz) * k;
        if (!hit(px + vx * dt, py, pz)) px += vx * dt; else vx = 0;
        if (!hit(px, py + vy * dt, pz)) py += vy * dt; else vy = 0;
        if (!hit(px, py, pz + vz * dt)) pz += vz * dt; else vz = 0;
        if (py < 3) { py = 3; if (vy < 0) vy = 0; }
        if (py > 5000) { py = 5000; if (vy > 0) vy = 0; }
        float sv2 = sqrtf(vx * vx + vy * vy + vz * vz);

        stream_chunks(px, pz, 1);
        cull_chunks(px, pz, yaw);
        int nycnear;
        { float lx = px * cA + pz * sA, lz = -px * sA + pz * cA; nycnear = lx > -6800 && lx < 7800 && lz > -9500 && lz < 10600; }
        glViewport(0, 0, W, Hh);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glMatrixMode(GL_PROJECTION); glLoadIdentity();
        { float fov = 1.0f + (sv2 / 1200.f > .35f ? .35f : sv2 / 1200.f), nr = 2, t = nr * tanf(fov * .5f), r = t * (float)W / (float)Hh;
          glFrustum(-r, r, -t, t, nr, 30000); }
        glMatrixMode(GL_MODELVIEW); glLoadIdentity();
        glRotatef(-pitch * 57.29578f, 1, 0, 0); glRotatef(yaw * 57.29578f, 0, 1, 0);
        sky();
        glTranslatef(-px, -py, -pz);
        glEnable(GL_FOG); glFogfv(GL_FOG_COLOR, fog);
        glDisable(GL_TEXTURE_2D); if (nycnear) glCallList(lists); draw_sub(0);
        glEnable(GL_TEXTURE_2D);
        for (int s = 0; s < 3; s++) { glBindTexture(GL_TEXTURE_2D, ta[s]); if (nycnear) glCallList(lists + 1 + s); draw_sub(1 + s); }
        /* glowing windows pass */
        glFogfv(GL_FOG_COLOR, blk);
        glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE); glDepthFunc(GL_LEQUAL); glDepthMask(GL_FALSE);
        for (int s = 0; s < 3; s++) { glBindTexture(GL_TEXTURE_2D, tb[s]); if (nycnear) glCallList(lists + 1 + s); draw_sub(1 + s); }
        glDepthMask(GL_TRUE); glDepthFunc(GL_LESS); glDisable(GL_BLEND);
        /* HUD */
        glDisable(GL_FOG); glDisable(GL_TEXTURE_2D); glDisable(GL_DEPTH_TEST);
        glMatrixMode(GL_PROJECTION); glLoadIdentity(); glOrtho(0, W, 0, Hh, -1, 1);
        glMatrixMode(GL_MODELVIEW); glLoadIdentity();
        if (fr++ % 6 == 0) {
            _snprintf(l1, sizeof l1, "NYC Flight  -  %s", zone(px, pz));
            _snprintf(l2, sizeof l2, "Altitude %d m   Speed %d m/s   %s", (int)py, (int)sv2, cruise ? "Cruise ON" : "");
        }
        text(14, Hh - 28, l1); text(14, Hh - 52, l2);
        text(14, 16, "WASD move  Space/C up/down  Shift boost  F cruise  Drag mouse or arrows to look  Esc quit");
        glEnable(GL_DEPTH_TEST);
        SwapBuffers(dc);
        Sleep(1);
    }
    wglMakeCurrent(NULL, NULL); wglDeleteContext(rc);
    return 0;
}
