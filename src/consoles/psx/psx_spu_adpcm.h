// psx_spu_adpcm.h: the SPU's own sound compression, 16-byte blocks of 28
// samples (psx-spx "SPU ADPCM Samples"). Shared by the sound bank readers.

#ifndef RECOMPUI_PSX_SPU_ADPCM_H
#define RECOMPUI_PSX_SPU_ADPCM_H

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

// Unpacks up to `size` bytes, stopping at the block marked as the last. The
// samples come from malloc. `loop` is the sample it repeats from, -1 when it
// ends. 0 when there is no whole block, or no memory.
static inline int psx_spu_decode(const uint8_t* p, size_t size, int16_t** pcm, int* frames, int* loop) {
    static const int k0[5] = {0, 60, 115, 98, 122}, k1[5] = {0, 0, -52, -55, -60};
    const size_t blocks = size / 16;
    *pcm = NULL;
    *frames = 0;
    *loop = -1;
    if (!blocks) return 0;
    *pcm = (int16_t*)malloc(blocks * 28 * sizeof **pcm);
    if (!*pcm) return 0;
    int h1 = 0, h2 = 0, start = 0;
    for (size_t i = 0; i < blocks; ++i, p += 16) {
        const int filter = p[0] >> 4 > 4 ? 4 : p[0] >> 4;
        const int shift = (p[0] & 15) > 12 ? 9 : p[0] & 15;
        if (p[1] & 4) start = *frames;
        for (int k = 0; k < 28; ++k) {
            const int nibble = p[2 + k / 2] >> (k & 1 ? 4 : 0) & 15;
            int s = (nibble >= 8 ? nibble - 16 : nibble) * 4096 / (1 << shift);
            s += (h1 * k0[filter] + h2 * k1[filter] + 32) >> 6;
            s = s < -32768 ? -32768 : s > 32767 ? 32767 : s;
            h2 = h1;
            h1 = s;
            (*pcm)[(*frames)++] = (int16_t)s;
        }
        if (p[1] & 1) {   // the last block: over, or back to the start mark
            if (p[1] & 2) *loop = start;
            break;
        }
    }
    return 1;
}

#endif
