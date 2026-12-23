// psx_vab.c — see psx_vab.h.
//
// References: psx-spx "SPU ADPCM Samples", "SPU ADPCM Pitch", "SPU Volume and
// ADSR Generator"; the volume sums are libsnd's.

#include "psx_vab.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum {
    RATE = 44100,
    VH_FIXED = 32 + 128 * 16,        // what a header has before its tones
    TONES = 16, TONE_SIZE = 32,      // room for 16 tones a program
    BODIES = 256,
    VOICES = 24,                     // as many as the SPU has
    MOST = RATE * 60 * 5             // no tune longer than this
};

typedef struct {
    int16_t* pcm;
    int frames, loop;   // loop: where it repeats from; -1 = it ends
} Body;

typedef struct {
    int program, volume, pan, center, shift, low, high, bend;
    unsigned adsr1, adsr2;
    int body;
} Tone;

struct PsxVab {
    int volume, tones, loose;   // `loose` more follow the tones: see add_loose
    int program_volume[128], program_pan[128];
    Tone* tone;
    Body body[BODIES];
};

static unsigned r16(const uint8_t* p) { return p[0] | (unsigned)p[1] << 8; }

// ---- the bank

// The SPU's compression: 16-byte blocks of 28 samples.
static int decode_body(const uint8_t* p, size_t size, Body* b) {
    static const int k0[5] = {0, 60, 115, 98, 122}, k1[5] = {0, 0, -52, -55, -60};
    const size_t blocks = size / 16;
    b->loop = -1;
    if (!blocks) return 0;
    b->pcm = (int16_t*)malloc(blocks * 28 * sizeof *b->pcm);
    if (!b->pcm) return 0;
    int h1 = 0, h2 = 0, start = 0;
    for (size_t i = 0; i < blocks; ++i, p += 16) {
        const int filter = p[0] >> 4 > 4 ? 4 : p[0] >> 4;
        const int shift = (p[0] & 15) > 12 ? 9 : p[0] & 15;
        if (p[1] & 4) start = b->frames;
        for (int k = 0; k < 28; ++k) {
            const int nibble = p[2 + k / 2] >> (k & 1 ? 4 : 0) & 15;
            int s = (nibble >= 8 ? nibble - 16 : nibble) * 4096 / (1 << shift);
            s += (h1 * k0[filter] + h2 * k1[filter] + 32) >> 6;
            s = s < -32768 ? -32768 : s > 32767 ? 32767 : s;
            h2 = h1;
            h1 = s;
            b->pcm[b->frames++] = (int16_t)s;
        }
        if (p[1] & 1) {   // the last block: over, or back to the start mark
            if (p[1] & 2) b->loop = start;
            break;
        }
    }
    return 1;
}

static size_t header_size(const uint8_t* vh) { return VH_FIXED + (size_t)r16(vh + 18) * TONES * TONE_SIZE + BODIES * 2; }

static size_t body_size(const uint8_t* vh) {
    const uint8_t* sizes = vh + header_size(vh) - BODIES * 2;
    const int bodies = (int)r16(vh + 22);
    size_t all = 0;
    for (int i = 0; i <= bodies && i < BODIES; ++i) all += (size_t)r16(sizes + i * 2) * 8;
    return all;
}

static int is_header(const uint8_t* vh, size_t size) {
    return size >= VH_FIXED && memcmp(vh, "pBAV", 4) == 0 && r16(vh + 18) >= 1 && r16(vh + 18) <= 128;
}

// Sounds in the bank that no tone plays. Some still sit in a slot past the
// end of a program, switched off, which says how fast they ran; the rest get
// the usual half speed, 22050 Hz.
static void add_loose(PsxVab* v, const uint8_t* vh, int rows) {
    unsigned char played[BODIES] = {0};
    for (int i = 0; i < v->tones; ++i) played[v->tone[i].body] = 1;
    for (int body = 1; body < BODIES; ++body) {
        if (played[body] || !v->body[body].frames) continue;
        Tone* o = &v->tone[v->tones + v->loose++];
        o->program = v->tone[0].program;
        o->volume = 127;
        o->pan = 64;
        o->center = 72;
        o->high = 127;
        o->adsr1 = 0x80FF;   // on at once, and held
        o->body = body;
        for (int i = 0; i < rows * TONES; ++i) {
            const uint8_t* t = vh + VH_FIXED + i * TONE_SIZE;
            if ((int)r16(t + 22) != body) continue;
            o->center = t[4];
            o->shift = t[5];
            break;
        }
    }
}

PsxVab* psx_vab_parse(const uint8_t* vh, size_t vh_size, const uint8_t* vb, size_t vb_size) {
    if (!vh || !vb || !is_header(vh, vh_size) || vh_size < header_size(vh)) return NULL;
    PsxVab* v = (PsxVab*)calloc(1, sizeof *v);
    if (!v) return NULL;
    const int programs = (int)r16(vh + 18);
    v->tone = (Tone*)calloc((size_t)programs * TONES + BODIES, sizeof *v->tone);
    if (!v->tone) { free(v); return NULL; }
    v->volume = vh[24];

    const uint8_t* sizes = vh + header_size(vh) - BODIES * 2;
    size_t at = 0;
    for (int i = 0; i <= (int)r16(vh + 22) && i < BODIES; ++i) {
        const size_t size = (size_t)r16(sizes + i * 2) * 8;
        if (at + size > vb_size) break;
        if (i) decode_body(vb + at, size, &v->body[i]);   // body 0 is never one
        at += size;
    }

    // Tones are stored for the programs that have any, in order.
    int row = 0;
    for (int p = 0; p < 128 && row < programs; ++p) {
        const uint8_t* prog = vh + 32 + p * 16;
        v->program_volume[p] = prog[1];
        v->program_pan[p] = prog[4];
        if (!prog[0]) continue;
        for (int i = 0; i < prog[0] && i < TONES; ++i) {
            const uint8_t* t = vh + VH_FIXED + (row * TONES + i) * TONE_SIZE;
            const unsigned body = r16(t + 22);
            if (body < 1 || body >= BODIES || !v->body[body].frames || !t[2]) continue;
            Tone* o = &v->tone[v->tones++];
            o->program = p;
            o->volume = t[2];
            o->pan = t[3];
            o->center = t[4];
            o->shift = t[5];
            o->low = t[6];
            o->high = t[7];
            o->bend = t[13];
            o->adsr1 = r16(t + 16);
            o->adsr2 = r16(t + 18);
            o->body = (int)body;
        }
        ++row;
    }
    if (!v->tones) { psx_vab_free(v); return NULL; }
    add_loose(v, vh, programs);
    return v;
}

PsxVab* psx_vab_open(PsxDisc* d, const char* name, uint32_t vh, uint32_t vb) {
    static const size_t most = VH_FIXED + 128 * TONES * TONE_SIZE + BODIES * 2;
    uint8_t* head = (uint8_t*)malloc(most);
    PsxVab* v = NULL;
    const size_t got = head && d ? psx_disc_read_file(d, name, vh, head, most) : 0;
    if (head && is_header(head, got) && got >= header_size(head)) {
        const size_t size = body_size(head);
        uint8_t* body = (uint8_t*)malloc(size ? size : 1);
        if (body && psx_disc_read_file(d, name, vb, body, size) == size) v = psx_vab_parse(head, got, body, size);
        free(body);
    }
    free(head);
    return v;
}

void psx_vab_free(PsxVab* v) {
    if (!v) return;
    for (int i = 0; i < BODIES; ++i) free(v->body[i].pcm);
    free(v->tone);
    free(v);
}

// ---- playing it

enum { ATTACK, DECAY, SUSTAIN, RELEASE, OFF };

typedef struct {
    const Tone* tone;
    const Body* body;
    int channel, note;
    double at, step;
    float left, right;
    int phase, level, wait;
    unsigned age;
} Voice;

typedef struct {
    int program, volume, pan, expression;
    double bend;   // -1..1
} Channel;

typedef struct {
    const PsxVab* bank;
    Voice voice[VOICES];
    Channel channel[16];
    unsigned age;
    float bell[256][4];   // how much each of four samples counts, by how far between two we are
    float* mix;   // left, right
    int frames, room;
} Player;

// One 44100 Hz step of a note's rise and fall.
static void envelope(Voice* v) {
    const unsigned a = v->tone->adsr1, s = v->tone->adsr2;
    int shift, step, curved, down;
    switch (v->phase) {
    case ATTACK: curved = a >> 15 & 1; down = 0; shift = a >> 10 & 31; step = 7 - (int)(a >> 8 & 3); break;
    case DECAY: curved = 1; down = 1; shift = a >> 4 & 15; step = -8; break;
    case SUSTAIN:
        curved = s >> 15 & 1;
        down = s >> 14 & 1;
        shift = s >> 8 & 31;
        step = down ? -8 + (int)(s >> 6 & 3) : 7 - (int)(s >> 6 & 3);
        break;
    case RELEASE: curved = s >> 5 & 1; down = 1; shift = s & 31; step = -8; break;
    default: return;
    }
    if (v->wait > 0) { --v->wait; return; }
    int wait = shift > 11 ? 1 << (shift - 11) : 1;
    step *= shift < 11 ? 1 << (11 - shift) : 1;
    if (curved && !down && v->level > 0x6000) wait *= 4;
    if (curved && down) step = step * v->level / 0x8000 - (step * v->level % 0x8000 != 0);
    v->wait = wait - 1;
    v->level += step;
    v->level = v->level < 0 ? 0 : v->level > 0x7FFF ? 0x7FFF : v->level;
    if (v->phase == ATTACK && v->level == 0x7FFF) v->phase = DECAY, v->wait = 0;
    else if (v->phase == DECAY && v->level <= (int)((a & 15) + 1) * 0x800) v->phase = SUSTAIN, v->wait = 0;
    else if (v->phase == RELEASE && v->level == 0) v->phase = OFF;
}

static float body_at(const Body* b, int i) {
    if (i < 0) return 0.0f;
    if (i >= b->frames) {
        if (b->loop < 0) return 0.0f;
        i = b->loop + (i - b->loop) % (b->frames - b->loop);
    }
    return b->pcm[i];
}

// Adds `frames` of every sounding voice to the mix.
static int render(Player* p, int frames) {
    if (p->frames + frames > p->room) {
        int room = p->room ? p->room : RATE * 4;
        while (room < p->frames + frames) room *= 2;
        float* grown = (float*)realloc(p->mix, (size_t)room * 2 * sizeof *grown);
        if (!grown) return 0;
        p->mix = grown;
        p->room = room;
    }
    float* out = p->mix + (size_t)p->frames * 2;
    memset(out, 0, (size_t)frames * 2 * sizeof *out);
    for (int n = 0; n < VOICES; ++n) {
        Voice* v = &p->voice[n];
        for (int i = 0; i < frames && v->phase != OFF; ++i) {
            const int at = (int)v->at;
            const float* w = p->bell[(int)((v->at - at) * 256.0)];
            float s = 0.0f;
            for (int k = 0; k < 4; ++k) s += w[k] * body_at(v->body, at + k - 1);
            s *= (float)v->level / 32768.0f;
            out[i * 2] += s * v->left;
            out[i * 2 + 1] += s * v->right;
            envelope(v);
            v->at += v->step;
            if (v->at >= v->body->frames) {
                if (v->body->loop < 0) v->phase = OFF;
                else v->at = v->body->loop + fmod(v->at - v->body->loop, v->body->frames - v->body->loop);
            }
        }
    }
    p->frames += frames;
    return 1;
}

static int sounding(const Player* p) {
    for (int i = 0; i < VOICES; ++i)
        if (p->voice[i].phase != OFF) return 1;
    return 0;
}

static double pitch_of(const Tone* t, int note, double bend) {
    const double step = pow(2.0, (note + t->shift / 128.0 + bend * t->bend - t->center) / 12.0);
    return step > 4.0 ? 4.0 : step;   // the SPU goes no higher
}

// libsnd's sums: the volumes multiplied, the pans taken off one side at a
// time, and the result squared.
static void loudness(const PsxVab* bank, const Tone* t, int velocity, const Channel* c, Voice* v) {
    double both = velocity * c->volume / 127 * (double)c->expression / 127.0 / 127.0;
    both *= bank->volume / 127.0 * bank->program_volume[t->program] / 127.0 * t->volume / 127.0;
    double left = both, right = both;
    const int pans[3] = {t->pan, bank->program_pan[t->program], c->pan};
    for (int i = 0; i < 3; ++i) {
        if (pans[i] < 64) right *= pans[i] / 63.0;
        else left *= (127 - pans[i]) / 63.0;
    }
    v->left = (float)(left * left * 0.5);   // full volume is half of what the SPU can take
    v->right = (float)(right * right * 0.5);
}

static void note_on(Player* p, const Tone* t, int channel, int note, int velocity) {
    Voice* v = &p->voice[0];
    for (int i = 0; i < VOICES; ++i) {   // a free one, or the oldest
        Voice* o = &p->voice[i];
        if (o->phase == OFF) { v = o; break; }
        if (o->age < v->age) v = o;
    }
    memset(v, 0, sizeof *v);
    v->tone = t;
    v->body = &p->bank->body[t->body];
    v->channel = channel;
    v->note = note;
    v->step = pitch_of(t, note, p->channel[channel].bend);
    v->age = ++p->age;
    loudness(p->bank, t, velocity, &p->channel[channel], v);
}

static void note_off(Player* p, int channel, int note) {
    for (int i = 0; i < VOICES; ++i) {
        Voice* v = &p->voice[i];
        if (v->phase < RELEASE && v->channel == channel && v->note == note) v->phase = RELEASE, v->wait = 0;
    }
}

static void player_init(Player* p, const PsxVab* bank) {
    memset(p, 0, sizeof *p);
    p->bank = bank;
    for (int i = 0; i < VOICES; ++i) p->voice[i].phase = OFF;
    for (int i = 0; i < 16; ++i) {
        const Channel c = {i, 127, 64, 127, 0.0};   // libsnd starts channel n on program n
        p->channel[i] = c;
    }
    for (int i = 0; i < 256; ++i) {   // close to the table the SPU has
        float all = 0.0f;
        for (int k = 0; k < 4; ++k) {
            const float x = (float)i / 256.0f - (float)(k - 1);
            all += p->bell[i][k] = expf(-x * x / 0.64f);
        }
        for (int k = 0; k < 4; ++k) p->bell[i][k] /= all;
    }
}

// The mix as 16-bit sound: at its own level, or with its loudest moment at
// `peak`. Either way it doesn't clip.
static int finish(Player* p, float peak, PsxXaSound* out) {
    float most = 0.0f;
    const size_t count = (size_t)p->frames * 2;
    for (size_t i = 0; i < count; ++i) most = fmaxf(most, fabsf(p->mix[i]));
    if (most > 0.0f) out->samples = (int16_t*)malloc(count * sizeof *out->samples);
    if (out->samples) {
        const float scale = peak > 0.0f ? peak / most : most > 32767.0f ? 32767.0f / most : 1.0f;
        for (size_t i = 0; i < count; ++i) out->samples[i] = (int16_t)lrintf(p->mix[i] * scale);
        out->frames = p->frames;
        out->channels = 2;
        out->rate = RATE;
    }
    free(p->mix);
    return out->samples != NULL;
}

int psx_vab_sounds(const PsxVab* v) { return v ? v->tones + v->loose : 0; }

int psx_vab_sound(const PsxVab* v, int i, PsxXaSound* out) {
    if (!out) return 0;
    memset(out, 0, sizeof *out);
    if (!v || i < 0 || i >= psx_vab_sounds(v)) return 0;
    Player* p = (Player*)malloc(sizeof *p);
    if (!p) return 0;
    player_init(p, v);
    const Tone* t = &v->tone[i];
    note_on(p, t, 0, t->low > 60 ? t->low : t->high < 60 && t->high >= t->low ? t->high : 60, 127);
    const Body* b = &v->body[t->body];
    const double once = b->frames / p->voice[0].step;
    int frames = once < RATE * 20.0 ? (int)once + 1 : RATE * 20, fade = 0;
    if (b->loop >= 0) {
        fade = RATE / 4;
        if (frames < RATE + fade) frames = RATE + fade;
    }
    int ok = render(p, frames);
    for (int k = 0; ok && k < fade; ++k) {
        p->mix[(size_t)(frames - 1 - k) * 2] *= (float)k / (float)fade;
        p->mix[(size_t)(frames - 1 - k) * 2 + 1] *= (float)k / (float)fade;
    }
    if (ok) ok = finish(p, 0.0f, out);
    else free(p->mix);
    free(p);
    return ok;
}

// A .SEQ: a short header, then one MIDI track.
int psx_vab_play(const PsxVab* v, const uint8_t* seq, size_t size, unsigned channels, int pace, PsxXaSound* out) {
    if (!out) return 0;
    memset(out, 0, sizeof *out);
    if (!v || !seq || size < 16 || memcmp(seq, "pQES", 4) != 0) return 0;
    const int beat = seq[8] << 8 | seq[9];   // ticks a quarter note
    int tempo = seq[10] << 16 | seq[11] << 8 | seq[12];   // its microseconds
    if (!beat || !tempo) return 0;
    const double speed = pace > 0 ? pace * (double)tempo / 6e7 : 1.0;
    Player* p = (Player*)malloc(sizeof *p);
    if (!p) return 0;
    player_init(p, v);
    size_t at = 15;
    int status = 0, ok = 1;
    double due = 0.0;   // in frames, so rounding doesn't add up
    while (ok && at < size) {
        unsigned wait = 0;
        for (int i = 0; i < 4 && at < size; ++i) {
            wait = wait << 7 | (seq[at] & 127);
            if (!(seq[at++] & 128)) break;
        }
        due += (double)wait * tempo / beat * RATE / 1e6 / speed;
        if (!p->age) due = 0.0;   // no waiting for the first note
        if (due > MOST) break;
        if ((int)due > p->frames) ok = render(p, (int)due - p->frames);
        if (at >= size) break;
        if (seq[at] & 128) status = seq[at++];
        if (status == 0xFF) {
            if (at >= size || seq[at] == 0x2F) break;   // the end
            if (seq[at] != 0x51 || at + 4 > size) break;
            const int next = seq[at + 1] << 16 | seq[at + 2] << 8 | seq[at + 3];
            if (next) tempo = next;
            at += 4;
            continue;
        }
        const int kind = status >> 4, n = status & 15;
        const int bytes = kind == 0xC || kind == 0xD ? 1 : 2;
        if (kind < 8 || kind == 0xF || at + bytes > size) break;
        const int a = seq[at] & 127, b = bytes == 2 ? seq[at + 1] & 127 : 0;
        at += bytes;
        Channel* c = &p->channel[n];
        if (kind == 9 && b) {
            if (channels && !(channels >> n & 1)) continue;
            for (int i = 0; i < v->tones; ++i) {
                const Tone* t = &v->tone[i];
                if (t->program == c->program && a >= t->low && a <= t->high) note_on(p, t, n, a, b);
            }
        } else if (kind == 8 || kind == 9) {
            note_off(p, n, a);
        } else if (kind == 0xC) {
            c->program = a;
        } else if (kind == 0xB) {
            if (a == 7) c->volume = b;
            else if (a == 10) c->pan = b;
            else if (a == 11) c->expression = b;
        } else if (kind == 0xE) {
            c->bend = ((b << 7 | a) - 8192) / 8192.0;
            for (int i = 0; i < VOICES; ++i) {
                Voice* o = &p->voice[i];
                if (o->phase != OFF && o->channel == n) o->step = pitch_of(o->tone, o->note, c->bend);
            }
        }
    }
    // What still sounds rings out.
    for (int i = 0; i < VOICES; ++i)
        if (p->voice[i].phase < RELEASE) p->voice[i].phase = RELEASE, p->voice[i].wait = 0;
    for (int i = 0; ok && i < 40 && sounding(p); ++i) ok = render(p, RATE / 10);
    if (ok) ok = finish(p, 26000.0f, out);
    else free(p->mix);
    free(p);
    return ok;
}

int psx_vab_tune(const PsxVab* v, PsxDisc* d, const char* name, uint32_t seq, unsigned channels, int tempo, PsxXaSound* out) {
    enum { SEQ_MOST = 1 << 18 };   // its own end mark comes well before
    if (out) memset(out, 0, sizeof *out);
    uint8_t* data = d ? (uint8_t*)malloc(SEQ_MOST) : NULL;
    if (!data) return 0;
    const int ok = psx_vab_play(v, data, psx_disc_read_file(d, name, seq, data, SEQ_MOST), channels, tempo, out);
    free(data);
    return ok;
}
