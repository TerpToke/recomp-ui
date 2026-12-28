// psx_model.c — see psx_model.h. Posing, light and drawing; the game formats
// are read in files of their own (psx_model_format.h).

#include "psx_model_format.h"

#include <float.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

// Every format the launcher can read. A new game's own is one file beside
// this one, and a line here.
static const PsxModelFormat* const k_formats[] = {&psx_model_3dactor, &psx_model_bzz, &psx_model_pairs, &psx_model_db};

// Baked light evened out, so that every model is shown the same way.
static void even_light(PsxModel* a) {
    // Baked dim or bright, every model is shown under the same light: four
    // faces in five draw their texture no brighter than it is. (Not simply the
    // brightest face: one glowing lens would leave the rest of a model dark.)
    // Only up to half as bright again, or pale skin washes out.
    int seen = 0, level = 31, count[32] = {0};
    for (int i = 0; i < a->tri_count; ++i) {
        const float* c = a->tris[i].c;
        ++count[(int)(fminf(1.0f, fmaxf(c[0], fmaxf(c[1], c[2]))) * 31.0f + 0.5f)];   // a face can be lit past 1
    }
    while (level > 1 && (seen += count[level]) * 5 < a->tri_count) --level;
    const float gain = fminf(1.5f, 31.0f / (float)level);
    for (int i = 0; i < a->tri_count; ++i)
        for (int j = 0; j < 3; ++j) {
            a->tris[i].c[j] *= gain;
            for (int k = 0; k < 3; ++k) a->tris[i].corner[k][j] *= gain;
        }
}

PsxModel* psx_model_parse(const uint8_t* data, size_t len) { return psx_model_parse_item(data, len, 0); }

PsxModel* psx_model_parse_item(const uint8_t* data, size_t len, int item) { return psx_model_parse_parts(data, len, item, 0, 0, 0); }

PsxModel* psx_model_parse_parts(const uint8_t* data, size_t len, int item, int first, int last, int in_row) {
    if (!data || len > 16u * 1024 * 1024) return NULL;
    const PsxModelFormat* format = NULL;
    for (size_t i = 0; !format && i < sizeof k_formats / sizeof k_formats[0]; ++i)
        if (k_formats[i]->is(data, len)) format = k_formats[i];
    PsxModel* a = format ? (PsxModel*)calloc(1, sizeof *a) : NULL;
    if (!a) return NULL;
    a->format = format;
    a->item = item;
    a->part_first = first;
    a->part_last = last;
    a->in_row = in_row;
    a->poses = 1;
    a->fit_first = -1;
    if (!format->open(a, data, len) || a->vert_count <= 0 || a->tri_count <= 0 || a->part_count <= 0) goto bad;
    even_light(a);
    for (int i = 0; i < 2; ++i) {
        a->pos[i] = (float*)calloc((size_t)a->vert_count * 3, sizeof(float));
        a->mats[i] = (PsxModelMat*)calloc((size_t)a->part_count, sizeof(PsxModelMat));
        a->hidden[i] = (uint8_t*)calloc((size_t)a->part_count, 1);
        if (!a->pos[i] || !a->mats[i] || !a->hidden[i]) goto bad;
    }
    return a;
bad:
    psx_model_free(a);
    return NULL;
}

void psx_model_free(PsxModel* a) {
    if (!a) return;
    if (a->textures)
        for (int i = 0; i < a->texture_count; ++i) free(a->textures[i].rgba);
    free(a->textures);
    free(a->steps);
    free(a->moves);
    free(a->tris);
    for (int i = 0; i < 2; ++i) { free(a->pos[i]); free(a->mats[i]); free(a->hidden[i]); }
    free(a->depth);
    free(a->color);
    free(a->faces);
    if (a->file) a->format->close(a);
    free(a);
}

int psx_model_triangles(const PsxModel* a) { return a ? a->tri_count : 0; }
int psx_model_is_place(const PsxModel* a) { return a && a->one_sided; }
int psx_model_frames(const PsxModel* a) { return a ? a->poses : 0; }
float psx_model_rate(const PsxModel* a) { return a ? a->rate : 0.0f; }
int psx_model_moves(const PsxModel* a) { return a ? a->move_count : 0; }
int psx_model_move(const PsxModel* a, int move, const PsxModelStep** steps) {
    if (!a || move < 0 || move >= a->move_count) return 0;
    *steps = a->steps + a->moves[move];
    return a->moves[move + 1] - a->moves[move];
}

static void pose(PsxModel* a, int f, int slot) {
    memset(a->hidden[slot], 0, (size_t)a->part_count);
    a->format->pose(a, f, slot);
}

static int clamp_pose(const PsxModel* a, int f) { return f < 0 ? 0 : f >= a->poses ? a->poses - 1 : f; }

// Where the middle of the pose in slot 0 is on the ground.
static void middle(const PsxModel* a, float out[2]) {
    out[0] = out[1] = 0.0f;
    for (int i = 0; i < a->vert_count; ++i) {
        out[0] += a->pos[0][3 * i] / (float)a->vert_count;
        out[1] += a->pos[0][3 * i + 2] / (float)a->vert_count;
    }
}

// A pose as `fit` measured it: with in_place, the ground it has covered since
// the first pose is taken off.
static void placed_pose(PsxModel* a, int f, int slot) {
    pose(a, f, slot);
    const float n = (float)(f - a->fit_first), dx = a->stride[0] * n, dz = a->stride[1] * n;
    if (dx == 0.0f && dz == 0.0f) return;
    for (int i = 0; i < a->vert_count; ++i) {
        a->pos[slot][3 * i] -= dx;
        a->pos[slot][3 * i + 2] -= dz;
    }
}

// The upright cylinder that holds poses first..last.
static void fit(PsxModel* a, int first, int last, int in_place) {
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
                for (int j = 0; j < 3 && !a->hidden[0][a->tris[t].part]; ++j) {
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
    if (lo[0] > hi[0]) memset(lo, 0, sizeof lo), memset(hi, 0, sizeof hi);   // nothing shown in any of them
    a->fit_x = (lo[0] + hi[0]) * 0.5f;
    a->fit_z = (lo[2] + hi[2]) * 0.5f;
    a->fit_lo = lo[1];
    a->fit_hi = hi[1] > lo[1] ? hi[1] : lo[1] + 1.0f;
    a->fit_radius = r2 > 0.0f ? sqrtf(r2) : 1.0f;
    a->fit_deep = (hi[2] - lo[2]) * 0.5f;
}

float psx_model_aspect(PsxModel* a, int first, int last, int in_place) {
    if (!a) return 1.0f;
    fit(a, first, last, in_place != 0);
    return 2.0f * a->fit_radius / (a->fit_hi - a->fit_lo);
}

// ---- drawing ---------------------------------------------------------------

typedef struct { float x, y, iz, u, v; } Corner;

// A triangle ready to be filled: where it is in the picture, and its light.
typedef struct PsxModelFace {
    Corner c[3];
    const PsxModelTexture* tex;
    unsigned mul[3];      // light, 256 = 1
    const float* corner;  // or the corners' own, 3 x 3, times `shade`; NULL: mul all over
    float shade;
    int x0, x1, y0, y1;   // the pixels it can touch
} PsxModelFace;

// Everything the bands of one picture share. Each writes only its own rows.
typedef struct {
    PsxModel* a;
    uint8_t* rgba;
    int w, h;             // the picture
    int dw, dh;           // drawn at this size
    int console;          // textures uncorrected
    int smooth;           // and blended between their pixels
    int faces;
    int x0, x1, y0, y1;   // the drawn pixels the model can touch
} Job;

enum { STEP = 8, BAND = 32 };   // pixels filled at a time; rows of the picture in a band

// Where a face lands, and its light. 0 when none of it is in the picture.
static int place(PsxModelFace* f, int w, int h, const float light[3]) {
    const Corner* c = f->c;
    const float area = (c[1].x - c[0].x) * (c[2].y - c[0].y) - (c[2].x - c[0].x) * (c[1].y - c[0].y);
    if (!(fabsf(area) > 1e-6f)) return 0;
    const float fx0 = fminf(c[0].x, fminf(c[1].x, c[2].x)), fx1 = fmaxf(c[0].x, fmaxf(c[1].x, c[2].x));
    const float fy0 = fminf(c[0].y, fminf(c[1].y, c[2].y)), fy1 = fmaxf(c[0].y, fmaxf(c[1].y, c[2].y));
    if (fx1 <= 0.0f || fy1 <= 0.0f || fx0 >= (float)w || fy0 >= (float)h) return 0;
    f->x0 = fx0 > 0.0f ? (int)fx0 : 0;
    f->x1 = fx1 < (float)(w - 1) ? (int)fx1 : w - 1;
    f->y0 = fy0 > 0.0f ? (int)fy0 : 0;
    f->y1 = fy1 < (float)(h - 1) ? (int)fy1 : h - 1;
    for (int i = 0; i < 3; ++i) f->mul[i] = (unsigned)(light[i] * 256.0f + 0.5f);
    return 1;
}

// The colour between a texture's pixels at u, v. See-through neighbours count
// as `own`, so edges don't pick up the colour behind them.
static void blend_texels(const PsxModelTexture* tex, float u, float v, const uint8_t* own, uint8_t out[4]) {
    u = fmaxf(0.0f, u - 0.5f);
    v = fmaxf(0.0f, v - 0.5f);
    const int x = (int)u < tex->w - 1 ? (int)u : tex->w - 1, y = (int)v < tex->h - 1 ? (int)v : tex->h - 1;
    const float fx = fminf(1.0f, u - (float)x), fy = fminf(1.0f, v - (float)y);
    float sum[3] = {0.0f, 0.0f, 0.0f};
    for (int k = 0; k < 4; ++k) {
        const int tx = x + (k & 1) < tex->w ? x + (k & 1) : tex->w - 1, ty = y + (k >> 1) < tex->h ? y + (k >> 1) : tex->h - 1;
        const uint8_t* s = tex->rgba + ((size_t)ty * (size_t)tex->w + (size_t)tx) * 4;
        if (!s[3]) s = own;
        const float part = (k & 1 ? fx : 1.0f - fx) * (k >> 1 ? fy : 1.0f - fy);
        for (int i = 0; i < 3; ++i) sum[i] += part * (float)s[i];
    }
    for (int i = 0; i < 3; ++i) out[i] = (uint8_t)(sum[i] + 0.5f);
    out[3] = 255;
}

// Rows top..bottom of one triangle into the depth and colour buffers.
// `console` skips perspective correction on the texture, as the hardware did.
static void raster(PsxModel* a, int w, const PsxModelFace* f, int top, int bottom, int console, int smooth) {
    const Corner* c = f->c;
    const PsxModelTexture* tex = f->tex;
    const float inv = 1.0f / ((c[1].x - c[0].x) * (c[2].y - c[0].y) - (c[2].x - c[0].x) * (c[1].y - c[0].y));
    // Weights of corners 1 and 2 as planes over the picture; corner 0 has the rest.
    const float w1x = (c[2].y - c[0].y) * inv, w1y = -(c[2].x - c[0].x) * inv;
    const float w2x = -(c[1].y - c[0].y) * inv, w2y = (c[1].x - c[0].x) * inv;
    const float c0x = c[0].x, right = (float)(tex->w - 1), low = (float)(tex->h - 1);
    float q[3], u[3], v[3];
    for (int i = 0; i < 3; ++i) {
        q[i] = c[i].iz;
        u[i] = console ? c[i].u : c[i].u * c[i].iz;
        v[i] = console ? c[i].v : c[i].v * c[i].iz;
    }
    if (top < f->y0) top = f->y0;
    if (bottom > f->y1) bottom = f->y1;
    for (int y = top; y <= bottom; ++y) {
        const float py = (float)y + 0.5f - c[0].y;
        const float r1 = w1y * py, r2 = w2y * py;
        float* zrow = a->depth + (size_t)y * (size_t)w;
        uint8_t* crow = a->color + (size_t)y * (size_t)w * 4;
        // The stretch of this row inside all three edges, a pixel wide of it...
        float from = (float)f->x0, to = (float)f->x1;
        const float slope[3] = {-(w1x + w2x), w1x, w2x}, start[3] = {1.0f - r1 - r2, r1, r2};
        for (int i = 0; i < 3; ++i) {
            if (fabsf(slope[i]) < 1e-9f) continue;
            const float at = c0x - 0.5f - start[i] / slope[i];
            if (slope[i] > 0.0f) from = fmaxf(from, at - 1.0f);
            else to = fminf(to, at + 1.0f);
        }
        if (from > to) continue;
        // ...then exactly, so that the pixels between needn't be tested.
        int x = (int)from, last = (int)to;
        for (int side = 0; side < 2; ++side)
            while (x <= last) {
                const float px = (float)(side ? last : x) + 0.5f - c0x;
                const float b1 = w1x * px + r1, b2 = w2x * px + r2, b0 = 1.0f - b1 - b2;
                if (!(b0 < -1e-5f || b1 < -1e-5f || b2 < -1e-5f)) break;
                if (side) --last;
                else ++x;
            }
        for (; x <= last; x += STEP) {
            // Always a whole step, with no branches: compilers make it SIMD.
            // What lies past the end is worked out and dropped.
            float depth[STEP];
            int across[STEP], down[STEP];
            float su[STEP], sv[STEP];
            for (int i = 0; i < STEP; ++i) {
                const float px = (float)(x + i) + 0.5f - c0x;
                const float b1 = w1x * px + r1, b2 = w2x * px + r2, b0 = 1.0f - b1 - b2;
                const float iz = b0 * q[0] + b1 * q[1] + b2 * q[2];
                const float z = console ? 1.0f : 1.0f / iz;
                float tu = (b0 * u[0] + b1 * u[1] + b2 * u[2]) * z + 0.01f;
                float tv = (b0 * v[0] + b1 * v[1] + b2 * v[2]) * z + 0.01f;
                tu = tu > 0.0f ? tu : 0.0f;
                tv = tv > 0.0f ? tv : 0.0f;
                depth[i] = iz;
                su[i] = tu;
                sv[i] = tv;
                across[i] = (int)(tu < right ? tu : right);
                down[i] = (int)(tv < low ? tv : low);
            }
            const int n = last - x + 1 < STEP ? last - x + 1 : STEP;
            for (int i = 0; i < n; ++i) {
                if (depth[i] <= zrow[x + i]) continue;   // larger is nearer
                const uint8_t* s = tex->rgba + ((size_t)down[i] * (size_t)tex->w + (size_t)across[i]) * 4;
                if (!s[3]) continue;
                uint8_t mixed[4];
                if (smooth) { blend_texels(tex, su[i], sv[i], s, mixed); s = mixed; }
                zrow[x + i] = depth[i];
                uint8_t* o = crow + 4 * (size_t)(x + i);
                const unsigned* mul = f->mul;
                unsigned own[3];
                if (f->corner) {
                    const float px = (float)(x + i) + 0.5f - c0x;
                    const float b1 = w1x * px + r1, b2 = w2x * px + r2, b0 = 1.0f - b1 - b2;
                    for (int k = 0; k < 3; ++k) own[k] = (unsigned)(fmaxf(0.0f, b0 * f->corner[k] + b1 * f->corner[3 + k] + b2 * f->corner[6 + k]) * f->shade * 256.0f + 0.5f);
                    mul = own;
                }
                const unsigned r = (s[0] * mul[0]) >> 8, g = (s[1] * mul[1]) >> 8, b = (s[2] * mul[2]) >> 8;
                o[0] = (uint8_t)(r > 255 ? 255 : r);
                o[1] = (uint8_t)(g > 255 ? 255 : g);
                o[2] = (uint8_t)(b > 255 ? 255 : b);
                o[3] = 255;
            }
        }
    }
}

// The triangles into drawn rows top..bottom, cleared first where the model goes.
static void fill(const Job* j, int top, int bottom) {
    if (top < j->y0) top = j->y0;
    if (bottom > j->y1) bottom = j->y1;
    if (!j->faces && !j->console) return;
    const size_t across = (size_t)(j->x1 - j->x0 + 1);
    for (int y = top; y <= bottom; ++y) {
        const size_t at = (size_t)y * (size_t)j->dw + (size_t)j->x0;
        memset(j->a->depth + at, 0, across * sizeof(float));
        memset(j->a->color + at * 4, 0, across * 4);
    }
    for (int i = 0; i < j->faces; ++i) raster(j->a, j->dw, &j->a->faces[i], top, bottom, j->console, j->smooth);
}

// One band of the smooth picture: filled at twice the size, then averaged down.
static void band(void* job, int n) {
    const Job* j = (const Job*)job;
    const int top = n * BAND, end = top + BAND < j->h ? top + BAND : j->h;
    fill(j, 2 * top, 2 * end - 1);
    const uint32_t even = 0x00FF00FFu;   // two channels at a time, whichever way the bytes lie
    for (int y = top; y < end; ++y) {
        uint8_t* o = j->rgba + (size_t)y * (size_t)j->w * 4;
        memset(o, 0, (size_t)j->w * 4);
        if (2 * y < j->y0 || 2 * y > j->y1) continue;
        o += (size_t)(j->x0 / 2) * 4;
        const uint8_t* r0 = j->a->color + ((size_t)(2 * y) * (size_t)j->dw + (size_t)j->x0) * 4;
        const uint8_t* r1 = r0 + (size_t)j->dw * 4;
        for (int x = j->x0; x < j->x1; x += 2, r0 += 8, r1 += 8, o += 4) {
            const unsigned n = (r0[3] + r0[7] + r1[3] + r1[7]) / 255u;   // samples the model covers
            if (n == 4) {   // inside, as most are
                uint32_t s[4];
                memcpy(s, r0, 8);
                memcpy(s + 2, r1, 8);
                const uint32_t a = (s[0] & even) + (s[1] & even) + (s[2] & even) + (s[3] & even);
                const uint32_t b = (s[0] >> 8 & even) + (s[1] >> 8 & even) + (s[2] >> 8 & even) + (s[3] >> 8 & even);
                const uint32_t whole = (a >> 2 & even) | (b >> 2 & even) << 8;
                memcpy(o, &whole, 4);
            } else if (n) {
                for (int i = 0; i < 3; ++i) o[i] = (uint8_t)((r0[i] + r0[4 + i] + r1[i] + r1[4 + i]) / n);
                o[3] = (uint8_t)(n * 255u / 4u);
            }
        }
    }
}

static int grow_scratch(PsxModel* a, size_t pixels) {
    if (!a->faces && !(a->faces = (PsxModelFace*)malloc((size_t)a->tri_count * sizeof *a->faces))) return 0;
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

static Camera camera(const PsxModel* a, const PsxModelView* v, float w, float h) {
    Camera c;
    c.half = (a->fit_hi - a->fit_lo) * 0.5f;
    c.mid = (a->fit_hi + a->fit_lo) * 0.5f + v->rise * c.half;
    c.dist = 5.0f * sqrtf(c.half * c.half + a->fit_radius * a->fit_radius);
    const float nearest = c.dist - a->fit_radius * (a->one_sided ? cosf(v->pitch) : 1.0f);   // the closest any of it comes, seen level
    float tall = fmaxf(c.half, a->fit_deep * fabsf(sinf(v->pitch)));   // something flat, seen from above
    if (a->one_sided)   // a place fills the picture, and none of it is cut off as it turns
        tall = c.half * fabsf(cosf(v->pitch)) + a->fit_radius * fabsf(sinf(v->pitch));
    c.scale = fmaxf(v->zoom, 0.05f) * 0.97f * fminf(h * 0.5f / tall, w * 0.5f / a->fit_radius) * nearest;
    return c;
}

void psx_model_floor(PsxModel* a, const PsxModelView* view, float w, float h, float out[4]) {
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

int psx_model_render(PsxModel* a, const PsxModelView* view, uint8_t* rgba, int w, int h) {
    return psx_model_render_shared(a, view, rgba, w, h, NULL);
}

int psx_model_render_shared(PsxModel* a, const PsxModelView* view, uint8_t* rgba, int w, int h, PsxModelShare share) {
    if (!a || !view || !rgba || w < 1 || h < 1 || w > 4096 || h > 4096) return 0;
    fit(a, view->first, view->last, view->in_place != 0);
    // Drawn at twice the size and averaged down for smooth edges; as the
    // console would, about 160 lines tall (a close-up on its 240-line screen) and blown up in
    // whole pixels.
    const int raw = view->raw & PSX_MODEL_RAW;
    const int block = raw ? 1 : view->console ? ((h + 80) / 160 > 1 ? (h + 80) / 160 : 1) : 1;
    const int over = view->console || raw ? 1 : 2;
    const int dw = (w + block - 1) / block * over, dh = (h + block - 1) / block * over;
    const size_t pixels = (size_t)dw * (size_t)dh;
    if (!grow_scratch(a, pixels)) return 0;
    Job job = {a, rgba, w, h, dw, dh, raw ? (view->raw & PSX_MODEL_AFFINE) != 0 : view->console,
               raw && (view->raw & PSX_MODEL_SMOOTH), 0, dw, -1, dh, -1};
    // How far apart the places are that vertices snap to; 0 = nowhere.
    const float grid = raw ? (view->raw & PSX_MODEL_SNAP ? (view->lines > 0 ? (float)h / (float)view->lines : 1.0f) : 0.0f)
                           : view->console ? 1.0f : 0.0f;

    const int from = clamp_pose(a, view->from), to = clamp_pose(a, view->to);
    const float blend = from == to ? 0.0f : fminf(1.0f, fmaxf(0.0f, view->blend));
    placed_pose(a, from, 0);
    if (blend > 0.0f) placed_pose(a, to, 1);
    else memcpy(a->mats[1], a->mats[0], (size_t)a->part_count * sizeof(PsxModelMat));

    const Camera cam = camera(a, view, (float)dw, (float)dh);
    const float cy = cosf(view->yaw), sy = sinf(view->yaw), cp = cosf(view->pitch), sp = sinf(view->pitch);

    // What of the ground is in the middle of the picture.
    const float mx = a->fit_x + (cy * view->aside + sy * view->ahead) * a->fit_radius;
    const float mz = a->fit_z + (sy * view->aside - cy * view->ahead) * a->fit_radius;
    for (int i = 0; i < a->tri_count; ++i) {
        const PsxModelTri* t = &a->tris[i];
        if (a->hidden[0][t->part]) continue;   // between two poses, as the earlier one has it
        PsxModelFace* f = &a->faces[job.faces];
        Corner* c = f->c;
        int ok = 1;
        for (int j = 0; j < 3; ++j) {
            const float* p0 = a->pos[0] + 3 * t->v[j];
            float p[3] = {p0[0], p0[1], p0[2]};
            if (blend > 0.0f) {
                const float* p1 = a->pos[1] + 3 * t->v[j];
                for (int k = 0; k < 3; ++k) p[k] += (p1[k] - p[k]) * blend;
            }
            const float x = p[0] - mx, y = p[1] - cam.mid, z = p[2] - mz;
            const float rx = cy * x + sy * z, rz = -sy * x + cy * z;
            const float ry = cp * y - sp * rz, depth = cam.dist - (sp * y + cp * rz);
            if (depth < cam.dist * 0.02f) { ok = 0; break; }
            const float s = cam.scale / depth;
            c[j].x = (float)dw * 0.5f + rx * s;
            c[j].y = (float)dh * 0.5f - ry * s;
            if (grid > 0.0f) { c[j].x = floorf(c[j].x / grid) * grid; c[j].y = floorf(c[j].y / grid) * grid; }
            c[j].iz = 1.0f / depth;
            c[j].u = t->u[j];
            c[j].v = t->t[j];
        }
        if (!ok) continue;
        const int put = view->texture > 0 ? view->texture : t->texture == 0 ? view->skin : 0;
        const int sheet = put > 0 && put <= a->texture_count && a->textures[put - 1].rgba ? put - 1 : t->texture;
        // One light per face, over the viewer's shoulder: it stays put as the model turns.
        const PsxModelMat* m = &a->mats[0][t->part];
        float n[3];
        for (int k = 0; k < 3; ++k) n[k] = m->r[k * 3] * t->n[0] + m->r[k * 3 + 1] * t->n[1] + m->r[k * 3 + 2] * t->n[2];
        const float nx = cy * n[0] + sy * n[2], nz = -sy * n[0] + cy * n[2];
        const float vy = cp * n[1] - sp * nz, vz = sp * n[1] + cp * nz;
        const float shade = 0.72f + 0.46f * fmaxf(0.0f, -0.35f * nx + 0.45f * vy + 0.82f * vz);
        const float light[3] = {t->c[0] * shade, t->c[1] * shade, t->c[2] * shade};
        f->tex = &a->textures[sheet];
        f->corner = a->corner_light ? t->corner[0] : NULL;
        f->shade = shade;
        if (a->one_sided && (c[1].x - c[0].x) * (c[2].y - c[0].y) - (c[2].x - c[0].x) * (c[1].y - c[0].y) <= 0.0f) continue;
        if (!place(f, dw, dh, light)) continue;
        ++job.faces;
        if (f->x0 < job.x0) job.x0 = f->x0;
        if (f->x1 > job.x1) job.x1 = f->x1;
        if (f->y0 < job.y0) job.y0 = f->y0;
        if (f->y1 > job.y1) job.y1 = f->y1;
    }

    if (view->console || raw) {   // small enough not to share out
        job.x0 = job.y0 = 0;   // all of it is copied below, so all of it is cleared
        job.x1 = dw - 1;
        job.y1 = dh - 1;
        fill(&job, 0, dh - 1);
        static const int dither[4][4] = {{-4, 0, -3, 1}, {2, -2, 3, -1}, {-3, 1, -4, 0}, {3, -1, 2, -2}};   // the GPU's own
        for (int y = 0; !raw && y < dh; ++y)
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
    if (job.faces) {   // whole pixels of the picture
        job.x0 &= ~1;
        job.y0 &= ~1;
        job.x1 |= 1;
        job.y1 |= 1;
    }
    const int bands = (h + BAND - 1) / BAND;
    if (share) share(band, &job, bands);
    else
        for (int i = 0; i < bands; ++i) band(&job, i);
    return 1;
}
