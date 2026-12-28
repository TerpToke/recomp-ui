/* psx_xa.c on a disc made here: a volume, one .XA file with two sounds taking
 * turns, and nothing from any game. */
#include "psx_xa.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { RAW = 2352, XA_AT = 20, XA_SECTORS = 32, SECTORS = XA_AT + XA_SECTORS };

static int failed;
static void expect(int ok, const char* what) {
    if (!ok) { fprintf(stderr, "FAIL psx_xa: %s\n", what); failed = 1; }
}
static void w32(uint8_t* p, uint32_t v) { for (int i = 0; i < 4; ++i) p[i] = (uint8_t)(v >> (8 * i)); }

static void build(uint8_t* disc) {
    memset(disc, 0, SECTORS * RAW);
    for (int i = 0; i < SECTORS; ++i) {
        uint8_t* s = disc + i * RAW;
        memset(s + 1, 0xFF, 10);
        s[15] = 2;
        s[18] = 0x08;
    }
    uint8_t* pvd = disc + 16 * RAW + 24;
    pvd[0] = 1;
    memcpy(pvd + 1, "CD001", 5);
    w32(pvd + 156 + 2, 18);
    w32(pvd + 156 + 10, 2048);
    uint8_t* rec = disc + 18 * RAW + 24;
    rec[0] = 42;
    w32(rec + 2, XA_AT);
    w32(rec + 10, XA_SECTORS * 2048);
    rec[32] = 6;
    memcpy(rec + 33, "A.XA;1", 6);
    for (int i = 8; i < XA_SECTORS; ++i) {   /* channel 5: a sector of sound, silence, a pop, silence */
        uint8_t* s = disc + (XA_AT + i) * RAW;
        s[16] = 1;
        s[17] = 5;
        s[18] = (uint8_t)(0x64 | (i == XA_SECTORS - 1 ? 0x80 : 0));
        s[19] = 0x04;
        if (i == 8) memset(s + 24 + 16, 0x11, 112), memset(s + 24 + 17 * 128 + 16, 0x11, 112);
        if (i == 30) memset(s + 24 + 16, 0x77, 112);
    }
    for (int i = 0; i < 8; ++i) {   /* channels 0 and 1 in turn */
        uint8_t* s = disc + (XA_AT + i) * RAW;
        s[16] = 1;
        s[17] = (uint8_t)(i & 1);
        s[18] = (uint8_t)(0x64 | (i == 4 || i == 7 ? 0x80 : 0));   /* 0 ends after 3 sectors, 1 after 4 */
        s[19] = (uint8_t)(i & 1 ? 0x01 : 0x04);                    /* mono 18900; stereo 37800 */
        for (int g = 0; g < 18; ++g) {
            uint8_t* group = s + 24 + g * 128;
            memset(group + 16, i & 1 ? 0x21 : 0x11, 112);          /* stereo: left 1, right 2 */
        }
    }
}

int main(void) {
    static uint8_t disc[SECTORS * RAW];
    static const char path[] = "psx_xa_test.bin";
    build(disc);
    FILE* f = fopen(path, "wb");
    if (!f || fwrite(disc, 1, sizeof disc, f) != sizeof disc) return 1;
    fclose(f);
    PsxDisc* d = psx_disc_open(path);
    expect(d != NULL, "opens");
    PsxXaSound s;
    expect(psx_xa_read(d, "A.XA", 0, &s) && s.channels == 1 && s.rate == 18900 && s.frames == 3 * 18 * 8 * 28, "a mono sound, to its end mark");
    expect(s.samples && s.samples[0] == 4096 && s.samples[s.frames - 1] == 4096, "its samples");
    psx_xa_free(&s);
    expect(psx_xa_read(d, "A.XA", 1, &s) && s.channels == 2 && s.rate == 37800 && s.frames == 4 * 18 * 4 * 28, "a stereo sound");
    expect(s.samples && s.samples[0] == 4096 && s.samples[1] == 8192, "left, then right");
    psx_xa_free(&s);
    expect(psx_xa_read(d, "A.XA", 5, &s) && s.frames == 18 * 8 * 28 + 18900 / 4, "no silence or pop after the sound");
    psx_xa_free(&s);
    expect(psx_xa_read_sectors(d, "A.XA", 1, 2, 4, &s) && s.channels == 2 && s.frames == 2 * 18 * 4 * 28, "a few sectors of a file");
    psx_xa_free(&s);
    expect(!psx_xa_read_sectors(d, "A.XA", 1, 8, 4, &s) && !psx_xa_read_sectors(d, "A.XA", 1, 1u << 30, 4, &s), "sectors it isn't in");
    expect(!psx_xa_read(d, "A.XA", 2, &s) && !s.samples, "a channel with nothing on it");
    expect(!psx_xa_read(d, "B.XA", 0, &s), "no such file");
    expect(!psx_xa_read(d, "A.XA", 99, &s), "no such channel");
    /* Part of a sound: channel 1, stereo, has 4 sectors of 2016 frames, every other sector. */
    const double sector = 2016.0 / 37800.0;
    expect(psx_xa_read_part(d, "A.XA", 1, 0.5 * sector, 3.0 * sector, &s) && s.channels == 2 && s.rate == 37800 && s.frames == 3 * 2016, "part of a sound");
    expect(s.samples && s.samples[0] == 0 && s.samples[3024 * 2] == 4096 && s.samples[3024 * 2 + 1] == 8192 && s.samples[s.frames * 2 - 1] == 0, "its middle, and faded ends");
    psx_xa_free(&s);
    expect(psx_xa_read_part(d, "A.XA", 0, 0.0, 3 * 4032.0 / 18900.0, &s) && s.channels == 1 && s.frames == 3 * 4032, "all of a sound, to its last sample");
    psx_xa_free(&s);
    expect(!psx_xa_read_part(d, "A.XA", 1, 2.0 * sector, 3.0 * sector, &s) && !s.samples, "a part that runs past the sound");
    expect(!psx_xa_read_part(d, "A.XA", 2, 0.0, sector, &s) && !psx_xa_read_part(d, "B.XA", 1, 0.0, sector, &s) &&
           !psx_xa_read_part(d, "A.XA", 1, -1.0, sector, &s) && !psx_xa_read_part(d, "A.XA", 1, 0.0, 0.0, &s), "a part of nothing");
    psx_disc_close(d);
    remove(path);

    /* CD audio: track 2 in a file of its own, tracks 3 and 4 sharing one. */
    static uint8_t music[6 * RAW];
    memset(music, 0, sizeof music);
    for (int i = 2 * RAW + 400; i < 3 * RAW; i += 4) music[i + 1] = 0x10, music[i + 3] = 0xF0;   /* 4096, -4096 */
    static const char cue[] = "psx_xa_test.cue", audio[] = "psx_xa_test_2.bin";
    FILE* c = fopen(cue, "wb");
    FILE* m = fopen(audio, "wb");
    f = fopen(path, "wb");
    if (!c || !m || !f || fwrite(disc, 1, sizeof disc, f) != sizeof disc || fwrite(music, 1, sizeof music, m) != sizeof music) return 1;
    fprintf(c, "FILE \"%s\" BINARY\r\n  TRACK 01 MODE2/2352\r\n    INDEX 01 00:00:00\r\n", path);
    fprintf(c, "FILE \"%s\" BINARY\r\n  TRACK 02 AUDIO\r\n    INDEX 00 00:00:00\r\n    INDEX 01 00:00:01\r\n", audio);
    fprintf(c, "FILE \"%s\" BINARY\r\n  TRACK 03 AUDIO\r\n    INDEX 01 00:00:00\r\n", audio);
    fprintf(c, "  TRACK 04 AUDIO\r\n    INDEX 00 00:00:03\r\n    INDEX 01 00:00:04\r\n");
    fclose(c); fclose(m); fclose(f);
    d = psx_disc_open(cue);
    expect(d != NULL, "opens by its cue sheet");
    expect(psx_disc_audio_sectors(d, 2) == 5 && psx_disc_audio_sectors(d, 3) == 3 && psx_disc_audio_sectors(d, 4) == 2, "how long tracks are");
    expect(!psx_disc_audio_sectors(d, 1) && !psx_disc_audio_sectors(d, 5), "data, and no such track");
    expect(psx_cdda_read(d, 3, &s) && s.channels == 2 && s.rate == 44100 && s.frames == (RAW - 400) / 4, "a track, less its silence");
    expect(s.samples && s.samples[0] == 4096 && s.samples[1] == -4096 && s.samples[2 * s.frames - 1] == -4096, "a track's samples");
    psx_xa_free(&s);
    expect(!psx_cdda_read(d, 4, &s) && !s.samples, "a silent track");
    psx_disc_close(d);
    remove(path); remove(cue); remove(audio);

    /* Any bytes decode to something, within bounds. */
    static uint8_t junk[2304];
    int16_t* out = (int16_t*)malloc(PSX_XA_SECTOR_SAMPLES * sizeof(int16_t));
    if (!out) return 1;
    srand(3);
    for (int n = 0; n < 400; ++n) {
        int history[2][2] = {{0, 0}, {0, 0}};
        for (size_t i = 0; i < sizeof junk; ++i) junk[i] = (uint8_t)rand();
        const int count = psx_xa_decode(junk, (unsigned)rand() & 255, history, out);
        expect(count > 0 && count <= PSX_XA_SECTOR_SAMPLES, "a full sector");
    }
    free(out);
    return failed;
}
