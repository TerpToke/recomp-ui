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
// The same, looking only at `count` sectors of the file from sector `first`
// (0 = all the rest): for a file with many lines of speech one after the other.
int psx_xa_read_sectors(PsxDisc* d, const char* name, int channel, uint32_t first, uint32_t count, PsxXaSound* out);
void psx_xa_free(PsxXaSound* s);

// The same for a CD audio track (psx_disc_audio_sectors), less the silence
// at either end. 0 when there is none, or nothing but silence.
int psx_cdda_read(PsxDisc* d, int number, PsxXaSound* out);

// Part of a long sound, such as a line spoken in a movie (.STR, whose sound is
// spaced evenly between its pictures): `seconds` of it from `from`, with ends
// faded over a few milliseconds so the cut doesn't click. Reads only the
// sectors it needs. 1 on success, 0 if any of it isn't there.
int psx_xa_read_part(PsxDisc* d, const char* name, int channel, double from, double seconds, PsxXaSound* out);

// The same for a host with its own way to the disc: `read` gets one whole
// sector (1 on success), and the file is `sectors` long from `lba`.
typedef int (*PsxXaSectorFn)(void* ctx, uint32_t lba, uint8_t sector[2352]);
int psx_xa_read_part_with(PsxXaSectorFn read, void* ctx, uint32_t lba, uint32_t sectors, int channel,
                          double from, double seconds, PsxXaSound* out);

// One sector's sound: 2304 bytes, and the coding byte of its subheader.
// Writes up to 4032 samples, returns how many. `history` is two samples a
// side, zeroed before a sound's first sector.
enum { PSX_XA_SECTOR_SAMPLES = 4032 };
int psx_xa_decode(const uint8_t* sector, unsigned coding, int history[2][2], int16_t* out);

#ifdef __cplusplus
}
#endif

#endif
