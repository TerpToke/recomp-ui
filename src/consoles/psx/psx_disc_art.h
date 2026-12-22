// psx_disc_art.h — pictures read straight from the player's own PS1 disc.
//
// A title's theme can name still images that live on its disc (a world map,
// unlockable postcards) so the launcher can show them without shipping a
// byte of the game. This reads them from the disc image the player chose:
// nothing is copied, cached or written anywhere.
//
// Disc images: a .cue (its first FILE is the data track), or a raw .bin/.img
// (2352-byte sectors, Mode 1 or Mode 2 Form 1) or a cooked .iso (2048-byte
// sectors), or a .chd when the host links recomp-image-core (psxrecomp does);
// without it a CHD just doesn't show.
//
// Image formats: PS1 MDEC still frames ("BS", versions 1 and 2), the format
// most games use for full-screen pictures and FMV frames.

#ifndef RECOMPUI_PSX_DISC_ART_H
#define RECOMPUI_PSX_DISC_ART_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct PsxDisc PsxDisc;

// Opens a disc image read-only; NULL if it can't be read as an ISO 9660 disc.
PsxDisc* psx_disc_open(const char* path);
void psx_disc_close(PsxDisc* d);

// Reads `len` bytes at `offset` into the file `name` (ISO 9660 path such as
// "GAME.BAF" or "BIN/MENU.BIK", case-insensitive, ";1" optional). Returns the
// number of bytes read: less than `len` past the file's end, 0 on error.
size_t psx_disc_read_file(PsxDisc* d, const char* name, uint32_t offset, void* out, size_t len);

// Where a file is: its first sector and its size in bytes. 1 when found.
int psx_disc_find_file(PsxDisc* d, const char* name, uint32_t* lba, uint32_t* size);

// One whole sector, 2352 bytes with its sync and headers (sound streams keep
// data where the 2048 bytes of a file sector don't reach). 0 on an .iso,
// which doesn't have them.
int psx_disc_read_raw(PsxDisc* d, uint32_t lba, uint8_t out[2352]);

// CD audio, the music tracks that follow the data: how many sectors track
// `number` holds, 75 a second, or 0 when it isn't an audio track. They are in
// the files a .cue names, or in a .chd; a .bin opened by itself has none.
uint32_t psx_disc_audio_sectors(PsxDisc* d, int number);
// Reads `count` of them from sector `first` on, 2352 bytes each: 16-bit
// little-endian stereo at 44100. Returns how many it read.
uint32_t psx_disc_read_audio(PsxDisc* d, int number, uint32_t first, uint32_t count, uint8_t* out);

// Decodes a BS (MDEC still, version 1 or 2) frame of `w` x `h` pixels (both
// multiples of 16) into `rgba` (w*h*4 bytes, opaque). Returns 1 on success,
// 0 if the data isn't a frame of that size.
int psx_bs_decode(const uint8_t* bs, size_t len, int w, int h, uint8_t* rgba);

#ifdef __cplusplus
}
#endif

#endif
