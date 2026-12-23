// psx_model_bzz.c — models in .BZZ archives (psx_bzz.h): Jersey Devil's
// characters and scenery. See psx_model_format.h.
//
// An archive holds many models, so one is asked for by its resource number
// (PsxModel's `item`). The script names, for each thing in a level, the
// resources it is made of: a model, a skeleton and its animations. `item` can
// name one of the animations too, in its upper 16 bits: only that one is played,
// on a thing that uses both.
//
// The devil's eyes are in no level's file: the game puts one of the looks
// STATUS.BZZ holds where his model expects them. With STATUS.BZZ after the
// level's own file, he gets the wide-open one.
//
//   model      Sony's TMD, with the game's own packing of the polygons: a word
//              with the kind in its top byte, then texture corners or a
//              colour, then normals and vertices as 16-bit numbers
//   skeleton   Sony's TOD, one frame: which part draws which TMD object, and
//              which part it hangs from
//   animation  Sony's TOD: every frame's turns, sizes and moves
//
// Every read is bounds-checked: a damaged file draws wrong or not at all, but
// never reads outside its data.

#include "psx_bzz.h"
#include "psx_model_format.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum {
    MAX_PARTS = 256, MAX_POSES = 1024, MAX_TEXTURES = 256, MAX_USED = 128, PAGE = 256,
    EYES = 46,   // which of STATUS.BZZ's pictures
    RESOURCE = 0x22, RESOURCE_MODEL = 0x24, RESOURCE_MOTION = 0x25, RESOURCE_NUMBER = 0x2A, USES = 0x0F,
    SCENERY = 0x20, SCENERY_NUMBER = 0x21
};

typedef struct {
    int object;           // what it draws: a TMD object, -1 for none
    int parent;           // -1 for none
    int verts, first_vert;
    uint32_t vert_at;     // in the member
} Part;

typedef struct {
    PsxBzz z;
    PsxBzz status;        // the archive after it; empty without one
    const uint8_t* d;     // the member with the models
    size_t len;
    uint32_t tmd;         // where the model is
    uint32_t objects;
    Part* parts;
    PsxModelMat* mats;    // every pose's parts, in the file's space (y down)
    uint32_t page[MAX_TEXTURES];   // the console's texture page and palette, texture by texture
} File;

static uint32_t rd32(const File* a, uint64_t at) {
    if (at + 4 > a->len) return 0;
    const uint8_t* p = a->d + at;
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static unsigned rd16(const File* a, uint64_t at) { return at + 2 > a->len ? 0 : (unsigned)a->d[at] | (unsigned)a->d[at + 1] << 8; }
static float rds16(const File* a, uint64_t at) { return (float)(int16_t)rd16(a, at); }
static uint32_t word(const uint8_t* p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

// ---- the script ------------------------------------------------------------

// Where resource `number` is, if it is of the kind `tag`. 1 when found.
static int find_resource(const File* a, unsigned number, unsigned tag, uint32_t* at) {
    PsxBzzCursor c = {0};
    PsxBzzEntry e;
    int block = -1;
    uint32_t here = 0;
    while (psx_bzz_next(&a->z, &c, &e)) {
        if (e.block != RESOURCE) continue;
        if (e.tag == tag) { block = e.index; here = word(e.data); }
        if (e.tag == RESOURCE_NUMBER && word(e.data) >> 16 == number && block == e.index) {
            *at = here;
            return here < a->len;
        }
    }
    return 0;
}

// Scenery `number`'s model, which is in no list: it says itself where it is.
static int find_scenery(const File* a, unsigned number, uint32_t* at) {
    PsxBzzCursor c = {0};
    PsxBzzEntry e;
    int block = -1;
    uint32_t here = 0;
    while (psx_bzz_next(&a->z, &c, &e)) {
        if (e.block != SCENERY) continue;
        if (e.tag == RESOURCE_MODEL) { block = e.index; here = word(e.data); }
        if (e.tag == SCENERY_NUMBER && word(e.data) == number && block == e.index) {
            *at = here;
            return here < a->len;
        }
    }
    return 0;
}

// Everything used by the first thing that uses resource `number`, and `motion` when that isn't 0.
static int used_with(const File* a, unsigned number, unsigned motion, unsigned out[MAX_USED]) {
    PsxBzzCursor c = {0};
    PsxBzzEntry e;
    int block = -1, n = 0, found = 0;
    const int all = motion ? 3 : 1;
    while (psx_bzz_next(&a->z, &c, &e)) {
        if (e.tag != USES || (e.block != 0x07 && e.block != 0x08 && e.block != 0x0A)) continue;
        if (e.index != block) {
            if (found == all) break;
            block = e.index;
            n = found = 0;
        }
        found |= (word(e.data) == number) | (motion && word(e.data) == motion) << 1;
        if (n < MAX_USED) out[n++] = word(e.data);
    }
    return found == all ? n : 0;
}

// ---- TOD -------------------------------------------------------------------

typedef struct { float turn[3], size[3], move[3]; } Joint;

// Sony's order: about z, then y, then x.
static void joint_matrix(const Joint* j, PsxModelMat* m) {
    float s[3], c[3];
    for (int i = 0; i < 3; ++i) {
        const float a = j->turn[i] * 6.28318531f / 4096.0f;
        s[i] = sinf(a);
        c[i] = cosf(a);
    }
    m->r[0] = c[1] * c[2];
    m->r[1] = -c[1] * s[2];
    m->r[2] = s[1];
    m->r[3] = c[0] * s[2] + s[0] * s[1] * c[2];
    m->r[4] = c[0] * c[2] - s[0] * s[1] * s[2];
    m->r[5] = -s[0] * c[1];
    m->r[6] = s[0] * s[2] - c[0] * s[1] * c[2];
    m->r[7] = s[0] * c[2] + c[0] * s[1] * s[2];
    m->r[8] = c[0] * c[1];
    for (int i = 0; i < 9; ++i) m->r[i] *= j->size[i % 3] / 4096.0f;
    memcpy(m->t, j->move, sizeof m->t);
}

static void under(const PsxModelMat* up, const PsxModelMat* own, PsxModelMat* to) {
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j)
            to->r[i * 3 + j] = up->r[i * 3] * own->r[j] + up->r[i * 3 + 1] * own->r[3 + j] + up->r[i * 3 + 2] * own->r[6 + j];
        to->t[i] = up->r[i * 3] * own->t[0] + up->r[i * 3 + 1] * own->t[1] + up->r[i * 3 + 2] * own->t[2] + up->t[i];
    }
}

typedef struct { uint64_t frame, packet; int packets; } TodCursor;
typedef struct { int part, kind, flags; uint64_t at; uint64_t end; } TodPacket;

static int tod_frames(const File* a, uint32_t at) {
    if ((rd32(a, at) & 255) != 0x50) return 0;
    const uint32_t n = rd32(a, (uint64_t)at + 4);
    return n > MAX_POSES ? MAX_POSES : (int)n;
}
static void tod_frame(const File* a, TodCursor* c) {   // c->frame is where one starts
    c->packet = c->frame + 8;
    c->packets = (int)rd16(a, c->frame + 2);
}
static int tod_packet(const File* a, TodCursor* c, TodPacket* p) {
    if (c->packets-- <= 0) return 0;
    const uint32_t head = rd32(a, c->packet);
    if (!(head >> 24)) return 0;
    p->part = (int)(head & 0xFFFF) - 1;   // counted from 1
    p->kind = (int)(head >> 16 & 15);
    p->flags = (int)(head >> 20 & 15);
    p->at = c->packet + 4;
    c->packet += 4ull * (head >> 24);
    p->end = c->packet;
    return 1;
}

// The skeleton: a TOD whose first frame says what hangs from what.
static int read_skeleton(PsxModel* m, File* a, uint32_t at) {
    if (!tod_frames(a, at)) return 0;
    TodCursor c = {(uint64_t)at + 8, 0, 0};
    TodPacket p;
    int draws = 0;
    tod_frame(a, &c);
    while (tod_packet(a, &c, &p)) {
        if (p.part < 0 || p.part >= MAX_PARTS || (p.kind != 2 && p.kind != 3)) continue;
        const int to = (int)rd16(a, p.at) - 1;
        if (p.kind == 2) { a->parts[p.part].object = to; draws = 1; }
        else a->parts[p.part].parent = to < MAX_PARTS && to != p.part ? to : -1;
        if (p.part >= m->part_count) m->part_count = p.part + 1;
        if (p.kind == 3 && to < MAX_PARTS && to >= m->part_count) m->part_count = to + 1;
    }
    return draws;
}

static int animates(const File* a, uint32_t at) {
    TodCursor c = {(uint64_t)at + 8, 0, 0};
    TodPacket p;
    if (!tod_frames(a, at)) return 0;
    tod_frame(a, &c);
    while (tod_packet(a, &c, &p))
        if (p.kind == 1) return 1;
    return 0;
}

static void read_motion(PsxModel* m, File* a, uint32_t at, int first, int count) {
    Joint joint[MAX_PARTS];
    memset(joint, 0, sizeof joint);
    for (int i = 0; i < MAX_PARTS; ++i)
        for (int j = 0; j < 3; ++j) joint[i].size[j] = 4096.0f;
    TodCursor c = {(uint64_t)at + 8, 0, 0};
    uint8_t hidden[MAX_PARTS] = {0};
    for (int f = 0; f < count; ++f) {
        TodPacket p;
        tod_frame(a, &c);
        while (c.frame + 8 <= a->len && tod_packet(a, &c, &p)) {
            if (p.part < 0 || p.part >= m->part_count) continue;
            if (p.kind == 8 && p.flags == 11) hidden[p.part] = 1;   // until it is next placed
            if (p.kind != 1) continue;
            hidden[p.part] = 0;
            // Bit 0: added to what was there. Then a turn, a size and a move.
            Joint* j = &joint[p.part];
            const int add = p.flags & 1;
            uint64_t from = p.at;
            if (p.flags & 2) {
                for (int i = 0; i < 3; ++i) j->turn[i] = rds16(a, from + 2u * (unsigned)i) + (add ? j->turn[i] : 0.0f);
                from += 8;
            }
            if (p.flags & 4) {
                for (int i = 0; i < 3; ++i) j->size[i] = rds16(a, from + 2u * (unsigned)i) * (add ? j->size[i] / 4096.0f : 1.0f);
                from += 8;
            }
            if (p.flags & 8)
                for (int i = 0; i < 3; ++i) j->move[i] = (float)(int32_t)rd32(a, from + 4u * (unsigned)i) + (add ? j->move[i] : 0.0f);
        }
        const uint64_t size = 4ull * rd16(a, c.frame);
        c.frame += size ? size : 8;
        PsxModelMat* pose = a->mats + (size_t)(first + f) * (size_t)m->part_count;
        for (int i = 0; i < m->part_count; ++i) {
            // Up through the parents: a part can come before the one it hangs from.
            PsxModelMat all, up, own;
            joint_matrix(&joint[i], &all);
            int hops = 0;
            for (int k = a->parts[i].parent; k >= 0 && hops < 64; k = a->parts[k].parent, ++hops) {
                joint_matrix(&joint[k], &up);
                own = all;
                under(&up, &own, &all);
            }
            pose[i] = all;
            if (hidden[i] && !m->part_first) memset(pose[i].r, 0, sizeof pose[i].r);   // shrunk to its joint
        }
    }
}

// Its parts side by side in the order the file has them, in every pose. It is for
// letters, which face the other way from characters: half a turn, first one left.
static void stand_in_row(PsxModel* m, File* a) {
    float lo[MAX_PARTS] = {0}, hi[MAX_PARTS] = {0}, widest = 0.0f, x = 0.0f;
    int order[MAX_PARTS], n = 0;
    for (int i = 0; i < m->part_count; ++i) {
        const Part* p = &a->parts[i];
        if (!p->verts) continue;
        for (int v = 0; v < p->verts; ++v) {
            const float at = rds16(a, (uint64_t)p->vert_at + 8ull * (unsigned)v);
            if (v == 0 || at < lo[i]) lo[i] = at;
            if (v == 0 || at > hi[i]) hi[i] = at;
        }
        if (hi[i] - lo[i] > widest) widest = hi[i] - lo[i];
        int k = n++;
        for (; k > 0 && a->parts[order[k - 1]].object > p->object; --k) order[k] = order[k - 1];
        order[k] = i;
    }
    for (int k = 0; k < n; ++k) {
        const int i = order[k];
        for (int f = 0; f < m->poses; ++f) {
            PsxModelMat* to = a->mats + (size_t)f * (size_t)m->part_count + i;
            memset(to, 0, sizeof *to);
            to->r[0] = to->r[8] = -1.0f;
            to->r[4] = 1.0f;
            to->t[0] = lo[i] - x;
        }
        x += hi[i] - lo[i] + widest * 0.1f;
    }
}

// ---- polygons --------------------------------------------------------------

// One kind: its corners, whether each has its own normal, whether it is textured.
static int polygon_kind(unsigned kind, int* corners, int* smooth, int* textured) {
    *corners = kind & 8 ? 4 : 3;
    switch (kind) {
    case 0x14: *smooth = 0; *textured = 0; return 1;
    case 0x18: *smooth = 1; *textured = 0; *corners = 3; return 1;
    case 0x1C: *smooth = 0; *textured = 1; *corners = 3; return 1;
    case 0x20: *smooth = 1; *textured = 1; return 1;
    case 0x24: *smooth = 0; *textured = 0; *corners = 4; return 1;
    case 0x28: *smooth = 1; *textured = 0; return 1;
    case 0x2C: *smooth = 0; *textured = 1; return 1;
    case 0x30: *smooth = 1; *textured = 1; *corners = 4; return 1;
    default: return 0;
    }
}

static int texture_for(PsxModel* m, File* a, uint32_t page) {
    for (int i = 0; i < m->texture_count; ++i)
        if (a->page[i] == page) return i;
    if (m->texture_count >= MAX_TEXTURES) return -1;
    a->page[m->texture_count] = page;
    return m->texture_count++;
}

// The model's triangles; with `tris` NULL it only counts them.
static int read_polygons(PsxModel* m, File* a, PsxModelTri* tris) {
    int n = 0;
    for (int k = 0; k < m->part_count; ++k) {
        const Part* part = &a->parts[k];
        if (!part->verts) continue;
        const uint64_t base = (uint64_t)a->tmd + 12, object = base + 28ull * (unsigned)part->object;
        const uint64_t normals = base + rd32(a, object + 8);
        const uint32_t normal_count = rd32(a, object + 12), polygons = rd32(a, object + 20);
        uint64_t at = base + rd32(a, object + 16);
        for (uint32_t i = 0; i < polygons && at + 4 <= a->len; ++i) {
            int corners, smooth, textured;
            if (!polygon_kind(rd32(a, at) >> 24, &corners, &smooth, &textured)) break;
            const uint64_t paint = at + 4, index = paint + (textured ? 4ull * (unsigned)corners : 4);
            const unsigned numbers = smooth ? 2u * (unsigned)corners : 1u + (unsigned)corners;
            at = index + (2ull * numbers + 3) / 4 * 4;
            int v[4], ok = at <= a->len;
            float normal[3] = {0, 0, 0};
            for (int j = 0; j < corners; ++j) {
                v[j] = (int)rd16(a, index + 2u * (unsigned)(smooth ? 2 * j + 1 : j + 1));
                ok &= v[j] < part->verts;
                const unsigned which = rd16(a, index + 2u * (unsigned)(smooth ? 2 * j : 0));
                if (which < normal_count)
                    for (int c = 0; c < 3; ++c) normal[c] += rds16(a, normals + 8ull * which + 2u * (unsigned)c);
            }
            if (!ok) continue;
            if (!tris) {
                n += corners - 2;
                continue;
            }
            const float size = sqrtf(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
            const int texture = texture_for(m, a, textured ? rd16(a, paint + 6) << 16 | rd16(a, paint + 2) : 0xFFFFFFFFu);
            if (texture < 0) continue;
            for (int half = 0; half < corners - 2; ++half) {
                PsxModelTri* t = &tris[n++];
                t->part = k;
                t->texture = texture;
                for (int j = 0; j < 3; ++j) {
                    const int c = half + j;
                    t->v[j] = part->first_vert + v[c];
                    // The file's y points down: half a turn puts it up, and
                    // characters still face the viewer.
                    t->n[j] = size > 0.0f ? (j < 2 ? -normal[j] : normal[j]) / size : 0.0f;
                    t->c[j] = textured ? 1.0f : (float)(rd32(a, paint) >> (8 * j) & 255) / 255.0f;
                    if (!textured) continue;
                    const unsigned uv = rd16(a, paint + 4u * (unsigned)c);
                    t->u[j] = (float)(uv & 255);
                    t->t[j] = (float)(uv >> 8);
                }
            }
        }
    }
    return n;
}

// Eyes for a texture that no picture in the level's own file is for.
static void open_eyes(const PsxModel* m, const File* a, int texture, uint16_t* vram) {
    const unsigned page = a->page[texture] >> 16, palette = a->page[texture] & 0xFFFF;
    const int px = (int)(palette & 63) * 16, py = (int)(palette >> 6 & 511);
    if (!a->status.count || page >> 7 & 3) return;
    for (int i = 0; i < 16; ++i)
        if (vram[py * 1024 + px + i]) return;
    int left = PAGE, top = PAGE;
    for (int i = 0; i < m->tri_count; ++i)
        for (int j = 0; j < 3 && m->tris[i].texture == texture; ++j) {
            if (m->tris[i].u[j] < left) left = (int)m->tris[i].u[j];
            if (m->tris[i].t[j] < top) top = (int)m->tris[i].t[j];
        }
    psx_bzz_put(&a->status, EYES, vram, (int)(page & 15) * 64 + left / 4, (int)(page >> 4 & 1) * 256 + top, px, py);
}

static int read_textures(PsxModel* m, const File* a) {
    enum { W = 1024, H = 512 };
    uint16_t* vram = psx_bzz_vram(&a->z);
    int ok = vram != NULL;
    for (int i = 0; ok && i < m->texture_count; ++i) {
        PsxModelTexture* t = &m->textures[i];
        const unsigned page = a->page[i] >> 16, palette = a->page[i] & 0xFFFF;
        const int plain = a->page[i] == 0xFFFFFFFFu;
        t->w = t->h = plain ? 1 : PAGE;
        t->rgba = (uint8_t*)malloc((size_t)t->w * (size_t)t->h * 4);
        if (!t->rgba) { ok = 0; break; }
        if (plain) {   // a colour of its own; short of white, so that light still shows on white
            memset(t->rgba, 216, 3);
            t->rgba[3] = 255;
            continue;
        }
        open_eyes(m, a, i, vram);
        const int left = (int)(page & 15) * 64, top = (int)(page >> 4 & 1) * 256;
        const int bits = 4 << ((page >> 7 & 3) > 2 ? 2 : (page >> 7 & 3)), per = 16 / bits;
        const int px = (int)(palette & 63) * 16, py = (int)(palette >> 6 & 511);
        for (int y = 0; y < PAGE; ++y)
            for (int x = 0; x < PAGE; ++x) {
                unsigned c = vram[(top + y) * W + (left + x / per) % W];
                if (bits < 16) c = vram[py * W + (px + (int)(c >> (x % per * bits) & ((1u << bits) - 1))) % W];
                uint8_t* o = t->rgba + 4 * (y * PAGE + x);
                for (int j = 0; j < 3; ++j) {
                    const unsigned v = c >> (5 * j) & 31;
                    o[j] = (uint8_t)(v << 3 | v >> 2);
                }
                o[3] = c ? 255 : 0;   // colour 0 is see-through
            }
    }
    free(vram);
    return ok;
}

// ---- the format ------------------------------------------------------------

static void close_file(PsxModel* m) {
    File* a = (File*)m->file;
    psx_bzz_free(&a->z);
    psx_bzz_free(&a->status);
    free(a->parts);
    free(a->mats);
    free(a);
}

static int open_file(PsxModel* m, const uint8_t* data, size_t len) {
    File* a = (File*)calloc(1, sizeof *a);
    if (!a) return 0;
    m->file = a;
    m->rate = 30.0f;
    if (!psx_bzz_open(&a->z, data, len)) return 0;
    const size_t end = psx_bzz_end(data, len);
    if (end < len) psx_bzz_open(&a->status, data + end, len - end);
    a->d = a->z.data[a->z.count - 1];
    a->len = a->z.size[a->z.count - 1];
    a->parts = (Part*)calloc(MAX_PARTS, sizeof *a->parts);
    const unsigned model = (unsigned)m->item & 0xFFFF, only = (unsigned)m->item >> 16;
    if (!a->parts || !model || (!find_resource(a, model, RESOURCE_MODEL, &a->tmd) && !find_scenery(a, model, &a->tmd)) ||
        rd32(a, a->tmd) != 0x41) return 0;
    a->objects = rd32(a, (uint64_t)a->tmd + 8);
    if (!a->objects || a->tmd + 12 + 28ull * a->objects > a->len) return 0;
    for (int i = 0; i < MAX_PARTS; ++i) a->parts[i].object = a->parts[i].parent = -1;

    unsigned used[MAX_USED];
    uint32_t motion[MAX_USED], at;
    const int uses = used_with(a, model, only, used);
    int motions = 0, posed = 0, skeleton = 0;
    for (int i = 0; i < uses; ++i) {
        if (!find_resource(a, used[i], RESOURCE_MOTION, &at)) continue;
        if (!skeleton && read_skeleton(m, a, at)) skeleton = 1;
        else if ((!only || only == used[i]) && animates(a, at)) motion[motions++] = at;
    }
    if (only && !motions) return 0;
    if (!skeleton) {   // scenery: one part for each object, where they stand
        m->part_count = a->objects < MAX_PARTS ? (int)a->objects : MAX_PARTS;
        for (int i = 0; i < m->part_count; ++i) a->parts[i].object = i;
    }
    for (int i = 0; i < m->part_count; ++i) {
        Part* p = &a->parts[i];
        if (p->parent >= m->part_count) p->parent = -1;
        if (p->object < 0 || (uint32_t)p->object >= a->objects) continue;
        if (m->part_first && (p->object + 1 < m->part_first || p->object + 1 > m->part_last)) continue;
        const uint64_t object = (uint64_t)a->tmd + 12 + 28ull * (unsigned)p->object;
        const uint64_t verts = (uint64_t)a->tmd + 12 + rd32(a, object);
        const uint32_t count = rd32(a, object + 4);
        if (count > 65535 || verts + 8ull * count > a->len) return 0;
        p->vert_at = (uint32_t)verts;
        p->verts = (int)count;
        p->first_vert = m->vert_count;
        m->vert_count += (int)count;
    }

    // Its animations one after another; without any, as it was built.
    for (int i = 0; i < motions; ++i) posed += tod_frames(a, motion[i]);
    m->poses = posed > MAX_POSES ? MAX_POSES : posed > 0 ? posed : 1;
    a->mats = (PsxModelMat*)calloc((size_t)m->poses * (size_t)m->part_count, sizeof *a->mats);
    if (!a->mats) return 0;
    for (int i = 0; i < m->poses * m->part_count; ++i) a->mats[i].r[0] = a->mats[i].r[4] = a->mats[i].r[8] = 1.0f;
    for (int i = 0, first = 0; i < motions && first < m->poses; ++i) {
        const int count = tod_frames(a, motion[i]), room = m->poses - first;
        read_motion(m, a, motion[i], first, count < room ? count : room);
        first += count;
    }
    if (m->in_row) stand_in_row(m, a);

    const int most = read_polygons(m, a, NULL);
    if (!m->vert_count || !most) return 0;
    m->tris = (PsxModelTri*)calloc((size_t)most, sizeof *m->tris);
    if (!m->tris) return 0;
    m->tri_count = read_polygons(m, a, m->tris);
    m->textures = (PsxModelTexture*)calloc((size_t)m->texture_count + 1, sizeof *m->textures);
    return m->textures && read_textures(m, a);
}

static void pose(PsxModel* m, int f, int slot) {
    const File* a = (const File*)m->file;
    for (int k = 0; k < m->part_count; ++k) {
        const Part* p = &a->parts[k];
        const PsxModelMat* own = a->mats + (size_t)f * (size_t)m->part_count + k;
        // Half a turn about z, for the shared drawing's space: x and y turn over.
        PsxModelMat* to = &m->mats[slot][k];
        for (int i = 0; i < 9; ++i) to->r[i] = own->r[i] * ((i / 3 < 2) == (i % 3 < 2) ? 1.0f : -1.0f);
        for (int i = 0; i < 3; ++i) to->t[i] = i < 2 ? -own->t[i] : own->t[i];
        for (int i = 0; i < p->verts; ++i) {
            float v[3], *o = m->pos[slot] + 3 * (p->first_vert + i);
            for (int j = 0; j < 3; ++j) v[j] = rds16(a, (uint64_t)p->vert_at + 8ull * (unsigned)i + 2u * (unsigned)j) * (j < 2 ? -1.0f : 1.0f);
            for (int j = 0; j < 3; ++j) o[j] = to->r[j * 3] * v[0] + to->r[j * 3 + 1] * v[1] + to->r[j * 3 + 2] * v[2] + to->t[j];
        }
    }
}

const PsxModelFormat psx_model_bzz = {psx_bzz_is, open_file, pose, close_file};
