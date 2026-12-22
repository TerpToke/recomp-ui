// psx_bzz.c — see psx_bzz.h.

#include "psx_bzz.h"
#include "psx_spu_adpcm.h"

#include <stdlib.h>
#include <string.h>

enum {
    ALIGN = 2048, MAX_UNPACKED = 4 * 1024 * 1024,
    BLOCK_OPEN = 0x30, BLOCK_CLOSE = 0x31, SCRIPT_END = 0x32, MODELS_NEXT = 0x2F, CODE_BANK = 0x4B,
    PICTURES = 0x2C, PICTURE = 0x2D, BANK = 0x00, BANK_HEADER = 1, BANK_BODY = 2,
    VRAM_W = 1024, VRAM_H = 512
};

static uint32_t rd32(const uint8_t* p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static unsigned rd16(const uint8_t* p) { return (unsigned)p[0] | (unsigned)p[1] << 8; }

// ---- unpacking -------------------------------------------------------------

// A parameter byte (how a back-reference's 16 bits split into distance and
// length), a 24-bit token count, then flags and tokens. The count can run a
// little past the data, so the stream ends where the data does.
static size_t unpack(const uint8_t* in, size_t len, uint8_t* out, size_t cap) {
    if (len < 5 || in[0] >= 32) return 0;
    const int length_bits = 7 - (in[0] & 7), shift = in[0] >> 3 & 3;
    const unsigned mask = 127u >> (in[0] & 7), linear = mask >= 31 ? 19 : mask / 2;
    uint32_t tokens = ((uint32_t)in[1] << 16 | (uint32_t)in[2] << 8 | in[3]) + 1;
    size_t at = 4, n = 0;
    unsigned flags = 0;
    while (tokens--) {
        if (flags <= 1) {
            if (at >= len) break;
            flags = in[at++] | 256u;
        }
        const unsigned literal = flags & 1;
        flags >>= 1;
        if (at + (literal ? 1 : 2) > len) break;
        if (literal) {
            if (n >= cap) return 0;
            out[n++] = in[at++];
            continue;
        }
        const unsigned token = (unsigned)in[at] << 8 | in[at + 1];
        at += 2;
        const unsigned code = token & mask, distance = token >> length_bits;
        unsigned length = (code <= linear ? code : linear + ((code - linear) << shift)) + 3;
        if (!distance || distance > n) break;
        if (length > cap - n) return 0;
        for (; length; --length, ++n) out[n] = out[n - distance];
    }
    return n;
}

int psx_bzz_is(const uint8_t* data, size_t len) {
    if (!data || len <= ALIGN || rd32(data) != 1) return 0;
    const uint32_t count = rd32(data + 4);
    if (count < 2 || count > PSX_BZZ_MEMBERS) return 0;
    uint64_t at = ALIGN;
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t stored = rd32(data + 8 + 8 * i), padded = rd32(data + 12 + 8 * i);
        if (!stored || stored > padded || padded % ALIGN || at + stored > len) return 0;
        at += padded;
    }
    return 1;
}

size_t psx_bzz_end(const uint8_t* data, size_t len) {
    if (!psx_bzz_is(data, len)) return 0;
    size_t at = ALIGN;
    for (uint32_t i = 0; i < rd32(data + 4); ++i) at += rd32(data + 12 + 8 * i);
    return at < len ? at : len;
}

int psx_bzz_open(PsxBzz* z, const uint8_t* data, size_t len) {
    memset(z, 0, sizeof *z);
    if (!psx_bzz_is(data, len)) return 0;
    uint8_t* room = (uint8_t*)malloc(MAX_UNPACKED);
    if (!room) return 0;
    z->count = (int)rd32(data + 4);
    size_t at = ALIGN;
    int ok = 1;
    for (int i = 0; ok && i < z->count; ++i) {
        z->size[i] = unpack(data + at, rd32(data + 8 + 8 * i), room, MAX_UNPACKED);
        z->data[i] = z->size[i] ? (uint8_t*)malloc(z->size[i]) : NULL;
        ok = z->data[i] != NULL;
        if (ok) memcpy(z->data[i], room, z->size[i]);
        at += rd32(data + 12 + 8 * i);
    }
    free(room);
    if (!ok) psx_bzz_free(z);
    return ok;
}

void psx_bzz_free(PsxBzz* z) {
    for (int i = 0; i < PSX_BZZ_MEMBERS; ++i) free(z->data[i]);
    memset(z, 0, sizeof *z);
}

// ---- the script ------------------------------------------------------------

// How many bytes follow a tag, by the block it is in: -1 for one the game's
// own files never use there.
static int entry_size(unsigned block, unsigned tag) {
    switch (block) {
    case 0x00: return tag == 1 || tag == 2 ? 8 : tag == 3 || tag == 4 || tag == 0x4A ? 12 : -1;
    case 0x05: return tag == 6 ? 8 : -1;
    case 0x07: case 0x08: case 0x0A:   // something placed in the level
        switch (tag) {
        case 0x0B: case 0x0C: case 0x0E: case 0x0F: case 0x13: case 0x15: case 0x19: case 0x1A: case 0x1D:
        case 0x1E: case 0x1F: case 0x2A: case 0x3D: case 0x3E: case 0x4D: return 4;
        case 0x16: case 0x48: return 8;
        case 0x10: case 0x11: case 0x12: case 0x1B: case 0x1C: case 0x35: return 12;
        case 0x18: return 16;
        case 0x37: case 0x47: return 20;
        case 0x38: return 24;
        case 0x33: case 0x34: return 28;
        case 0x17: return 36;
        default: return -1;
        }
    case 0x09: return tag == 0x36 ? 32 : tag == 0x1F ? 4 : tag == 0x10 || tag == 0x11 || tag == 0x1C ? 12 : -1;
    case 0x20:
        switch (tag) {
        case 0x21: case 0x3E: case 0x49: return 4;
        case 0x24: return 8;
        case 0x10: case 0x11: case 0x12: case 0x39: return 12;
        case 0x3A: return 32;
        default: return -1;
        }
    case 0x22:   // a model, or an animation
        switch (tag) {
        case 0x26: case 0x27: case 0x28: case 0x29: case 0x2A: return 4;
        case 0x24: case 0x25: case 0x2B: case 0x45: case 0x46: return 8;
        case 0x0D: return 16;
        default: return -1;
        }
    case 0x2C: return tag == 0x2D ? 8 : -1;
    case 0x3B: return tag == 0x3C ? 8 : -1;
    case 0x3F: return tag == 0x4E ? 4 : tag == 0x2E || (tag >= 0x40 && tag <= 0x44) || tag == 0x4C ? 12 : 0;
    case 0x4F: return tag == 0x50 ? 8 : -1;
    default: return -1;
    }
}

int psx_bzz_next(const PsxBzz* z, PsxBzzCursor* c, PsxBzzEntry* e) {
    const uint8_t* d = z->data[0];
    const size_t len = z->size[0];
    enum { OUTSIDE = 0xFFFF, OPENING = 0xFFFE };
    if (c->at == 0) c->block = OUTSIDE;
    while (d && c->at + 4 <= len) {
        const unsigned tag = rd32(d + c->at);
        c->at += 4;
        if (c->block == OUTSIDE) {
            if (tag == SCRIPT_END) break;
            if (tag == CODE_BANK) c->at += 4;
            else if (tag == BLOCK_OPEN) c->block = OPENING;
            else if (tag != MODELS_NEXT && tag != BLOCK_CLOSE) break;
        } else if (tag == BLOCK_CLOSE) {
            c->block = OUTSIDE;
        } else if (c->block == OPENING) {
            c->block = tag;
            ++c->index;
        } else {
            const int size = entry_size(c->block, tag);
            if (size < 0 || c->at + (size_t)size > len) break;
            e->block = c->block;
            e->tag = tag;
            e->size = (unsigned)size;
            e->index = c->index;
            e->data = d + c->at;
            c->at += (size_t)size;
            return 1;
        }
    }
    c->at = len + 1;   // stays at the end
    return 0;
}

// ---- pictures --------------------------------------------------------------

typedef struct { int x, y, w, h; const uint8_t* at; } Block;   // in 16-bit pixels
typedef struct { int bpp; Block pixels, palette; } Tim;

static int tim_block(const uint8_t* d, size_t len, size_t at, Block* b, size_t* next) {
    if (at + 12 > len) return 0;
    const uint32_t size = rd32(d + at);
    b->x = (int)rd16(d + at + 4);
    b->y = (int)rd16(d + at + 6);
    b->w = (int)rd16(d + at + 8);
    b->h = (int)rd16(d + at + 10);
    b->at = d + at + 12;
    if (!b->w || !b->h || b->x + b->w > VRAM_W || b->y + b->h > VRAM_H ||
        size < 12 || at + size > len || 2ull * (unsigned)b->w * (unsigned)b->h > size - 12) return 0;
    *next = at + size;
    return 1;
}

static int read_tim(const PsxBzz* z, const PsxBzzEntry* e, Tim* t) {
    memset(t, 0, sizeof *t);
    const int member = z->count - 2;
    const uint8_t* d = z->data[member];
    size_t at = rd32(e->data);
    const size_t len = z->size[member];
    if (at + 8 > len || rd32(d + at) != 0x10) return 0;
    const uint32_t mode = rd32(d + at + 4);
    if ((mode & 7) > 2) return 0;
    t->bpp = 4 << (mode & 7);
    at += 8;
    if (mode & 8 && !tim_block(d, len, at, &t->palette, &at)) return 0;
    return tim_block(d, len, at, &t->pixels, &at);
}

static void into_vram(uint16_t* vram, const Block* b) {
    for (int y = 0; y < b->h; ++y)
        for (int x = 0; x < b->w; ++x)
            vram[(b->y + y) * VRAM_W + b->x + x] = (uint16_t)rd16(b->at + 2 * ((size_t)y * (size_t)b->w + (size_t)x));
}

uint16_t* psx_bzz_vram(const PsxBzz* z) {
    uint16_t* vram = (uint16_t*)calloc((size_t)VRAM_W * VRAM_H, sizeof *vram);
    PsxBzzCursor c = {0};
    PsxBzzEntry e;
    Tim t;
    while (vram && psx_bzz_next(z, &c, &e))
        if (e.block == PICTURES && e.tag == PICTURE && read_tim(z, &e, &t)) {
            into_vram(vram, &t.pixels);
            if (t.palette.at) into_vram(vram, &t.palette);
        }
    return vram;
}

int psx_bzz_put(const PsxBzz* z, int number, uint16_t* vram, int x, int y, int px, int py) {
    PsxBzzCursor c = {0};
    PsxBzzEntry e;
    Tim t;
    while (psx_bzz_next(z, &c, &e)) {
        if (e.block != PICTURES || e.tag != PICTURE || number--) continue;
        if (!read_tim(z, &e, &t) || !t.palette.at) return 0;
        t.pixels.x = x;
        t.pixels.y = y;
        t.palette.x = px;
        t.palette.y = py;
        if (x < 0 || y < 0 || px < 0 || py < 0 || x + t.pixels.w > VRAM_W || y + t.pixels.h > VRAM_H ||
            px + t.palette.w > VRAM_W || py + t.palette.h > VRAM_H) return 0;
        into_vram(vram, &t.pixels);
        into_vram(vram, &t.palette);
        return 1;
    }
    return 0;
}

static void draw_tim(const Tim* t, int left, int top, int w, int h, uint8_t* rgba) {
    const int per = 16 / t->bpp, wide = t->pixels.w * per;
    for (int y = 0; y < t->pixels.h; ++y)
        for (int x = 0; x < wide; ++x) {
            unsigned c = rd16(t->pixels.at + 2 * ((size_t)y * (size_t)t->pixels.w + (size_t)(x / per)));
            if (t->bpp < 16) {
                const unsigned i = c >> (x % per * t->bpp) & ((1u << t->bpp) - 1);
                c = t->palette.at && (int)i < t->palette.w * t->palette.h ? rd16(t->palette.at + 2 * i) : 0;
            }
            const int ox = left + x, oy = top + y;
            if (!c || ox < 0 || oy < 0 || ox >= w || oy >= h) continue;
            uint8_t* o = rgba + 4 * ((size_t)oy * (size_t)w + (size_t)ox);
            for (int i = 0; i < 3; ++i) {
                const unsigned v = c >> (5 * i) & 31;
                o[i] = (uint8_t)(v << 3 | v >> 2);
            }
        }
}

int psx_bzz_screen(const uint8_t* data, size_t len, const char* parts, int w, int h, uint8_t* rgba) {
    PsxBzz z;
    if (!parts || !rgba || w <= 0 || h <= 0 || !psx_bzz_open(&z, data, len)) return 0;
    for (size_t i = 0; i < (size_t)w * (size_t)h; ++i) {
        memset(rgba + 4 * i, 0, 3);
        rgba[4 * i + 3] = 255;
    }
    int drawn = 0, ok = 1;
    for (const char* p = parts; ok;) {
        while (*p == ' ') ++p;
        if (!*p) break;
        char* end;
        const long number = strtol(p, &end, 10);
        ok = end != p && *end == '@';
        if (!ok) break;
        const long x = strtol(p = end + 1, &end, 10);
        ok = end != p && *end == ':';
        if (!ok) break;
        const long y = strtol(p = end + 1, &end, 10);
        ok = end != p && (*end == ' ' || !*end) && labs(x) < 4096 && labs(y) < 4096;
        if (!ok) break;
        p = end;
        PsxBzzCursor c = {0};
        PsxBzzEntry e;
        Tim t;
        long n = -1;
        ok = 0;
        while (n < number && psx_bzz_next(&z, &c, &e))
            if (e.block == PICTURES && e.tag == PICTURE && ++n == number) ok = read_tim(&z, &e, &t);
        if (ok) draw_tim(&t, (int)x, (int)y, w, h, rgba);
        ++drawn;
    }
    psx_bzz_free(&z);
    return ok && drawn > 0;
}

// ---- sounds ----------------------------------------------------------------

// The part of the pictures' member an entry's offset and size name.
static const uint8_t* bank_part(const PsxBzz* z, const PsxBzzEntry* e, size_t* size) {
    const int member = z->count - 2;
    const size_t at = rd32(e->data), len = z->size[member];
    *size = rd32(e->data + 4);
    return at <= len && *size <= len - at ? z->data[member] + at : NULL;
}

// The bank's header: a word, where its last table starts, 128 programs of 2
// bytes, sounds of 16 bytes, then that table: where each recording starts in
// the body, a word each, in rising order.
static int bank_sound(const uint8_t* head, size_t head_size, const uint8_t* body, size_t body_size, int number, PsxXaSound* out) {
    enum { SOUNDS = 0x108, SOUND = 16, PITCH = 8, RECORDING = 14 };
    if (head_size < SOUNDS) return 0;
    const size_t table = rd32(head + 4);
    if (table < SOUNDS || table > head_size || number < 0 || (size_t)number >= (head_size - table) / 4) return 0;
    const size_t from = rd32(head + table + 4 * (size_t)number);
    const size_t to = (size_t)number + 1 < (head_size - table) / 4 ? rd32(head + table + 4 * (size_t)number + 4) : body_size;
    if (from >= to || to > body_size) return 0;
    unsigned pitch = 0;   // 4096 is 44100 a second
    for (size_t at = SOUNDS; !pitch && at + SOUND <= table; at += SOUND)
        if (rd16(head + at + RECORDING) == (unsigned)number) pitch = rd16(head + at + PITCH);
    out->rate = (int)((pitch * 44100u + 2048) / 4096);
    out->channels = 1;
    int loop;
    return out->rate > 0 && psx_spu_decode(body + from, to - from, &out->samples, &out->frames, &loop);
}

int psx_bzz_sound(const uint8_t* data, size_t len, int number, PsxXaSound* out) {
    PsxBzz z;
    memset(out, 0, sizeof *out);
    if (!psx_bzz_open(&z, data, len)) return 0;
    PsxBzzCursor c = {0};
    PsxBzzEntry e;
    const uint8_t *head = NULL, *body = NULL;
    size_t head_size = 0, body_size = 0;
    while (!(head && body) && psx_bzz_next(&z, &c, &e)) {
        if (e.block == BANK && e.tag == BANK_HEADER) head = bank_part(&z, &e, &head_size);
        if (e.block == BANK && e.tag == BANK_BODY) body = bank_part(&z, &e, &body_size);
    }
    const int ok = head && body && bank_sound(head, head_size, body, body_size, number, out);
    psx_bzz_free(&z);
    return ok;
}
