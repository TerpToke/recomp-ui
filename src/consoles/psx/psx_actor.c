// psx_actor.c — see psx_actor.h.
//
// The file is a 0x30-byte header, then a body whose offsets are relative to
// the body or to one of its sections:
//
//   body   +4 parts, +8 textures, +12 palettes, +16 root part
//          +32 matrix section, +40 vertex-motion section
//          +52 palettes (48 bytes each: 16 colours, then padding), +56 meshes
//          +60 part offsets, then texture offsets
//   part   +0 name[8], +8 vertices, +10 triangles, +14 poses, +16 its matrices
//          +20 poses with vertex motion, +28 rest matrix, +60 its motion
//          +68 its mesh (-1 = none), +72 children, +76 their numbers
//   mesh   vertices (s16 x, y, z, u8 flags, u8 weld), then triangles (20 bytes:
//          u8 vertex[3], u8 flags, s16 normal[3], colour, texture, uv[3])
//   matrix s16 rotation[9] (4096 = 1), pad, s32 translation[3]
//   texture +16 width, +18 height, +20 palette, +21 bits a pixel, +24 pixels
//
// Every read is bounds-checked: a damaged file draws wrong or not at all, but
// never reads outside its data.

#include "psx_actor.h"

#include <float.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { HEADER = 0x30, MAX_PARTS = 256, MAX_TEXTURES = 256, MAX_DEPTH = 32, MAX_POSES = 1024 };

typedef struct { float r[9], t[3]; } Mat;

typedef struct {
    uint32_t at;          // the part, from the body
    int parent;           // index into parts, -1 for the root; always an earlier part
    int is_root;
    int verts, tris;      // 0 for a part that draws nothing
    int first_vert;       // in the pose's vertices
    uint32_t mesh;        // from the body
} Part;

typedef struct {
    int w, h;
    uint8_t* rgba;
} Texture;

typedef struct {
    int v[3], part, texture;
    float n[3], c[3];     // normal; colour, 1 = the texture unchanged
    float u[3], t[3];
} Tri;

struct PsxActor {
    uint8_t* body;
    size_t len;
    Part* parts;
    int part_count, poses, vert_count;
    Texture* textures;
    int texture_count;
    Tri* tris;
    int tri_count;
    float* pos[2];        // two poses' vertices, xyz
    Mat* mats[2];         // and their part matrices
    int fit_first, fit_last, fit_still;  // the poses `fit` was measured over, and how
    float stride[2];                     // x, z taken off per pose after fit_first
    float fit_radius, fit_lo, fit_hi, fit_x, fit_z;
    float* depth;         // drawing scratch, grown as needed
    uint8_t* color;
    size_t scratch;
};

static uint32_t rd32(const PsxActor* a, uint64_t at) {
    if (at + 4 > a->len) return 0;
    const uint8_t* p = a->body + at;
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static unsigned rd16(const PsxActor* a, uint64_t at) {
    if (at + 2 > a->len) return 0;
    return (unsigned)a->body[at] | (unsigned)a->body[at + 1] << 8;
}
static unsigned rd8(const PsxActor* a, uint64_t at) { return at < a->len ? a->body[at] : 0; }
static int rds16(const PsxActor* a, uint64_t at) { return (int16_t)rd16(a, at); }

// ---- reading ---------------------------------------------------------------

static void read_matrix(const PsxActor* a, uint64_t at, Mat* m) {
    for (int i = 0; i < 9; ++i) m->r[i] = (float)rds16(a, at + 2u * (unsigned)i) / 4096.0f;
    for (int i = 0; i < 3; ++i) m->t[i] = (float)(int32_t)rd32(a, at + 20 + 4u * (unsigned)i);
}

// Lists the file's part `number` and everything under it, parents first.
static int walk(PsxActor* a, uint32_t number, int parent, int depth) {
    if (depth > MAX_DEPTH || a->part_count >= MAX_PARTS || number >= rd32(a, 4)) return 0;
    const uint32_t at = rd32(a, 60 + 4ull * number);
    if ((uint64_t)at + 76 > a->len) return 0;
    const int index = a->part_count++;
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
        p->first_vert = a->vert_count;
        a->vert_count += nv;
        a->tri_count += nt;
    }
    const int poses = (int)rd16(a, (uint64_t)at + 14);
    if (poses > a->poses) a->poses = poses < MAX_POSES ? poses : MAX_POSES;
    const unsigned kids = rd16(a, (uint64_t)at + 72);
    for (unsigned i = 0; i < kids; ++i)
        if (!walk(a, rd32(a, (uint64_t)at + 76 + 4ull * i), index, depth + 1)) return 0;
    return 1;
}

static void rgb555(unsigned c, uint8_t* o) {
    for (int i = 0; i < 3; ++i) {
        const unsigned v = c >> (5 * i) & 31;
        o[i] = (uint8_t)(v << 3 | v >> 2);
    }
    o[3] = c ? 255 : 0;   // colour 0 is see-through
}

static int read_texture(const PsxActor* a, uint32_t at, Texture* t) {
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

static void read_tris(PsxActor* a) {
    int n = 0;
    for (int k = 0; k < a->part_count; ++k) {
        const Part* p = &a->parts[k];
        for (int i = 0; i < p->tris; ++i) {
            const uint64_t at = (uint64_t)p->mesh + 8ull * (unsigned)p->verts + 20ull * (unsigned)i;
            Tri* t = &a->tris[n];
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
            if (ok && t->texture < a->texture_count && a->textures[t->texture].rgba) ++n;
        }
    }
    a->tri_count = n;
    // Baked dim or bright, every model is shown under the same light: four
    // faces in five draw their texture no brighter than it is. (Not simply the
    // brightest face: one glowing lens would leave the rest of a model dark.)
    // Only up to half as bright again, or pale skin washes out.
    int seen = 0, level = 31, count[32] = {0};
    for (int i = 0; i < n; ++i) {
        const float* c = a->tris[i].c;
        ++count[(int)(fmaxf(c[0], fmaxf(c[1], c[2])) * 31.0f + 0.5f)];
    }
    while (level > 1 && (seen += count[level]) * 5 < n) --level;
    const float gain = fminf(1.5f, 31.0f / (float)level);
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < 3; ++j) a->tris[i].c[j] *= gain;
}

PsxActor* psx_actor_parse(const uint8_t* data, size_t len) {
    if (!data || len < HEADER + 64 || len > 16u * 1024 * 1024 || memcmp(data + 16, "3DACTOR_MAX", 12) != 0) return NULL;
    PsxActor* a = (PsxActor*)calloc(1, sizeof *a);
    if (!a) return NULL;
    a->len = len - HEADER;
    a->poses = 1;
    a->fit_first = -1;
    a->body = (uint8_t*)malloc(a->len);
    a->parts = (Part*)calloc(MAX_PARTS, sizeof *a->parts);
    if (!a->body || !a->parts) goto bad;
    memcpy(a->body, data + HEADER, a->len);
    const uint32_t parts = rd32(a, 4), textures = rd32(a, 8), root = rd32(a, 16);
    if (parts == 0 || parts > MAX_PARTS || textures > MAX_TEXTURES || root >= parts) goto bad;
    if (!walk(a, root, -1, 0) || !a->vert_count || !a->tri_count) goto bad;
    a->texture_count = (int)textures;
    a->textures = (Texture*)calloc(textures ? textures : 1, sizeof *a->textures);
    a->tris = (Tri*)calloc((size_t)a->tri_count, sizeof *a->tris);
    if (!a->textures || !a->tris) goto bad;
    for (uint32_t i = 0; i < textures; ++i) read_texture(a, rd32(a, 60 + 4ull * parts + 4ull * i), &a->textures[i]);
    read_tris(a);
    if (!a->tri_count) goto bad;
    for (int i = 0; i < 2; ++i) {
        a->pos[i] = (float*)malloc((size_t)a->vert_count * 3 * sizeof(float));
        a->mats[i] = (Mat*)malloc((size_t)a->part_count * sizeof(Mat));
        if (!a->pos[i] || !a->mats[i]) goto bad;
    }
    return a;
bad:
    psx_actor_free(a);
    return NULL;
}

void psx_actor_free(PsxActor* a) {
    if (!a) return;
    if (a->textures)
        for (int i = 0; i < a->texture_count; ++i) free(a->textures[i].rgba);
    free(a->textures);
    free(a->tris);
    for (int i = 0; i < 2; ++i) { free(a->pos[i]); free(a->mats[i]); }
    free(a->depth);
    free(a->color);
    free(a->parts);
    free(a->body);
    free(a);
}

int psx_actor_triangles(const PsxActor* a) { return a ? a->tri_count : 0; }
int psx_actor_frames(const PsxActor* a) { return a ? a->poses : 0; }

// ---- posing ----------------------------------------------------------------

static int sign_extend(unsigned v, int bits) { return (v & (1u << (bits - 1))) ? (int)v - (1 << bits) : (int)v; }

// Every vertex of pose `f`, into pos[slot] and mats[slot].
static void pose(PsxActor* a, int f, int slot) {
    float weld[256][3];
    uint8_t welded[256] = {0};
    const uint64_t matrices = rd32(a, 32), motion = rd32(a, 40);
    for (int k = 0; k < a->part_count; ++k) {
        const Part* p = &a->parts[k];
        Mat own, *m = &a->mats[slot][k];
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
        if (p->parent < 0) *m = own;
        else {
            const Mat* up = &a->mats[slot][p->parent];
            for (int i = 0; i < 3; ++i) {
                for (int j = 0; j < 3; ++j)
                    m->r[i * 3 + j] = up->r[i * 3] * own.r[j] + up->r[i * 3 + 1] * own.r[3 + j] + up->r[i * 3 + 2] * own.r[6 + j];
                m->t[i] = up->r[i * 3] * own.t[0] + up->r[i * 3 + 1] * own.t[1] + up->r[i * 3 + 2] * own.t[2] + up->t[i];
            }
        }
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
            float v[3], *o = a->pos[slot] + 3 * (p->first_vert + i);
            for (int j = 0; j < 3; ++j) v[j] = (float)rds16(a, at + 2u * (unsigned)j);
            if (moved) {
                const uint32_t d = rd32(a, moved + 4 + 4ull * (unsigned)i);
                v[0] += (float)sign_extend(d >> 21, 11);
                v[1] += (float)sign_extend(d >> 11 & 1023, 10);
                v[2] += (float)sign_extend(d & 2047, 11);
            }
            for (int j = 0; j < 3; ++j) o[j] = m->r[j * 3] * v[0] + m->r[j * 3 + 1] * v[1] + m->r[j * 3 + 2] * v[2] + m->t[j];
            if (rd8(a, at + 6) & 2) {   // shared with another part: the first one places it
                const unsigned w = rd8(a, at + 7);
                if (welded[w]) memcpy(o, weld[w], sizeof weld[w]);
                else { memcpy(weld[w], o, sizeof weld[w]); welded[w] = 1; }
            }
        }
    }
}

static int clamp_pose(const PsxActor* a, int f) { return f < 0 ? 0 : f >= a->poses ? a->poses - 1 : f; }

// Where the middle of the pose in slot 0 is on the ground.
static void middle(const PsxActor* a, float out[2]) {
    out[0] = out[1] = 0.0f;
    for (int i = 0; i < a->vert_count; ++i) {
        out[0] += a->pos[0][3 * i] / (float)a->vert_count;
        out[1] += a->pos[0][3 * i + 2] / (float)a->vert_count;
    }
}

// A pose as `fit` measured it: with in_place, the ground it has covered since
// the first pose is taken off.
static void placed_pose(PsxActor* a, int f, int slot) {
    pose(a, f, slot);
    const float n = (float)(f - a->fit_first), dx = a->stride[0] * n, dz = a->stride[1] * n;
    if (dx == 0.0f && dz == 0.0f) return;
    for (int i = 0; i < a->vert_count; ++i) {
        a->pos[slot][3 * i] -= dx;
        a->pos[slot][3 * i + 2] -= dz;
    }
}

// The upright cylinder that holds poses first..last.
static void fit(PsxActor* a, int first, int last, int in_place) {
    first = clamp_pose(a, first);
    last = clamp_pose(a, last);
    if (last < first) last = first;
    if (a->fit_first == first && a->fit_last == last && a->fit_still == in_place) return;
    a->fit_first = first;
    a->fit_last = last;
    a->fit_still = in_place;
    a->stride[0] = a->stride[1] = 0.0f;
    if (in_place && last > first) {
        float p[2], q[2];
        pose(a, first, 0);
        middle(a, p);
        pose(a, last, 0);
        middle(a, q);
        for (int i = 0; i < 2; ++i) a->stride[i] = (q[i] - p[i]) / (float)(last - first);
    }
    float lo[3] = {FLT_MAX, FLT_MAX, FLT_MAX}, hi[3] = {-FLT_MAX, -FLT_MAX, -FLT_MAX};
    float r2 = 0.0f;
    for (int pass = 0; pass < 2; ++pass) {
        const float cx = (lo[0] + hi[0]) * 0.5f, cz = (lo[2] + hi[2]) * 0.5f;
        for (int f = first; f <= last; ++f) {
            placed_pose(a, f, 0);
            for (int t = 0; t < a->tri_count; ++t)
                for (int j = 0; j < 3; ++j) {
                    const float* v = a->pos[0] + 3 * a->tris[t].v[j];
                    if (pass == 0) {
                        for (int k = 0; k < 3; ++k) {
                            if (v[k] < lo[k]) lo[k] = v[k];
                            if (v[k] > hi[k]) hi[k] = v[k];
                        }
                    } else {
                        const float dx = v[0] - cx, dz = v[2] - cz, d = dx * dx + dz * dz;
                        if (d > r2) r2 = d;
                    }
                }
        }
    }
    a->fit_x = (lo[0] + hi[0]) * 0.5f;
    a->fit_z = (lo[2] + hi[2]) * 0.5f;
    a->fit_lo = lo[1];
    a->fit_hi = hi[1] > lo[1] ? hi[1] : lo[1] + 1.0f;
    a->fit_radius = r2 > 0.0f ? sqrtf(r2) : 1.0f;
}

float psx_actor_aspect(PsxActor* a, int first, int last) {
    if (!a) return 1.0f;
    fit(a, first, last, 0);
    return 2.0f * a->fit_radius / (a->fit_hi - a->fit_lo);
}

// ---- drawing ---------------------------------------------------------------

typedef struct { float x, y, iz, u, v; } Corner;

// One triangle into the depth and colour buffers. `console` skips perspective
// correction on the texture, as the hardware did.
static void raster(PsxActor* a, int w, int h, const Corner c[3], const Texture* tex, const float light[3], int console) {
    const float area = (c[1].x - c[0].x) * (c[2].y - c[0].y) - (c[2].x - c[0].x) * (c[1].y - c[0].y);
    if (!(fabsf(area) > 1e-6f)) return;
    float fx0 = fminf(c[0].x, fminf(c[1].x, c[2].x)), fx1 = fmaxf(c[0].x, fmaxf(c[1].x, c[2].x));
    float fy0 = fminf(c[0].y, fminf(c[1].y, c[2].y)), fy1 = fmaxf(c[0].y, fmaxf(c[1].y, c[2].y));
    if (fx1 <= 0.0f || fy1 <= 0.0f || fx0 >= (float)w || fy0 >= (float)h) return;
    const int x0 = fx0 > 0.0f ? (int)fx0 : 0, x1 = fx1 < (float)(w - 1) ? (int)fx1 : w - 1;
    const int y0 = fy0 > 0.0f ? (int)fy0 : 0, y1 = fy1 < (float)(h - 1) ? (int)fy1 : h - 1;
    const float inv = 1.0f / area;
    // Weights of corners 1 and 2 as planes over the picture; corner 0 has the rest.
    const float w1x = (c[2].y - c[0].y) * inv, w1y = -(c[2].x - c[0].x) * inv;
    const float w2x = -(c[1].y - c[0].y) * inv, w2y = (c[1].x - c[0].x) * inv;
    float q[3], u[3], v[3];
    for (int i = 0; i < 3; ++i) {
        q[i] = c[i].iz;
        u[i] = console ? c[i].u : c[i].u * c[i].iz;
        v[i] = console ? c[i].v : c[i].v * c[i].iz;
    }
    unsigned mul[3];   // light, 256 = 1
    for (int i = 0; i < 3; ++i) mul[i] = (unsigned)(light[i] * 256.0f + 0.5f);
    for (int y = y0; y <= y1; ++y) {
        const float py = (float)y + 0.5f - c[0].y;
        const float r1 = w1y * py, r2 = w2y * py;
        float* zrow = a->depth + (size_t)y * (size_t)w;
        uint8_t* crow = a->color + (size_t)y * (size_t)w * 4;
        // The stretch of this row inside all three edges, a pixel wide of it.
        float from = (float)x0, to = (float)x1;
        const float slope[3] = {-(w1x + w2x), w1x, w2x}, start[3] = {1.0f - r1 - r2, r1, r2};
        for (int i = 0; i < 3; ++i) {
            if (fabsf(slope[i]) < 1e-9f) continue;
            const float at = c[0].x - 0.5f - start[i] / slope[i];
            if (slope[i] > 0.0f) from = fmaxf(from, at - 1.0f);
            else to = fminf(to, at + 1.0f);
        }
        for (int x = (int)from, last = (int)to; x <= last; ++x) {
            const float px = (float)x + 0.5f - c[0].x;
            const float b1 = w1x * px + r1, b2 = w2x * px + r2, b0 = 1.0f - b1 - b2;
            if (b0 < -1e-5f || b1 < -1e-5f || b2 < -1e-5f) continue;
            const float iz = b0 * q[0] + b1 * q[1] + b2 * q[2];
            if (iz <= zrow[x]) continue;   // larger is nearer
            float tu = b0 * u[0] + b1 * u[1] + b2 * u[2], tv = b0 * v[0] + b1 * v[1] + b2 * v[2];
            if (!console) { const float z = 1.0f / iz; tu *= z; tv *= z; }
            int ix = (int)(tu + 0.01f), iy = (int)(tv + 0.01f);
            ix = ix < 0 ? 0 : ix >= tex->w ? tex->w - 1 : ix;
            iy = iy < 0 ? 0 : iy >= tex->h ? tex->h - 1 : iy;
            const uint8_t* s = tex->rgba + ((size_t)iy * (size_t)tex->w + (size_t)ix) * 4;
            if (!s[3]) continue;
            zrow[x] = iz;
            uint8_t* o = crow + 4 * (size_t)x;
            for (int i = 0; i < 3; ++i) {
                const unsigned l = (s[i] * mul[i]) >> 8;
                o[i] = (uint8_t)(l > 255 ? 255 : l);
            }
            o[3] = 255;
        }
    }
}

static int grow_scratch(PsxActor* a, size_t pixels) {
    if (pixels <= a->scratch) return 1;
    free(a->depth);
    free(a->color);
    a->depth = (float*)malloc(pixels * sizeof(float));
    a->color = (uint8_t*)malloc(pixels * 4);
    a->scratch = a->depth && a->color ? pixels : 0;
    return a->scratch != 0;
}

// The camera stands back far enough that the model barely tapers.
typedef struct { float half, mid, dist, scale; } Camera;

static Camera camera(const PsxActor* a, const PsxActorView* v, float w, float h) {
    Camera c;
    c.half = (a->fit_hi - a->fit_lo) * 0.5f;
    c.mid = (a->fit_hi + a->fit_lo) * 0.5f + v->rise * c.half;
    c.dist = 5.0f * sqrtf(c.half * c.half + a->fit_radius * a->fit_radius);
    const float nearest = c.dist - a->fit_radius;   // the closest any of it comes, seen level
    c.scale = fmaxf(v->zoom, 0.05f) * 0.97f * fminf(h * 0.5f / c.half, w * 0.5f / a->fit_radius) * nearest;
    return c;
}

void psx_actor_floor(PsxActor* a, const PsxActorView* view, float w, float h, float out[4]) {
    memset(out, 0, 4 * sizeof(float));
    if (!a || !view) return;
    fit(a, view->first, view->last, view->in_place != 0);
    const Camera c = camera(a, view, w, h);
    const float cp = cosf(view->pitch), sp = sinf(view->pitch);
    const float below = c.mid - a->fit_lo, s = c.scale / (c.dist + sp * below);
    out[0] = w * 0.5f;
    out[1] = h * 0.5f + cp * below * s;
    out[2] = a->fit_radius * s;
    out[3] = a->fit_radius * s * fabsf(sp);
}

int psx_actor_render(PsxActor* a, const PsxActorView* view, uint8_t* rgba, int w, int h) {
    if (!a || !view || !rgba || w < 1 || h < 1 || w > 4096 || h > 4096) return 0;
    fit(a, view->first, view->last, view->in_place != 0);
    // Drawn at twice the size and averaged down for smooth edges; as the
    // console would, about 160 lines tall (a close-up on its 240-line screen) and blown up in
    // whole pixels.
    const int block = view->console ? ((h + 80) / 160 > 1 ? (h + 80) / 160 : 1) : 1;
    const int over = view->console ? 1 : 2;
    const int dw = (w + block - 1) / block * over, dh = (h + block - 1) / block * over;
    const size_t pixels = (size_t)dw * (size_t)dh;
    if (!grow_scratch(a, pixels)) return 0;
    memset(a->depth, 0, pixels * sizeof(float));
    memset(a->color, 0, pixels * 4);

    const int from = clamp_pose(a, view->from), to = clamp_pose(a, view->to);
    const float blend = from == to ? 0.0f : fminf(1.0f, fmaxf(0.0f, view->blend));
    placed_pose(a, from, 0);
    if (blend > 0.0f) placed_pose(a, to, 1);
    else memcpy(a->mats[1], a->mats[0], (size_t)a->part_count * sizeof(Mat));

    const Camera cam = camera(a, view, (float)dw, (float)dh);
    const float cy = cosf(view->yaw), sy = sinf(view->yaw), cp = cosf(view->pitch), sp = sinf(view->pitch);

    for (int i = 0; i < a->tri_count; ++i) {
        const Tri* t = &a->tris[i];
        Corner c[3];
        int ok = 1;
        for (int j = 0; j < 3; ++j) {
            const float* p0 = a->pos[0] + 3 * t->v[j];
            float p[3] = {p0[0], p0[1], p0[2]};
            if (blend > 0.0f) {
                const float* p1 = a->pos[1] + 3 * t->v[j];
                for (int k = 0; k < 3; ++k) p[k] += (p1[k] - p[k]) * blend;
            }
            const float x = p[0] - a->fit_x, y = p[1] - cam.mid, z = p[2] - a->fit_z;
            const float rx = cy * x + sy * z, rz = -sy * x + cy * z;
            const float ry = cp * y - sp * rz, depth = cam.dist - (sp * y + cp * rz);
            if (depth < cam.dist * 0.02f) { ok = 0; break; }
            const float s = cam.scale / depth;
            c[j].x = (float)dw * 0.5f + rx * s;
            c[j].y = (float)dh * 0.5f - ry * s;
            if (view->console) { c[j].x = floorf(c[j].x); c[j].y = floorf(c[j].y); }
            c[j].iz = 1.0f / depth;
            c[j].u = t->u[j];
            c[j].v = t->t[j];
        }
        if (!ok) continue;
        // One light per face, over the viewer's shoulder: it stays put as the model turns.
        const Mat* m = &a->mats[0][t->part];
        float n[3];
        for (int k = 0; k < 3; ++k) n[k] = m->r[k * 3] * t->n[0] + m->r[k * 3 + 1] * t->n[1] + m->r[k * 3 + 2] * t->n[2];
        const float nx = cy * n[0] + sy * n[2], nz = -sy * n[0] + cy * n[2];
        const float vy = cp * n[1] - sp * nz, vz = sp * n[1] + cp * nz;
        const float shade = 0.72f + 0.46f * fmaxf(0.0f, -0.35f * nx + 0.45f * vy + 0.82f * vz);
        const float light[3] = {t->c[0] * shade, t->c[1] * shade, t->c[2] * shade};
        raster(a, dw, dh, c, &a->textures[t->texture], light, view->console);
    }

    if (view->console) {
        static const int dither[4][4] = {{-4, 0, -3, 1}, {2, -2, 3, -1}, {-3, 1, -4, 0}, {3, -1, 2, -2}};   // the GPU's own
        for (int y = 0; y < dh; ++y)
            for (int x = 0; x < dw; ++x) {
                uint8_t* p = a->color + ((size_t)y * (size_t)dw + (size_t)x) * 4;
                for (int i = 0; p[3] && i < 3; ++i) {
                    const int v = p[i] + dither[y & 3][x & 3], k = (v < 0 ? 0 : v > 255 ? 255 : v) >> 3;
                    p[i] = (uint8_t)(k << 3 | k >> 2);
                }
            }
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                memcpy(rgba + ((size_t)y * (size_t)w + (size_t)x) * 4,
                       a->color + ((size_t)(y / block) * (size_t)dw + (size_t)(x / block)) * 4, 4);
        return 1;
    }
    for (int y = 0; y < h; ++y) {
        const uint8_t* r0 = a->color + (size_t)(2 * y) * (size_t)dw * 4;
        const uint8_t* r1 = r0 + (size_t)dw * 4;
        uint8_t* o = rgba + (size_t)y * (size_t)w * 4;
        for (int x = 0; x < w; ++x, r0 += 8, r1 += 8, o += 4) {
            if (r0[3] & r0[7] & r1[3] & r1[7]) {   // inside, as most are
                for (int i = 0; i < 3; ++i) o[i] = (uint8_t)((r0[i] + r0[4 + i] + r1[i] + r1[4 + i]) >> 2);
                o[3] = 255;
                continue;
            }
            const unsigned n = (r0[3] + r0[7] + r1[3] + r1[7]) / 255u;   // samples the model covers
            if (!n) { memset(o, 0, 4); continue; }
            for (int i = 0; i < 3; ++i) o[i] = (uint8_t)((r0[i] + r0[4 + i] + r1[i] + r1[4 + i]) / n);
            o[3] = (uint8_t)(n * 255u / 4u);
        }
    }
    return 1;
}
