// psx_vab.h — sound banks and sequenced music off the player's own PS1 disc.
//
// A VAB is Sony's sound bank: a header (.VH) that says how each sound is
// played and a body (.VB) with the sounds in the SPU's own compression. A
// .SEQ is a tune played on one. Both come from Sony's sound library, so this
// reads any title that used it. Like psx_disc_art.h, nothing is copied,
// cached or written anywhere.
//
// Volume, pan and pitch follow the library's own sums, and notes fade the way
// the SPU does it. The SPU's echo is left out: a title sets that in code.

#ifndef RECOMPUI_PSX_VAB_H
#define RECOMPUI_PSX_VAB_H

#include "psx_xa.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct PsxVab PsxVab;

// The bank whose header starts `vh` bytes and whose body starts `vb` bytes
// into the file `name`, or into each of the two of "A.VH+A.VB". NULL if there
// is none there.
PsxVab* psx_vab_open(PsxDisc* d, const char* name, uint32_t vh, uint32_t vb);
// The same from memory; the header says how long both are.
PsxVab* psx_vab_parse(const uint8_t* vh, size_t vh_size, const uint8_t* vb, size_t vb_size);
void psx_vab_free(PsxVab* v);

// How many sounds the bank has, and one of them: middle C, or the closest
// note it answers to. One that repeats is faded out after a while. The ones
// the bank can play come first, in its own order; then any that sit in it
// with nothing to play them. A tune never uses those.
// 1 on success; free it with psx_xa_free.
int psx_vab_sounds(const PsxVab* v);
int psx_vab_sound(const PsxVab* v, int i, PsxXaSound* out);

// A .SEP is many tunes in one file: only the one at its start is played.
//
// The tune that starts `seq` bytes into the file `name`, once through
// from its first note, at an even listening level. `channels` picks the parts
// to play, a bit each (0 = all), and `tempo` the beats a minute (0 = its own):
// games mute parts and change the speed while a tune plays.
int psx_vab_tune(const PsxVab* v, PsxDisc* d, const char* name, uint32_t seq, unsigned channels, int tempo, PsxXaSound* out);
int psx_vab_play(const PsxVab* v, const uint8_t* seq, size_t size, unsigned channels, int tempo, PsxXaSound* out);

#ifdef __cplusplus
}
#endif

#endif
