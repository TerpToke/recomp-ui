// psx_tim.c — see psx_tim.h.

#include "psx_tim.h"

#include <stdlib.h>
#include <string.h>

static unsigned le16(const uint8_t* p) { return (unsigned)p[0] | (unsigned)p[1] << 8; }
static uint32_t le32(const uint8_t* p) { return le16(p) | (uint32_t)le16(p + 2) << 16; }

static void colour(unsigned c, uint8_t* o) {
    for (int i = 0; i < 3; ++i) {
        const unsigned v = c >> (5 * i) & 31;
        o[i] = (uint8_t)(v << 3 | v >> 2);
    }
    o[3] = c ? 255 : 0;
}

size_t psx_tim_size(const uint8_t* tim, size_t len) {
    if (!tim || len < 20 || le32(tim) != 0x10) return 0;
    size_t at = 8;
    for (int left = le32(tim + 4) & 8 ? 2 : 1; left; --left) {
        if (len - at < 12) return 0;
        const size_t size = le32(tim + at);
        if (size < 12 || size > len - at) return 0;
        at += size;
    }
    return at;
}

uint8_t* psx_tim_decode(const uint8_t* tim, size_t len, const PsxTimPart* part, int* w, int* h) {
    if (!tim || len < 20 || le32(tim) != 0x10) return NULL;
    const uint32_t flags = le32(tim + 4);
    size_t at = 8;
    const uint8_t* clut = NULL;
    size_t colours = 0;
    if (flags & 8) {   // a palette first
        const size_t size = le32(tim + at);
        if (size < 12 || size > len - at || len - at - size < 12) return NULL;
        clut = tim + at + 12;
        colours = (size - 12) / 2;
        at += size;
    }
    const size_t wide = le16(tim + at + 8), tall = le16(tim + at + 10);
    const uint8_t* px = tim + at + 12;
    if (!wide || !tall || wide > 1024 || tall > 512 || wide * tall * 2 > len - at - 12) return NULL;
    int bpp = (flags & 7) == 0 ? 4 : (flags & 7) == 1 ? 8 : (flags & 7) == 2 ? 16 : 0;
    size_t x = 0, y = 0, pw = wide, ph = tall;
    if (part) {
        if (part->w > 0) {
            if (part->x < 0 || part->y < 0 || part->h <= 0 || (size_t)part->x + (size_t)part->w > wide ||
                (size_t)part->y + (size_t)part->h > tall) return NULL;
            x = (size_t)part->x; y = (size_t)part->y; pw = (size_t)part->w; ph = (size_t)part->h;
        }
        if (part->bpp) {
            bpp = part->bpp;
            if ((bpp != 4 && bpp != 8) || part->clut_x < 0 || part->clut_y < 0 || (size_t)part->clut_x >= wide ||
                (size_t)part->clut_y >= tall) return NULL;
            const size_t from = (size_t)part->clut_y * wide + (size_t)part->clut_x;
            clut = px + from * 2;
            colours = wide * tall - from;
        }
    }
    if (!bpp || (bpp < 16 && colours < (size_t)1 << bpp)) return NULL;
    const size_t each = 16u / (unsigned)bpp, out_w = pw * each;
    uint8_t* rgba = (uint8_t*)malloc(out_w * ph * 4);
    if (!rgba) return NULL;
    for (size_t j = 0; j < ph; ++j)
        for (size_t i = 0; i < out_w; ++i) {
            const uint8_t* cell = px + ((y + j) * wide + x + i / each) * 2;
            unsigned c = le16(cell);
            if (bpp < 16) c = le16(clut + 2 * (c >> (unsigned)bpp * (i % each) & ((1u << bpp) - 1)));
            colour(c, rgba + (j * out_w + i) * 4);
        }
    *w = (int)out_w;
    *h = (int)ph;
    return rgba;
}

// A layer: +48 how many tiles, then room for 128 of each: +52 where each is
// packed in the level's file, one after the other, +564 its x, +820 its y. Tiles are 1024 palette numbers, packed: a
// count and that many bytes; 0x40 + a count and one byte to repeat; 0x80 and
// 11 bits of how far back, 5 of how many to copy; 0 ends it.
enum { TILE = 32, TILES = 128, LAYER_HEAD = 1076 };

static int unpack(const uint8_t* p, const uint8_t* end, uint8_t out[TILE * TILE]) {
    size_t n = 0;
    while (p < end) {
        const unsigned c = *p++;
        if (!c) return n == TILE * TILE;
        if (p >= end) return 0;
        const size_t left = TILE * TILE - n;
        if (c & 0x80) {
            const size_t back = (size_t)(c & 127) << 3 | *p >> 5, count = *p & 31;
            ++p;
            if (!back || back > n || count > left) return 0;
            for (size_t i = 0; i < count; ++i, ++n) out[n] = out[n - back];
        } else if (c & 0x40) {
            const size_t count = c & 63;
            if (count > left) return 0;
            memset(out + n, *p++, count);
            n += count;
        } else {
            if (c > left || c > (size_t)(end - p)) return 0;
            memcpy(out + n, p, c);
            n += c;
            p += c;
        }
    }
    return 0;
}

int psx_layer_draw(const uint8_t* layer, size_t len, const uint8_t* tiles, size_t tiles_len, const uint8_t palette[512],
                   uint8_t* rgba, int w, int h) {
    if (!layer || !tiles || !palette || !rgba || len < LAYER_HEAD) return 0;
    const unsigned count = le16(layer + 48);
    if (!count || count > TILES) return 0;
    uint8_t px[TILE * TILE];
    for (unsigned k = 0; k < count; ++k) {
        const uint32_t from = le32(layer + 52 + 4 * k) - le32(layer + 52);
        if (from >= tiles_len || !unpack(tiles + from, tiles + tiles_len, px)) return 0;
        const int x = (int16_t)le16(layer + 564 + 2 * k), y = (int16_t)le16(layer + 820 + 2 * k);
        for (int j = 0; j < TILE; ++j)
            for (int i = 0; i < TILE; ++i) {
                const unsigned c = le16(palette + 2 * px[j * TILE + i]);
                if (c && x + i >= 0 && x + i < w && y + j >= 0 && y + j < h)
                    colour(c, rgba + ((size_t)(y + j) * (size_t)w + (size_t)(x + i)) * 4);
            }
    }
    return 1;
}
