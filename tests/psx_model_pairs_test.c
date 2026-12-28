/* psx_model_pairs.c on three files built here: a square of two halves, one a
 * step up from the other, and a loose square. No game data. */
#include "psx_model.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { W = 64, H = 64, HIE = 1024 + 44 + 80, MODEL = 36 + 24 + 4 + 24 + 4, MOD = 3072 + 3 * MODEL, RAW = 448 * 2 * 4, SIZE = HIE + MOD + RAW };

static int failed;
static void expect(int ok, const char* what) {
    if (!ok) { fprintf(stderr, "FAIL psx_model_pairs: %s\n", what); failed = 1; }
}
static void w16(uint8_t* p, int v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void w32(uint8_t* p, int v) { w16(p, v); w16(p + 2, v >> 16); }

/* A flat square 200 across. Textured with 4-bit texels from page 8, palette line 2. */
static void square(uint8_t* m) {
    w32(m + 20, 141); w16(m + 24, 4); w32(m + 28, 60); w32(m + 32, 60);
    static const int x[4] = {-100, 100, -100, 100}, y[4] = {-100, -100, 100, 100};
    for (int i = 0; i < 4; i += 2) {   /* x0 y0 z0 z1 x1 y1 */
        uint8_t* p = m + 36 + 6 * i;
        w16(p, x[i]); w16(p + 2, y[i]); w16(p + 8, x[i + 1]); w16(p + 10, y[i + 1]);
    }
    uint8_t* f = m + 60;
    w16(f, 0x2C); w16(f + 2, 1);
    for (int i = 0; i < 4; ++i) f[8 + i] = (uint8_t)i;
    memset(f + 12, 128, 3);
    uint8_t* t = f + 16;
    w16(t + 2, 2 << 6 | 32); w16(t + 6, 8);   /* palette at 512, 2 */
    t[4] = 3; t[9] = 3; t[10] = 3; t[11] = 3;
    w16(m + 88, 0xFF);
}

static void build(uint8_t* f) {
    memset(f, 0, SIZE);
    w32(f, 1024);
    w16(f + 1024, 2);
    for (int i = 0; i < 2; ++i) {
        uint8_t* p = f + 1024 + 44 + 40 * i;
        w16(p + 2, i + 1);
        w32(p + 24, i ? -200 : 7777);          /* the root's own place is ignored */
        w32(p + 36, i);
    }
    uint8_t* m = f + HIE;
    w32(m + 4, MODEL); w32(m + 4 * 767, 2 * MODEL);
    for (int i = 0; i < 3; ++i) square(m + 3072 + MODEL * i);
    uint8_t* raw = m + MOD;
    for (int y = 0; y < 4; ++y) memset(raw + 896 * y, y == 2 ? 0 : 0x11, y == 2 ? 0 : 2);
    w16(raw + 896 * 2 + 2, 31);                /* colour 1 is red */
}

int main(void) {
    uint8_t* file = (uint8_t*)malloc(SIZE);
    static uint8_t rgba[W * H * 4];
    if (!file) return 1;
    build(file);
    PsxModelView v = {0};
    v.zoom = 1.0f;
    PsxModel* m = psx_model_parse_item(file, SIZE, 1);
    expect(m && psx_model_triangles(m) == 4 && psx_model_frames(m) == 1, "a figure of two parts");
    expect(psx_model_render(m, &v, rgba, W, H), "it draws");
    const uint8_t* mid = rgba + (H / 4 * W + W / 2) * 4;
    expect(mid[3] == 255 && mid[0] > 100 && mid[1] == 0 && mid[2] == 0, "red, from the picture's palette");
    expect(psx_model_aspect(m, 0, 0, 0) < 0.8f, "the second stands on the first");
    psx_model_free(m);
    m = psx_model_parse_item(file, SIZE, 1767);
    expect(m && psx_model_triangles(m) == 2, "a model by itself");
    psx_model_free(m);
    expect(!psx_model_parse_item(file, SIZE, 2), "no second figure");
    expect(!psx_model_parse_item(file, SIZE, 1500), "no such model");
    expect(!psx_model_parse_item(file, SIZE - 1, 1), "a picture cut short");
    /* Damaged anywhere, it may draw wrong but never reads outside. */
    srand(1);
    for (int n = 0; n < 3000; ++n) {
        const size_t len = n % 3 ? SIZE : (size_t)(rand() % SIZE);
        uint8_t* bad = (uint8_t*)malloc(len + 1);
        if (!bad) return 1;
        memcpy(bad, file, len);
        for (int k = 0; k <= n % 4 && len; ++k) bad[n % 2 && len > HIE ? HIE + (size_t)rand() % (len - HIE) : (size_t)rand() % len] = (uint8_t)rand();
        m = psx_model_parse_item(bad, len, n % 5 ? 1 : 1767);
        if (m) psx_model_render(m, &v, rgba, W, H);
        psx_model_free(m);
        free(bad);
    }
    free(file);
    if (!failed) printf("psx_model_pairs_test: all checks passed\n");
    return failed;
}
