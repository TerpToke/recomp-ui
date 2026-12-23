/* psx_bzz.c and psx_model_bzz.c on an archive built here: one red square that
 * steps aside in its second pose, two small pictures and a sound. No game data. */
#include "psx_bzz.h"
#include "psx_model.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { W = 64, H = 64, ALIGN = 2048 };

static int failed;
static void expect(int ok, const char* what) {
    if (!ok) { fprintf(stderr, "FAIL psx_bzz: %s\n", what); failed = 1; }
}

typedef struct { uint8_t b[4096]; int n; } Buf;
static void w8(Buf* f, int v) { f->b[f->n++] = (uint8_t)v; }
static void w16(Buf* f, int v) { w8(f, v); w8(f, v >> 8); }
static void w32(Buf* f, unsigned v) { w16(f, (int)(v & 0xFFFF)); w16(f, (int)(v >> 16)); }

/* Packs with literals only, and one back-reference when the data opens with a run. */
static int pack(uint8_t* out, const Buf* f) {
    int run = 1, n = 4, tokens = 0, at = 0, flag = 0;
    while (run < 20 && f->b[run] == f->b[0]) ++run;
    out[0] = 3;   /* 4 length bits */
    while (at < f->n) {
        if (tokens % 8 == 0) { flag = n; out[n++] = 0; }
        if (at == 1 && run >= 4) {   /* distance 1, length 3 */
            out[n++] = 0;
            out[n++] = 1 << 4;
            at += 3;
        } else {
            out[flag] |= (uint8_t)(1 << tokens % 8);
            out[n++] = f->b[at++];
        }
        ++tokens;
    }
    out[1] = 0;
    out[2] = (uint8_t)((tokens - 1) >> 8);
    out[3] = (uint8_t)(tokens - 1);
    return n;
}

static void tim(Buf* f, int x, int y, int color) {   /* 4 x 2, one colour, its left column see-through */
    w32(f, 0x10); w32(f, 8);
    w32(f, 12 + 32); w16(f, 0); w16(f, 480); w16(f, 16); w16(f, 1);
    w16(f, 0); w16(f, color);
    for (int i = 2; i < 16; ++i) w16(f, 0);
    w32(f, 12 + 4); w16(f, x); w16(f, y); w16(f, 1); w16(f, 2);
    w16(f, 0x1110); w16(f, 0x1110);
}

static size_t build(uint8_t* file) {
    static Buf script, pictures, models;
    memset(&script, 0, sizeof script); memset(&pictures, 0, sizeof pictures); memset(&models, 0, sizeof models);
    tim(&pictures, 640, 0, 31 << 5);
    const int second = pictures.n;
    tim(&pictures, 644, 0, 31 << 10);
    const int pictures_end = pictures.n;
    w32(&pictures, 0x108); w32(&pictures, 0x118);                /* a bank: its table's place, */
    for (int i = 0; i < 128; ++i) w16(&pictures, 0);             /* programs, one sound */
    for (int i = 0; i < 4; ++i) w16(&pictures, 0);
    w16(&pictures, 2048); w16(&pictures, 0); w16(&pictures, 0); w16(&pictures, 1);
    w32(&pictures, 0); w32(&pictures, 16);                       /* and two recordings */
    const int body = pictures.n;
    for (int i = 0; i < 48; ++i) w8(&pictures, i == 17 ? 0 : i == 33 ? 1 : i % 16 < 2 ? 0 : i < 16 ? 0 : 0x11);

    Buf* m = &models;
    w32(m, 0x41); w32(m, 0); w32(m, 1);                          /* one object: */
    w32(m, 28 + 24); w32(m, 4); w32(m, 28 + 24 + 32); w32(m, 1); /* 4 vertices, 1 normal */
    w32(m, 28); w32(m, 1); w32(m, 0);                            /* 1 polygon */
    w32(m, 0x24000000); w32(m, 0x0000FF);                        /* flat, four corners, red */
    w16(m, 0); w16(m, 0); w16(m, 1); w16(m, 2); w16(m, 3); w16(m, 0);
    w32(m, 0);
    for (int i = 0; i < 4; ++i) { w16(m, i & 1 ? 100 : -100); w16(m, i & 2 ? 100 : -100); w16(m, 0); w16(m, 0); }
    w16(m, 0); w16(m, 0); w16(m, 4096); w16(m, 0);
    const int skeleton = m->n;
    w32(m, 0x10050); w32(m, 1);
    w16(m, 6); w16(m, 2); w32(m, 0);
    w16(m, 1); w8(m, 0x02); w8(m, 2); w32(m, 1);                 /* part 1 draws object 1 */
    w16(m, 1); w8(m, 0x03); w8(m, 2); w32(m, 0);                 /* and hangs from nothing */
    const int motion = m->n;
    w32(m, 0x20050); w32(m, 2);
    for (int i = 0; i < 2; ++i) {
        w16(m, 6); w16(m, 1); w32(m, (unsigned)i);
        w16(m, 1); w8(m, 0x81); w8(m, 4); w32(m, i ? 100 : 0); w32(m, 0); w32(m, 0);
    }
    const int blink = m->n;
    w32(m, 0x30050); w32(m, 2);                                  /* there, then hidden */
    w16(m, 6); w16(m, 1); w32(m, 0);
    w16(m, 1); w8(m, 0x81); w8(m, 4); w32(m, 0); w32(m, 0); w32(m, 0);
    w16(m, 3); w16(m, 1); w32(m, 1);
    w16(m, 1); w8(m, 0xB8); w8(m, 1);
    const int end = m->n;

    Buf* s = &script;
    w32(s, 0x4B); w32(s, 0);
    w32(s, 0x30); w32(s, 0x2C); w32(s, 0x2D); w32(s, 0); w32(s, (unsigned)second);
    w32(s, 0x2D); w32(s, (unsigned)second); w32(s, (unsigned)(pictures_end - second)); w32(s, 0x31);
    w32(s, 0x30); w32(s, 0); w32(s, 1); w32(s, (unsigned)pictures_end); w32(s, (unsigned)(body - pictures_end));
    w32(s, 2); w32(s, (unsigned)body); w32(s, (unsigned)(pictures.n - body)); w32(s, 0x31);
    w32(s, 0x2F);
    const unsigned at[5] = {0, (unsigned)skeleton, (unsigned)motion, (unsigned)blink, (unsigned)end};
    for (unsigned i = 0; i < 4; ++i) {
        w32(s, 0x30); w32(s, 0x22); w32(s, i ? 0x25 : 0x24); w32(s, at[i]); w32(s, at[i + 1] - at[i]);
        w32(s, 0x2A); w32(s, (i + 7) << 16 | 4); w32(s, 0x31);
    }
    w32(s, 0x30); w32(s, 0x07);
    for (unsigned i = 0; i < 4; ++i) { w32(s, 0x0F); w32(s, i + 7); }
    w32(s, 0x31);
    w32(s, 0x30); w32(s, 0x20); w32(s, 0x24); w32(s, 0); w32(s, (unsigned)skeleton); w32(s, 0x21); w32(s, 5); w32(s, 0x31);
    w32(s, 0x32);

    const Buf* member[3] = {s, &pictures, m};
    memset(file, 0, ALIGN * 4);
    file[0] = 1;
    file[4] = 3;
    for (int i = 0; i < 3; ++i) {
        const int n = pack(file + ALIGN * (i + 1), member[i]);
        file[8 + 8 * i] = (uint8_t)n;
        file[9 + 8 * i] = (uint8_t)(n >> 8);
        file[13 + 8 * i] = ALIGN >> 8;
    }
    return ALIGN * 4;
}

static const uint8_t* at(const uint8_t* rgba, int x, int y) { return rgba + (y * W + x) * 4; }

int main(void) {
    static uint8_t file[ALIGN * 4], hurt[ALIGN * 4], rgba[W * H * 4];
    const size_t len = build(file);
    PsxModel* a = psx_model_parse_item(file, len, 7);
    expect(a != NULL, "finds model 7");
    expect(psx_model_triangles(a) == 2 && psx_model_frames(a) == 4 && psx_model_rate(a) == 30.0f, "its triangles and poses");
    PsxModelView v = {0};
    v.last = 1;
    v.zoom = 1.0f;
    expect(psx_model_render(a, &v, rgba, W, H), "draws");
    /* Pose 1 moves it +100 in the file, to the viewer's left. */
    const uint8_t* right = at(rgba, 40, 32);
    expect(right[3] == 255 && right[0] > 150 && right[1] == 0, "red, where pose 0 has it");
    int first = W, second = W;
    for (int x = W - 1; x >= 0; --x) if (at(rgba, x, 32)[3]) first = x;
    v.from = v.to = 1;
    expect(psx_model_render(a, &v, rgba, W, H), "draws pose 1");
    for (int x = W - 1; x >= 0; --x) if (at(rgba, x, 32)[3]) second = x;
    expect(second < first, "pose 1 is to the left");
    psx_model_free(a);
    a = psx_model_parse_item(file, len, 7 | 10 << 16);
    expect(a && psx_model_frames(a) == 2, "one animation of its two");
    int shown[2] = {0, 0};
    for (int i = 0; a && i < 2; ++i) {
        v.from = v.to = i;
        expect(psx_model_render(a, &v, rgba, W, H), "draws it");
        for (int x = 0; x < W * H; ++x) shown[i] += rgba[4 * x + 3] != 0;
    }
    expect(shown[0] > 100 && shown[1] == 0, "a part the animation hides");
    psx_model_free(a);
    a = psx_model_parse_parts(file, len, 7 | 10 << 16, 1, 1, 0);
    v.from = v.to = 1;
    shown[1] = 0;
    expect(a && psx_model_render(a, &v, rgba, W, H), "draws the part that is asked for");
    for (int x = 0; x < W * H; ++x) shown[1] += rgba[4 * x + 3] != 0;
    expect(shown[1] == shown[0], "even where the animation hides it");
    psx_model_free(a);
    a = psx_model_parse_parts(file, len, 7, 1, 1, 1);
    expect(a && psx_model_frames(a) == 4 && psx_model_render(a, &v, rgba, W, H) && at(rgba, W / 2, H / 2)[3] == 255, "parts in a row");
    psx_model_free(a);
    expect(!psx_model_parse_parts(file, len, 7, 2, 3, 0), "parts that aren't there");
    a = psx_model_parse_item(file, len, 5);
    expect(a && psx_model_triangles(a) == 2 && psx_model_frames(a) == 1, "scenery");
    psx_model_free(a);
    expect(!psx_model_parse_item(file, len, 7 | 8 << 16), "a skeleton is not an animation");
    expect(!psx_model_parse_item(file, len, 7 | 11 << 16), "an animation that isn't there");
    expect(!psx_model_parse_item(file, len, 8), "a skeleton is not a model");
    expect(!psx_model_parse(file, len), "it has to be told which");

    expect(psx_bzz_screen(file, len, "0@0:0 1@2:1", 8, 4, rgba), "a screen");
    expect(rgba[4 * 1 + 1] == 255 && rgba[4 * 1 + 3] == 255, "picture 0");
    expect(rgba[4 * (8 + 3) + 2] == 255 && rgba[4 * (8 + 3) + 1] == 0, "picture 1 over it");
    expect(rgba[4 * (8 + 2) + 1] == 255, "which is see-through at its left");
    expect(rgba[4 * 31] == 0 && rgba[4 * 31 + 3] == 255, "black elsewhere");
    expect(!psx_bzz_screen(file, len, "2@0:0", 8, 4, rgba), "a picture that isn't there");
    expect(!psx_bzz_screen(file, len, "0@0", 8, 4, rgba), "a place that makes no sense");

    PsxBzz z;
    uint16_t* vram = NULL;
    expect(psx_bzz_end(file, len) == len && psx_bzz_end(file, len - 1) == len - 1 && !psx_bzz_end(file + 1, len - 1), "where it ends");
    if (psx_bzz_open(&z, file, len)) vram = psx_bzz_vram(&z);
    expect(vram && psx_bzz_put(&z, 1, vram, 100, 200, 32, 300) && vram[200 * 1024 + 100] == 0x1110 && vram[300 * 1024 + 33] == 31 << 10,
           "a picture put somewhere else");
    expect(vram && !psx_bzz_put(&z, 2, vram, 100, 200, 32, 300) && !psx_bzz_put(&z, 1, vram, 1024, 0, 0, 0), "or nowhere");
    free(vram);
    psx_bzz_free(&z);

    PsxXaSound sound;
    expect(psx_bzz_sound(file, len, 1, &sound), "a sound");
    expect(sound.frames == 56 && sound.channels == 1 && sound.rate == 22050 && sound.samples && sound.samples[0] == 4096, "its samples and speed");
    free(sound.samples);
    expect(!psx_bzz_sound(file, len, 0, &sound), "a recording no sound uses has no speed");
    expect(!psx_bzz_sound(file, len, 2, &sound), "a recording that isn't there");

    /* Damaged files: anything but a crash. */
    unsigned seed = 1;
    for (int i = 0; i < 4000; ++i) {
        memcpy(hurt, file, len);
        for (int j = 0; j < 4; ++j) {
            seed = seed * 1103515245u + 12345u;
            hurt[ALIGN * (1 + (seed >> 16) % 3) + (seed >> 8) % 500] = (uint8_t)(seed >> 20);
        }
        PsxModel* b = psx_model_parse_item(hurt, i % 3 ? len : (seed >> 12) % len, 7);
        if (b) { psx_model_render(b, &v, rgba, W, H); psx_model_free(b); }
        if (psx_bzz_sound(hurt, len, 1, &sound)) free(sound.samples);
        psx_bzz_screen(hurt, len, "0@0:0 1@2:1", 8, 4, rgba);
    }
    if (!failed) puts("psx_bzz: ok");
    return failed;
}
