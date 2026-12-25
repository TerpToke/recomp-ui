// psx_str.h — movies read straight from the player's own PS1 disc.
//
// A .STR file is Sony's movie stream: every picture an MDEC frame spread over
// a few sectors, with CD-XA sound in between. The format is the console's
// library's, so this reads any title that used it as it came. Like
// psx_disc_art.h, nothing is copied, cached or written anywhere.
//
// Like CD-XA sound, it needs a .cue/.bin or a .chd.

#ifndef RECOMPUI_PSX_STR_H
#define RECOMPUI_PSX_STR_H

#include "psx_disc_art.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint32_t lba, sectors;   // where the file is
    uint32_t first;          // its first picture's number
    int w, h;
    int frames;
    double fps;              // from how the pictures are spaced on the disc
    int channel;             // of its sound, for psx_xa_read; -1 = silent
} PsxStr;

// Looks at both ends of the movie `name`. 1 on success, 0 if it isn't one.
int psx_str_open(PsxDisc* d, const char* name, PsxStr* out);

// Picture `frame`, from 0, into `rgba` (w*h*4 bytes, opaque). Reads only its
// own sectors, so any frame is as quick as the next. 1 on success.
int psx_str_frame(PsxDisc* d, const PsxStr* s, int frame, uint8_t* rgba);

#ifdef __cplusplus
}
#endif

#endif
