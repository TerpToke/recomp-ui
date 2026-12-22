// psx_xa.h — sound read straight from the player's own PS1 disc.
//
// CD-XA files (.XA) hold up to 32 sounds at once, a sector of each in turn;
// games stream their speech and long sounds from them. The format is the
// console's, so this reads any title's. Like psx_disc_art.h, nothing is
// copied, cached or written anywhere.
//
// It needs a .cue/.bin or a .chd: a .iso leaves out part of these sectors.

#ifndef RECOMPUI_PSX_XA_H
#define RECOMPUI_PSX_XA_H

#include "psx_disc_art.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int16_t* samples;   // left, right, left... when there are two channels
    int frames;         // samples a side
    int channels, rate; // 1 or 2; 37800 or 18900 (44100 for CD audio)
} PsxXaSound;

// Reads the sound on `channel` of the file `name`, up to its end mark, less
// the silence it ends on. 1 on
// success; free it with psx_xa_free. 0 when there is none, or on an .iso.
int psx_xa_read(PsxDisc* d, const char* name, int channel, PsxXaSound* out);
void psx_xa_free(PsxXaSound* s);

// The same for a CD audio track (psx_disc_audio_sectors), less the silence
// at either end. 0 when there is none, or nothing but silence.
int psx_cdda_read(PsxDisc* d, int number, PsxXaSound* out);

// One sector's sound: 2304 bytes, and the coding byte of its subheader.
// Writes up to 4032 samples, returns how many. `history` is two samples a
// side, zeroed before a sound's first sector.
enum { PSX_XA_SECTOR_SAMPLES = 4032 };
int psx_xa_decode(const uint8_t* sector, unsigned coding, int history[2][2], int16_t* out);

#ifdef __cplusplus
}
#endif

#endif
