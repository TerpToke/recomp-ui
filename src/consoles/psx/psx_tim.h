// psx_tim.h — small pictures read from the player's own PS1 disc: a .TIM,
// Sony's own picture format, and the cut-out layers one engine keeps apart
// from its painted backdrops.

#ifndef RECOMPUI_PSX_TIM_H
#define RECOMPUI_PSX_TIM_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Part of a TIM, whose pixels games often pack several pictures in.
typedef struct {
    int bpp;             // 4 or 8 to read its pixels that way whatever it says; 0 = as it says
    int x, y, w, h;      // in 16-bit pixels but for h, as on the console; w = 0: all of it
    int clut_x, clut_y;  // the palette, when bpp is set: where it is in the same pixels
} PsxTimPart;

// How long the TIM `tim` starts with is, or 0 if it isn't one.
size_t psx_tim_size(const uint8_t* tim, size_t len);

// The picture as RGBA (straight alpha; colour 0 is see-through) from malloc,
// or NULL. `part` may be NULL.
uint8_t* psx_tim_decode(const uint8_t* tim, size_t len, const PsxTimPart* part, int* w, int* h);

// A cut-out layer (Wild Thornberrys: Animal Adventures' levels): what stands
// in front of a backdrop, in 32 x 32 tiles, with the backdrop's palette of 256
// 16-bit colours. Draws it over `rgba`, w x h. `layer` says where they go;
// `tiles` is their pixels, packed, from its first tile's on. 0 if it isn't one
// or is damaged.
int psx_layer_draw(const uint8_t* layer, size_t len, const uint8_t* tiles, size_t tiles_len, const uint8_t palette[512],
                   uint8_t* rgba, int w, int h);

#ifdef __cplusplus
}
#endif

#endif
