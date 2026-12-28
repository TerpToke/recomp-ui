/* psx_str.c and psx_tim.c on a disc and pictures made up here. No game data. */
#include "psx_str.h"
#include "psx_tim.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failed;
static void expect(int ok, const char* what) {
    if (!ok) { fprintf(stderr, "FAIL psx_str: %s\n", what); failed = 1; }
}
static void w16(uint8_t* p, unsigned v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void w32(uint8_t* p, uint32_t v) { w16(p, v & 0xFFFF); w16(p + 2, v >> 16); }

enum { RAW = 2352, MOVIE = 24, PICTURES = 6, EACH = 10, SECTORS = MOVIE + PICTURES * EACH + 3, WIDE = 32, HIGH = 16 };

/* A 32 x 16 frame in one flat grey: 12 blocks of a level and an end. */
static size_t flat(uint8_t* bs, int level) {
    memset(bs, 0, 64);
    w16(bs + 2, 0x3800); w16(bs + 4, 1); w16(bs + 6, 2);
    unsigned word = 0, n = 0;
    size_t at = 8;
    for (int b = 0; b < 12; ++b) {
        const unsigned v = (unsigned)(b % 6 < 2 ? 0 : level) & 1023;
        const unsigned long bits = (unsigned long)v << 2 | 2;   /* 10 bits, then 10 = the end */
        for (int i = 11; i >= 0; --i) {
            word = word << 1 | (unsigned)(bits >> i & 1);
            if (++n % 16 == 0) { w16(bs + at, word & 0xFFFF); at += 2; word = 0; }
        }
    }
    if (n % 16) { w16(bs + at, word << (16 - n % 16) & 0xFFFF); at += 2; }
    return at;
}

static void entry(uint8_t* p, const char* name, uint32_t lba, uint32_t size) {
    const size_t n = strlen(name);
    p[0] = (uint8_t)(33 + n + !(n & 1));
    w32(p + 2, lba);
    w32(p + 10, size);
    p[32] = (uint8_t)n;
    memcpy(p + 33, name, n);
}

static int make_disc(const char* path) {
    FILE* f = fopen(path, "wb");
    if (!f) return 0;
    for (int s = 0; s < SECTORS; ++s) {
        uint8_t raw[RAW] = {0};
        memset(raw + 1, 0xFF, 10);
        raw[15] = 2;
        uint8_t* data = raw + 24;
        if (s == 16) {
            data[0] = 1;
            memcpy(data + 1, "CD001", 5);
            w32(data + 156 + 2, 20);
            w32(data + 156 + 10, 2048);
        } else if (s == 20) {
            entry(data, "A.STR;1", MOVIE, (SECTORS - MOVIE) * 2048);
        } else if (s >= MOVIE && s < MOVIE + PICTURES * EACH) {
            const int in = (s - MOVIE) % EACH, k = (s - MOVIE) / EACH;
            if (in == 7) {   /* a sound sector on channel 1 */
                raw[17] = 1;
                raw[18] = 0x64;
            } else if (in < 2) {   /* a picture in two pieces */
                uint8_t bs[4032] = {0};
                const size_t len = flat(bs, 100 * k - 250);
                raw[18] = 0x48;
                w16(data, 0x0160); w16(data + 2, 0x8001);
                w16(data + 4, (unsigned)in); w16(data + 6, 2);
                w32(data + 8, (uint32_t)k + 1); w32(data + 12, (uint32_t)(len > 2016 ? len : 2020));
                w16(data + 16, WIDE); w16(data + 18, HIGH);
                memcpy(data + 32, bs + in * 2016, 2016);
            }
        }
        fwrite(raw, 1, sizeof raw, f);
    }
    return fclose(f) == 0;
}

static void movie(void) {
    const char* path = "psx_str_test.bin";
    expect(make_disc(path), "a disc");
    PsxDisc* d = psx_disc_open(path);
    expect(d != NULL, "opens");
    if (!d) return;
    PsxStr s;
    expect(!psx_str_open(d, "B.STR", &s), "no such movie");
    expect(psx_str_open(d, "A.STR", &s), "a movie");
    expect(s.w == WIDE && s.h == HIGH && s.frames == PICTURES && s.first == 1 && s.channel == 1, "its size, length and sound");
    expect(s.fps >= 15.0 && s.fps <= 18.0, "about 15 a second");
    uint8_t a[WIDE * HIGH * 4], b[sizeof a];
    int was = -1;
    for (int k = 0; k < PICTURES; ++k) {
        expect(psx_str_frame(d, &s, k, a), "a picture");
        expect(a[0] > was, "each lighter than the one before");
        was = a[0];
    }
    expect(psx_str_frame(d, &s, 2, a) && psx_str_frame(d, &s, 5, b) && psx_str_frame(d, &s, 2, b) && !memcmp(a, b, sizeof a),
           "in any order");
    expect(!psx_str_frame(d, &s, PICTURES, a) && !psx_str_frame(d, &s, -1, a), "none past the ends");
    psx_disc_close(d);
    remove(path);
}

static void tim(void) {
    /* 16-bit, 4 x 2: red, clear, blue, white over a palette of the first two */
    uint8_t t[8 + 12 + 16] = {0};
    static const unsigned px[8] = {31, 0, 31 << 10, 0x7FFF, 0x3210, 0, 31, 31 << 5};
    w32(t, 0x10); w32(t + 4, 2); w32(t + 8, 28); w16(t + 16, 4); w16(t + 18, 2);
    for (int i = 0; i < 8; ++i) w16(t + 20 + 2 * i, px[i]);
    int w = 0, h = 0;
    uint8_t* p = psx_tim_decode(t, sizeof t, NULL, &w, &h);
    expect(p && w == 4 && h == 2 && p[0] == 255 && p[3] == 255 && p[7] == 0 && p[10] == 255, "16-bit");
    free(p);
    PsxTimPart part = {4, 0, 1, 1, 1, 0, 0};
    p = psx_tim_decode(t, sizeof t, &part, &w, &h);
    expect(p == NULL, "a palette that runs out");
    free(p);
    uint8_t big[20 + 2 * 32] = {0};
    memcpy(big, t, 20);
    w32(big + 8, 12 + 64); w16(big + 16, 16);
    for (int i = 0; i < 16; ++i) w16(big + 20 + 2 * i, i < 8 ? px[i] : 0);
    w16(big + 20 + 32 + 4, 0x3210);
    part.x = 2;
    p = psx_tim_decode(big, sizeof big, &part, &w, &h);
    expect(p && w == 4 && h == 1 && p[0] == 255 && p[7] == 0 && p[10] == 255 && p[12] == 255 && p[13] == 255, "a 4-bit part of one");
    free(p);
    part.x = 16;
    expect(!psx_tim_decode(big, sizeof big, &part, &w, &h), "a part outside it");
    for (size_t n = 0; n < sizeof t; ++n) {
        uint8_t* cut = (uint8_t*)malloc(n ? n : 1);
        if (!cut) return;
        memcpy(cut, t, n);
        expect(!psx_tim_decode(cut, n, NULL, &w, &h), "one cut short");
        free(cut);
    }
}

static void layer(void) {
    static uint8_t f[1076 + 80], rgba[64 * 40 * 4];
    uint8_t palette[512] = {0};
    w16(palette + 2, 31);
    w16(f + 48, 1); w32(f + 52, 5000); w16(f + 564, 40); w16(f + 820, 20);
    /* 4 clear, then 4 red, over and over: 8 as they are, then copies of them */
    uint8_t* p = f + 1076;
    *p++ = 4; memset(p, 0, 4); p += 4;
    *p++ = 0x44; *p++ = 1;
    int left = 1024 - 8;
    while (left) { const int n = left < 31 ? left : 31; *p++ = 0x80 | 8 >> 3; *p++ = (uint8_t)n; left -= n; }
    *p = 0;
    expect(psx_layer_draw(f, 1076, f + 1076, 80, palette, rgba, 64, 40), "a layer");
    const uint8_t* at = rgba + (20 * 64 + 40) * 4;
    expect(at[3] == 0 && at[16] == 255 && at[19] == 255 && at[32 + 3] == 0 && rgba[3] == 0, "where it goes, off the edges and all");
    srand(3);
    for (int n = 0; n < 3000; ++n) {
        static uint8_t bad[sizeof f];
        memcpy(bad, f, sizeof f);
        for (int i = 0; i < 2; ++i) bad[n % 2 ? 1076 + rand() % 70 : 48 + rand() % 8] = (uint8_t)rand();
        const size_t len = 1076 + (size_t)(rand() % 81);
        uint8_t* exact = (uint8_t*)malloc(len);
        if (!exact) return;
        memcpy(exact, bad, len);
        psx_layer_draw(exact, 1076, exact + 1076, len - 1076, palette, rgba, 64, 40);
        free(exact);
    }
}

/* A version 3 still, 16 x 16: each block says how far its level is from the last of its kind. */
static void differences(void) {
    static const char* const blocks[6] = {
        "11110" "10100",        /* Cr: 5 bits, +20 */
        "00",                   /* Cb: no change */
        "1110" "11001",         /* Y: 5 bits, +25 */
        "100",                  /* the same again */
        "101" "011",            /* 3 bits, -4 */
        "00" "1",               /* 1 bit, +1 */
    };
    uint8_t bs[32] = {0}, rgba[16 * 16 * 4];
    w16(bs + 2, 0x3800); w16(bs + 4, 1); w16(bs + 6, 3);
    unsigned n = 0;
    for (int b = 0; b < 6; ++b)
        for (const char* part = blocks[b], *end = "10"; part; part = part == end ? NULL : end)
            for (const char* c = part; *c; ++c, ++n)
                if (*c == '1') bs[8 + (n / 16 * 2 + (n % 16 < 8))] |= (uint8_t)(0x80 >> n % 8);
    expect(psx_bs_decode(bs, sizeof bs, 16, 16, rgba), "a version 3 still");
    /* a level is a quarter of a grey step: 80, 0; 100, 100, 84, 88 */
    const uint8_t *a = rgba, *b = rgba + 8 * 4, *c = rgba + 8 * 16 * 4, *d = c + 8 * 4;
    expect(a[2] == 153 && b[2] == 153 && c[2] == 149 && d[2] == 150, "its levels add up");
    expect(a[0] == 181, "and its colour");
}

int main(void) {
    differences();
    movie();
    tim();
    layer();
    return failed;
}
