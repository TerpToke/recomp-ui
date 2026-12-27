/* psx_model.c on a model built here: a square card, red on one side and blue
 * on the other, that steps aside in its second pose. No game data. */
#include "psx_model.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { W = 64, H = 64, BODY = 0x30, SIZE = 1280 };

static void w16(uint8_t* f, int at, int v) { f[BODY + at] = (uint8_t)v; f[BODY + at + 1] = (uint8_t)(v >> 8); }
static void w32(uint8_t* f, int at, int v) { w16(f, at, v); w16(f, at + 2, v >> 16); }
static void matrix(uint8_t* f, int at, int x) {
    for (int i = 0; i < 9; ++i) w16(f, at + 2 * i, i % 4 == 0 ? 4096 : 0);
    w32(f, at + 20, x);
}

/* body: +60 two part offsets and two texture offsets; the parts, then sections. */
static void build(uint8_t* f) {
    enum { ROOT = 80, CARD = 180, TEX = 280, CLUT = 320, MATS = 380, MESH = 460, BLUE = 540 };
    memset(f, 0, SIZE);
    memcpy(f + 16, "3DACTOR_MAX", 12);
    memcpy(f + 32, "TERMINATOR", 11);
    w32(f, 4, 2); w32(f, 8, 2); w32(f, 12, 1); w32(f, 16, 0);
    w32(f, 32, MATS); w32(f, 52, CLUT); w32(f, 56, MESH);
    w32(f, 60, ROOT); w32(f, 64, CARD); w32(f, 68, TEX); w32(f, 72, BLUE);
    memcpy(f + BODY + ROOT, "root", 4);
    matrix(f, ROOT + 28, 9999);              /* where a level would put it: ignored */
    w32(f, ROOT + 68, -1);
    w16(f, ROOT + 72, 1); w32(f, ROOT + 76, 1);
    memcpy(f + BODY + CARD, "card", 4);
    w16(f, CARD + 8, 4); w16(f, CARD + 10, 2); w16(f, CARD + 14, 2);
    w16(f, MATS, 0); w16(f, MATS + 2, 1);
    matrix(f, MATS + 4, 0); matrix(f, MATS + 36, 100);
    /* a 4x4 texture: red on the left, blue on the right */
    w16(f, TEX + 16, 4); w16(f, TEX + 18, 4); f[BODY + TEX + 21] = 4;
    for (int i = 0; i < 4; ++i) { f[BODY + TEX + 24 + 2 * i] = 0x11; f[BODY + TEX + 25 + 2 * i] = 0x22; }
    /* and one all blue */
    w16(f, BLUE + 16, 4); w16(f, BLUE + 18, 4); f[BODY + BLUE + 21] = 4;
    memset(f + BODY + BLUE + 24, 0x22, 8);
    w16(f, CLUT + 2, 31); w16(f, CLUT + 4, 31 << 10);
    static const int xy[4][2] = {{-100, 100}, {100, 100}, {-100, -100}, {100, -100}};
    static const int uv[4] = {0, 4, 4 << 8, 4 | 4 << 8};
    static const int tri[2][3] = {{0, 1, 2}, {1, 3, 2}};
    for (int i = 0; i < 4; ++i) { w16(f, MESH + 8 * i, xy[i][0]); w16(f, MESH + 8 * i + 2, xy[i][1]); }
    for (int i = 0; i < 2; ++i) {
        const int at = MESH + 32 + 20 * i;
        for (int j = 0; j < 3; ++j) { f[BODY + at + j] = (uint8_t)tri[i][j]; w16(f, at + 14 + 2 * j, uv[tri[i][j]]); }
        w16(f, at + 8, 4096);
        w16(f, at + 10, 0x7FFF);
    }
}

static int failed;
static void expect(int ok, const char* what) {
    if (!ok) { fprintf(stderr, "FAIL psx_model: %s\n", what); failed = 1; }
}
static const uint8_t* at(const uint8_t* rgba, int x, int y) { return rgba + (y * W + x) * 4; }

/* Three moves, the second left empty: 0 1, and 1 with the blue texture on, then as it is. */
static void moves(uint8_t* f) {
    enum { AT = 800 };
    w32(f, 24, AT);
    w32(f, AT, 3); w16(f, AT + 6, 8);
    w32(f, AT + 16, 2); w32(f, AT + 20, 40);
    w32(f, AT + 24, 0); w32(f, AT + 28, 56);
    w32(f, AT + 32, 2); w32(f, AT + 36, 56);
    w16(f, AT + 40, 0); w16(f, AT + 42, 0x1FFE);
    w16(f, AT + 48, 1); w16(f, AT + 50, 0x1FFE);
    w16(f, AT + 56, 1); w16(f, AT + 58, 0x1F00); w16(f, AT + 60, 1);
    w16(f, AT + 64, 99); w16(f, AT + 66, 0x1FFE);
}

/* Bands in another order than drawn alone, as threads might take them. */
static void backwards(void (*band)(void* job, int i), void* job, int bands) {
    while (bands-- > 0) band(job, bands);
}

int main(void) {
    static uint8_t file[SIZE], rgba[W * H * 4];
    build(file);
    PsxModel* a = psx_model_parse(file, sizeof file);
    expect(a != NULL, "parses");
    if (!a) return 1;
    expect(psx_model_triangles(a) == 2 && psx_model_frames(a) == 2, "two triangles, two poses");
    PsxModelView v = {0};
    v.zoom = 0.5f;
    expect(psx_model_render(a, &v, rgba, W, H), "draws");
    const uint8_t *left = at(rgba, 25, 32), *right = at(rgba, 39, 32);
    expect(left[3] == 255 && left[0] > 150 && left[2] < 60, "red on the viewer's left");
    expect(right[3] == 255 && right[2] > 150 && right[0] < 60, "blue on the viewer's right");
    expect(at(rgba, 2, 2)[3] == 0, "clear around it");
    static uint8_t shared[W * H * 4];
    v.zoom = 1.3f;
    v.yaw = 0.7f;
    psx_model_render(a, &v, rgba, W, H);
    memset(shared, 0xAA, sizeof shared);
    expect(psx_model_render_shared(a, &v, shared, W, H, backwards) && !memcmp(rgba, shared, sizeof shared),
           "shared out, the same picture");
    v.zoom = 0.5f;
    v.yaw = 3.14159265f;
    psx_model_render(a, &v, rgba, W, H);
    expect(at(rgba, 25, 32)[2] > 100, "turned round, the sides swap");
    v.yaw = 0.0f;
    v.first = 0; v.last = v.from = v.to = 1;   /* both poses fit; the second is shown */
    psx_model_render(a, &v, rgba, W, H);
    expect(at(rgba, 25, 32)[3] == 0 && at(rgba, 40, 32)[3] == 255, "the second pose has moved right");
    v.in_place = 1;
    psx_model_render(a, &v, rgba, W, H);
    expect(at(rgba, 25, 32)[3] == 255 && at(rgba, 39, 32)[3] == 255, "in place, it stays in the middle");
    v.in_place = 0;
    psx_model_render(a, &v, rgba, W, H);
    expect(at(rgba, 25, 32)[3] == 0, "and moves again without it");
    expect(psx_model_aspect(a, 0, 1, 1) < psx_model_aspect(a, 0, 1, 0), "in place, it needs less room");
    v.first = v.last = v.from = v.to = 0;
    v.texture = 2;
    psx_model_render(a, &v, rgba, W, H);
    expect(at(rgba, 25, 32)[2] > 150 && at(rgba, 39, 32)[2] > 150, "all of it in the second texture");
    v.texture = 99;
    psx_model_render(a, &v, rgba, W, H);
    expect(at(rgba, 25, 32)[0] > 150 && at(rgba, 39, 32)[2] > 150, "a texture it doesn't have changes nothing");
    v.texture = 0;
    v.console = 1;
    expect(psx_model_render(a, &v, rgba, W, H), "draws as the console would");
    psx_model_free(a);

    /* the card switched off in its second pose */
    w32(file, 44, 600);
    w32(file, 80 + 64, -1);
    w32(file, 180 + 64, 4);
    file[BODY + 604] = 1;
    a = psx_model_parse(file, sizeof file);
    expect(a != NULL, "parses with switches");
    if (!a) return 1;
    memset(&v, 0, sizeof v);
    v.zoom = 0.5f;
    psx_model_render(a, &v, rgba, W, H);
    expect(at(rgba, 25, 32)[3] == 255, "shown where its switch is on");
    v.last = v.to = 1; v.blend = 0.5f;
    psx_model_render(a, &v, rgba, W, H);
    expect(at(rgba, 32, 32)[3] == 255, "still there on the way to the next pose");
    v.from = 1; v.blend = 0.0f;
    psx_model_render(a, &v, rgba, W, H);
    int drawn = 0;
    for (int i = 0; i < W * H; ++i) drawn |= rgba[4 * i + 3];
    expect(!drawn, "gone where it is off");
    v.first = 1;
    expect(psx_model_render(a, &v, rgba, W, H), "and nothing to show is not an error");
    psx_model_free(a);
    build(file);

    expect(psx_model_moves(NULL) == 0, "no model, no moves");
    moves(file);
    a = psx_model_parse(file, sizeof file);
    expect(a != NULL, "parses with moves");
    if (!a) return 1;
    const PsxModelStep* step = NULL;
    expect(psx_model_moves(a) == 2 && psx_model_move(a, 2, &step) == 0, "the empty one is left out");
    expect(psx_model_move(a, 0, &step) == 2 && step[0].pose == 0 && step[1].pose == 1 && !step[0].skin, "the first");
    expect(psx_model_move(a, 1, &step) == 2 && step[0].pose == 1 && step[0].skin == 2 && step[1].pose == 1 && !step[1].skin,
           "the last, its second pose brought back in range");
    memset(&v, 0, sizeof v);
    v.zoom = 0.5f;
    v.skin = 2;
    psx_model_render(a, &v, rgba, W, H);
    expect(at(rgba, 25, 32)[2] > 150 && at(rgba, 39, 32)[2] > 150, "the second texture in place of the first");
    psx_model_free(a);
    build(file);

    /* the textures in a piece of their own */
    memmove(file + BODY + 16, file + BODY, SIZE - BODY - 16);
    memset(file + 32, 0, 32);
    memcpy(file + 16, "3DA MODEL", 10);
    memcpy(file + 32, "3DA TEXTURE", 12);
    memcpy(file + 48, "TERMINATOR", 11);
    file[28] = 24;   /* each now 24 bytes on from where its offset says... */
    file[BODY + 16 + 68] -= 24;
    file[BODY + 16 + 72] -= 24;
    a = psx_model_parse(file, sizeof file);
    expect(a != NULL, "parses with its textures apart");
    if (!a) return 1;
    v.skin = 0;
    psx_model_render(a, &v, rgba, W, H);
    expect(at(rgba, 25, 32)[0] > 150 && at(rgba, 39, 32)[2] > 150, "and finds them");
    psx_model_free(a);
    build(file);

    expect(psx_model_parse(file, 100) == NULL, "too short");
    file[16] = 'X';
    expect(psx_model_parse(file, sizeof file) == NULL, "not an actor");
    /* Damaged files are refused or drawn wrong, never read past their end. */
    srand(7);
    for (int n = 0; n < 4000; ++n) {
        build(file);
        moves(file);
        if (n % 3 == 0) for (int i = 0; i < 2; ++i) file[BODY + 800 + rand() % 72] = (uint8_t)rand();
        for (int i = 0; i < 3; ++i) file[BODY + rand() % 560] = (uint8_t)rand();
        const size_t len = n % 4 ? sizeof file : (size_t)(rand() % SIZE);
        uint8_t* exact = (uint8_t*)malloc(len ? len : 1);
        if (!exact) return 1;
        memcpy(exact, file, len);
        PsxModel* b = psx_model_parse(exact, len);
        if (b) {
            PsxModelView w = {0};
            w.last = 1; w.to = 1; w.blend = 0.5f; w.zoom = 1.0f; w.yaw = 0.4f; w.console = n & 1; w.in_place = n & 2;
            psx_model_render(b, &w, rgba, 24, 24);
            psx_model_free(b);
        }
        free(exact);
    }
    return failed;
}
