// psx_model_vram.h — textures out of the console's video memory, for the
// model readers (psx_model_format.h) whose files keep them as it held them:
// whole pictures at a place in it, and faces that name a page and a palette.

#ifndef RECOMPUI_PSX_MODEL_VRAM_H
#define RECOMPUI_PSX_MODEL_VRAM_H

#include "psx_model_format.h"

enum { PSX_VRAM_PICTURES = 2, PSX_VRAM_SHEETS = 256 };

typedef struct {
    struct { const uint8_t* data; int x, y, w, h; } picture[PSX_VRAM_PICTURES];   // 16-bit pixels, all there
    int pictures;
    struct { unsigned page, palette; int u0, v0, u1, v1; } sheet[PSX_VRAM_SHEETS];   // what the model uses of one
} PsxVram;

// Whether a face's page and palette are both in the pictures, at its first corner.
int psx_vram_has(const PsxVram* m, unsigned page, unsigned palette, int u, int v);
// Whether that palette is there but empty, so that nothing would show.
int psx_vram_blank(const PsxVram* m, unsigned page, unsigned palette);

// Which of the model's textures a face has, widened to hold its corners. Texture 0 is
// plain white, for faces without one, so set texture_count to 1 first, and textures
// to room for PSX_VRAM_SHEETS. -1 when there are too many.
int psx_vram_sheet(PsxModel* model, PsxVram* m, unsigned page, unsigned palette, const int u[4], const int v[4], int corners);

// Reads the textures, once every triangle is in; until then u and t are the
// page's own, and this makes them the texture's. 0 when out of memory.
int psx_vram_finish(PsxModel* model, const PsxVram* m);

#endif
