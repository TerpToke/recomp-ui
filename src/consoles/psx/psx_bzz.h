// psx_bzz.h — reads .BZZ files, the archives Behaviour Interactive's Jersey
// Devil keeps its levels, menus and scenes in.
//
// An archive is a header (version 1, how many members, then two sizes for
// each: stored and padded) and its members from 0x800, each LZSS-compressed.
// Member 0 is a script of tagged blocks that says what the others hold. The
// last member is 3D models and their animations, the one before it pictures
// (standard TIM images) and the sound bank.
//
// Every read is bounds-checked: a damaged file gives less or nothing, but is
// never read past its end.

#ifndef RECOMPUI_PSX_BZZ_H
#define RECOMPUI_PSX_BZZ_H

#include "psx_xa.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { PSX_BZZ_MEMBERS = 8 };

typedef struct {
    int count;
    uint8_t* data[PSX_BZZ_MEMBERS];   // unpacked, from malloc
    size_t size[PSX_BZZ_MEMBERS];
} PsxBzz;

// Is this one? Only looks.
int psx_bzz_is(const uint8_t* data, size_t len);
// Where it ends, for one with another after it. 0 when it isn't one.
size_t psx_bzz_end(const uint8_t* data, size_t len);
// Unpacks every member. 1 on success; free it with psx_bzz_free.
int psx_bzz_open(PsxBzz* z, const uint8_t* data, size_t len);
void psx_bzz_free(PsxBzz* z);

// One entry of the script: `tag` in a block of kind `block`, with `size`
// bytes of its own. `index` counts the blocks, so entries of one block share it.
typedef struct {
    unsigned block, tag, size;
    int index;
    const uint8_t* data;
} PsxBzzEntry;
// Steps through the script; `at` starts at 0. 0 at its end.
typedef struct { size_t at; unsigned block; int index; } PsxBzzCursor;
int psx_bzz_next(const PsxBzz* z, PsxBzzCursor* c, PsxBzzEntry* e);

// The console's video memory, 1024 x 512, with every picture where the script
// loads it. NULL when out of memory; free() it.
uint16_t* psx_bzz_vram(const PsxBzz* z);

// Puts picture `number` (counted from 0, in the script's order) into `vram` at
// x, y and its palette at px, py. 0 when it isn't there or doesn't fit.
int psx_bzz_put(const PsxBzz* z, int number, uint16_t* vram, int x, int y, int px, int py);

// Draws a menu screen out of the archive's pictures: "45@0:0 10@144:16" puts
// picture 45 (counted from 0, in the script's order) at the top left and
// picture 10 over it, at x 144, y 16. Black is see-through, as on the console.
// `rgba` is w*h*4 bytes and comes out opaque. 1 if it drew every picture asked for.
int psx_bzz_screen(const uint8_t* data, size_t len, const char* parts, int w, int h, uint8_t* rgba);

// One recording of the archive's sound bank, counted from 0 in the bank's
// order, at the speed the bank's first sound made from it plays at. Once
// through, even when it repeats in the game. 1 on success; free it with
// psx_xa_free. 0 when it isn't there, or no sound uses it to say how fast.
int psx_bzz_sound(const uint8_t* data, size_t len, int number, PsxXaSound* out);

#ifdef __cplusplus
}
#endif

#endif
