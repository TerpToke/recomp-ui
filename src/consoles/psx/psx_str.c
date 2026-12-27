// psx_str.c — see psx_str.h.
//
// A picture sector, from its 2048 data bytes: 0x0160, 0x8001, which piece of
// the picture this is, how many there are, the picture's number, its size in
// bytes, width, height, then 12 bytes this has no use for and 2016 of picture.

#include "psx_str.h"

#include <stdlib.h>
#include <string.h>

enum { RAW = 2352, DATA = 24, PIECE = 2016, MAX_PIECES = 64, MAX_SIDE = 640, PER_SECOND = 150 };

typedef struct {
    unsigned piece, pieces, w, h;
    uint32_t frame, size;
} Head;

static unsigned le16(const uint8_t* p) { return (unsigned)p[0] | (unsigned)p[1] << 8; }
static uint32_t le32(const uint8_t* p) { return le16(p) | (uint32_t)le16(p + 2) << 16; }

static int picture(const uint8_t* raw, Head* h) {
    const uint8_t* p = raw + DATA;
    if ((raw[18] & 4) || le16(p) != 0x0160 || le16(p + 2) != 0x8001) return 0;
    h->piece = le16(p + 4);
    h->pieces = le16(p + 6);
    h->frame = le32(p + 8);
    h->size = le32(p + 12);
    h->w = le16(p + 16);
    h->h = le16(p + 18);
    return h->pieces > 0 && h->pieces <= MAX_PIECES && h->piece < h->pieces && h->size <= h->pieces * (uint32_t)PIECE;
}

int psx_str_open(PsxDisc* d, const char* name, PsxStr* out) {
    uint8_t raw[RAW];
    uint32_t size = 0;
    Head head, last;
    memset(out, 0, sizeof *out);
    out->channel = -1;
    if (!psx_disc_find_file(d, name, &out->lba, &size)) return 0;
    out->sectors = (size + 2047) / 2048;
    // The first picture and the sound are both within the first few sectors.
    int found = 0;
    for (uint32_t i = 0; i < out->sectors && i < 64 && (!found || out->channel < 0); ++i) {
        if (!psx_disc_read_raw(d, out->lba + i, raw)) return 0;
        if (raw[18] & 4) {
            if (out->channel < 0) out->channel = raw[17];
        } else if (!found && picture(raw, &head)) {
            found = 1;
        }
    }
    if (!found || !head.w || !head.h || head.w > MAX_SIDE || head.h > MAX_SIDE || head.w % 16 || head.h % 16) return 0;
    // The last one can have anything after it.
    uint32_t end = out->sectors;
    int have = 0;
    while (end > 0 && !have) have = psx_disc_read_raw(d, out->lba + --end, raw) && picture(raw, &last);
    if (!have || last.frame < head.frame || last.frame - head.frame > 1000000u) return 0;
    out->first = head.frame;
    out->w = (int)head.w;
    out->h = (int)head.h;
    out->frames = (int)(last.frame - head.frame) + 1;
    // A movie runs at 150 sectors a second, and its rate is a whole number.
    out->fps = (double)(int)((double)out->frames * PER_SECOND / (end + 1) + 0.5);
    if (out->fps < 1.0) out->fps = 1.0;
    return 1;
}

int psx_str_frame(PsxDisc* d, const PsxStr* s, int frame, uint8_t* rgba) {
    if (!d || !s || !rgba || frame < 0 || frame >= s->frames) return 0;
    const uint32_t want = s->first + (uint32_t)frame;
    uint8_t raw[RAW];
    Head h;
    // Pictures are evenly spaced, so this starts next to it: back until one
    // before it, then on through its pieces.
    uint32_t at = (uint32_t)((double)frame * PER_SECOND / s->fps);
    if (at >= s->sectors) at = s->sectors - 1;
    while (at > 0) {
        if (!psx_disc_read_raw(d, s->lba + at, raw)) return 0;
        if (picture(raw, &h) && h.frame < want) break;
        --at;
    }
    uint8_t* bs = NULL;
    uint32_t size = 0;
    unsigned got = 0, pieces = 0;
    int ok = 0;
    for (; at < s->sectors; ++at) {
        if (!psx_disc_read_raw(d, s->lba + at, raw)) break;
        if (!picture(raw, &h) || h.frame < want) continue;
        if (h.frame > want || (bs && h.pieces != pieces)) break;
        if (!bs) {
            pieces = h.pieces;
            size = h.size;
            bs = (uint8_t*)calloc(pieces, PIECE);
            if (!bs) return 0;
        }
        memcpy(bs + (size_t)h.piece * PIECE, raw + DATA + 32, PIECE);
        if (++got < pieces) continue;
        ok = psx_bs_decode(bs, size, s->w, s->h, rgba);
        break;
    }
    free(bs);
    return ok;
}
