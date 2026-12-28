// psx_xa.c — see psx_xa.h.
//
// References: psx-spx "CDROM XA Subheader, File, Channel, Interleave" and
// "CDROM XA Audio ADPCM Compression".

#include "psx_xa.h"

#include <stdlib.h>
#include <string.h>

int psx_xa_decode(const uint8_t* sector, unsigned coding, int history[2][2], int16_t* out) {
    static const int k0[4] = {0, 60, 115, 98}, k1[4] = {0, 0, -52, -55};
    const int stereo = (coding & 3) == 1, wide = (coding >> 4 & 3) == 1;   // 8 bits a sample, not 4
    const int units = wide ? 4 : 8, sides = stereo ? 2 : 1;
    int16_t* side_at[2] = {out, out + 1};
    for (int g = 0; g < 18; ++g, sector += 128)
        for (int u = 0; u < units; ++u) {
            const int side = stereo ? u & 1 : 0;
            const unsigned head = sector[4 + u], filter = head >> 4 & 3;
            unsigned shift = head & 15;
            if (shift > 12) shift = 9;   // as the hardware does
            int* h = history[side];
            for (int i = 0; i < 28; ++i) {
                const uint8_t* row = sector + 16 + 4 * i;
                const unsigned raw = wide ? (unsigned)row[u] << 8 : (unsigned)(row[u >> 1] >> (u & 1 ? 4 : 0) & 15) << 12;
                int v = (int)(int16_t)raw;
                v = v >= 0 ? v >> shift : -((-v - 1) >> shift) - 1;   // rounds down either way
                const int guess = h[0] * k0[filter] + h[1] * k1[filter] + 32;
                v += guess >= 0 ? guess >> 6 : -((-guess - 1) >> 6) - 1;
                v = v < -32768 ? -32768 : v > 32767 ? 32767 : v;
                h[1] = h[0];
                h[0] = v;
                *side_at[side] = (int16_t)v;
                side_at[side] += sides;
            }
        }
    return 18 * units * 28;
}

static int loud(const PsxXaSound* s, int frame) {
    for (int c = 0; c < s->channels; ++c) {
        const int v = s->samples[frame * s->channels + c];
        if (v > 600 || v < -600) return 1;
    }
    return 0;
}

// Leaves off the silence at the end, and a pop out in it: a sound made from a
// .WAV with notes after its samples plays those as a burst of noise, which
// the game never lets you hear.
static void trim_end(PsxXaSound* s) {
    int end = s->frames;
    for (int pass = 0; pass < 2; ++pass) {
        while (end > 0 && !loud(s, end - 1)) --end;
        int start = end, quiet = 0;   // back over the last burst, to a full second of silence
        for (int i = end - 1; i >= 0 && quiet < s->rate && end - start < s->rate / 4; --i) {
            if (loud(s, i)) { start = i; quiet = 0; }
            else ++quiet;
        }
        if (quiet < s->rate || start == 0) break;
        end = start;
    }
    if (end > 0 && s->frames > end + s->rate / 4) s->frames = end + s->rate / 4;
}

int psx_xa_read(PsxDisc* d, const char* name, int channel, PsxXaSound* out) {
    return psx_xa_read_sectors(d, name, channel, 0, 0, out);
}

int psx_xa_read_sectors(PsxDisc* d, const char* name, int channel, uint32_t first, uint32_t count, PsxXaSound* out) {
    if (!out) return 0;
    memset(out, 0, sizeof *out);
    uint32_t lba = 0, size = 0;
    if (channel < 0 || channel > 31 || !psx_disc_find_file(d, name, &lba, &size)) return 0;
    uint32_t sectors = size / 2048 + (size % 2048 != 0);
    if (first >= sectors) return 0;
    lba += first;
    sectors -= first;
    if (count && count < sectors) sectors = count;
    enum { MOST = 1 << 25 };   // samples; many minutes
    int history[2][2] = {{0, 0}, {0, 0}};
    int used = 0, room = 0, coding = -1;
    uint32_t last = 0, step = 1;   // sectors of one sound come at an even spacing
    uint8_t raw[2352];
    for (uint32_t i = 0; i < sectors;) {
        if (!psx_disc_read_raw(d, lba + i, raw)) break;
        const uint8_t* sub = raw + 16;   // file, channel, what it is, coding
        const int mine = raw[15] == 2 && sub[1] == channel && (sub[2] & 0x04);
        if (!mine) {
            if (step > 1) { i = last + 1; step = 1; continue; }   // not where it was due: look one by one
            ++i;
            continue;
        }
        if (coding < 0) {
            coding = sub[3];
            out->channels = (coding & 3) == 1 ? 2 : 1;
            out->rate = (coding >> 2 & 3) == 1 ? 18900 : 37800;
        } else if (step == 1) {
            step = i - last;
        }
        if (sub[3] != coding || used >= MOST) break;
        if (used + PSX_XA_SECTOR_SAMPLES > room) {
            room = room ? room * 2 : PSX_XA_SECTOR_SAMPLES * 16;
            int16_t* grown = (int16_t*)realloc(out->samples, (size_t)room * sizeof *grown);
            if (!grown) break;
            out->samples = grown;
        }
        used += psx_xa_decode(raw + 24, (unsigned)coding, history, out->samples + used);
        last = i;
        if (sub[2] & 0x80) break;   // the sound's own end
        i += step;
    }
    if (!used) { psx_xa_free(out); return 0; }
    out->frames = used / out->channels;
    trim_end(out);
    return 1;
}

int psx_cdda_read(PsxDisc* d, int number, PsxXaSound* out) {
    if (!out) return 0;
    memset(out, 0, sizeof *out);
    const uint32_t sectors = psx_disc_audio_sectors(d, number);
    if (!sectors || sectors > 75u * 60 * 20) return 0;   // 20 minutes
    enum { SIDE = 2352 / 4 };                            // samples a side in a sector
    uint8_t* raw = (uint8_t*)malloc((size_t)sectors * 2352);
    if (!raw) return 0;
    const int frames = (int)psx_disc_read_audio(d, number, 0, sectors, raw) * SIDE;
    out->channels = 2;
    out->rate = 44100;
    // Bytes to samples in place: each is written over the two it came from.
    int16_t* s = (int16_t*)(void*)raw;
    int first = frames, last = -1;
    for (int i = 0; i < frames * 2; ++i) {
        const int v = (int16_t)((unsigned)raw[2 * i] | (unsigned)raw[2 * i + 1] << 8);
        s[i] = (int16_t)v;
        if (v > 16 || v < -16) {
            if (last < 0) first = i / 2;
            last = i / 2;
        }
    }
    if (last < 0) { free(raw); return 0; }
    out->frames = last - first + 1;
    memmove(s, s + 2 * first, (size_t)out->frames * 2 * sizeof *s);
    out->samples = s;
    return 1;
}

static int is_sound(const uint8_t* raw, int channel) {
    return raw[15] == 2 && raw[17] == channel && (raw[18] & 0x04);
}

static void fade_ends(PsxXaSound* s) {
    const int in = s->rate * 15 / 1000, out = s->rate * 50 / 1000;
    for (int i = 0; i < s->frames; ++i) {
        const int left = s->frames - 1 - i;
        for (int c = 0; c < s->channels; ++c) {
            int v = s->samples[i * s->channels + c];
            if (i < in) v = v * i / in;
            if (left < out) v = v * left / out;
            s->samples[i * s->channels + c] = (int16_t)v;
        }
    }
}

int psx_xa_read_part_with(PsxXaSectorFn read, void* ctx, uint32_t lba, uint32_t sectors, int channel,
                          double from, double seconds, PsxXaSound* out) {
    if (!out) return 0;
    memset(out, 0, sizeof *out);
    if (!read || channel < 0 || channel > 31 || !(from >= 0.0 && from < 36000.0) || !(seconds > 0.0 && seconds < 600.0)) return 0;
    uint8_t raw[2352];
    uint32_t at[2];   // the sound's first two sectors give its spacing
    for (uint32_t i = 0, found = 0; found < 2; ++i) {
        if (i >= sectors || i >= 256 || !read(ctx, lba + i, raw)) return 0;
        if (is_sound(raw, channel)) at[found++] = i;
    }
    const unsigned coding = raw[19];
    const int channels = (coding & 3) == 1 ? 2 : 1, rate = (coding >> 2 & 3) == 1 ? 18900 : 37800;
    const int each = 18 * ((coding >> 4 & 3) == 1 ? 4 : 8) * 28 / channels;   // frames in a sector
    const int64_t first = (int64_t)(from * rate + 0.5), frames = (int64_t)(seconds * rate + 0.5);
    if (!frames) return 0;
    int16_t* some = (int16_t*)malloc(PSX_XA_SECTOR_SAMPLES * sizeof *some);
    out->samples = (int16_t*)malloc((size_t)frames * (size_t)channels * sizeof *out->samples);
    out->channels = channels;
    out->rate = rate;
    // Samples build on those before them. Two sectors are plenty to settle.
    int history[2][2] = {{0, 0}, {0, 0}};
    int64_t sector = first / each - 2;
    if (sector < 0) sector = 0;
    int ok = some && out->samples;
    for (; ok && sector * each < first + frames; ++sector) {
        const uint64_t i = at[0] + (uint64_t)sector * (at[1] - at[0]);
        ok = i < sectors && read(ctx, lba + (uint32_t)i, raw) && is_sound(raw, channel) && raw[19] == coding;
        if (!ok) break;
        psx_xa_decode(raw + 24, coding, history, some);
        for (int k = 0; k < each; ++k) {
            const int64_t to = sector * each + k - first;
            if (to >= 0 && to < frames) memcpy(out->samples + to * channels, some + k * channels, (size_t)channels * sizeof *some);
        }
    }
    free(some);
    if (!ok) { psx_xa_free(out); return 0; }
    out->frames = (int)frames;
    fade_ends(out);
    return 1;
}

static int disc_sector(void* disc, uint32_t lba, uint8_t sector[2352]) {
    return psx_disc_read_raw((PsxDisc*)disc, lba, sector);
}

int psx_xa_read_part(PsxDisc* d, const char* name, int channel, double from, double seconds, PsxXaSound* out) {
    uint32_t lba = 0, size = 0;
    if (!out) return 0;
    memset(out, 0, sizeof *out);
    if (!psx_disc_find_file(d, name, &lba, &size)) return 0;
    return psx_xa_read_part_with(disc_sector, d, lba, size / 2048 + (size % 2048 != 0), channel, from, seconds, out);
}

void psx_xa_free(PsxXaSound* s) {
    if (!s) return;
    free(s->samples);
    memset(s, 0, sizeof *s);
}
