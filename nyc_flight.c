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
static Buf FL, SD; /* FL: x y z r g b   SD: x y z r g b u v */
static void bp(Buf *b, const float *v, int k) {
    while (b->n + k > b->c) { b->c = b->c ? b->c * 2 : (1 << 20); b->d = (float *)realloc(b->d, (size_t)b->c * sizeof(float)); }
    memcpy(b->d + b->n, v, (size_t)k * sizeof(float));
    b->n += k;
}

/* ---------- collision boxes (local frame) ---------- */
typedef struct { float x0, x1, y1, z0, z1; } Bx;
static Bx *BXs; static int nb, cb;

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
    float v[8] = { rx, y, rz, c[0] * l, c[1] * l, c[2] * l, u, t }; bp(&SD, v, 8);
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
        if (win) {
            sv(px[i], y0, pz[i], c, l, u0, v0); sv(px[j], y0, pz[j], c, l, u1, v0); sv(px[j], y1, pz[j], c, l, u1, v1);
            sv(px[i], y0, pz[i], c, l, u0, v0); sv(px[j], y1, pz[j], c, l, u1, v1); sv(px[i], y1, pz[i], c, l, u0, v1);
        } else {
            fv(px[i], y0, pz[i], c, l); fv(px[j], y0, pz[j], c, l); fv(px[j], y1, pz[j], c, l);
            fv(px[i], y0, pz[i], c, l); fv(px[j], y1, pz[j], c, l); fv(px[i], y1, pz[i], c, l);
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
    if (r < .22f) { c[0] = .55f + R() * .15f; c[1] = .3f + R() * .06f; c[2] = .24f; }              /* brick */
    else if (r < .5f) { float g = .4f + .3f * R(); c[0] = g * .75f; c[1] = g * .95f; c[2] = g + .15f; } /* glass */
    else if (r < .65f) { float g = .62f + .2f * R(); c[0] = g; c[1] = g * .95f; c[2] = g * .82f; }     /* limestone */
    else { float g = .3f + .35f * R(); c[0] = g; c[1] = g + .03f; c[2] = g + .08f; }                   /* concrete */
}
/* building with NYC-style setbacks and a spire on the tall ones */
static void bld(float cx, float cz, float h, const float *c) {
    if (h < 60) { addbox(cx - 20, cz - 15, cx + 20, cz + 15, 1, h, c, 1, 1, R() * 8, R()); }
    else if (h < 200) { float t[6] = { 20, 15, h * .7f, 13, 10, h }; tower(cx, cz, t, 2, c); }
    else { float t[12] = { 20, 15, h * .5f, 15, 11.5f, h * .75f, 9, 7, h * .93f, 2.5f, 2.5f, h }; tower(cx, cz, t, 4, c); }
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
    for (int i = 0; i < 3; i++) if (fabsf(SPOTS[i][0] - x) < 35 && fabsf(SPOTS[i][1] - z) < 30) return 1;
    return 0;
}
static const float GR[3] = { .2f, .2f, .23f }, PK[3] = { .18f, .42f, .2f };

/* outer-borough low-rise grid with a wobbly coastline */
static void region(float x0, float x1, float z0, float z1, float dens, float wob) {
    for (float cx = ceilf(x0 / 50) * 50 + 25; cx < x1; cx += 50)
        for (float cz = ceilf(z0 / 40) * 40 + 20; cz < z1; cz += 40) {
            float de = fminf(fminf(cx - x0, x1 - cx), fminf(cz - z0, z1 - cz));
            float ins = wob * (.6f + .4f * sinf(cz * .0021f + cx * .0007f)) + wob * .5f * sinf(cx * .0031f + 1.7f);
            if (de < ins) continue;
            fquad(cx - 25, cz - 20, cx + 25, cz + 20, 1, GR, 1);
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
    for (int i = -8; i < 8; i++) for (int j = -100; j < 100; j++) {
        float cx = i * 50 + 25.f, cz = j * 40 + 20.f;
        float hw = cz < -3200 ? 400 * (.45f + .55f * (cz + 4000) / 800) : 400;
        if (fabsf(cx) > hw - 10) continue;
        int park = cz > 520 && cz < 1500 && fabsf(cx) < 150;
        fquad(cx - 25, cz - 20, cx + 25, cz + 20, park ? 2.f : 1.f, park ? PK : GR, 1);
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
    const float esb[12] = { 18, 14, 250, 12, 9, 800, 6, 4.5f, 1000, 1.5f, 1.5f, 1180 };
    const float chr[12] = { 12, 12, 450, 8, 8, 700, 4, 4, 820, 1, 1, 920 };
    const float wtc[6] = { 15, 15, 1100, 1.5f, 1.5f, 1500 };
    const float cesb[3] = { .78f, .76f, .7f }, cchr[3] = { .82f, .84f, .88f }, cwtc[3] = { .65f, .78f, .9f };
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
static int hit(float x, float y, float z) {
    float lx = x * cA + z * sA, lz = -x * sA + z * cA;
    for (int i = 0; i < nb; i++) { const Bx *b = &BXs[i]; if (y < b->y1 && lx > b->x0 && lx < b->x1 && lz > b->z0 && lz < b->z1) return 1; }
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
static void make_textures(GLuint *ta, GLuint *tb) {
    static unsigned char A[TS * TS * 4], B[TS * TS * 4]; int lit[8][8];
    srand(12345);
    for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) lit[y][x] = (rand() % 100) < 45;
    for (int y = 0; y < TS; y++) for (int x = 0; x < TS; x++) {
        int lx = x % 16, ly = y % 16, win = lx >= 4 && lx < 12 && ly >= 3 && ly < 13, on = lit[y / 16][x / 16];
        unsigned char *a = &A[(y * TS + x) * 4], *b = &B[(y * TS + x) * 4];
        if (!win) { a[0] = 235; a[1] = 235; a[2] = 240; b[0] = b[1] = b[2] = 0; }
        else if (on) { a[0] = 235; a[1] = 205; a[2] = 150; b[0] = 255; b[1] = 200; b[2] = 110; }
        else { a[0] = 70; a[1] = 80; a[2] = 100; b[0] = b[1] = b[2] = 0; }
        a[3] = b[3] = 255;
    }
    *ta = mkgl(A); *tb = mkgl(B);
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
    GLuint ta, tb; make_textures(&ta, &tb);
    float fog[4] = { .7f, .62f, .8f, 1 }, blk[4] = { 0, 0, 0, 1 };
    glClearColor(fog[0], fog[1], fog[2], 1); glEnable(GL_DEPTH_TEST);
    glEnableClientState(GL_VERTEX_ARRAY); glEnableClientState(GL_COLOR_ARRAY);
    GLuint lists = glGenLists(2);
    glVertexPointer(3, GL_FLOAT, 24, FL.d); glColorPointer(3, GL_FLOAT, 24, FL.d + 3);
    glNewList(lists, GL_COMPILE); glDrawArrays(GL_TRIANGLES, 0, FL.n / 6); glEndList();
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glVertexPointer(3, GL_FLOAT, 32, SD.d); glColorPointer(3, GL_FLOAT, 32, SD.d + 3); glTexCoordPointer(2, GL_FLOAT, 32, SD.d + 6);
    glNewList(lists + 1, GL_COMPILE); glDrawArrays(GL_TRIANGLES, 0, SD.n / 8); glEndList();
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    free(FL.d); free(SD.d);
    glDisableClientState(GL_VERTEX_ARRAY); glDisableClientState(GL_COLOR_ARRAY);
    glFogi(GL_FOG_MODE, GL_EXP2); glFogf(GL_FOG_DENSITY, .00020f);

    { HMODULE h = LoadLibraryA("xinput1_4.dll"); if (!h) h = LoadLibraryA("xinput1_3.dll"); if (!h) h = LoadLibraryA("xinput9_1_0.dll");
      if (h) xget = (XGS)(void *)GetProcAddress(h, "XInputGetState"); }

    rotp(0, -300, &px, &pz); py = 800; yaw = atan2f(-sA, -cA); pitch = -.15f;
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

        glViewport(0, 0, W, Hh);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glMatrixMode(GL_PROJECTION); glLoadIdentity();
        { float fov = 1.0f + (sv2 / 1200.f > .35f ? .35f : sv2 / 1200.f), nr = 2, t = nr * tanf(fov * .5f), r = t * (float)W / (float)Hh;
          glFrustum(-r, r, -t, t, nr, 30000); }
        glMatrixMode(GL_MODELVIEW); glLoadIdentity();
        glRotatef(-pitch * 57.29578f, 1, 0, 0); glRotatef(yaw * 57.29578f, 0, 1, 0); glTranslatef(-px, -py, -pz);
        glEnable(GL_FOG); glFogfv(GL_FOG_COLOR, fog);
        glDisable(GL_TEXTURE_2D); glCallList(lists);
        glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D, ta); glCallList(lists + 1);
        /* glowing windows pass */
        glBindTexture(GL_TEXTURE_2D, tb); glFogfv(GL_FOG_COLOR, blk);
        glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE); glDepthFunc(GL_LEQUAL); glDepthMask(GL_FALSE);
        glCallList(lists + 1);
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
