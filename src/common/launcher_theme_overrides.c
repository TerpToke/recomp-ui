#include "launcher_theme_overrides.h"

#include <ctype.h>
#include <stddef.h>
#if defined(_WIN32)
#include <windows.h>
#ifndef SPI_GETCLIENTAREAANIMATION   /* older SDK headers gate it behind Vista */
#define SPI_GETCLIENTAREAANIMATION 0x1042
#endif
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define OVERRIDE_SECTION "colors"
#define OVERRIDE_MAX_FILE_BYTES (64 * 1024)
#define OVERRIDE_WARN_PREFIX "recomp-ui: theme_game.ini: "

typedef struct {
    const char* key;
    size_t offset;
} OverrideToken;

// Order defines the bit in LauncherThemeOverrides.set_mask.
static const OverrideToken k_tokens[LAUNCHER_THEME_OVERRIDE_TOKENS] = {
    {"background", offsetof(LauncherTheme, background)},
    {"background2", offsetof(LauncherTheme, background2)},
    {"panel", offsetof(LauncherTheme, panel)},
    {"panel_hovered", offsetof(LauncherTheme, panel_hovered)},
    {"control", offsetof(LauncherTheme, control)},
    {"control_hovered", offsetof(LauncherTheme, control_hovered)},
    {"border", offsetof(LauncherTheme, border)},
    {"accent", offsetof(LauncherTheme, accent)},
    {"accent_dim", offsetof(LauncherTheme, accent_dim)},
    {"accent_text", offsetof(LauncherTheme, accent_text)},
    {"accent2", offsetof(LauncherTheme, accent2)},
    {"text", offsetof(LauncherTheme, text)},
    {"text_muted", offsetof(LauncherTheme, text_muted)},
    {"good", offsetof(LauncherTheme, good)},
    {"warn", offsetof(LauncherTheme, warn)},
    {"focus_ring", offsetof(LauncherTheme, focus_ring)},
};

static LauncherThemeOverrides g_game_overrides;
static int g_game_overrides_loaded;
static LauncherAmbient g_game_ambient = {"motes", 1.0f, 0u, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}, -1.0f, 0};
static LauncherSound g_game_sound = {"soft", 0.5f, "", 0, 0.0, 0.0};
static LauncherShell g_game_shell;
static LauncherUpdateSource g_game_update;
static LauncherMap g_game_map;
static LauncherPuzzle g_game_puzzle;
static LauncherFinds g_game_finds;
static LauncherDisc g_game_disc;
static LauncherNews g_game_news;
static LauncherSupport g_game_support;
static LauncherModPictures g_game_mod_pictures;

static void trim(const char** begin, const char** end) {
    while (*begin < *end && isspace((unsigned char)**begin)) ++*begin;
    while (*end > *begin && isspace((unsigned char)(*end)[-1])) --*end;
}

// Drops a trailing comment from a value: ';' anywhere, or '#' after whitespace.
// The value's own leading '#' (the color) is never a comment.
static void strip_inline_comment(const char* begin, const char** end) {
    for (const char* p = begin + 1; p < *end; ++p) {
        if (*p == ';' || (*p == '#' && isspace((unsigned char)p[-1]))) {
            *end = p;
            break;
        }
    }
    trim(&begin, end);
}

static int token_index(const char* key, size_t len) {
    for (int i = 0; i < LAUNCHER_THEME_OVERRIDE_TOKENS; ++i)
        if (strlen(k_tokens[i].key) == len && strncmp(k_tokens[i].key, key, len) == 0) return i;
    return -1;
}

static int hex_byte(const char* s, float* out) {
    if (!isxdigit((unsigned char)s[0]) || !isxdigit((unsigned char)s[1])) return 0;
    const char pair[3] = {s[0], s[1], 0};
    *out = (float)strtoul(pair, NULL, 16) / 255.0f;
    return 1;
}

// "#RRGGBB" or "#RRGGBBAA"; anything else is rejected.
static int parse_color(const char* v, size_t len, LngColor* out) {
    if ((len != 7 && len != 9) || v[0] != '#') return 0;
    LngColor c = lng_rgba(0, 0, 0, 1.0f);
    if (!hex_byte(v + 1, &c.r) || !hex_byte(v + 3, &c.g) || !hex_byte(v + 5, &c.b)) return 0;
    if (len == 9 && !hex_byte(v + 7, &c.a)) return 0;
    *out = c;
    return 1;
}

static int parse_entry(const char* line, const char* end, LauncherThemeOverrides* out) {
    const char* eq = memchr(line, '=', (size_t)(end - line));
    if (!eq) return 0;
    const char *kb = line, *ke = eq, *vb = eq + 1, *ve = end;
    trim(&kb, &ke);
    trim(&vb, &ve);
    strip_inline_comment(vb, &ve);
    const int index = token_index(kb, (size_t)(ke - kb));
    LngColor color;
    if (index < 0 || !parse_color(vb, (size_t)(ve - vb), &color)) {
        fprintf(stderr, OVERRIDE_WARN_PREFIX "skipped \"%.*s\"\n", (int)(end - line), line);
        return 0;
    }
    out->color[index] = color;
    out->set_mask |= 1u << index;
    return 1;
}

int launcher_theme_overrides_parse(const char* text, LauncherThemeOverrides* out) {
    memset(out, 0, sizeof *out);
    int count = 0, in_section = 0;
    for (const char* p = text; p && *p;) {
        const char* nl = strchr(p, '\n');
        const char* end = nl ? nl : p + strlen(p);
        const char *b = p, *e = end;
        trim(&b, &e);
        if (b < e && *b == '[')
            in_section = (size_t)(e - b) == strlen(OVERRIDE_SECTION) + 2 &&
                         strncmp(b + 1, OVERRIDE_SECTION, strlen(OVERRIDE_SECTION)) == 0;
        else if (b < e && *b != ';' && in_section)
            count += parse_entry(b, e, out);
        p = nl ? nl + 1 : end;
    }
    return count;
}

// ---- [ambient]
static int ambient_entry(const char* line, const char* end, LauncherAmbient* out) {
    const char* eq = memchr(line, '=', (size_t)(end - line));
    if (!eq) return 0;
    const char *kb = line, *ke = eq, *vb = eq + 1, *ve = end;
    trim(&kb, &ke);
    trim(&vb, &ve);
    strip_inline_comment(vb, &ve);
    const size_t klen = (size_t)(ke - kb), vlen = (size_t)(ve - vb);
    if (klen == 5 && strncmp(kb, "style", 5) == 0 && vlen > 0 && vlen < sizeof out->style) {
        memcpy(out->style, vb, vlen);
        out->style[vlen] = '\0';
        return 1;
    }
    if (klen == 4 && strncmp(kb, "time", 4) == 0) {
        static const struct { const char* name; float hour; } times[] = {
            {"clock", -1.0f}, {"dawn", 7.0f}, {"day", 13.0f}, {"dusk", 19.0f}, {"night", 23.0f},
        };
        for (size_t i = 0; i < sizeof times / sizeof times[0]; ++i)
            if (vlen == strlen(times[i].name) && strncmp(vb, times[i].name, vlen) == 0) {
                out->hour = times[i].hour;
                return 1;
            }
    }
    if (klen == 6 && strncmp(kb, "motion", 6) == 0) {
        if (vlen == 4 && strncmp(vb, "full", 4) == 0) { out->reduced_motion = 0; return 1; }
        if (vlen == 7 && strncmp(vb, "reduced", 7) == 0) { out->reduced_motion = 1; return 1; }
    }
    if (klen == 7 && strncmp(kb, "density", 7) == 0 && vlen > 0 && vlen < 16) {
        char num[16];
        memcpy(num, vb, vlen);
        num[vlen] = '\0';
        char* stop = NULL;
        const double d = strtod(num, &stop);
        if (stop && *stop == '\0' && d >= 0.0 && d <= 2.0) { out->density = (float)d; return 1; }
    }
    static const struct { const char* key; uint32_t bit; size_t offset; } colors[] = {
        {"mote", LAUNCHER_AMBIENT_MOTE, offsetof(LauncherAmbient, mote)},
        {"glow", LAUNCHER_AMBIENT_GLOW, offsetof(LauncherAmbient, glow)},
        {"beam", LAUNCHER_AMBIENT_BEAM, offsetof(LauncherAmbient, beam)},
    };
    for (size_t i = 0; i < sizeof colors / sizeof colors[0]; ++i) {
        LngColor c;
        if (klen == strlen(colors[i].key) && strncmp(kb, colors[i].key, klen) == 0 &&
            parse_color(vb, vlen, &c)) {
            *(LngColor*)((char*)out + colors[i].offset) = c;
            out->set_mask |= colors[i].bit;
            return 1;
        }
    }
    fprintf(stderr, OVERRIDE_WARN_PREFIX "skipped \"%.*s\"\n", (int)(end - line), line);
    return 0;
}

int launcher_ambient_parse(const char* text, LauncherAmbient* out) {
    memset(out, 0, sizeof *out);
    memcpy(out->style, "motes", 6);
    out->density = 1.0f;
    out->hour = -1.0f;
    int count = 0, in_section = 0;
    for (const char* p = text; p && *p;) {
        const char* nl = strchr(p, '\n');
        const char* end = nl ? nl : p + strlen(p);
        const char *b = p, *e = end;
        trim(&b, &e);
        if (b < e && *b == '[')
            in_section = (size_t)(e - b) == 9 && strncmp(b, "[ambient]", 9) == 0;
        else if (b < e && *b != ';' && in_section)
            count += ambient_entry(b, e, out);
        p = nl ? nl + 1 : end;
    }
    return count;
}

const LauncherAmbient* launcher_theme_game_ambient(void) { return &g_game_ambient; }

int launcher_os_reduced_motion(void) {
#if defined(_WIN32)
    static int cached = 0, calls = 0;
    if (calls++ % 120 == 0) {   // the player can flip it while we run
        BOOL animate = TRUE;
        if (SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0))
            cached = animate ? 0 : 1;
    }
    return cached;
#else
    return 0;
#endif
}

int launcher_reduced_motion(void) {
    return g_game_ambient.reduced_motion || launcher_os_reduced_motion();
}

// ---- [sound]
static int sound_entry(const char* line, const char* end, LauncherSound* out) {
    const char* eq = memchr(line, '=', (size_t)(end - line));
    if (!eq) return 0;
    const char *kb = line, *ke = eq, *vb = eq + 1, *ve = end;
    trim(&kb, &ke);
    trim(&vb, &ve);
    strip_inline_comment(vb, &ve);
    const size_t klen = (size_t)(ke - kb), vlen = (size_t)(ve - vb);
    if (klen == 7 && strncmp(kb, "palette", 7) == 0 && vlen > 0 && vlen < sizeof out->palette) {
        memcpy(out->palette, vb, vlen);
        out->palette[vlen] = '\0';
        return 1;
    }
    if (klen == 6 && strncmp(kb, "volume", 6) == 0 && vlen > 0 && vlen < 16) {
        char num[16];
        memcpy(num, vb, vlen);
        num[vlen] = '\0';
        char* stop = NULL;
        const double v = strtod(num, &stop);
        if (stop && *stop == '\0' && v >= 0.0 && v <= 1.0) { out->volume = (float)v; return 1; }
    }
    char text[128];
    if (klen == 4 && strncmp(kb, "play", 4) == 0 && vlen < sizeof text) {
        LauncherSound s = *out;
        int used = 0;
        memcpy(text, vb, vlen);
        text[vlen] = '\0';
        if (sscanf(text, "%63[^,],%d,%lf,%lf%n", s.play_file, &s.play_channel, &s.play_from, &s.play_to, &used) == 4 &&
            (size_t)used == vlen && s.play_channel >= 0 && s.play_channel < 32 && s.play_from >= 0.0 && s.play_to > s.play_from) {
            *out = s;
            return 1;
        }
    }
    fprintf(stderr, OVERRIDE_WARN_PREFIX "skipped \"%.*s\"\n", (int)(end - line), line);
    return 0;
}

int launcher_sound_parse(const char* text, LauncherSound* out) {
    memset(out, 0, sizeof *out);
    memcpy(out->palette, "soft", 5);
    out->volume = 0.5f;
    int count = 0, in_section = 0;
    for (const char* p = text; p && *p;) {
        const char* nl = strchr(p, '\n');
        const char* end = nl ? nl : p + strlen(p);
        const char *b = p, *e = end;
        trim(&b, &e);
        if (b < e && *b == '[')
            in_section = (size_t)(e - b) == 7 && strncmp(b, "[sound]", 7) == 0;
        else if (b < e && *b != ';' && in_section)
            count += sound_entry(b, e, out);
        p = nl ? nl + 1 : end;
    }
    return count;
}

const LauncherSound* launcher_theme_game_sound(void) { return &g_game_sound; }

// ---- [shell]
/* A relative path inside assets/: no drive, no leading slash, no "..". */
static int shell_path_ok(const char* v, size_t n) {
    if (n == 0 || v[0] == '/' || v[0] == '\\' || memchr(v, ':', n)) return 0;
    for (size_t i = 0; i + 1 < n; ++i)
        if (v[i] == '.' && v[i + 1] == '.') return 0;
    return 1;
}

static int shell_entry(const char* line, const char* end, LauncherShell* out) {
    const char* eq = memchr(line, '=', (size_t)(end - line));
    if (!eq) return 0;
    const char *kb = line, *ke = eq, *vb = eq + 1, *ve = end;
    trim(&kb, &ke);
    trim(&vb, &ve);
    strip_inline_comment(vb, &ve);
    const size_t klen = (size_t)(ke - kb), vlen = (size_t)(ve - vb);
    struct { const char* key; char* dst; size_t cap; int path; } keys[] = {
        {"style", out->style, sizeof out->style, 0},
        {"scene", out->scene, sizeof out->scene, 1},
        {"logo", out->logo, sizeof out->logo, 1},
        {"icon", out->icon, sizeof out->icon, 1},
        {"display_font", out->display_font, sizeof out->display_font, 1},
        {"kicker_font", out->kicker_font, sizeof out->kicker_font, 1},
        {"text_font", out->text_font, sizeof out->text_font, 1},
        {"bold_font", out->bold_font, sizeof out->bold_font, 1},
        {"heading_font", out->heading_font, sizeof out->heading_font, 1},
        {"brand", out->brand, sizeof out->brand, 0},
        {"kicker", out->kicker, sizeof out->kicker, 0},
        {"headline", out->headline, sizeof out->headline, 0},
        {"menu_title", out->menu_title, sizeof out->menu_title, 0},
        {"menu_kicker", out->menu_kicker, sizeof out->menu_kicker, 0},
        {"best_resolution", out->best_resolution, sizeof out->best_resolution, 0},
        {"frame", out->frame, sizeof out->frame, 0},
        {"window", out->window, sizeof out->window, 0},
        {"window_min", out->window_min, sizeof out->window_min, 0},
        {"window_fill", out->window_fill, sizeof out->window_fill, 0},
        {"display_mods", out->display_mods, sizeof out->display_mods, 0},
        {"general_mods", out->general_mods, sizeof out->general_mods, 0},
        {"best_mods", out->best_mods, sizeof out->best_mods, 0},
        {"hide_settings", out->hide_settings, sizeof out->hide_settings, 0},
        {"corners", out->corners, sizeof out->corners, 0},
        {"text_scale", out->text_scale, sizeof out->text_scale, 0},
        {"scene_shade", out->scene_shade, sizeof out->scene_shade, 0},
        {"logo_title", out->logo_title, sizeof out->logo_title, 0},
    };
    for (size_t i = 0; i < sizeof keys / sizeof keys[0]; ++i) {
        if (klen != strlen(keys[i].key) || strncmp(kb, keys[i].key, klen) != 0) continue;
        if (vlen == 0 || vlen >= keys[i].cap || (keys[i].path && !shell_path_ok(vb, vlen))) break;
        memcpy(keys[i].dst, vb, vlen);
        keys[i].dst[vlen] = '\0';
        return 1;
    }
    fprintf(stderr, OVERRIDE_WARN_PREFIX "skipped \"%.*s\"\n", (int)(end - line), line);
    return 0;
}

int launcher_shell_parse(const char* text, LauncherShell* out) {
    memset(out, 0, sizeof *out);
    int count = 0, in_section = 0;
    for (const char* p = text; p && *p;) {
        const char* nl = strchr(p, '\n');
        const char* end = nl ? nl : p + strlen(p);
        const char *b = p, *e = end;
        trim(&b, &e);
        if (b < e && *b == '[')
            in_section = (size_t)(e - b) == 7 && strncmp(b, "[shell]", 7) == 0;
        else if (b < e && *b != ';' && in_section)
            count += shell_entry(b, e, out);
        p = nl ? nl + 1 : end;
    }
    return count;
}

const LauncherShell* launcher_theme_game_shell(void) { return &g_game_shell; }

static int shell_list_has(const char* list, const char* package) {
    if (!package || !package[0]) return 0;
    const size_t n = strlen(package);
    for (const char* p = list; *p;) {
        const char* comma = strchr(p, ',');
        const char *b = p, *e = comma ? comma : p + strlen(p);
        trim(&b, &e);
        if ((size_t)(e - b) == n && strncmp(b, package, n) == 0) return 1;
        if (!comma) break;
        p = comma + 1;
    }
    return 0;
}

float launcher_theme_game_corners(void) {
    if (!g_game_shell.style[0] || !g_game_shell.corners[0]) return -1.0f;
    char* end = NULL;
    const float v = strtof(g_game_shell.corners, &end);
    return *end == '\0' && v >= 0.0f && v <= 32.0f ? v : -1.0f;
}

float launcher_theme_game_text_scale(void) {
    if (!g_game_shell.style[0] || !g_game_shell.text_scale[0]) return 1.0f;
    char* end = NULL;
    const float v = strtof(g_game_shell.text_scale, &end);
    return *end == '\0' && v >= 0.8f && v <= 1.25f ? v : 1.0f;
}

float launcher_theme_game_scene_shade(void) {
    if (!g_game_shell.style[0] || !g_game_shell.scene_shade[0]) return 1.0f;
    char* end = NULL;
    const float v = strtof(g_game_shell.scene_shade, &end);
    return *end == '\0' && v >= 0.2f && v <= 1.0f ? v : 1.0f;
}

int launcher_theme_game_display_mod(const char* package) {
    return shell_list_has(g_game_shell.display_mods, package);
}

int launcher_theme_game_general_mod(const char* package) {
    return shell_list_has(g_game_shell.general_mods, package);
}

int launcher_theme_game_best_mod(const char* package) {
    return shell_list_has(g_game_shell.best_mods, package);
}

int launcher_theme_game_hides_setting(const char* id) {
    return shell_list_has(g_game_shell.hide_settings, id);
}

int launcher_theme_game_logo_title(void) {
    return g_game_shell.style[0] && g_game_shell.logo[0] && strcmp(g_game_shell.logo_title, "on") == 0;
}

int launcher_theme_game_wants_frameless(void) {
    return g_game_shell.style[0] && strcmp(g_game_shell.frame, "borderless") == 0;
}

static int shell_size(const char* text, int* w, int* h) {
    int a = 0, b = 0;
    char tail = 0;
    if (!text[0] || sscanf(text, "%dx%d%c", &a, &b, &tail) != 2) return 0;
    if (a < 320 || b < 240 || a > 16384 || b > 16384) return 0;
    *w = a;
    *h = b;
    return 1;
}

int launcher_theme_game_window_policy(int* w, int* h, int* min_w, int* min_h, int* fill_percent) {
    int any = 0, f = 0;
    char tail = 0;
    if (!g_game_shell.style[0]) return 0;
    if (w && h) any |= shell_size(g_game_shell.window, w, h);
    if (min_w && min_h) any |= shell_size(g_game_shell.window_min, min_w, min_h);
    if (fill_percent && g_game_shell.window_fill[0] &&
        sscanf(g_game_shell.window_fill, "%d%c", &f, &tail) == 1 && f >= 0 && f <= 100) {
        *fill_percent = f;
        any = 1;
    }
    return any;
}

// ---- [update]
static int update_entry(const char* line, const char* end, LauncherUpdateSource* out) {
    const char* eq = memchr(line, '=', (size_t)(end - line));
    if (!eq) return 0;
    const char *kb = line, *ke = eq, *vb = eq + 1, *ve = end;
    trim(&kb, &ke);
    trim(&vb, &ve);
    strip_inline_comment(vb, &ve);
    const size_t klen = (size_t)(ke - kb), vlen = (size_t)(ve - vb);
    char* dst = NULL;
    size_t cap = 0;
    if (klen == 4 && strncmp(kb, "repo", 4) == 0) { dst = out->repo; cap = sizeof out->repo; }
    else if (klen == 5 && strncmp(kb, "asset", 5) == 0) { dst = out->asset; cap = sizeof out->asset; }
    // owner/name only: one slash, no spaces, nothing that could leave the API path.
    if (dst == out->repo) {
        int slashes = 0;
        for (size_t i = 0; i < vlen; ++i) {
            const char c = vb[i];
            if (c == '/') ++slashes;
            else if (!(isalnum((unsigned char)c) || c == '-' || c == '_' || c == '.')) { dst = NULL; break; }
        }
        if (slashes != 1) dst = NULL;
    }
    if (!dst || vlen == 0 || vlen >= cap) {
        fprintf(stderr, OVERRIDE_WARN_PREFIX "skipped \"%.*s\"\n", (int)(end - line), line);
        return 0;
    }
    memcpy(dst, vb, vlen);
    dst[vlen] = '\0';
    return 1;
}

int launcher_update_source_parse(const char* text, LauncherUpdateSource* out) {
    memset(out, 0, sizeof *out);
    int count = 0, in_section = 0;
    for (const char* p = text; p && *p;) {
        const char* nl = strchr(p, '\n');
        const char* end = nl ? nl : p + strlen(p);
        const char *b = p, *e = end;
        trim(&b, &e);
        if (b < e && *b == '[')
            in_section = (size_t)(e - b) == 8 && strncmp(b, "[update]", 8) == 0;
        else if (b < e && *b != ';' && in_section)
            count += update_entry(b, e, out);
        p = nl ? nl + 1 : end;
    }
    return count;
}

const LauncherUpdateSource* launcher_theme_game_update(void) { return &g_game_update; }

// ---- [map]
static void copy_field(char* dst, size_t cap, const char* b, const char* e) {
    trim(&b, &e);
    size_t n = (size_t)(e - b);
    if (n >= cap) n = cap - 1;
    memcpy(dst, b, n);
    dst[n] = '\0';
}

static int parse_unit(const char* b, const char* e, float* out) {
    char num[32];
    trim(&b, &e);
    const size_t n = (size_t)(e - b);
    if (n == 0 || n >= sizeof num) return 0;
    memcpy(num, b, n);
    num[n] = '\0';
    char* stop = NULL;
    const double v = strtod(num, &stop);
    if (!stop || *stop != '\0' || v < 0.0 || v > 1.0) return 0;
    *out = (float)v;
    return 1;
}

// "Name, x, y, b.b[=Part], ..." -- one stop.
static int map_stop(const char* b, const char* e, LauncherMapStop* s) {
    memset(s, 0, sizeof *s);
    const char* field[2 + 2 + LAUNCHER_MAP_FLAGS + 1];
    const char* fend[2 + 2 + LAUNCHER_MAP_FLAGS + 1];
    int n = 0;
    for (const char* p = b; n < (int)(sizeof field / sizeof field[0]);) {
        const char* c = memchr(p, ',', (size_t)(e - p));
        field[n] = p;
        fend[n] = c ? c : e;
        ++n;
        if (!c) break;
        p = c + 1;
    }
    if (n < 4 || n > 3 + LAUNCHER_MAP_FLAGS) return 0;
    copy_field(s->name, sizeof s->name, field[0], fend[0]);
    if (!s->name[0] || !parse_unit(field[1], fend[1], &s->x) || !parse_unit(field[2], fend[2], &s->y)) return 0;
    for (int i = 3; i < n; ++i) {
        const char *fb = field[i], *fe = fend[i];
        trim(&fb, &fe);
        const char* eq = memchr(fb, '=', (size_t)(fe - fb));
        const char* ve = eq ? eq : fe;
        // "byte.bit": decimal digits, a dot, one digit 0-7.
        const char* q = fb;
        unsigned byte = 0, digits = 0;
        while (q < ve && *q >= '0' && *q <= '9' && digits < 3) byte = byte * 10u + (unsigned)(*q++ - '0'), ++digits;
        const char* r = q;
        while (r < ve && (*r == ' ' || *r == '\t')) ++r;
        if (!digits || byte > 255 || r + 2 > ve || r[0] != '.' || r[1] < '0' || r[1] > '7') return 0;
        const unsigned bit = (unsigned)(r[1] - '0');
        for (r += 2; r < ve; ++r) if (*r != ' ' && *r != '\t') return 0;
        const int k = s->flag_count++;
        s->byte[k] = (unsigned char)byte;
        s->bit[k] = (unsigned char)bit;
        if (eq) copy_field(s->part[k], sizeof s->part[k], eq + 1, fe);
    }
    return 1;
}

// "123" or "0x7B": a whole number up to `max`.
static int parse_uint(const char* b, const char* e, unsigned long max, unsigned long* out) {
    char num[24];
    trim(&b, &e);
    const size_t n = (size_t)(e - b);
    if (n == 0 || n >= sizeof num || *b == '-' || *b == '+') return 0;
    memcpy(num, b, n);
    num[n] = '\0';
    char* stop = NULL;
    const unsigned long v = strtoul(num, &stop, 0);
    if (!stop || *stop != '\0' || v > max) return 0;
    *out = v;
    return 1;
}

// Splits "a, b, c" into at most `cap` fields; returns the count.
static int split_fields(const char* b, const char* e, const char** fb, const char** fe, int cap) {
    int n = 0;
    for (const char* p = b; n < cap;) {
        const char* c = memchr(p, ',', (size_t)(e - p));
        fb[n] = p;
        fe[n] = c ? c : e;
        ++n;
        if (!c) return n;
        p = c + 1;
    }
    return cap + 1;   // too many
}

// "file, offset, WxH[, x0, y0, x1, y1]" from field `at` on.
static int disc_picture(const char** fb, const char** fe, int at, int n, LauncherDiscPicture* out) {
    memset(out, 0, sizeof *out);
    if (n - at != 3 && n - at != 7) return 0;
    copy_field(out->file, sizeof out->file, fb[at], fe[at]);
    unsigned long off = 0, v = 0;
    if (!out->file[0] || !parse_uint(fb[at + 1], fe[at + 1], 0xFFFFFFFFul, &off)) return 0;
    out->offset = (unsigned)off;
    const char *sb = fb[at + 2], *se = fe[at + 2];
    trim(&sb, &se);
    const char* x = sb;
    while (x < se && *x != 'x' && *x != 'X') ++x;
    if (x == se || !parse_uint(sb, x, 4096, &v)) return 0;
    out->w = (int)v;
    if (!parse_uint(x + 1, se, 4096, &v)) return 0;
    out->h = (int)v;
    if (out->w <= 0 || out->h <= 0 || out->w % 16 || out->h % 16) return 0;
    if (n - at == 7) {
        for (int i = 0; i < 4; ++i) {
            if (!parse_uint(fb[at + 3 + i], fe[at + 3 + i], 4096, &v)) return 0;
            out->crop[i] = (int)v;
        }
        if (out->crop[0] >= out->crop[2] || out->crop[1] >= out->crop[3] || out->crop[2] > out->w || out->crop[3] > out->h)
            return 0;
    }
    return 1;
}

// "byte.bit" alone.
static int flag_field(const char* b, const char* e, unsigned char* byte, unsigned char* bit) {
    trim(&b, &e);
    const char* dot = memchr(b, '.', (size_t)(e - b));
    unsigned long v = 0;
    if (!dot || !parse_uint(b, dot, 255, &v)) return 0;
    *byte = (unsigned char)v;
    if (!parse_uint(dot + 1, e, 7, &v) || e - dot != 2) return 0;
    *bit = (unsigned char)v;
    return 1;
}

static int map_entry(const char* line, const char* end, LauncherMap* out) {
    const char* eq = memchr(line, '=', (size_t)(end - line));
    if (!eq) return 0;
    const char *kb = line, *ke = eq, *vb = eq + 1, *ve = end;
    trim(&kb, &ke);
    trim(&vb, &ve);
    strip_inline_comment(vb, &ve);
    const size_t klen = (size_t)(ke - kb), vlen = (size_t)(ve - vb);
    if (klen == 5 && strncmp(kb, "image", 5) == 0 && vlen > 0 && vlen < sizeof out->image && shell_path_ok(vb, vlen)) {
        copy_field(out->image, sizeof out->image, vb, ve);
        return 1;
    }
    if (klen == 4 && strncmp(kb, "save", 4) == 0 && vlen > 0 && vlen <= 20) {
        copy_field(out->save, sizeof out->save, vb, ve);
        return 1;
    }
    if (klen == 4 && strncmp(kb, "unit", 4) == 0 && vlen > 0 && vlen < sizeof out->unit) {
        copy_field(out->unit, sizeof out->unit, vb, ve);
        return 1;
    }
    if (klen == 6 && strncmp(kb, "offset", 6) == 0 && vlen > 0 && vlen < 16) {
        char num[16];
        memcpy(num, vb, vlen);
        num[vlen] = '\0';
        char* stop = NULL;
        const long v = strtol(num, &stop, 0);
        if (stop && *stop == '\0' && v >= 0 && v < 8192) { out->offset = (int)v; return 1; }
    }
    const char *fb[9], *fe[9];
    if (klen == 4 && strncmp(kb, "card", 4) == 0 && out->card_count < LAUNCHER_MAP_CARDS) {
        const int n = split_fields(vb, ve, fb, fe, 8);
        LauncherMapCard* c = &out->cards[out->card_count];
        if (n <= 8 && flag_field(fb[0], fe[0], &c->byte, &c->bit) && disc_picture(fb, fe, 1, n, &c->pic)) {
            ++out->card_count;
            return 1;
        }
    }
    if (klen == 10 && strncmp(kb, "disc_image", 10) == 0) {
        const int n = split_fields(vb, ve, fb, fe, 7);
        if (n <= 7 && disc_picture(fb, fe, 0, n, &out->disc_image)) { out->has_disc_image = 1; return 1; }
    }
    if (klen == 8 && strncmp(kb, "disc_pos", 8) == 0) {
        // Matched to a stop by name, so it may come before or after the stop.
        const int n = split_fields(vb, ve, fb, fe, 3);
        char name[24];
        float x = 0, y = 0;
        if (n == 3 && out->pos_count < LAUNCHER_MAP_STOPS && parse_unit(fb[1], fe[1], &x) && parse_unit(fb[2], fe[2], &y)) {
            copy_field(name, sizeof name, fb[0], fe[0]);
            if (name[0]) {
                memcpy(out->pos_name[out->pos_count], name, sizeof name);
                out->pos_x[out->pos_count] = x;
                out->pos_y[out->pos_count] = y;
                ++out->pos_count;
                return 1;
            }
        }
    }
    if (klen == 4 && strncmp(kb, "stop", 4) == 0 && out->stop_count < LAUNCHER_MAP_STOPS &&
        map_stop(vb, ve, &out->stops[out->stop_count])) {
        ++out->stop_count;
        return 1;
    }
    fprintf(stderr, OVERRIDE_WARN_PREFIX "skipped \"%.*s\"\n", (int)(end - line), line);
    return 0;
}

int launcher_map_parse(const char* text, LauncherMap* out) {
    memset(out, 0, sizeof *out);
    int count = 0, in_section = 0;
    for (const char* p = text; p && *p;) {
        const char* nl = strchr(p, '\n');
        const char* end = nl ? nl : p + strlen(p);
        const char *b = p, *e = end;
        trim(&b, &e);
        if (b < e && *b == '[')
            in_section = (size_t)(e - b) == 5 && strncmp(b, "[map]", 5) == 0;
        else if (b < e && *b != ';' && in_section)
            count += map_entry(b, e, out);
        p = nl ? nl + 1 : end;
    }
    for (int k = 0; k < out->pos_count; ++k)
        for (int i = 0; i < out->stop_count; ++i)
            if (strcmp(out->stops[i].name, out->pos_name[k]) == 0) {
                out->has_disc_pos[i] = 1;
                out->disc_x[i] = out->pos_x[k];
                out->disc_y[i] = out->pos_y[k];
            }
    return count;
}

const LauncherMap* launcher_theme_game_map(void) { return &g_game_map; }

// ---- [finds]
// Splits "a, b, c[, the rest]" into `n` fields and the rest, which may hold
// commas; NULL there when nothing follows. 0 if there are fewer fields.
static int find_fields(const char* b, const char* e, int n, const char** fb, const char** fe, const char** rest) {
    const char* p = b;
    for (int i = 0; i < n; ++i) {
        const char* c = p ? memchr(p, ',', (size_t)(e - p)) : NULL;
        if (!p || (!c && i < n - 1)) return 0;
        fb[i] = p;
        fe[i] = c ? c : e;
        p = c ? c + 1 : NULL;
    }
    *rest = p;
    return 1;
}

// "name, file, offset, size, first-last[ in place][ parts first-last[ in a row]][ textures first-last][, about]"
static int find_range(const char* b, const char* e, unsigned long most, int* first, int* last) {
    const char* dash = memchr(b, '-', (size_t)(e - b));
    unsigned long from = 0, to = 0;
    if (!parse_uint(b, dash ? dash : e, most, &from)) return 0;
    to = from;
    if (dash && (!parse_uint(dash + 1, e, most, &to) || to < from)) return 0;
    *first = (int)from;
    *last = (int)to;
    return 1;
}

// Where `word` starts in [b, e), or NULL.
static const char* find_word(const char* b, const char* e, const char* word) {
    const size_t len = strlen(word);
    for (; (size_t)(e - b) >= len; ++b)
        if (memcmp(b, word, len) == 0) return b;
    return NULL;
}

// Takes `word` off the end of [b, *e). 1 when it was there.
static int drop_end(const char* b, const char** e, const char* word) {
    const size_t len = strlen(word);
    if ((size_t)(*e - b) <= len || memcmp(*e - len, word, len) != 0) return 0;
    *e -= len;
    return 1;
}

static int find_model(const char* b, const char* e, LauncherFind* f) {
    memset(f, 0, sizeof *f);
    const char *fb[5], *fe[5], *p;
    if (!find_fields(b, e, 5, fb, fe, &p)) return 0;
    copy_field(f->name, sizeof f->name, fb[0], fe[0]);
    copy_field(f->file, sizeof f->file, fb[1], fe[1]);
    if (p) copy_field(f->about, sizeof f->about, p, e);
    unsigned long offset = 0, size = 0, item = 0, motion = 0;
    char* hash = strchr(f->file, '#');
    if (hash) {
        char* one = strchr(hash, '@');
        if (one && (!parse_uint(one + 1, one + strlen(one), 0x7FFF, &motion) || !motion)) return 0;
        if (!parse_uint(hash + 1, one ? one : hash + strlen(hash), 0xFFFF, &item) || !item) return 0;
        *hash = '\0';
    }
    if (!f->name[0] || !f->file[0] || !parse_uint(fb[2], fe[2], 0xFFFFFFFFul, &offset) ||
        !parse_uint(fb[3], fe[3], 16ul * 1024 * 1024, &size) || (size == 0 && (!hash || offset))) return 0;
    f->item = (int)(item | motion << 16);
    trim(&fb[4], &fe[4]);
    f->texture_first = f->texture_last = -1;
    static const char wear[] = " textures ";
    const char* textures = find_word(fb[4], fe[4], wear);
    if (textures) {
        if (!find_range(textures + sizeof wear - 1, fe[4], 255, &f->texture_first, &f->texture_last)) return 0;
        fe[4] = textures;
        trim(&fb[4], &fe[4]);
    }
    static const char some[] = " parts ";
    const char* parts = find_word(fb[4], fe[4], some);
    if (parts) {
        f->in_row = drop_end(parts, &fe[4], " in a row");
        if (!find_range(parts + sizeof some - 1, fe[4], 255, &f->part_first, &f->part_last) || !f->part_first) return 0;
        fe[4] = parts;
        trim(&fb[4], &fe[4]);
    }
    f->in_place = drop_end(fb[4], &fe[4], " in place");
    if (!find_range(fb[4], fe[4], 1023, &f->first, &f->last)) return 0;
    f->offset = (unsigned)offset;
    f->size = (unsigned)size;
    return 1;
}

// "name, file, channel[ at sector for sectors][, about]"; for a `sample`, its number for the channel.
static int find_sound(const char* b, const char* e, int kind, LauncherFindSound* s) {
    memset(s, 0, sizeof *s);
    s->kind = kind;
    const char *fb[3], *fe[3], *p;
    unsigned long channel = 0;
    if (!find_fields(b, e, 3, fb, fe, &p)) return 0;
    copy_field(s->name, sizeof s->name, fb[0], fe[0]);
    copy_field(s->file, sizeof s->file, fb[1], fe[1]);
    if (p) copy_field(s->about, sizeof s->about, p, e);
    static const char start[] = " at ", length[] = " for ";
    const char* at = kind == LAUNCHER_FIND_CHANNEL ? find_word(fb[2], fe[2], start) : NULL;
    if (at) {
        unsigned long from = 0, sectors = 0;
        const char* most = find_word(at, fe[2], length);
        if (!most || !parse_uint(at + sizeof start - 1, most, 0xFFFFFFul, &from) ||
            !parse_uint(most + sizeof length - 1, fe[2], 0xFFFFul, &sectors) || !sectors) return 0;
        s->from = (unsigned)from;
        s->sectors = (unsigned)sectors;
        fe[2] = at;
    }
    if (!s->name[0] || !s->file[0] || !parse_uint(fb[2], fe[2], 255, &channel)) return 0;
    s->channel = (int)channel;
    return 1;
}

// "name, number[, about]": a CD audio track.
static int find_track(const char* b, const char* e, LauncherFindSound* s) {
    memset(s, 0, sizeof *s);
    s->kind = LAUNCHER_FIND_TRACK;
    const char *fb[2], *fe[2], *p;
    unsigned long number = 0;
    if (!find_fields(b, e, 2, fb, fe, &p)) return 0;
    copy_field(s->name, sizeof s->name, fb[0], fe[0]);
    if (p) copy_field(s->about, sizeof s->about, p, e);
    if (!s->name[0] || !parse_uint(fb[1], fe[1], 99, &number) || !number) return 0;
    s->channel = (int)number;
    return 1;
}

// "name, file, tune, header, sounds[, about]", or without the tune for a kit.
// A kit's sounds and a tune's start can end in " only 1 2 3", and after that a
// tune's in " at 120".
static int find_bank(const char* b, const char* e, int kind, LauncherFindSound* s) {
    memset(s, 0, sizeof *s);
    s->kind = kind;
    const char *fb[5], *fe[5], *p;
    const int n = kind == LAUNCHER_FIND_TUNE ? 5 : 4;
    unsigned long seq = 0, vh = 0, vb = 0;
    if (!find_fields(b, e, n, fb, fe, &p)) return 0;
    copy_field(s->name, sizeof s->name, fb[0], fe[0]);
    copy_field(s->file, sizeof s->file, fb[1], fe[1]);
    if (p) copy_field(s->about, sizeof s->about, p, e);
    static const char some[] = " only ", pace[] = " at ";
    const int part = kind == LAUNCHER_FIND_KIT ? 3 : 2;
    trim(&fb[part], &fe[part]);
    const char* at = kind == LAUNCHER_FIND_TUNE ? find_word(fb[part], fe[part], pace) : NULL;
    if (at) {
        unsigned long tempo = 0;
        if (!parse_uint(at + sizeof pace - 1, fe[part], 999, &tempo) || !tempo) return 0;
        s->tempo = (int)tempo;
        fe[part] = at;
    }
    const char* only = find_word(fb[part], fe[part], some);
    if (only) {
        const char *q = only + sizeof some - 1, *end = fe[part];
        fe[part] = only;
        while (q < end) {
            const char* stop = q;
            while (stop < end && *stop != ' ') ++stop;
            unsigned long which = 0;
            if (stop > q && (!parse_uint(q, stop, kind == LAUNCHER_FIND_KIT ? 64 : 16, &which) || which == 0)) return 0;
            if (which) s->only |= 1ull << (which - 1);
            q = stop + 1;
        }
    }
    if (!s->name[0] || !s->file[0] || (n == 5 && !parse_uint(fb[2], fe[2], 0xFFFFFFFFul, &seq)) ||
        !parse_uint(fb[n - 2], fe[n - 2], 0xFFFFFFFFul, &vh) || !parse_uint(fb[n - 1], fe[n - 1], 0xFFFFFFFFul, &vb)) return 0;
    s->seq = (unsigned)seq;
    s->vh = (unsigned)vh;
    s->vb = (unsigned)vb;
    return 1;
}

// "name, file, offset, size, WxH[, about]"
static int find_picture(const char* b, const char* e, LauncherFindPicture* f) {
    memset(f, 0, sizeof *f);
    const char *fb[5], *fe[5], *p;
    unsigned long offset = 0, size = 0, w = 0, h = 0;
    if (!find_fields(b, e, 5, fb, fe, &p)) return 0;
    copy_field(f->name, sizeof f->name, fb[0], fe[0]);
    copy_field(f->file, sizeof f->file, fb[1], fe[1]);
    if (p) copy_field(f->about, sizeof f->about, p, e);
    const char* x = memchr(fb[4], 'x', (size_t)(fe[4] - fb[4]));
    if (!f->name[0] || !f->file[0] || !x || !parse_uint(fb[2], fe[2], 0xFFFFFFFFul, &offset) ||
        !parse_uint(fb[3], fe[3], 4ul * 1024 * 1024, &size) || !parse_uint(fb[4], x, 1024, &w) ||
        !parse_uint(x + 1, fe[4], 1024, &h) || !size || !w || !h || w % 16 || h % 16) return 0;
    f->offset = (unsigned)offset;
    f->size = (unsigned)size;
    f->w = (int)w;
    f->h = (int)h;
    return 1;
}

// "name, file, pictures, WxH[, about]"
static int find_screen(const char* b, const char* e, LauncherFindPicture* f) {
    memset(f, 0, sizeof *f);
    const char *fb[4], *fe[4], *p;
    unsigned long w = 0, h = 0;
    if (!find_fields(b, e, 4, fb, fe, &p)) return 0;
    trim(&fb[2], &fe[2]);
    if ((size_t)(fe[2] - fb[2]) >= sizeof f->parts) return 0;   // half a screen is no find
    copy_field(f->name, sizeof f->name, fb[0], fe[0]);
    copy_field(f->file, sizeof f->file, fb[1], fe[1]);
    copy_field(f->parts, sizeof f->parts, fb[2], fe[2]);
    if (p) copy_field(f->about, sizeof f->about, p, e);
    const char* x = memchr(fb[3], 'x', (size_t)(fe[3] - fb[3]));
    if (!f->name[0] || !f->file[0] || !f->parts[0] || !x || !parse_uint(fb[3], x, 1024, &w) ||
        !parse_uint(x + 1, fe[3], 1024, &h) || !w || !h) return 0;
    f->w = (int)w;
    f->h = (int)h;
    return 1;
}

// "title, text"; the text may hold commas.
static int find_note(const char* b, const char* e, LauncherFindNote* n) {
    memset(n, 0, sizeof *n);
    const char* c = memchr(b, ',', (size_t)(e - b));
    if (!c) return 0;
    copy_field(n->title, sizeof n->title, b, c);
    copy_field(n->text, sizeof n->text, c + 1, e);
    return n->title[0] && n->text[0];
}

// "title, file[, about]"
static int find_page(const char* b, const char* e, LauncherFindNote* n) {
    memset(n, 0, sizeof *n);
    const char *fb[2], *fe[2], *p;
    if (!find_fields(b, e, 2, fb, fe, &p)) return 0;
    copy_field(n->title, sizeof n->title, fb[0], fe[0]);
    copy_field(n->file, sizeof n->file, fb[1], fe[1]);
    if (p) copy_field(n->text, sizeof n->text, p, e);
    return n->title[0] && n->file[0];
}

// "picture, corner, side, shown"
static int find_frame(const char* b, const char* e, LauncherFinds* out) {
    const char *fb[4], *fe[4], *p;
    unsigned long corner = 0, side = 0, shown = 0;
    char file[sizeof out->frame];
    if (!find_fields(b, e, 4, fb, fe, &p) || p) return 0;
    copy_field(file, sizeof file, fb[0], fe[0]);
    if (!file[0] || !parse_uint(fb[1], fe[1], 4096, &corner) || !parse_uint(fb[2], fe[2], corner, &side) ||
        !parse_uint(fb[3], fe[3], 64, &shown) || !side || !shown) return 0;
    memcpy(out->frame, file, sizeof file);
    out->frame_corner = (int)corner;
    out->frame_side = (int)side;
    out->frame_shown = (int)shown;
    return 1;
}

static int finds_entry(const char* line, const char* end, LauncherFinds* out) {
    const char* eq = memchr(line, '=', (size_t)(end - line));
    if (!eq) return 0;
    const char *kb = line, *ke = eq, *vb = eq + 1, *ve = end;
    trim(&kb, &ke);
    trim(&vb, &ve);
    strip_inline_comment(vb, &ve);
    const size_t klen = (size_t)(ke - kb), vlen = (size_t)(ve - vb);
    struct { const char* key; char* dst; size_t cap; } keys[] = {
        {"title", out->title, sizeof out->title},
        {"kicker", out->kicker, sizeof out->kicker},
        {"about", out->about, sizeof out->about},
        {"moves_about", out->moves_about, sizeof out->moves_about},
        {"places_about", out->places_about, sizeof out->places_about},
        {"pictures_about", out->pictures_about, sizeof out->pictures_about},
        {"sounds_about", out->sounds_about, sizeof out->sounds_about},
        {"notes_about", out->notes_about, sizeof out->notes_about},
    };
    for (size_t i = 0; i < sizeof keys / sizeof keys[0]; ++i) {
        if (klen != strlen(keys[i].key) || strncmp(kb, keys[i].key, klen) != 0) continue;
        if (vlen == 0 || vlen >= keys[i].cap) break;
        copy_field(keys[i].dst, keys[i].cap, vb, ve);
        return 1;
    }
    const int sample = klen == 6 && strncmp(kb, "sample", 6) == 0;
    if ((sample || (klen == 5 && strncmp(kb, "sound", 5) == 0)) && out->sounds < LAUNCHER_FIND_SOUNDS &&
        find_sound(vb, ve, sample ? LAUNCHER_FIND_SAMPLE : LAUNCHER_FIND_CHANNEL, &out->sound[out->sounds])) {
        ++out->sounds;
        return 1;
    }
    if (klen == 5 && strncmp(kb, "track", 5) == 0 && out->sounds < LAUNCHER_FIND_SOUNDS && find_track(vb, ve, &out->sound[out->sounds])) {
        ++out->sounds;
        return 1;
    }
    if (klen == 6 && strncmp(kb, "screen", 6) == 0 && out->pictures < LAUNCHER_FIND_PICTURES &&
        find_screen(vb, ve, &out->picture[out->pictures])) {
        ++out->pictures;
        return 1;
    }
    if (klen == 5 && strncmp(kb, "frame", 5) == 0 && find_frame(vb, ve, out)) return 1;
    const int kind = klen == 4 && strncmp(kb, "tune", 4) == 0 ? LAUNCHER_FIND_TUNE
                     : klen == 3 && strncmp(kb, "kit", 3) == 0 ? LAUNCHER_FIND_KIT : 0;
    if (kind && out->sounds < LAUNCHER_FIND_SOUNDS && find_bank(vb, ve, kind, &out->sound[out->sounds])) {
        ++out->sounds;
        return 1;
    }
    if (klen == 7 && strncmp(kb, "picture", 7) == 0 && out->pictures < LAUNCHER_FIND_PICTURES &&
        find_picture(vb, ve, &out->picture[out->pictures])) {
        ++out->pictures;
        return 1;
    }
    if (klen == 4 && strncmp(kb, "page", 4) == 0 && out->notes < LAUNCHER_FIND_NOTES && find_page(vb, ve, &out->note[out->notes])) {
        ++out->notes;
        return 1;
    }
    if (klen == 4 && strncmp(kb, "note", 4) == 0 && out->notes < LAUNCHER_FIND_NOTES && find_note(vb, ve, &out->note[out->notes])) {
        ++out->notes;
        return 1;
    }
    const int small = klen == 4 && strncmp(kb, "more", 4) == 0;
    const int move = klen == 4 && strncmp(kb, "move", 4) == 0;
    const int place = klen == 5 && strncmp(kb, "place", 5) == 0;
    if ((small || move || place || (klen == 5 && strncmp(kb, "model", 5) == 0)) && out->count < LAUNCHER_FINDS &&
        find_model(vb, ve, &out->model[out->count])) {
        out->model[out->count].small = small || move;
        out->model[out->count++].list = move ? LAUNCHER_FIND_MOVE : place ? LAUNCHER_FIND_PLACE : LAUNCHER_FIND_MODEL;
        return 1;
    }
    fprintf(stderr, OVERRIDE_WARN_PREFIX "skipped \"%.*s\"\n", (int)(end - line), line);
    return 0;
}

int launcher_finds_parse(const char* text, LauncherFinds* out) {
    memset(out, 0, sizeof *out);
    int count = 0, in_section = 0;
    for (const char* p = text; p && *p;) {
        const char* nl = strchr(p, '\n');
        const char* end = nl ? nl : p + strlen(p);
        const char *b = p, *e = end;
        trim(&b, &e);
        if (b < e && *b == '[')
            in_section = (size_t)(e - b) == 7 && strncmp(b, "[finds]", 7) == 0;
        else if (b < e && *b != ';' && in_section)
            count += finds_entry(b, e, out);
        p = nl ? nl + 1 : end;
    }
    return count;
}

const LauncherFinds* launcher_theme_game_finds(void) { return &g_game_finds; }

// Calls entry(key, value, out) for each "key = value" line of one section;
// returns how many it took.
typedef int (*SectionEntry)(const char* kb, const char* ke, const char* vb, const char* ve, void* out);
static int parse_section(const char* text, const char* section, SectionEntry entry, void* out) {
    const size_t len = strlen(section);
    int count = 0, in_section = 0;
    for (const char* p = text; p && *p;) {
        const char* nl = strchr(p, '\n');
        const char* end = nl ? nl : p + strlen(p);
        const char *b = p, *e = end;
        trim(&b, &e);
        if (b < e && *b == '[')
            in_section = (size_t)(e - b) == len && strncmp(b, section, len) == 0;
        else if (b < e && *b != ';' && in_section) {
            const char* eq = memchr(b, '=', (size_t)(e - b));
            int ok = 0;
            if (eq) {
                const char *ke = eq, *vb = eq + 1, *ve = e;
                trim(&b, &ke);
                trim(&vb, &ve);
                strip_inline_comment(vb, &ve);
                ok = vb < ve && entry(b, ke, vb, ve, out);
            }
            if (!ok) fprintf(stderr, OVERRIDE_WARN_PREFIX "skipped \"%.*s\"\n", (int)(e - p), p);
            count += ok;
        }
        p = nl ? nl + 1 : end;
    }
    return count;
}
static int key_is(const char* b, const char* e, const char* key) {
    return (size_t)(e - b) == strlen(key) && strncmp(b, key, (size_t)(e - b)) == 0;
}

// ---- [disc]
static int disc_entry(const char* kb, const char* ke, const char* vb, const char* ve, void* to) {
    LauncherDisc* d = (LauncherDisc*)to;
    struct { const char* key; char* dst; size_t cap; } keys[] = {
        {"title", d->title, sizeof d->title}, {"kicker", d->kicker, sizeof d->kicker}, {"index", d->index, sizeof d->index},
    };
    for (size_t i = 0; i < sizeof keys / sizeof keys[0]; ++i) {
        if (!key_is(kb, ke, keys[i].key) || (size_t)(ve - vb) >= keys[i].cap) continue;
        copy_field(keys[i].dst, keys[i].cap, vb, ve);
        return 1;
    }
    return 0;
}
int launcher_disc_parse(const char* text, LauncherDisc* out) {
    memset(out, 0, sizeof *out);
    return parse_section(text, "[disc]", disc_entry, out);
}
const LauncherDisc* launcher_theme_game_disc(void) { return &g_game_disc; }

// ---- [puzzle]
// "12" or "-12", at most `most` either way.
static int parse_int(const char* b, const char* e, int most, int* out) {
    trim(&b, &e);
    const int minus = b < e && *b == '-';
    unsigned long v = 0;
    if (!parse_uint(b + minus, e, (unsigned long)most, &v)) return 0;
    *out = minus ? -(int)v : (int)v;
    return 1;
}
// "WxH"
static int parse_size(const char* b, const char* e, int* w, int* h) {
    trim(&b, &e);
    const char* x = memchr(b, 'x', (size_t)(e - b));
    unsigned long v = 0, u = 0;
    if (!x || !parse_uint(b, x, 1024, &v) || !parse_uint(x + 1, e, 1024, &u) || !v || !u) return 0;
    *w = (int)v;
    *h = (int)u;
    return 1;
}
// "x, y, WxH, palette x, palette y[, at x, at y]"
static int puzzle_cut(const char* vb, const char* ve, int placed, LauncherPuzzleCut* out) {
    const char *fb[7], *fe[7];
    LauncherPuzzleCut c;
    memset(&c, 0, sizeof c);
    if (split_fields(vb, ve, fb, fe, 7) != (placed ? 7 : 5)) return 0;
    if (!parse_int(fb[0], fe[0], 1023, &c.x) || !parse_int(fb[1], fe[1], 511, &c.y) || !parse_size(fb[2], fe[2], &c.w, &c.h) ||
        !parse_int(fb[3], fe[3], 1023, &c.clut_x) || !parse_int(fb[4], fe[4], 511, &c.clut_y)) return 0;
    if (c.x < 0 || c.y < 0 || c.clut_x < 0 || c.clut_y < 0 || c.w > 64 || c.h > 256) return 0;
    if (placed && (!parse_int(fb[5], fe[5], 512, &c.at_x) || !parse_int(fb[6], fe[6], 512, &c.at_y))) return 0;
    *out = c;
    return 1;
}
static int puzzle_entry(const char* kb, const char* ke, const char* vb, const char* ve, void* to) {
    LauncherPuzzle* p = (LauncherPuzzle*)to;
    const char *fb[5], *fe[5];
    unsigned long v[5];
    if (key_is(kb, ke, "sheet")) {
        int w = 0, h = 0;
        if (split_fields(vb, ve, fb, fe, 2) != 2 || !parse_size(fb[1], fe[1], &w, &h) || h > 512) return 0;
        const char *nb = fb[0], *ne = fe[0];
        trim(&nb, &ne);
        if (nb == ne || (size_t)(ne - nb) >= sizeof p->sheet) return 0;
        copy_field(p->sheet, sizeof p->sheet, nb, ne);
        p->sheet_w = w;
        p->sheet_h = h;
        return 1;
    }
    if (key_is(kb, ke, "board")) return puzzle_cut(vb, ve, 0, &p->board) ? (p->has_board = 1) : 0;
    if (key_is(kb, ke, "piece"))
        return p->pieces < LAUNCHER_PUZZLE_PIECES && puzzle_cut(vb, ve, 1, &p->piece[p->pieces]) ? (++p->pieces, 1) : 0;
    if (key_is(kb, ke, "slots")) {
        int first = 0, last = 0;
        if (split_fields(vb, ve, fb, fe, 5) != 5 || !parse_uint(fb[0], fe[0], 8191, &v[0]) || !find_range(fb[1], fe[1], 31, &first, &last) ||
            !parse_uint(fb[2], fe[2], 8191, &v[2]) || !parse_uint(fb[3], fe[3], 8191, &v[3]) || !v[3] || !parse_uint(fb[4], fe[4], 8191, &v[4])) return 0;
        p->has_slots = 1;
        p->slot_last = (int)v[0];
        p->slot_min = first;
        p->slot_max = last;
        p->slot_at = (int)v[2];
        p->slot_size = (int)v[3];
        p->slot_used = (int)v[4];
        return 1;
    }
    if (key_is(kb, ke, "name")) {
        int at = 0;
        if (split_fields(vb, ve, fb, fe, 2) != 2 || !parse_int(fb[0], fe[0], 8191, &at) || !parse_uint(fb[1], fe[1], 23, &v[1]) || !v[1]) return 0;
        p->name_at = at;
        p->name_len = (int)v[1];
        return 1;
    }
    if (key_is(kb, ke, "earned")) return parse_int(vb, ve, 8191, &p->earned) && p->earned >= 0;
    if (key_is(kb, ke, "placed")) return parse_int(vb, ve, 8191, &p->placed) && p->placed >= 0;
    if (key_is(kb, ke, "tip") && (size_t)(ve - vb) < sizeof p->tip) {
        copy_field(p->tip, sizeof p->tip, vb, ve);
        return 1;
    }
    if (key_is(kb, ke, "counter")) {
        if (split_fields(vb, ve, fb, fe, 5) != 5) return 0;
        for (int i = 1; i < 5; ++i) if (!parse_uint(fb[i], fe[i], i < 3 ? 8191 : i == 3 ? 64 : 9999, &v[i])) return 0;
        const char *nb = fb[0], *ne = fe[0];
        trim(&nb, &ne);
        if (nb == ne || (size_t)(ne - nb) >= sizeof p->counter || !v[3] || !v[4]) return 0;
        copy_field(p->counter, sizeof p->counter, nb, ne);
        p->found = (int)v[1];
        p->spent = (int)v[2];
        p->words = (int)v[3];
        p->price = (int)v[4];
        return 1;
    }
    if (key_is(kb, ke, "place") && p->places < LAUNCHER_PUZZLE_PLACES) {
        if (split_fields(vb, ve, fb, fe, 2) != 2) return 0;
        const char *nb = fb[0], *ne = fe[0];
        trim(&nb, &ne);
        if (nb == ne || (size_t)(ne - nb) >= sizeof p->place[0].name || !flag_field(fb[1], fe[1], &p->place[p->places].byte, &p->place[p->places].bit)) return 0;
        copy_field(p->place[p->places].name, sizeof p->place[0].name, nb, ne);
        ++p->places;
        return 1;
    }
    return 0;
}
int launcher_puzzle_parse(const char* text, LauncherPuzzle* out) {
    memset(out, 0, sizeof *out);
    out->earned = out->placed = -1;
    return parse_section(text, "[puzzle]", puzzle_entry, out);
}
const LauncherPuzzle* launcher_theme_game_puzzle(void) { return &g_game_puzzle; }

// Little-endian, `n` bytes; 0 where the save doesn't reach.
static unsigned save_uint(const unsigned char* save, size_t len, long at, int n) {
    unsigned v = 0;
    if (at < 0 || (size_t)at + (size_t)n > len) return 0;
    for (int i = n; i-- > 0;) v = v << 8 | save[at + i];
    return v;
}
static int bits_set(unsigned v) {
    int n = 0;
    for (; v; v &= v - 1) ++n;
    return n;
}
void launcher_puzzle_read(const LauncherPuzzle* p, const unsigned char* save, size_t len, LauncherPuzzleState* out) {
    memset(out, 0, sizeof *out);
    if (!save || !len || p->earned < 0) return;
    long at = 0;
    if (p->has_slots) {
        const unsigned used = save_uint(save, len, p->slot_used, 4);
        const unsigned last = save_uint(save, len, p->slot_last, 4);
        int slot = -1;
        if (last >= (unsigned)p->slot_min && last <= (unsigned)p->slot_max && used >> last & 1) slot = (int)last;
        for (int i = p->slot_min; slot < 0 && i <= p->slot_max; ++i) if (used >> i & 1) slot = i;
        if (slot < 0) return;   // a file with no game in it
        at = p->slot_at + (long)slot * p->slot_size;
        out->slot = slot;
    }
    if (at < 0 || (size_t)at >= len) return;
    out->found = 1;
    const unsigned all = p->pieces >= 32 ? ~0u : (1u << p->pieces) - 1u;
    const int wide = p->pieces > 16 ? 4 : 2;
    out->earned = save_uint(save, len, at + p->earned, wide) & all;
    out->placed = p->placed < 0 ? out->earned : save_uint(save, len, at + p->placed, wide) & all & out->earned;
    out->won = bits_set(out->earned);
    out->on_board = bits_set(out->placed);
    int gone = 0;
    for (int i = 0; i < p->words; ++i) {
        out->counter_all += bits_set(save_uint(save, len, at + p->found + 4L * i, 4));
        gone += bits_set(save_uint(save, len, at + p->spent + 4L * i, 4));
    }
    out->counter = out->counter_all > gone ? out->counter_all - gone : 0;
    for (int i = 0; i < p->places; ++i)
        if (save_uint(save, len, at + p->place[i].byte, 1) >> p->place[i].bit & 1) out->places |= 1u << i;
    size_t n = 0;
    for (int i = 0; i < p->name_len && n + 1 < sizeof out->name; ++i) {
        const unsigned c = save_uint(save, len, at + p->name_at + i, 1);
        if (!c) break;
        if (c >= 0x20 && c < 0x7F) out->name[n++] = (char)c;
    }
    while (n && out->name[n - 1] == ' ') --n;
    out->name[n] = '\0';
}

// ---- [news]
static int news_entry(const char* kb, const char* ke, const char* vb, const char* ve, void* to) {
    LauncherNews* n = (LauncherNews*)to;
    const size_t len = (size_t)(ve - vb);
    if (key_is(kb, ke, "version") && len < sizeof n->version) { copy_field(n->version, sizeof n->version, vb, ve); return 1; }
    if (key_is(kb, ke, "more") && len < sizeof n->more && len > 8 && strncmp(vb, "https://", 8) == 0) {
        copy_field(n->more, sizeof n->more, vb, ve);
        return 1;
    }
    if (key_is(kb, ke, "line") && len < sizeof n->line[0] && n->count < LAUNCHER_NEWS_LINES) {
        copy_field(n->line[n->count++], sizeof n->line[0], vb, ve);
        return 1;
    }
    return 0;
}
int launcher_news_parse(const char* text, LauncherNews* out) {
    memset(out, 0, sizeof *out);
    return parse_section(text, "[news]", news_entry, out);
}
const LauncherNews* launcher_theme_game_news(void) { return &g_game_news; }

// ---- [support]
static int support_entry(const char* kb, const char* ke, const char* vb, const char* ve, void* to) {
    LauncherSupport* s = (LauncherSupport*)to;
    const size_t len = (size_t)(ve - vb);
    if (key_is(kb, ke, "link")) {
        if (len >= sizeof s->link || len <= 8 || strncmp(vb, "https://", 8) != 0) return 0;
        for (const char* p = vb; p < ve; ++p)
            if ((unsigned char)*p <= ' ' || (unsigned char)*p >= 0x7F || strchr("\"'<>\\^`{|}", *p)) return 0;
        copy_field(s->link, sizeof s->link, vb, ve);
        return 1;
    }
    if (key_is(kb, ke, "label") && len < sizeof s->label) { copy_field(s->label, sizeof s->label, vb, ve); return 1; }
    if (key_is(kb, ke, "color") && parse_color(vb, len, &s->color)) return s->has_color = 1;
    if (key_is(kb, ke, "art") && (key_is(vb, ve, "mug") || key_is(vb, ve, "diaper"))) { s->diaper = *vb == 'd'; return 1; }
    return 0;
}
int launcher_support_parse(const char* text, LauncherSupport* out) {
    memset(out, 0, sizeof *out);
    return parse_section(text, "[support]", support_entry, out);
}
const LauncherSupport* launcher_theme_game_support(void) { return &g_game_support; }

// ---- [mods]
// "package, file, offset, size, WxH" or "package, art file"
static int mod_picture_entry(const char* kb, const char* ke, const char* vb, const char* ve, void* to) {
    LauncherModPictures* all = (LauncherModPictures*)to;
    if (!key_is(kb, ke, "picture") || all->count >= LAUNCHER_MOD_PICTURES) return 0;
    LauncherModPicture* m = &all->picture[all->count];
    memset(m, 0, sizeof *m);
    LauncherFindPicture disc;
    if (find_picture(vb, ve, &disc)) {   // the same fields, the package for a name
        m->disc = 1;
        copy_field(m->file, sizeof m->file, disc.file, disc.file + strlen(disc.file));
        m->offset = disc.offset;
        m->size = disc.size;
        m->w = disc.w;
        m->h = disc.h;
    } else {
        const char *fb[2], *fe[2], *rest;
        if (!find_fields(vb, ve, 2, fb, fe, &rest) || rest) return 0;
        trim(&fb[1], &fe[1]);
        if (fb[1] == fe[1] || (size_t)(fe[1] - fb[1]) >= sizeof m->file || !shell_path_ok(fb[1], (size_t)(fe[1] - fb[1]))) return 0;
        copy_field(m->file, sizeof m->file, fb[1], fe[1]);
    }
    const char *pb = vb, *pe = (const char*)memchr(vb, ',', (size_t)(ve - vb));
    trim(&pb, &pe);
    if (pb == pe || (size_t)(pe - pb) >= sizeof m->package) return 0;
    copy_field(m->package, sizeof m->package, pb, pe);
    ++all->count;
    return 1;
}
int launcher_mod_pictures_parse(const char* text, LauncherModPictures* out) {
    memset(out, 0, sizeof *out);
    return parse_section(text, "[mods]", mod_picture_entry, out);
}
const LauncherModPictures* launcher_theme_game_mod_pictures(void) { return &g_game_mod_pictures; }

void launcher_theme_overrides_apply(const LauncherThemeOverrides* o, LauncherTheme* t) {
    for (int i = 0; i < LAUNCHER_THEME_OVERRIDE_TOKENS; ++i)
        if (o->set_mask & (1u << i))
            *(LngColor*)((char*)t + k_tokens[i].offset) = o->color[i];
}

static char* read_small_file(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) return NULL;
    char* buf = malloc(OVERRIDE_MAX_FILE_BYTES + 1);
    const size_t n = buf ? fread(buf, 1, OVERRIDE_MAX_FILE_BYTES, f) : 0;
    fclose(f);
    if (buf) buf[n] = '\0';
    return buf;
}

int launcher_theme_load_game_overrides(const char* path) {
    char* text = path ? read_small_file(path) : NULL;
    const int count = launcher_theme_overrides_parse(text, &g_game_overrides);
    launcher_ambient_parse(text, &g_game_ambient);
    launcher_sound_parse(text, &g_game_sound);
    launcher_shell_parse(text, &g_game_shell);
    launcher_update_source_parse(text, &g_game_update);
    launcher_map_parse(text, &g_game_map);
    launcher_puzzle_parse(text, &g_game_puzzle);
    launcher_finds_parse(text, &g_game_finds);
    launcher_disc_parse(text, &g_game_disc);
    launcher_news_parse(text, &g_game_news);
    launcher_support_parse(text, &g_game_support);
    launcher_mod_pictures_parse(text, &g_game_mod_pictures);
    free(text);
    g_game_overrides_loaded = 1;
    return count;
}

const LauncherThemeOverrides* launcher_theme_game_overrides(void) { return &g_game_overrides; }

int launcher_theme_game_overrides_loaded(void) { return g_game_overrides_loaded; }

void launcher_theme_apply_game_overrides(LauncherTheme* t) {
    launcher_theme_overrides_apply(&g_game_overrides, t);
    const float corners = launcher_theme_game_corners();
    if (corners >= 0.0f) t->radius_sm = t->radius_lg = corners;
}

LauncherTheme launcher_theme_for_game(const char* theme_name) {
    LauncherTheme t = launcher_theme_by_name(theme_name);
    launcher_theme_apply_game_overrides(&t);
    return t;
}
