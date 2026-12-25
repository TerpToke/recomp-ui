// psx_model_3dactor.c — "3DACTOR_MAX" files: Wild Thornberrys: Animal
// Adventures' .WDL models. See psx_model_format.h.
//
// The file starts with 16 bytes, then its pieces: a name, room to 12 bytes, and
// a length, up to one named TERMINATOR. The pieces follow in that order. A
// model is one, "3DACTOR_MAX", or "3DA MODEL" with its textures in another,
// "3DA TEXTURE". Its offsets are relative to the piece or to one of its sections:
//
//   body   +4 parts, +8 textures, +12 palettes, +16 root part, +24 moves
//          +32 matrix section, +40 vertex-motion section, +44 show/hide section
//          +52 palettes (48 bytes each: 16 colours, then padding), +56 meshes
//          +60 part offsets, then texture offsets
//   part   +0 name[8], +8 vertices, +10 triangles, +14 poses, +16 its matrices
//          +20 poses with vertex motion, +28 rest matrix, +60 its motion
//          +64 its show/hide switches, a byte a pose, bit 0 = shown (-1 = always)
//          +68 its mesh (-1 = none), +72 children, +76 their numbers
//   mesh   vertices (s16 x, y, z, u8 flags, u8 weld), then triangles (20 bytes:
//          u8 vertex[3], u8 flags, s16 normal[3], colour, texture, uv[3])
//   matrix s16 rotation[9] (4096 = 1), pad, s32 translation[3]
//   moves  +0 how many, +6 bytes a step (4 or 8), +16 each: steps, where they start
//   step   +0 pose. With 8 bytes, +2 = 0 puts texture +4 in place of the first (0xFE: none)
//   texture +16 width, +18 height, +20 palette, +21 bits a pixel, +24 pixels
//
// Every read is bounds-checked: a damaged file draws wrong or not at all, but
// never reads outside its data.

#include "psx_model_format.h"

#include <stdlib.h>
#include <string.h>

enum { MAX_PARTS = 256, MAX_TEXTURES = 256, MAX_DEPTH = 32, MAX_POSES = 1024, MAX_MOVES = 1024, MAX_STEPS = 1 << 16 };

typedef struct {
    uint32_t at;          // the part, from the body
    int parent;           // index into parts, -1 for the root; always an earlier part
    int is_root;
    int verts, tris;      // 0 for a part that draws nothing
    int first_vert;       // in the pose's vertices
    uint32_t mesh;        // from the body
} Part;

typedef struct {
    uint8_t* body;
    size_t len;
    uint32_t textures;    // where their piece starts, from the body
    Part* parts;
} File;

static uint32_t rd32(const File* a, uint64_t at) {
    if (at + 4 > a->len) return 0;
    const uint8_t* p = a->body + at;
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static unsigned rd16(const File* a, uint64_t at) {
    if (at + 2 > a->len) return 0;
    return (unsigned)a->body[at] | (unsigned)a->body[at + 1] << 8;
}
static unsigned rd8(const File* a, uint64_t at) { return at < a->len ? a->body[at] : 0; }
static int rds16(const File* a, uint64_t at) { return (int16_t)rd16(a, at); }

// ---- reading ---------------------------------------------------------------

static void read_matrix(const File* a, uint64_t at, PsxModelMat* m) {
    for (int i = 0; i < 9; ++i) m->r[i] = (float)rds16(a, at + 2u * (unsigned)i) / 4096.0f;
    for (int i = 0; i < 3; ++i) m->t[i] = (float)(int32_t)rd32(a, at + 20 + 4u * (unsigned)i);
}

// Lists the file's part `number` and everything under it, parents first.
static int walk(PsxModel* m, File* a, uint32_t number, int parent, int depth) {
    if (depth > MAX_DEPTH || m->part_count >= MAX_PARTS || number >= rd32(a, 4)) return 0;
    const uint32_t at = rd32(a, 60 + 4ull * number);
    if ((uint64_t)at + 76 > a->len) return 0;
    const int index = m->part_count++;
    Part* p = &a->parts[index];
    memset(p, 0, sizeof *p);
    p->at = at;
    p->parent = parent;
    p->is_root = parent < 0;
    const uint32_t mesh = rd32(a, (uint64_t)at + 68);
    // The blob shadow under a character is a part too; a model on show has its own.
    const int shadow = at + 8 <= a->len && memcmp(a->body + at, "shadow", 6) == 0;
    if (mesh != 0xFFFFFFFFu && !shadow) {
        const uint64_t from = (uint64_t)rd32(a, 56) + mesh;
        const int nv = (int)rd16(a, (uint64_t)at + 8), nt = (int)rd16(a, (uint64_t)at + 10);
        if (from + 8ull * (unsigned)nv + 20ull * (unsigned)nt > a->len) return 0;
        p->mesh = (uint32_t)from;
        p->verts = nv;
        p->tris = nt;
        p->first_vert = m->vert_count;
        m->vert_count += nv;
        m->tri_count += nt;
    }
    const int poses = (int)rd16(a, (uint64_t)at + 14);
    if (poses > m->poses) m->poses = poses < MAX_POSES ? poses : MAX_POSES;
    const unsigned kids = rd16(a, (uint64_t)at + 72);
    for (unsigned i = 0; i < kids; ++i)
        if (!walk(m, a, rd32(a, (uint64_t)at + 76 + 4ull * i), index, depth + 1)) return 0;
    return 1;
}

static void rgb555(unsigned c, uint8_t* o) {
    for (int i = 0; i < 3; ++i) {
        const unsigned v = c >> (5 * i) & 31;
        o[i] = (uint8_t)(v << 3 | v >> 2);
    }
    o[3] = c ? 255 : 0;   // colour 0 is see-through
}

static int read_texture(const File* a, uint32_t at, PsxModelTexture* t) {
    const int w = (int)rd16(a, (uint64_t)at + 16), h = (int)rd16(a, (uint64_t)at + 18);
    const unsigned palette = rd8(a, (uint64_t)at + 20), bpp = rd8(a, (uint64_t)at + 21);
    if (w <= 0 || h <= 0 || w > 256 || h > 256 || (bpp != 4 && bpp != 16)) return 0;
    const uint64_t pixels = (uint64_t)at + 24, clut = (uint64_t)rd32(a, 52) + 48ull * palette;
    if (pixels + (uint64_t)w * (unsigned)h * bpp / 8 > a->len) return 0;
    t->rgba = (uint8_t*)malloc((size_t)w * (size_t)h * 4);
    if (!t->rgba) return 0;
    t->w = w;
    t->h = h;
    for (uint32_t i = 0; i < (uint32_t)w * (uint32_t)h; ++i) {
        unsigned c;
        if (bpp == 4) {
            const unsigned pair = rd8(a, pixels + i / 2);
            c = rd16(a, clut + 2ull * (i & 1 ? pair >> 4 : pair & 15));
        } else {
            c = rd16(a, pixels + 2ull * i);
        }
        rgb555(c, t->rgba + 4u * i);
    }
    return 1;
}

static void read_tris(PsxModel* m, const File* a) {
    int n = 0;
    for (int k = 0; k < m->part_count; ++k) {
        const Part* p = &a->parts[k];
        for (int i = 0; i < p->tris; ++i) {
            const uint64_t at = (uint64_t)p->mesh + 8ull * (unsigned)p->verts + 20ull * (unsigned)i;
            PsxModelTri* t = &m->tris[n];
            int ok = 1;
            for (int j = 0; j < 3; ++j) {
                const int v = (int)rd8(a, at + (unsigned)j);
                ok &= v < p->verts;
                t->v[j] = p->first_vert + v;
                t->n[j] = (float)rds16(a, at + 4 + 2u * (unsigned)j) / 4096.0f;
                t->c[j] = (float)(rd16(a, at + 10) >> (5 * j) & 31) / 31.0f;
                const unsigned uv = rd16(a, at + 14 + 2u * (unsigned)j);
                t->u[j] = (float)(uv & 255);
                t->t[j] = (float)(uv >> 8);
            }
            t->part = k;
            t->texture = (int)rd16(a, at + 12);
            if (ok && t->texture < m->texture_count && m->textures[t->texture].rgba) ++n;
        }
    }
    m->tri_count = n;
}

static int is_3dactor(const uint8_t* data, size_t len) {
    return len >= 128 && (memcmp(data + 16, "3DACTOR_MAX", 12) == 0 || memcmp(data + 16, "3DA MODEL", 10) == 0);
}

// A file with no moves, or damaged ones, is still a model: it just has none.
// Every Eliza file has room for all her moves, and leaves most of them empty.
static void read_moves(PsxModel* m, const File* a) {
    const uint32_t at = rd32(a, 24), count = rd32(a, at);
    const unsigned size = rd16(a, (uint64_t)at + 6);
    if (!at || count == 0 || count > MAX_MOVES || (size != 4 && size != 8) || at + 16 + 8ull * count > a->len) return;
    uint64_t total = 0;
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t steps = rd32(a, at + 16 + 8ull * i), from = rd32(a, at + 20 + 8ull * i);
        if (steps > MAX_STEPS || (uint64_t)at + from + (uint64_t)steps * size > a->len) return;
        total += steps;
    }
    if (!total || total > MAX_STEPS) return;
    m->steps = (PsxModelStep*)malloc((size_t)total * sizeof *m->steps);
    m->moves = (int*)malloc(((size_t)count + 1) * sizeof *m->moves);
    if (!m->steps || !m->moves) return;
    int n = 0, moves = 0;
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t steps = rd32(a, at + 16 + 8ull * i);
        const uint64_t from = (uint64_t)at + rd32(a, at + 20 + 8ull * i);
        if (!steps) continue;
        m->moves[moves++] = n;
        for (uint32_t k = 0; k < steps; ++k) {
            const uint64_t s = from + (uint64_t)k * size;
            const int pose = (int)rd16(a, s);
            m->steps[n].pose = pose < m->poses ? pose : m->poses - 1;
            m->steps[n++].skin = size == 8 && rd8(a, s + 2) == 0 ? 1 + (int)rd16(a, s + 4) : 0;
        }
    }
    m->moves[moves] = n;
    m->move_count = moves;
}

static void close_file(PsxModel* m) {
    File* a = (File*)m->file;
    free(a->parts);
    free(a->body);
    free(a);
}

static int open_file(PsxModel* m, const uint8_t* data, size_t len) {
    File* a = (File*)calloc(1, sizeof *a);
    if (!a) return 0;
    m->file = a;
    // Its first piece starts after the list of them.
    size_t head = 16;
    while (head + 16 <= len && memcmp(data + head, "TERMINATOR", 10) != 0) head += 16;
    head += 16;
    if (head + 64 > len) return 0;
    if (memcmp(data + 32, "3DA TEXTURE", 12) == 0)
        a->textures = (uint32_t)data[28] | (uint32_t)data[29] << 8 | (uint32_t)data[30] << 16 | (uint32_t)data[31] << 24;
    a->len = len - head;
    a->body = (uint8_t*)malloc(a->len);
    a->parts = (Part*)calloc(MAX_PARTS, sizeof *a->parts);
    if (!a->body || !a->parts) return 0;
    memcpy(a->body, data + head, a->len);
    const uint32_t parts = rd32(a, 4), textures = rd32(a, 8), root = rd32(a, 16);
    if (parts == 0 || parts > MAX_PARTS || textures > MAX_TEXTURES || root >= parts) return 0;
    if (!walk(m, a, root, -1, 0) || !m->vert_count || !m->tri_count) return 0;
    m->texture_count = (int)textures;
    m->textures = (PsxModelTexture*)calloc(textures ? textures : 1, sizeof *m->textures);
    m->tris = (PsxModelTri*)calloc((size_t)m->tri_count, sizeof *m->tris);
    if (!m->textures || !m->tris) return 0;
    for (uint32_t i = 0; i < textures; ++i) read_texture(a, a->textures + rd32(a, 60 + 4ull * parts + 4ull * i), &m->textures[i]);
    read_tris(m, a);
    read_moves(m, a);
    return 1;
}

// ---- posing ----------------------------------------------------------------

static int sign_extend(unsigned v, int bits) { return (v & (1u << (bits - 1))) ? (int)v - (1 << bits) : (int)v; }

// Every vertex of pose `f`, into pos[slot] and mats[slot].
static void pose(PsxModel* m, int f, int slot) {
    const File* a = (const File*)m->file;
    float weld[256][3];
    uint8_t welded[256] = {0};
    const uint64_t matrices = rd32(a, 32), motion = rd32(a, 40);
    for (int k = 0; k < m->part_count; ++k) {
        const Part* p = &a->parts[k];
        PsxModelMat own, *to = &m->mats[slot][k];
        const int count = (int)rd16(a, (uint64_t)p->at + 14);
        if (p->is_root) {        // where the level puts it: not part of the model
            memset(&own, 0, sizeof own);
            own.r[0] = own.r[4] = own.r[8] = 1.0f;
        } else if (count) {
            const uint64_t from = matrices + rd32(a, (uint64_t)p->at + 16);
            const int g = f < count ? f : count - 1;
            read_matrix(a, from + 2ull * (unsigned)count + 32ull * rd16(a, from + 2ull * (unsigned)g), &own);
        } else {
            read_matrix(a, (uint64_t)p->at + 28, &own);
        }
        if (p->parent < 0) *to = own;
        else {
            const PsxModelMat* up = &m->mats[slot][p->parent];
            for (int i = 0; i < 3; ++i) {
                for (int j = 0; j < 3; ++j)
                    to->r[i * 3 + j] = up->r[i * 3] * own.r[j] + up->r[i * 3 + 1] * own.r[3 + j] + up->r[i * 3 + 2] * own.r[6 + j];
                to->t[i] = up->r[i * 3] * own.t[0] + up->r[i * 3 + 1] * own.t[1] + up->r[i * 3 + 2] * own.t[2] + up->t[i];
            }
        }
        // Things a character only holds in some moves are switched off in the rest.
        const uint32_t switches = rd32(a, 44), own_switches = rd32(a, (uint64_t)p->at + 64);
        if (switches && own_switches != 0xFFFFFFFFu)
            m->hidden[slot][k] = !(rd8(a, (uint64_t)switches + own_switches + (unsigned)f) & 1);
        // How far each vertex has moved from the mesh, packed 11:10:11 bits.
        const int moving = (int)rd16(a, (uint64_t)p->at + 20);
        uint64_t moved = 0;
        if (p->verts && moving) {
            const uint64_t table = motion + rd32(a, (uint64_t)p->at + 60);
            moved = table + rd32(a, table + 4ull * (unsigned)(f < moving ? f : moving - 1));
            if (rds16(a, moved) == 0) moved = 0;
        }
        for (int i = 0; i < p->verts; ++i) {
            const uint64_t at = (uint64_t)p->mesh + 8ull * (unsigned)i;
            float v[3], *o = m->pos[slot] + 3 * (p->first_vert + i);
            for (int j = 0; j < 3; ++j) v[j] = (float)rds16(a, at + 2u * (unsigned)j);
            if (moved) {
                const uint32_t d = rd32(a, moved + 4 + 4ull * (unsigned)i);
                v[0] += (float)sign_extend(d >> 21, 11);
                v[1] += (float)sign_extend(d >> 11 & 1023, 10);
                v[2] += (float)sign_extend(d & 2047, 11);
            }
            for (int j = 0; j < 3; ++j) o[j] = to->r[j * 3] * v[0] + to->r[j * 3 + 1] * v[1] + to->r[j * 3 + 2] * v[2] + to->t[j];
            if (rd8(a, at + 6) & 2) {   // shared with another part: the first one places it
                const unsigned w = rd8(a, at + 7);
                if (welded[w]) memcpy(o, weld[w], sizeof weld[w]);
                else { memcpy(weld[w], o, sizeof weld[w]); welded[w] = 1; }
            }
        }
    }
}

const PsxModelFormat psx_model_3dactor = {is_3dactor, open_file, pose, close_file};
