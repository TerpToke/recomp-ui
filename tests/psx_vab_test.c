/* psx_vab.c on a sound bank and a tune made here; nothing from any game. */
#include "psx_vab.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { HEAD = 32 + 128 * 16 + 512 + 512, BLOCKS = 100, BODY = BLOCKS * 16 };

static int failed;
static void expect(int ok, const char* what) {
    if (!ok) { fprintf(stderr, "FAIL psx_vab: %s\n", what); failed = 1; }
}
static void w16(uint8_t* p, unsigned v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

/* One program with two tones: notes 0-71 play a square wave that ends, 72-127
 * one that repeats and sits on the right. */
static void build(uint8_t* vh, uint8_t* vb) {
    memset(vh, 0, HEAD);
    memcpy(vh, "pBAV", 4);
    w16(vh + 18, 1);
    w16(vh + 20, 2);
    w16(vh + 22, 2);
    vh[24] = 127;
    uint8_t* prog = vh + 32 + 3 * 16;   /* program 3 */
    prog[0] = 2, prog[1] = 127, prog[4] = 64;
    for (int i = 0; i < 2; ++i) {
        uint8_t* t = vh + 32 + 128 * 16 + i * 32;
        t[2] = 127, t[3] = i ? 127 : 64, t[4] = 60, t[6] = i ? 72 : 0, t[7] = i ? 127 : 71;
        w16(t + 16, 0x80FF);
        w16(t + 22, (unsigned)i + 1);
        w16(vh + HEAD - 512 + (i + 1) * 2, BODY / 8);
    }
    memset(vb, 0, BODY * 2);
    for (int b = 0; b < 2 * BLOCKS; ++b) {
        uint8_t* p = vb + b * 16;
        p[0] = 0x01;                                             /* no filter; 4 becomes 8192 */
        for (int k = 0; k < 7; ++k) p[2 + k] = 0x44, p[9 + k] = 0xCC;   /* 14 up, 14 down */
        if (b == BLOCKS - 1) p[1] = 1;
        if (b == BLOCKS) p[1] = 4;
        if (b == 2 * BLOCKS - 1) p[1] = 3;
    }
}

static int crossings(const PsxXaSound* s, int side, int from, int to) {
    int n = 0;
    for (int i = from + 1; i < to; ++i) n += (s->samples[(i - 1) * 2 + side] < 0) != (s->samples[i * 2 + side] < 0);
    return n;
}
static int loudest(const PsxXaSound* s, int side, int from, int to) {
    int most = 0;
    for (int i = from; i < to; ++i) if (abs(s->samples[i * 2 + side]) > most) most = abs(s->samples[i * 2 + side]);
    return most;
}

int main(void) {
    static uint8_t vh[HEAD], vb[BODY * 2];
    build(vh, vb);
    PsxVab* v = psx_vab_parse(vh, HEAD, vb, sizeof vb);
    expect(v && psx_vab_sounds(v) == 2, "two sounds");
    if (!v) return 1;
    PsxXaSound s;

    expect(psx_vab_sound(v, 0, &s) && s.rate == 44100 && s.channels == 2, "a sound that ends");
    expect(abs(s.frames - BLOCKS * 28) < 3, "at its own speed, for as long as it lasts");
    expect(abs(crossings(&s, 0, 0, s.frames) - BLOCKS * 2) < 4, "at its own pitch");
    psx_xa_free(&s);
    expect(psx_vab_sound(v, 1, &s) && s.frames > 44100 && s.frames < 88200, "one that repeats is ended");
    expect(loudest(&s, 0, 0, s.frames) == 0 && loudest(&s, 1, 0, 4000) > 1000, "panned right");
    expect(loudest(&s, 1, s.frames - 20, s.frames) < 200, "and fades");
    psx_xa_free(&s);
    expect(!psx_vab_sound(v, 2, &s) && !s.samples, "no third one");

    /* A third sound no tone plays comes after the two, and stays out of tunes. */
    static uint8_t more[BODY * 3];
    memcpy(more, vb, BODY * 2);
    memcpy(more + BODY * 2, vb, BODY);
    w16(vh + 22, 3);
    w16(vh + HEAD - 512 + 3 * 2, BODY / 8);
    PsxVab* m = psx_vab_parse(vh, HEAD, more, sizeof more);
    expect(m && psx_vab_sounds(m) == 3, "a sound left lying in the bank");
    expect(psx_vab_sound(m, 2, &s) && abs(s.frames - BLOCKS * 28 * 2) < 3 && loudest(&s, 0, 0, s.frames) > 1000, "at half speed");
    psx_xa_free(&s);
    psx_vab_free(m);
    uint8_t* off = vh + 32 + 128 * 16 + 2 * 32;   /* a switched off slot that knows its speed */
    off[4] = 60;
    w16(off + 22, 3);
    m = psx_vab_parse(vh, HEAD, more, sizeof more);
    expect(psx_vab_sounds(m) == 3 && psx_vab_sound(m, 2, &s) && abs(s.frames - BLOCKS * 28) < 3, "or the speed it had");
    psx_xa_free(&s);
    psx_vab_free(m);
    build(vh, vb);

    /* 120 beats a minute, 100 ticks a beat: a beat of waiting, then C an
     * octave up for a beat, a beat of rest, then low C. */
    static const uint8_t seq[] = {'p', 'Q', 'E', 'S', 0, 0, 0, 1, 0, 100, 0x07, 0xA1, 0x20, 4, 2,
        0, 0xC0, 3, 100, 0x90, 72, 127, 100, 72, 0, 100, 60, 127, 100, 60, 0, 0, 0xFF, 0x2F, 0};
    expect(psx_vab_play(v, seq, sizeof seq, 0, 0, &s), "a tune");
    const int beat = 22050;
    expect(loudest(&s, 1, 0, 100) > 1000, "starts on its first note");
    expect(abs(crossings(&s, 1, 100, beat) - (beat - 100) * 2 * 2 / 28) < 8, "an octave up is twice as fast");
    expect(loudest(&s, 1, beat + 100, beat * 2 - 100) == 0, "rests");
    expect(loudest(&s, 0, beat * 2, beat * 2 + 1000) > 1000, "plays the second note on time");
    expect(loudest(&s, 0, 0, s.frames) <= 26000 && loudest(&s, 1, 0, s.frames) <= 26000, "doesn't clip");
    psx_xa_free(&s);

    /* The same as the first of a .SEP's tunes: a shorter version, a number and a length. */
    static uint8_t sep[sizeof seq + 4];
    memcpy(sep, seq, 15);
    sep[7] = 0;
    sep[18] = sizeof seq - 15;
    memcpy(sep + 19, seq + 15, sizeof seq - 15);
    expect(psx_vab_play(v, sep, sizeof sep, 0, 0, &s) && loudest(&s, 1, 0, 100) > 1000 &&
           loudest(&s, 1, beat + 100, beat * 2 - 100) == 0, "a tune out of a .SEP");
    psx_xa_free(&s);

    /* One part of two, and another speed. Channel 1 plays C, then channel 2 a
     * beat later, both on the same program. */
    static const uint8_t two[] = {'p', 'Q', 'E', 'S', 0, 0, 0, 1, 0, 100, 0x07, 0xA1, 0x20, 4, 2,
        0, 0xC0, 3, 0, 0xC1, 3, 0, 0x90, 60, 127, 100, 60, 0, 0, 0x91, 60, 127, 100, 60, 0, 100, 0x90, 60, 127, 100, 60, 0,
        0, 0xFF, 0x2F, 0};
    expect(psx_vab_play(v, two, sizeof two, 0, 0, &s) && loudest(&s, 1, beat + 100, beat * 2 - 100) > 1000 &&
           loudest(&s, 1, beat * 2 + 100, beat * 3 - 100) == 0, "both parts");
    psx_xa_free(&s);
    expect(psx_vab_play(v, two, sizeof two, 1, 0, &s) && loudest(&s, 1, 0, 100) > 1000 && loudest(&s, 1, beat + 100, beat * 3 - 100) == 0 &&
           loudest(&s, 1, beat * 3, beat * 3 + 1000) > 1000, "the second one held back");
    psx_xa_free(&s);
    expect(psx_vab_play(v, two, sizeof two, 1, 240, &s) && loudest(&s, 1, beat / 2 + 100, beat * 3 / 2 - 100) == 0 &&
           loudest(&s, 1, beat * 3 / 2, beat * 3 / 2 + 1000) > 1000, "twice as fast");
    psx_xa_free(&s);

    /* Cut short or scrambled, it has to say no or play what's there. */
    for (size_t n = 0; n < sizeof seq; ++n) if (psx_vab_play(v, seq, n, 0, 0, &s)) psx_xa_free(&s);
    psx_vab_free(v);
    for (size_t n = 0; n < HEAD; n += 97) expect(!psx_vab_parse(vh, n, vb, sizeof vb), "half a header");
    psx_vab_free(psx_vab_parse(vh, HEAD, vb, 100));
    unsigned seed = 1;
    for (int round = 0; round < 60; ++round) {
        build(vh, vb);
        uint8_t noisy[sizeof seq];
        memcpy(noisy, seq, sizeof seq);
        for (int k = 0; k < 20; ++k) {
            seed = seed * 1103515245u + 12345u;
            vh[24 + (seed >> 8) % (HEAD - 24)] = (uint8_t)(seed >> 24);
            seed = seed * 1103515245u + 12345u;
            vb[(seed >> 8) % sizeof vb] = (uint8_t)(seed >> 24);
        }
        noisy[15 + (seed >> 9) % (sizeof seq - 15)] = (uint8_t)(seed >> 20);
        if (!(v = psx_vab_parse(vh, HEAD, vb, sizeof vb))) continue;
        for (int i = 0; i < psx_vab_sounds(v); ++i) if (psx_vab_sound(v, i, &s)) psx_xa_free(&s);
        if (psx_vab_play(v, noisy, sizeof noisy, 0, 0, &s)) psx_xa_free(&s);
        psx_vab_free(v);
    }
    if (!failed) puts("psx_vab: ok");
    return failed;
}
