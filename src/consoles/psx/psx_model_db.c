// psx_model_db.c — the finished models and whole levels of Rugrats: Search for
// Reptar, and one level left on its disc in an older form. See psx_model_format.h.
//
// A file and the pictures it takes its textures from, joined ("MOD+RAW" or
// "LEVEL+RAW" in a theme). A level can come without one: every face whose
// texture isn't there is drawn plain, in its own light.
//
//   models   u32 0xC0DE0001, u16 how many, u16, then a u32 each: the low 21
//            bits are where it starts after this table, the high 11 its number;
//            all ones = none. A model: +16 u16 vertices, u16 colours, +20 where
//            its vertices (s16 x y z w), colours (r g b 0) and faces are.
//            Faces are the ones of psx_model_pairs.c, but with kind & 16 the
//            colour holds which of the model's colours each corner has
//   level    four counted tables: 56, 48, 24 and 112 bytes an entry, the last
//            the rooms: s32 x y z first. A list a room (u8 count, then that
//            many bytes), up to a whole word and always at least one byte more;
//            a u32 a room, how long its shapes are; the shapes; then the textures,
//            counted: u8 u v, u16 palette, u8 u v, u16 page, u8 u v, u8 u v
//   older    u32 0, u32 rooms, 1000 bytes a room, the lengths and the shapes.
//            Each face has its texture written in it
//   shapes   u32 how many, a u32 length each, then the shapes: +20 u32
//            vertices, +24 where the faces are, +28 vertices of 12 bytes, s16
//            x y z 0 from the middle of the room and r g b 0
//   faces    groups of u16 kind, u16 count, up to kind 0xFF: 0x61 has four
//            corners, 0x60 three. u8 vertex[4], then u16 texture and u16, or
//            the 12 bytes of one
//   picture  576 x 256 at 0, 256, or the menus' 512 x 256; after a model's, one
//            of 384 x 256 at 576, 256 can follow. The older level's is 448 wide, at 512, 0
//
// Item n is model n. A level is one model, whichever item is asked for.
//
// Every read is bounds-checked: a damaged file draws wrong or not at all, but
// never reads outside its data.

#include "psx_model_vram.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum {
    MAGIC = (int)0xC0DE0001u, MAX_ROOMS = 256, MAX_TRIS = 1 << 16, MAX_VERTS = 1 << 17,
    OLD_ROOM = 1000,
    LEVEL_W = 576, MENU_W = 512, SHARED_W = 384, TALL = 256, OLD_W = 448,
};

typedef struct { const uint8_t* p; size_t len; } Bytes;

typedef struct {
    float* verts;   // xyz, as they are drawn
    int room_for;
    PsxVram video;
} File;

// Where things are in a level.
typedef struct {
    int old, rooms;
    uint64_t room, room_size;     // the rooms' own entries
    uint64_t sizes, shapes;
    uint64_t textures;            // 0: written in the faces
    uint32_t texture_count;
    uint64_t end;
} Level;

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

// ---- where one file ends and the next starts ---------------------------------

static uint32_t face_size(unsigned kind) { return kind & 4 ? 24u : 12u; }

// Where the model at `at` ends. 0 if it is no model.
static uint64_t model_end(Bytes b, uint64_t at) {
    const uint32_t faces = rd32(b, at + 28);
    const uint64_t verts = (uint64_t)rd32(b, at + 20) + 8ull * rd16(b, at + 16);
    const uint64_t colours = (uint64_t)rd32(b, at + 24) + 4ull * rd16(b, at + 18);
    uint64_t q = at + faces;
    if (faces < 32 || at + verts > b.len || (rd16(b, at + 18) && at + colours > b.len)) return 0;
    for (;;) {
        if (q + 4 > b.len) return 0;
        const unsigned kind = rd16(b, q), count = rd16(b, q + 2);
        q += 4;
        if (kind == 0xFF) return q;
        if (kind < 0x20 || kind > 0x3C || kind & 3) return 0;
        q += (uint64_t)count * face_size(kind);
    }
}

// Where the models end, and with `want` where that one starts (0: none with that number).
static uint64_t models_end(Bytes b, int want, uint64_t* start) {
    if (start) *start = 0;
    if (rd32(b, 0) != (uint32_t)MAGIC) return 0;
    const unsigned count = rd16(b, 4);
    const uint64_t base = 8 + 4ull * count;
    uint64_t end = 0;
    for (unsigned i = 0; i < count; ++i) {
        const uint32_t e = rd32(b, 8 + 4ull * i);
        if (e == 0xFFFFFFFFu) continue;
        const uint64_t at = base + (e & 0x1FFFFF), to = model_end(b, at);
        if (!to) return 0;
        if (to > end) end = to;
        if (start && (int)(e >> 21) == want) *start = at;
    }
    return end;
}

// Whether there is a shape at `at`, no longer than it says it is.
static int shape_is(Bytes b, uint64_t at, uint32_t len, int old) {
    const uint64_t to = at + len;
    const uint32_t verts = rd32(b, at + 20), faces = rd32(b, at + 24);
    if (to > b.len || verts > 256 || faces < 28 + 12 * verts) return 0;
    for (uint64_t q = at + faces;;) {
        if (q + 4 > to) return 0;
        const unsigned kind = rd16(b, q), count = rd16(b, q + 2);
        q += 4;
        if (kind == 0xFF) return 1;
        if (kind != 0x60 && kind != 0x61) return 0;
        q += (uint64_t)count * (old ? 16u : 8u);
    }
}

static int shapes_are(Bytes b, Level* l) {
    uint64_t at = l->shapes;
    if (l->shapes > b.len) return 0;
    for (int i = 0; i < l->rooms; ++i) {
        const uint32_t size = rd32(b, l->sizes + 4ull * (unsigned)i), count = rd32(b, at);
        const uint64_t to = at + size;
        if (size < 4 || to > b.len || count > size / 4) return 0;
        uint64_t q = at + 4 + 4ull * count;
        for (uint32_t k = 0; k < count; ++k) {
            const uint32_t len = rd32(b, at + 4 + 4ull * k);
            if (q + len > to || !shape_is(b, q, len, l->old)) return 0;
            q += len;
        }
        at = to;
    }
    l->end = at;
    return 1;
}

static int level_is(Bytes b, Level* l) {
    static const unsigned entry[4] = {56, 48, 24, 112};
    memset(l, 0, sizeof *l);
    uint64_t at = 0;
    for (int i = 0; i < 4; ++i) {
        const uint32_t count = rd32(b, at);
        if (at + 4 + (uint64_t)count * entry[i] > b.len) return 0;
        l->room = at + 4;
        l->rooms = count <= MAX_ROOMS ? (int)count : 0;
        at += 4 + (uint64_t)count * entry[i];
    }
    l->room_size = entry[3];
    if (!l->rooms) return 0;
    uint64_t lists = 0;
    for (int i = 0; i < l->rooms; ++i) lists += 1 + rd8(b, at + lists);
    l->sizes = at + lists + 4 - lists % 4;
    l->shapes = l->sizes + 4ull * (unsigned)l->rooms;
    if (!shapes_are(b, l)) return 0;
    l->texture_count = rd32(b, l->end);
    l->textures = l->end + 4;
    l->end = l->textures + 12ull * l->texture_count;
    return l->end <= b.len && l->texture_count <= 0xFFFF;
}

static int old_level_is(Bytes b, Level* l) {
    memset(l, 0, sizeof *l);
    const uint32_t rooms = rd32(b, 4);
    if (b.len < 8 || rd32(b, 0) || !rooms || rooms > MAX_ROOMS) return 0;
    l->old = 1;
    l->rooms = (int)rooms;
    l->room = 8;
    l->room_size = OLD_ROOM;
    l->sizes = 8 + (uint64_t)OLD_ROOM * rooms;
    l->shapes = l->sizes + 4ull * rooms;
    return shapes_are(b, l);
}

// The pictures after `at`: only whole ones, and nothing else.
static int pictures(Bytes b, uint64_t at, int old, int many, PsxVram* v) {
    uint64_t left = b.len - at;
    const uint64_t menu = 2ull * MENU_W * TALL, shared = 2ull * SHARED_W * TALL;
    const int first = left == menu || left == menu + shared ? MENU_W : LEVEL_W;
    memset(v, 0, sizeof *v);
    while (left && v->pictures < (many ? 2 : 1)) {
        const int i = v->pictures++, w = old ? OLD_W : i ? SHARED_W : first;
        const uint64_t line = 2ull * (unsigned)w, h = !old ? TALL : left / line;
        if (!h || h > 512 || line * h > left) return 0;
        v->picture[i].data = b.p + at;
        v->picture[i].x = old ? 512 : i ? LEVEL_W : 0;
        v->picture[i].y = old ? 0 : 256;
        v->picture[i].w = w;
        v->picture[i].h = (int)h;
        at += line * h;
        left -= line * h;
    }
    return !left;
}

// One of the three, with its pictures. `start` is for a model, `l` for a level.
static int look(Bytes b, int item, uint64_t* start, Level* l, PsxVram* v) {
    *start = 0;
    const uint64_t end = models_end(b, item, start);
    if (end) return pictures(b, end, 0, 1, v);
    return (level_is(b, l) || old_level_is(b, l)) && pictures(b, l->end, l->old, 0, v);
}

static int is_db(const uint8_t* data, size_t len) {
    uint64_t start;
    Level l;
    PsxVram* v = (PsxVram*)malloc(sizeof *v);
    const int ok = v && look((Bytes){data, len}, 0, &start, &l, v);
    free(v);
    return ok;
}

// ---- reading -----------------------------------------------------------------

typedef struct {
    int corners, v[4], u[4], t[4];
    unsigned page, palette;
    int textured;
    float light[4][3];
} Face;

static void read_texture(Bytes b, uint64_t at, Face* f) {
    static const int where[4] = {0, 4, 8, 10};
    for (int k = 0; k < 4; ++k) {
        f->u[k] = (int)rd8(b, at + (unsigned)where[k]);
        f->t[k] = (int)rd8(b, at + (unsigned)where[k] + 1);
    }
    f->palette = rd16(b, at + 2);
    f->page = rd16(b, at + 6);
}

// One more vertex, y and z the other way round: the console's y goes down, and its z away.
static int add_vert(PsxModel* m, File* a, float x, float y, float z) {
    if (m->vert_count >= MAX_VERTS) return 0;
    if (m->vert_count == a->room_for) {
        const int more = a->room_for ? a->room_for * 2 : 1024;
        float* to = (float*)realloc(a->verts, (size_t)more * 3 * sizeof *to);
        if (!to) return 0;
        a->verts = to;
        a->room_for = more;
    }
    float* v = a->verts + 3 * m->vert_count++;
    v[0] = x;
    v[1] = -y;
    v[2] = -z;
    return 1;
}

// `first` is the face's shape's first vertex, `room` how many triangles there is room for.
static int add_face(PsxModel* m, File* a, const Face* f, int first, int* room) {
    int sheet = 0;
    if (f->textured && psx_vram_has(&a->video, f->page, f->palette, f->u[0], f->t[0]) &&
        !(m->one_sided && psx_vram_blank(&a->video, f->page, f->palette))) {   // a wall is never see-through all over
        sheet = psx_vram_sheet(m, &a->video, f->page, f->palette, f->u, f->t, f->corners);
        if (sheet < 0) return 1;
    }
    for (int half = 0; half < f->corners - 2; ++half) {
        static const int pick[2][3] = {{0, 1, 2}, {1, 3, 2}};
        if (m->tri_count == *room) {
            const int more = *room ? *room * 2 : 1024;
            PsxModelTri* to = more <= MAX_TRIS ? (PsxModelTri*)realloc(m->tris, (size_t)more * sizeof *to) : NULL;
            if (!to) return 0;
            m->tris = to;
            *room = more;
        }
        PsxModelTri* t = &m->tris[m->tri_count++];
        memset(t, 0, sizeof *t);
        t->texture = sheet;
        const float* p[3];
        float e[3], g[3], size = 0.0f;
        for (int j = 0; j < 3; ++j) {
            const int k = pick[half][j];
            t->v[j] = first + f->v[k];
            t->u[j] = (float)f->u[k];
            t->t[j] = (float)f->t[k];
            p[j] = a->verts + 3 * t->v[j];
            for (int i = 0; i < 3; ++i) {
                // Twice as bright is 128 on a texture; a face without one is only its colour.
                t->corner[j][i] = f->light[k][i] / (sheet ? 128.0f : 255.0f);
                t->c[i] += t->corner[j][i] / 3.0f;
            }
        }
        for (int j = 0; j < 3; ++j) { e[j] = p[1][j] - p[0][j]; g[j] = p[2][j] - p[0][j]; }
        for (int j = 0; j < 3; ++j) {   // the console draws the side whose corners go clockwise
            t->n[j] = e[(j + 2) % 3] * g[(j + 1) % 3] - e[(j + 1) % 3] * g[(j + 2) % 3];
            size += t->n[j] * t->n[j];
        }
        for (int j = 0; j < 3; ++j) t->n[j] = size > 0.0f ? t->n[j] / sqrtf(size) : 0.0f;
    }
    return 1;
}

static int read_model(PsxModel* m, File* a, Bytes b, uint64_t at, int* room) {
    const int verts = (int)rd16(b, at + 16), colours = (int)rd16(b, at + 18), first = m->vert_count;
    const uint64_t v = at + rd32(b, at + 20), c = at + rd32(b, at + 24);
    for (int i = 0; i < verts; ++i) {
        const uint64_t p = v + 8ull * (unsigned)i;
        if (!add_vert(m, a, (float)rds16(b, p), (float)rds16(b, p + 2), (float)rds16(b, p + 4))) return 0;
    }
    for (uint64_t q = at + rd32(b, at + 28);;) {
        const unsigned kind = rd16(b, q), count = rd16(b, q + 2);
        q += 4;
        if (kind == 0xFF) return 1;
        for (unsigned n = 0; n < count; ++n, q += face_size(kind)) {
            Face f = {0};
            int ok = 1;
            f.corners = kind & 8 ? 4 : 3;
            f.textured = (kind & 4) != 0;
            for (int k = 0; k < f.corners; ++k) {
                const int own = (int)rd8(b, q + 8 + (unsigned)k);
                f.v[k] = (int)rd8(b, q + 4 + (unsigned)k);
                ok &= f.v[k] < verts;
                for (int j = 0; j < 3; ++j)
                    f.light[k][j] = !(kind & 16) ? (float)rd8(b, q + 8 + (unsigned)j)
                                    : own < colours ? (float)rd8(b, c + 4ull * (unsigned)own + (unsigned)j) : 128.0f;
            }
            if (f.textured) read_texture(b, q + 12, &f);
            if (ok && !add_face(m, a, &f, first, room)) return 0;
        }
    }
}

static int read_shape(PsxModel* m, File* a, Bytes b, const Level* l, uint64_t at, const int32_t middle[3], int* room) {
    const int verts = (int)rd32(b, at + 20), first = m->vert_count;
    for (int i = 0; i < verts; ++i) {
        const uint64_t p = at + 28 + 12ull * (unsigned)i;
        if (!add_vert(m, a, (float)middle[0] + (float)rds16(b, p), (float)middle[1] + (float)rds16(b, p + 2),
                      (float)middle[2] + (float)rds16(b, p + 4))) return 0;
    }
    for (uint64_t q = at + rd32(b, at + 24);;) {
        const unsigned kind = rd16(b, q), count = rd16(b, q + 2);
        q += 4;
        if (kind == 0xFF) return 1;
        for (unsigned n = 0; n < count; ++n, q += l->old ? 16 : 8) {
            Face f = {0};
            int ok = 1;
            const unsigned which = rd16(b, q + 4);
            f.corners = kind == 0x61 ? 4 : 3;
            f.textured = l->old || which < l->texture_count;
            for (int k = 0; k < f.corners; ++k) {
                f.v[k] = (int)rd8(b, q + (unsigned)k);
                ok &= f.v[k] < verts;
                for (int j = 0; j < 3; ++j) f.light[k][j] = (float)rd8(b, at + 28 + 12ull * (unsigned)f.v[k] + 8 + (unsigned)j);
            }
            if (f.textured) read_texture(b, l->old ? q + 4 : l->textures + 12ull * which, &f);
            if (ok && !add_face(m, a, &f, first, room)) return 0;
        }
    }
}

static int read_level(PsxModel* m, File* a, Bytes b, const Level* l, int* room) {
    uint64_t at = l->shapes;
    for (int i = 0; i < l->rooms; ++i) {
        int32_t middle[3];
        for (int k = 0; k < 3; ++k) middle[k] = (int32_t)rd32(b, l->room + l->room_size * (unsigned)i + 4ull * (unsigned)k);
        const uint32_t count = rd32(b, at);
        uint64_t q = at + 4 + 4ull * count;
        for (uint32_t k = 0; k < count; ++k) {
            if (!read_shape(m, a, b, l, q, middle, room)) return 0;
            q += rd32(b, at + 4 + 4ull * k);
        }
        at += rd32(b, l->sizes + 4ull * (unsigned)i);
    }
    return 1;
}

static void close_file(PsxModel* m) {
    File* a = (File*)m->file;
    free(a->verts);
    free(a);
}

static int open_file(PsxModel* m, const uint8_t* data, size_t len) {
    File* a = (File*)calloc(1, sizeof *a);
    if (!a) return 0;
    m->file = a;
    const Bytes b = {data, len};
    Level l;
    uint64_t start;
    int room = 0;
    if (!look(b, m->item & 0xFFFF, &start, &l, &a->video)) return 0;
    const int model = rd32(b, 0) == (uint32_t)MAGIC;
    m->textures = (PsxModelTexture*)calloc(PSX_VRAM_SHEETS, sizeof *m->textures);
    if (!m->textures || (model && !start)) return 0;
    m->texture_count = 1;
    m->part_count = 1;
    m->corner_light = 1;
    m->one_sided = !model;   // a level is looked into from outside
    if (!(model ? read_model(m, a, b, start, &room) : read_level(m, a, b, &l, &room))) return 0;
    const int ok = psx_vram_finish(m, &a->video);
    a->video.pictures = 0;   // they are the caller's
    return ok;
}

static void pose(PsxModel* m, int f, int slot) {
    (void)f;   // they hold still
    PsxModelMat* to = &m->mats[slot][0];
    memset(to, 0, sizeof *to);
    to->r[0] = to->r[4] = to->r[8] = 1.0f;
    memcpy(m->pos[slot], ((const File*)m->file)->verts, (size_t)m->vert_count * 3 * sizeof(float));
}

const PsxModelFormat psx_model_db = {is_db, open_file, pose, close_file};
