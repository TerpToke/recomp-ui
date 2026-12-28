// psx_model_pairs.c — the early models left on the Rugrats: Search for Reptar
// disc, from before the finished game's own format. See psx_model_format.h.
//
// Three files make one model, joined in this order: the figures, the models
// and the picture they take their textures from ("HIE+MOD+RAW" in a theme).
//
//   figures  256 offsets, 0 = none, then the figures one after the other:
//            s16 how many parts, the parts from +44, 40 bytes each:
//            +2 u16 depth (1 = the root), +20 s32 offset[3], +36 its model
//   models   768 offsets from 0xC00, 0 = none (but the first). A model:
//            +20 radius, +24 u16 vertices, +26 u16 colours, +28 where its
//            colours are, +32 its faces, both from the model, +36 vertices
//   vertices in pairs, as s16 x0 y0 z0 z1 x1 y1
//   faces    groups of u16 kind, u16 count, up to kind 0xFF. A face is u32
//            flags, u8 vertex[4], a colour (kind & 16: none, each corner has
//            its vertex's), then with kind & 4 its texture: u8 u v, u16
//            palette, u8 u v, u16 page, u8 u v, u8 u v. Kind & 8: four corners
//   picture  448 pixels of video memory wide, at 512, 0
//
// Item 1 is the first figure, and so on. Item 1000 + n is model n by itself.
//
// Every read is bounds-checked: a damaged file draws wrong or not at all, but
// never reads outside its data.

#include "psx_model_format.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum {
    FIGURES = 256, MODELS = 768, MODELS_AT = MODELS * 4, LOOSE = 1000,
    MAX_PARTS = 64, MAX_DEPTH = 32, MAX_TEXTURES = 128, MAX_FACES = 1 << 14,
    SHEET_X = 512, SHEET_W = 448,
};

typedef struct { unsigned page, palette; int u0, v0, u1, v1; } Sheet;   // what the model uses of one
typedef struct { uint32_t at; float move[3]; int first_vert, verts; } Part;

typedef struct {
    uint8_t* data;
    size_t len;
    uint32_t models, picture;   // where those files start
    Part parts[MAX_PARTS];
    Sheet sheets[MAX_TEXTURES];
} File;

typedef struct { const uint8_t* p; size_t len; } Bytes;

static uint32_t rd32(Bytes b, uint64_t at) {
    if (at + 4 > b.len) return 0;
    const uint8_t* p = b.p + at;
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static unsigned rd16(Bytes b, uint64_t at) {
    if (at + 2 > b.len) return 0;
    return (unsigned)b.p[at] | (unsigned)b.p[at + 1] << 8;
}
static unsigned rd8(Bytes b, uint64_t at) { return at < b.len ? b.p[at] : 0; }
static int rds16(Bytes b, uint64_t at) { return (int16_t)rd16(b, at); }

static uint32_t face_size(unsigned kind) { return 8u + (kind & 16 ? 0u : 4u) + (kind & 4 ? 12u : 0u); }

// ---- where one file ends and the next starts ---------------------------------

// The end of the figures, which is where the models start. 0 if they aren't figures.
static uint32_t figures_end(Bytes b) {
    uint32_t end = FIGURES * 4;
    int found = 0;
    for (uint32_t i = 0; i < FIGURES; ++i) {
        const uint32_t at = rd32(b, 4ull * i);
        if (!at) continue;
        const int parts = rds16(b, at);
        if (at != end || parts <= 0 || parts > MAX_PARTS) return 0;   // each right after the last
        end = at + 44u + 40u * (uint32_t)parts;
        if (end > b.len) return 0;
        ++found;
    }
    return found ? end : 0;
}

// Where the model at `at` ends. 0 if it is no model.
static uint64_t model_end(Bytes b, uint64_t at) {
    const uint32_t faces = rd32(b, at + 32);
    uint64_t q = at + faces;
    if (faces < 36) return 0;
    for (;;) {
        if (q + 4 > b.len) return 0;
        const unsigned kind = rd16(b, q), count = rd16(b, q + 2);
        q += 4;
        if (kind == 0xFF) return q;
        if (kind < 0x20 || kind > 0x3C || kind & 3) return 0;
        q += (uint64_t)count * face_size(kind);
    }
}

static uint32_t models_end(Bytes b, uint32_t models) {
    uint64_t end = 0;
    if ((uint64_t)models + MODELS_AT > b.len) return 0;
    for (uint32_t i = 0; i < MODELS; ++i) {
        const uint32_t at = rd32(b, models + 4ull * i);
        if (i && !at) continue;
        const uint64_t to = model_end(b, (uint64_t)models + MODELS_AT + at);
        if (!to) return 0;
        if (to > end) end = to;
    }
    return (uint32_t)end;
}

static int is_pairs(const uint8_t* data, size_t len) {
    const Bytes b = {data, len};
    const uint32_t models = figures_end(b), picture = models ? models_end(b, models) : 0;
    // The picture is the rest, in whole lines.
    return picture && len > picture && (len - picture) % (SHEET_W * 2) == 0 && (len - picture) / (SHEET_W * 2) <= 512;
}

// ---- reading -----------------------------------------------------------------

static Bytes bytes(const File* a) { return (Bytes){a->data, a->len}; }

static unsigned video(const File* a, unsigned x, unsigned y) {
    if (x < SHEET_X || x >= SHEET_X + SHEET_W) return 0;
    return rd16(bytes(a), a->picture + 2ull * ((uint64_t)y * SHEET_W + (x - SHEET_X)));
}

static unsigned texel(const File* a, const Sheet* s, unsigned u, unsigned v) {
    const unsigned x = (s->page & 15) * 64, y = (s->page >> 4 & 1) * 256 + v, deep = s->page >> 7 & 3;
    if (deep >= 2) return video(a, x + u, y);
    const unsigned i = deep ? video(a, x + u / 2, y) >> (u & 1) * 8 & 255 : video(a, x + u / 4, y) >> (u & 3) * 4 & 15;
    return video(a, (s->palette & 63) * 16 + i, s->palette >> 6 & 511);
}

static int read_sheet(const File* a, const Sheet* s, PsxModelTexture* t) {
    t->w = s->u1 - s->u0 + 1;
    t->h = s->v1 - s->v0 + 1;
    t->rgba = (uint8_t*)malloc((size_t)t->w * (size_t)t->h * 4);
    if (!t->rgba) return 0;
    uint8_t* o = t->rgba;
    for (int y = 0; y < t->h; ++y)
        for (int x = 0; x < t->w; ++x, o += 4) {
            const unsigned c = texel(a, s, (unsigned)(s->u0 + x), (unsigned)(s->v0 + y));
            for (int i = 0; i < 3; ++i) {
                const unsigned v = c >> (5 * i) & 31;
                o[i] = (uint8_t)(v << 3 | v >> 2);
            }
            o[3] = c ? 255 : 0;   // colour 0 is see-through
        }
    return 1;
}

// The texture for a face, widened to hold its corners. 0 is plain white, for
// faces without one. -1 when there are too many.
static int sheet_for(PsxModel* m, File* a, unsigned page, unsigned palette, const int u[4], const int v[4], int corners) {
    int i = 1;
    while (i < m->texture_count && (a->sheets[i].page != page || a->sheets[i].palette != palette)) ++i;
    if (i == MAX_TEXTURES) return -1;
    Sheet* s = &a->sheets[i];
    if (i == m->texture_count) {
        ++m->texture_count;
        *s = (Sheet){page, palette, 255, 255, 0, 0};
    }
    for (int k = 0; k < corners; ++k) {
        if (u[k] < s->u0) s->u0 = u[k];
        if (u[k] > s->u1) s->u1 = u[k];
        if (v[k] < s->v0) s->v0 = v[k];
        if (v[k] > s->v1) s->v1 = v[k];
    }
    return i;
}

// x and y the other way round: the console's y goes down, and they face away.
static void vertex(Bytes b, uint64_t model, int i, float out[3]) {
    static const int first[3] = {0, 1, 2}, second[3] = {4, 5, 3};
    const int* order = i & 1 ? second : first;
    const uint64_t pair = model + 36 + 12ull * (unsigned)(i / 2);
    for (int k = 0; k < 3; ++k) out[k] = (float)rds16(b, pair + 2ull * (unsigned)order[k]) * (k < 2 ? -1.0f : 1.0f);
}

static void read_part(PsxModel* m, File* a, int part) {
    const Bytes b = bytes(a);
    const Part* p = &a->parts[part];
    const uint64_t colours = (uint64_t)p->at + rd32(b, (uint64_t)p->at + 28);
    const unsigned colour_count = rd16(b, (uint64_t)p->at + 26);
    uint64_t q = (uint64_t)p->at + rd32(b, (uint64_t)p->at + 32);
    for (;;) {
        const unsigned kind = rd16(b, q), count = rd16(b, q + 2);
        q += 4;
        if (kind == 0xFF) return;
        const int corners = kind & 8 ? 4 : 3;
        for (unsigned n = 0; n < count; ++n, q += face_size(kind)) {
            int ok = 1, v[4], tu[4] = {0}, tv[4] = {0}, sheet = 0;
            float c[4][3], at[4][3];
            const float whole = kind & 4 ? 128.0f : 255.0f;   // what counts as full brightness
            for (int k = 0; k < corners; ++k) {
                v[k] = (int)rd8(b, q + 4 + (unsigned)k);
                ok &= v[k] < p->verts;
                const int own = kind & 16 && (unsigned)v[k] < colour_count;
                const uint64_t from = own ? colours + 4ull * (unsigned)v[k] : q + 8;
                for (int j = 0; j < 3; ++j) c[k][j] = kind & 16 && !own ? 1.0f : (float)rd8(b, from + (unsigned)j) / whole;
            }
            if (!ok) continue;
            for (int k = 0; k < corners; ++k) vertex(b, p->at, v[k], at[k]);
            if (kind & 4) {
                static const int where[4] = {0, 4, 8, 10};
                const uint64_t t = q + (kind & 16 ? 8 : 12);
                for (int k = 0; k < corners; ++k) {
                    tu[k] = (int)rd8(b, t + (unsigned)where[k]);
                    tv[k] = (int)rd8(b, t + (unsigned)where[k] + 1);
                }
                sheet = sheet_for(m, a, rd16(b, t + 6), rd16(b, t + 2), tu, tv, corners);
                if (sheet < 0) continue;
            }
            for (int half = 0; half < corners - 2; ++half) {
                static const int pick[2][3] = {{0, 1, 2}, {1, 3, 2}};
                PsxModelTri* t = &m->tris[m->tri_count++];
                const float *p0 = at[pick[half][0]], *p1 = at[pick[half][1]], *p2 = at[pick[half][2]];
                float e[3], f[3], normal[3], size = 0.0f;
                for (int j = 0; j < 3; ++j) { e[j] = p1[j] - p0[j]; f[j] = p2[j] - p0[j]; }
                for (int j = 0; j < 3; ++j) {
                    // The console draws the side whose corners go clockwise.
                    normal[j] = e[(j + 2) % 3] * f[(j + 1) % 3] - e[(j + 1) % 3] * f[(j + 2) % 3];
                    size += normal[j] * normal[j];
                }
                size = sqrtf(size);
                t->part = part;
                t->texture = sheet;
                for (int j = 0; j < 3; ++j) {
                    const int k = pick[half][j];
                    t->v[j] = p->first_vert + v[k];
                    t->n[j] = size > 0.0f ? normal[j] / size : 0.0f;
                    t->c[j] = (c[pick[half][0]][j] + c[pick[half][1]][j] + c[pick[half][2]][j]) / 3.0f;
                    t->u[j] = (float)tu[k];
                    t->t[j] = (float)tv[k];
                }
            }
        }
    }
}

static int add_part(PsxModel* m, File* a, uint32_t model, const float move[3]) {
    const Bytes b = bytes(a);
    if (model >= MODELS || m->part_count >= MAX_PARTS) return 0;
    const uint32_t from = rd32(b, a->models + 4ull * model);
    if (model && !from) return 1;   // a joint with nothing on it
    Part* p = &a->parts[m->part_count++];
    p->at = a->models + MODELS_AT + from;
    p->verts = (int)rd16(b, (uint64_t)p->at + 24);
    p->first_vert = m->vert_count;
    memcpy(p->move, move, sizeof p->move);
    if ((uint64_t)p->at + 36 + 12ull * (unsigned)((p->verts + 1) / 2) > a->picture) return 0;
    m->vert_count += p->verts;
    for (uint64_t q = (uint64_t)p->at + rd32(b, (uint64_t)p->at + 32);;) {   // `is` has walked these
        const unsigned kind = rd16(b, q), count = rd16(b, q + 2);
        if (kind == 0xFF) break;
        m->tri_count += (int)count * 2;
        if (m->tri_count > MAX_FACES) return 0;
        q += 4 + (uint64_t)count * face_size(kind);
    }
    return 1;
}

static void close_file(PsxModel* m) {
    File* a = (File*)m->file;
    free(a->data);
    free(a);
}

static int open_file(PsxModel* m, const uint8_t* data, size_t len) {
    File* a = (File*)calloc(1, sizeof *a);
    if (!a) return 0;
    m->file = a;
    a->data = (uint8_t*)malloc(len);
    if (!a->data) return 0;
    memcpy(a->data, data, len);
    a->len = len;
    const Bytes b = bytes(a);
    a->models = figures_end(b);
    a->picture = models_end(b, a->models);
    const int item = m->item & 0xFFFF;
    if (item >= LOOSE) {
        static const float none[3] = {0, 0, 0};
        if (!add_part(m, a, (uint32_t)(item - LOOSE), none)) return 0;
    } else {
        uint32_t figure = 0;
        for (int i = 0, n = item ? item : 1; i < FIGURES && n; ++i)
            if (rd32(b, 4ull * (unsigned)i) && --n == 0) figure = rd32(b, 4ull * (unsigned)i);
        if (!figure) return 0;
        float stand[MAX_DEPTH + 1][3] = {{0}};
        const int parts = rds16(b, figure);
        for (int i = 0; i < parts; ++i) {
            const uint64_t p = figure + 44ull + 40ull * (unsigned)i;
            const unsigned depth = rd16(b, p + 2);
            if (depth < 1 || depth > MAX_DEPTH) return 0;
            for (int k = 0; k < 3; ++k) {   // where the root goes is the level's business
                const float move = depth > 1 ? (float)(int32_t)rd32(b, p + 20 + 4ull * (unsigned)k) : 0.0f;
                stand[depth][k] = stand[depth - 1][k] + (k < 2 ? -move : move);
            }
            if (!add_part(m, a, rd32(b, p + 36), stand[depth])) return 0;
        }
    }
    if (!m->vert_count || !m->tri_count) return 0;
    m->tris = (PsxModelTri*)calloc((size_t)m->tri_count, sizeof *m->tris);
    m->textures = (PsxModelTexture*)calloc(MAX_TEXTURES, sizeof *m->textures);
    if (!m->tris || !m->textures) return 0;
    m->tri_count = 0;
    m->texture_count = 1;
    for (int i = 0; i < m->part_count; ++i) read_part(m, a, i);
    m->textures[0].rgba = (uint8_t*)malloc(4);
    if (!m->textures[0].rgba) return 0;
    memset(m->textures[0].rgba, 255, 4);
    m->textures[0].w = m->textures[0].h = 1;
    for (int i = 1; i < m->texture_count; ++i)
        if (!read_sheet(a, &a->sheets[i], &m->textures[i])) return 0;
    for (int i = 0; i < m->tri_count; ++i) {
        PsxModelTri* t = &m->tris[i];
        for (int j = 0; t->texture && j < 3; ++j) {
            t->u[j] -= (float)a->sheets[t->texture].u0;
            t->t[j] -= (float)a->sheets[t->texture].v0;
        }
    }
    return 1;
}

static void pose(PsxModel* m, int f, int slot) {
    (void)f;   // they hold still
    const File* a = (const File*)m->file;
    for (int i = 0; i < m->part_count; ++i) {
        const Part* p = &a->parts[i];
        PsxModelMat* to = &m->mats[slot][i];
        memset(to, 0, sizeof *to);
        to->r[0] = to->r[4] = to->r[8] = 1.0f;
        memcpy(to->t, p->move, sizeof to->t);
        for (int k = 0; k < p->verts; ++k) {
            float* o = m->pos[slot] + 3 * (p->first_vert + k);
            vertex(bytes(a), p->at, k, o);
            for (int j = 0; j < 3; ++j) o[j] += p->move[j];
        }
    }
}

const PsxModelFormat psx_model_pairs = {is_pairs, open_file, pose, close_file};
