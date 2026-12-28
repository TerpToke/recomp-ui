// psx_model_vram.c — see psx_model_vram.h.

#include "psx_model_vram.h"

#include <stdlib.h>
#include <string.h>

// Where a pixel is kept, or NULL when no picture covers it.
static const uint8_t* find(const PsxVram* m, unsigned x, unsigned y) {
    for (int i = 0; i < m->pictures; ++i) {
        const int px = (int)x - m->picture[i].x, py = (int)y - m->picture[i].y;
        if (px >= 0 && py >= 0 && px < m->picture[i].w && py < m->picture[i].h)
            return m->picture[i].data + 2 * ((size_t)py * (size_t)m->picture[i].w + (size_t)px);
    }
    return NULL;
}

static unsigned pixel(const PsxVram* m, unsigned x, unsigned y) {
    const uint8_t* p = find(m, x, y);
    return p ? (unsigned)p[0] | (unsigned)p[1] << 8 : 0;
}

// The pixel that holds u, v of a page: four, two or one of them to a pixel.
static void where(unsigned page, unsigned u, unsigned v, unsigned* x, unsigned* y) {
    const unsigned deep = page >> 7 & 3;
    *x = (page & 15) * 64 + (deep >= 2 ? u : deep ? u / 2 : u / 4);
    *y = (page >> 4 & 1) * 256 + v;
}

static unsigned texel(const PsxVram* m, unsigned page, unsigned palette, unsigned u, unsigned v) {
    const unsigned deep = page >> 7 & 3;
    unsigned x, y;
    where(page, u, v, &x, &y);
    const unsigned p = pixel(m, x, y);
    if (deep >= 2) return p;
    const unsigned i = deep ? p >> (u & 1) * 8 & 255 : p >> (u & 3) * 4 & 15;
    return pixel(m, (palette & 63) * 16 + i, palette >> 6 & 511);
}

int psx_vram_has(const PsxVram* m, unsigned page, unsigned palette, int u, int v) {
    unsigned x, y;
    where(page, (unsigned)u, (unsigned)v, &x, &y);
    return find(m, x, y) && ((page >> 7 & 3) >= 2 || find(m, (palette & 63) * 16, palette >> 6 & 511));
}

int psx_vram_blank(const PsxVram* m, unsigned page, unsigned palette) {
    const unsigned deep = page >> 7 & 3;
    for (unsigned i = 0; deep < 2 && i < (deep ? 256u : 16u); ++i)
        if (pixel(m, (palette & 63) * 16 + i, palette >> 6 & 511)) return 0;
    return deep < 2;
}

int psx_vram_sheet(PsxModel* model, PsxVram* m, unsigned page, unsigned palette, const int u[4], const int v[4], int corners) {
    int i = 1;
    while (i < model->texture_count && (m->sheet[i].page != page || m->sheet[i].palette != palette)) ++i;
    if (i == PSX_VRAM_SHEETS) return -1;
    if (i == model->texture_count) {
        ++model->texture_count;
        m->sheet[i].page = page;
        m->sheet[i].palette = palette;
        m->sheet[i].u0 = m->sheet[i].v0 = 255;
        m->sheet[i].u1 = m->sheet[i].v1 = 0;
    }
    for (int k = 0; k < corners; ++k) {
        if (u[k] < m->sheet[i].u0) m->sheet[i].u0 = u[k];
        if (u[k] > m->sheet[i].u1) m->sheet[i].u1 = u[k];
        if (v[k] < m->sheet[i].v0) m->sheet[i].v0 = v[k];
        if (v[k] > m->sheet[i].v1) m->sheet[i].v1 = v[k];
    }
    return i;
}

int psx_vram_finish(PsxModel* model, const PsxVram* m) {
    for (int i = 0; i < model->texture_count; ++i) {
        PsxModelTexture* t = &model->textures[i];
        t->w = i ? m->sheet[i].u1 - m->sheet[i].u0 + 1 : 1;
        t->h = i ? m->sheet[i].v1 - m->sheet[i].v0 + 1 : 1;
        t->rgba = (uint8_t*)malloc((size_t)t->w * (size_t)t->h * 4);
        if (!t->rgba) return 0;
        if (!i) { memset(t->rgba, 255, 4); continue; }
        uint8_t* o = t->rgba;
        for (int y = 0; y < t->h; ++y)
            for (int x = 0; x < t->w; ++x, o += 4) {
                const unsigned c = texel(m, m->sheet[i].page, m->sheet[i].palette, (unsigned)(m->sheet[i].u0 + x), (unsigned)(m->sheet[i].v0 + y));
                for (int k = 0; k < 3; ++k) {
                    const unsigned v = c >> (5 * k) & 31;
                    o[k] = (uint8_t)(v << 3 | v >> 2);
                }
                o[3] = c ? 255 : 0;   // colour 0 is see-through
            }
    }
    for (int i = 0; i < model->tri_count; ++i) {
        PsxModelTri* t = &model->tris[i];
        for (int k = 0; t->texture && k < 3; ++k) {
            t->u[k] -= (float)m->sheet[t->texture].u0;
            t->t[k] -= (float)m->sheet[t->texture].v0;
        }
    }
    return 1;
}
