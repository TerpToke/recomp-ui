/* psx_model_db.c on files built here: a model, a level of one room, and the
 * older kind of level. No game data. */
#include "psx_model.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { W = 64, H = 64, RAW = 576 * 2 * 256, OLD_RAW = 448 * 2 * 4, MOST = 2048 + RAW };

static int failed;
static void expect(int ok, const char* what) {
    if (!ok) { fprintf(stderr, "FAIL psx_model_db: %s\n", what); failed = 1; }
}
static void w16(uint8_t* p, int v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void w32(uint8_t* p, int v) { w16(p, v); w16(p + 2, v >> 16); }

static const int kX[4] = {-100, 100, -100, 100}, kY[4] = {-100, -100, 100, 100};

/* Four corners of a face: 4-bit texels, palette at `x`, `y`. */
static void texture(uint8_t* t, int x, int y, int page) {
    t[4] = 3; t[9] = 3; t[10] = 3; t[11] = 3;
    w16(t + 2, y << 6 | x / 16);
    w16(t + 6, page);
}

/* The picture: 4 x 4 texels of colour 1, and in their third line the palette that makes it red. */
static void picture(uint8_t* raw, int line) {
    for (int y = 0; y < 4; ++y) memset(raw + line * y, y == 2 ? 0 : 0x11, 2);
    w16(raw + line * 2 + 2, 31);
}

/* Model 5: a square 200 across. */
static size_t model(uint8_t* f) {
    memset(f, 0, MOST);
    w32(f, (int)0xC0DE0001u);
    w16(f + 4, 2);
    w32(f + 8, -1);
    w32(f + 12, (int)(5u << 21));
    uint8_t* m = f + 16;
    w16(m + 16, 4); w32(m + 20, 32); w32(m + 24, 64); w32(m + 28, 64);
    for (int i = 0; i < 4; ++i) { w16(m + 32 + 8 * i, kX[i]); w16(m + 34 + 8 * i, kY[i]); }
    uint8_t* q = m + 64;
    w16(q, 0x2C); w16(q + 2, 1);
    for (int i = 0; i < 4; ++i) q[8 + i] = (uint8_t)i;
    memset(q + 12, 128, 3);
    texture(q + 16, 0, 258, 16);
    w16(q + 28, 0xFF);
    uint8_t* raw = q + 32;
    picture(raw, 1152);
    return (size_t)(raw + RAW - f);
}

/* A shape: the same square lying flat, seen from above. */
static size_t shape(uint8_t* s, int old) {
    w32(s + 20, 4); w32(s + 24, 28 + 48);
    for (int i = 0; i < 4; ++i) {
        uint8_t* v = s + 28 + 12 * i;
        w16(v, kX[i]); w16(v + 4, -kY[i]);
        memset(v + 8, 128, 3);
    }
    uint8_t* q = s + 76;
    w16(q, 0x61); w16(q + 2, 1);
    for (int i = 0; i < 4; ++i) q[4 + i] = (uint8_t)i;
    q += 8;
    if (old) { texture(q, 512, 2, 8); q += 12; }
    else q += 4;
    w16(q, 0xFF);
    return (size_t)(q + 4 - s);
}

static size_t shapes(uint8_t* f, size_t sizes, int old) {
    const size_t at = sizes + 4, len = shape(f + at + 8, old);
    w32(f + at, 1); w32(f + at + 4, (int)len);
    w32(f + sizes, (int)len + 8);
    return at + 8 + len;
}

static size_t level(uint8_t* f) {
    memset(f, 0, MOST);
    w32(f + 12, 1);                         /* one room, at 0 0 0, and an empty list */
    size_t at = shapes(f, 16 + 112 + 4, 0);
    w32(f + at, 1);
    texture(f + at + 4, 0, 258, 16);
    at += 16;
    picture(f + at, 1152);
    return at + RAW;
}

static size_t older(uint8_t* f) {
    memset(f, 0, MOST);
    w32(f + 4, 1);
    const size_t at = shapes(f, 8 + 1000, 1);
    picture(f + at, 896);
    return at + OLD_RAW;
}

static uint8_t rgba[W * H * 4];
static int red(PsxModel* m, float pitch) {
    PsxModelView v = {0};
    v.zoom = 1.0f;
    v.pitch = pitch;
    if (!m || !psx_model_render(m, &v, rgba, W, H)) return 0;
    const uint8_t* mid = rgba + (H / 2 * W + W / 2) * 4;
    return mid[3] == 255 && mid[0] > 100 && mid[1] == 0 && mid[2] == 0;
}

int main(void) {
    static size_t (*const build[3])(uint8_t*) = {model, level, older};
    static const char* const what[3] = {"a model, red from its picture", "a level, red from above", "an older level, red from above"};
    uint8_t* file = (uint8_t*)malloc(MOST);
    if (!file) return 1;
    srand(1);
    for (int kind = 0; kind < 3; ++kind) {
        const size_t len = build[kind](file), head = len - (kind == 2 ? OLD_RAW : RAW);
        PsxModel* m = psx_model_parse_item(file, len, 5);
        expect(m && psx_model_triangles(m) == 2, "two triangles");
        expect(m && psx_model_is_place(m) == (kind != 0), "a level is a place, a model is not");
        expect(red(m, kind ? 1.2f : 0.0f), what[kind]);
        psx_model_free(m);
        if (!kind) expect(!psx_model_parse_item(file, len, 6), "no such model");
        expect(!psx_model_parse_item(file, len - 1, 5), "a picture cut short");
        m = psx_model_parse_item(file, head, 5);
        expect(m && psx_model_triangles(m) == 2, "plain without its picture");
        psx_model_free(m);
        if (kind) {   /* an empty palette: a wall, not a hole */
            memset(file + head + (kind == 2 ? 896 : 1152) * 2, 0, 4);
            m = psx_model_parse_item(file, len, 5);
            red(m, 1.2f);
            expect(rgba[(H / 2 * W + W / 2) * 4 + 3] == 255, "plain without its palette");
            psx_model_free(m);
        }
        /* Damaged anywhere, it may draw wrong but never reads outside. */
        for (int n = 0; n < 1500; ++n) {
            const size_t size = n % 3 ? len : (size_t)rand() % (head + 1);
            uint8_t* bad = (uint8_t*)malloc(size + 1);
            if (!bad) return 1;
            memcpy(bad, file, size);
            for (int k = 0; k <= n % 4 && size; ++k) bad[(size_t)rand() % (size < head ? size : head)] = (uint8_t)rand();
            m = psx_model_parse_item(bad, size, 5);
            if (m) red(m, 0.8f);
            psx_model_free(m);
            free(bad);
        }
    }
    free(file);
    if (!failed) printf("psx_model_db_test: all checks passed\n");
    return failed;
}
