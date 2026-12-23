// launcher_platform_sdl3.c — SDL3 implementation of the shared platform layer.

#include "launcher_platform.h"
#include "launcher_boot_timing.h"
#include "launcher_gl.h"

#include <stdio.h>
#include <stdlib.h>

static bool s_quit_sdl = true;
static bool s_hidden_window = false;

void launcher_platform_set_hidden_window(bool hidden) { s_hidden_window = hidden; }
static bool s_want_frameless = false;
void launcher_platform_request_frameless(bool on) { s_want_frameless = on; }

static void release_sdl(void) {
    if (s_quit_sdl) SDL_Quit();
    else SDL_QuitSubSystem(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_SENSOR);
}

void launcher_platform_set_quit_sdl(bool quit_sdl) {
    s_quit_sdl = quit_sdl;
}

static bool forced_usable_bounds(SDL_Rect* out) {
    const char* value = getenv("LNG_FORCE_USABLE_BOUNDS");
    if (!value || !value[0] || !out) return false;
    int w = 0, h = 0;
    if (sscanf(value, "%dx%d", &w, &h) != 2 || w <= 0 || h <= 0)
        return false;
    out->x = 0;
    out->y = 0;
    out->w = w;
    out->h = h;
    return true;
}

static void fit_initial_window_to_display(int* width, int* height) {
    if (!width || !height || *width <= 0 || *height <= 0) return;

    SDL_Rect usable = {0};
    bool have_bounds = forced_usable_bounds(&usable);
    if (!have_bounds) {
        SDL_DisplayID display = SDL_GetPrimaryDisplay();
        have_bounds = display != 0 && SDL_GetDisplayUsableBounds(display, &usable);
    }
    if (!have_bounds || usable.w <= 0 || usable.h <= 0) return;

    // Leave room for desktop panels/title bars. Normal desktop sizes keep the
    // default 1100x880 window; only cramped displays get a smaller launch size.
    const int margin = 64;
    int max_w = usable.w - margin;
    int max_h = usable.h - margin;
    if (max_w <= 0 || max_h <= 0) return;
    if (*width <= max_w && *height <= max_h) return;

    float scale_w = (float)max_w / (float)*width;
    float scale_h = (float)max_h / (float)*height;
    float scale = scale_w < scale_h ? scale_w : scale_h;
    if (scale <= 0.0f || scale >= 1.0f) return;

    const int min_w = 820;
    const int min_h = 600;
    int fitted_w = (int)((float)*width * scale);
    int fitted_h = (int)((float)*height * scale);
    if (fitted_w < min_w && max_w >= min_w) fitted_w = min_w;
    if (fitted_h < min_h && max_h >= min_h) fitted_h = min_h;
    if (fitted_w > max_w) fitted_w = max_w;
    if (fitted_h > max_h) fitted_h = max_h;
    if (fitted_w > 0) *width = fitted_w;
    if (fitted_h > 0) *height = fitted_h;
}

// Usable (work-area) bounds of the display the window is actually on, honouring
// the LNG_FORCE_USABLE_BOUNDS override the initial fit already understands.
static bool window_usable_bounds(SDL_Window* window, SDL_Rect* out) {
    SDL_DisplayID display;
    if (!out) return false;
    if (forced_usable_bounds(out)) return true;
    display = window ? SDL_GetDisplayForWindow(window) : SDL_GetPrimaryDisplay();
    if (!display || !SDL_GetDisplayUsableBounds(display, out)) return false;
    return out->w > 0 && out->h > 0;
}

#include "launcher_menu_size.h"

static bool policy_bounds(LauncherPlatform* p, SDL_Rect* usable, int* frame_w, int* frame_h);
#include "launcher_window_policy.h"

// The work area and the frame the window's own decorations take from it, for
// the size policy (launcher_window_policy.h).
static bool policy_bounds(LauncherPlatform* p, SDL_Rect* usable, int* frame_w, int* frame_h) {
    int t = 0, l = 0, b = 0, r = 0;
    if (!window_usable_bounds(p->window, usable)) return false;
    SDL_GetWindowBordersSize(p->window, &t, &l, &b, &r);
    *frame_w = l + r;
    *frame_h = t + b;
    return true;
}

// Centre the whole FRAME in the work area, never letting the caption cross the
// top edge. Called before a maximize too, so Restore lands somewhere sane.
static void place_window(SDL_Window* window, const SDL_Rect* usable, int w, int h,
                         int frame_t, int frame_l, int frame_b, int frame_r) {
    int x, y;
    SDL_SetWindowSize(window, w, h);
    x = usable->x + frame_l + (usable->w - (w + frame_l + frame_r)) / 2;
    y = usable->y + frame_t + (usable->h - (h + frame_t + frame_b)) / 2;
    if (x < usable->x + frame_l) x = usable->x + frame_l;
    if (y < usable->y + frame_t) y = usable->y + frame_t;
    SDL_SetWindowPosition(window, x, y);
}

// Size and place the window for the resolved scale, keeping every part the user
// has to grab — title bar, borders — inside the desktop's work area.
//
// The size the host asks for is LOGICAL, so where the point/pixel split is
// synthesized an 1100x880 launcher needs 1650x1320 pixels on a 150% desktop and
// 3300x2640 on a 300% one — usually more than the monitor has. Clamping those
// numbers to the work area and centring the result is not enough, and is how a
// window ends up unusable: SDL sizes and positions the CLIENT area, so the
// caption lives above y and has to be paid for here, and SDL_WINDOWPOS_CENTERED
// centres on the DISPLAY bounds rather than the work area — a window as tall as
// the work area is then pushed up by half the taskbar's height and its title bar
// leaves the top of the screen, with no grabbable edges either because it
// already spans the work area.
static void fit_window_to_display(LauncherPlatform* p, int logical_w, int logical_h) {
    SDL_Rect usable = {0};
    int frame_t = 0, frame_l = 0, frame_b = 0, frame_r = 0;
    int want_w, want_h, max_w, max_h, margin;
    float scale;

    if (!p || !p->window || logical_w <= 0 || logical_h <= 0) return;
    scale = p->input_scale > 0.0f ? p->input_scale : 1.0f;
    want_w = (int)((float)logical_w * scale);
    want_h = (int)((float)logical_h * scale);

    if (!window_usable_bounds(p->window, &usable)) {
        // No work area to reason about: honour the scale and let the window
        // manager place it, which is all this could do before any of the above.
        if (scale != 1.0f) {
            SDL_SetWindowSize(p->window, want_w, want_h);
            SDL_SetWindowPosition(p->window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
            launcher_platform_refresh_metrics(p);
        }
        return;
    }

    // Frame extents come from the live window, so they already carry the
    // display's own scale. Platforms without server-side decorations report
    // nothing and leave these at 0, where the margin alone is the slack.
    SDL_GetWindowBordersSize(p->window, &frame_t, &frame_l, &frame_b, &frame_r);
    margin = (int)(16.0f * scale);
    max_w = usable.w - frame_l - frame_r - margin * 2;
    max_h = usable.h - frame_t - frame_b - margin * 2;
    if (max_w <= 0 || max_h <= 0) {   // a work area smaller than its own chrome
        place_window(p->window, &usable, want_w, want_h,
                     frame_t, frame_l, frame_b, frame_r);
    } else if (want_w > max_w || want_h > max_h) {
        // Too big to place by hand. Maximizing is the honest version of what a
        // clamp was reaching for: the OS owns the geometry, the title bar stays
        // reachable, snapping works, and Restore gives back the size set here.
        place_window(p->window, &usable,
                     want_w < max_w ? want_w : max_w,
                     want_h < max_h ? want_h : max_h,
                     frame_t, frame_l, frame_b, frame_r);
        SDL_MaximizeWindow(p->window);
    } else {
        place_window(p->window, &usable, want_w, want_h,
                     frame_t, frame_l, frame_b, frame_r);
    }
    launcher_platform_refresh_metrics(p);
}

static void set_gl_attributes(void) {
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
}

bool launcher_platform_open_on_window(LauncherPlatform* p, SDL_Window* window) {
    if (!p || !window || !(SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO) ||
        !(SDL_GetWindowFlags(window) & SDL_WINDOW_OPENGL)) return false;
    SDL_zerop(p);
    launcher_boot_timing_mark("rui:platform_open:begin");
    p->borrowed_window = true;
    p->window = window;
    p->previous_gl_window = SDL_GL_GetCurrentWindow();
    p->previous_gl = SDL_GL_GetCurrentContext();
    const SDL_InitFlags required = SDL_INIT_GAMEPAD | SDL_INIT_SENSOR;
    const SDL_InitFlags missing = required & ~SDL_WasInit(required);
    if (missing && !SDL_InitSubSystem(missing)) {
        fprintf(stderr, "[launcher] SDL_InitSubSystem failed: %s\n", SDL_GetError());
        p->borrowed_subsystems = missing & SDL_WasInit(missing);
        launcher_platform_close(p);
        return false;
    }
    p->borrowed_subsystems = missing;
    /* The host retains process GL attributes for this borrowed window. */
    p->gl = SDL_GL_CreateContext(window);
    if (!p->gl || !SDL_GL_MakeCurrent(window, p->gl)) {
        fprintf(stderr, "[launcher] SDL GL attachment failed: %s\n", SDL_GetError());
        launcher_platform_close(p);
        return false;
    }
    SDL_GL_SetSwapInterval(1);
    launcher_platform_refresh_metrics(p);
    launcher_boot_timing_mark("rui:platform_open:window+gl_ready");
    return true;
}

bool launcher_platform_open(LauncherPlatform* p, const char* title,
                            int logical_w, int logical_h) {
    if (!p) return false;
    SDL_zerop(p);
    launcher_boot_timing_mark("rui:platform_open:begin");

    SDL_SetMainReady();   // we built with SDL_MAIN_HANDLED (real main() is entry)
    SDL_SetHint("SDL_JOYSTICK_HIDAPI_PS5", "1");
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_SENSOR)) {
        fprintf(stderr, "[launcher] SDL_Init failed: %s\n", SDL_GetError());
        return false;
    }
    {
        const int version = SDL_GetVersion();
        fprintf(stderr, "[launcher] SDL runtime %d.%d.%d (%s)\n",
                SDL_VERSIONNUM_MAJOR(version), SDL_VERSIONNUM_MINOR(version),
                SDL_VERSIONNUM_MICRO(version), SDL_GetRevision());
    }

    set_gl_attributes();

    // HIGH_PIXEL_DENSITY is the linchpin: it asks SDL for a native-resolution
    // backbuffer on fractional-scale displays (esp. Wayland) instead of a
    // logical-size buffer the compositor blurs up. RESIZABLE lets us exercise
    // the live-resize requirement.
    SDL_WindowFlags flags =
        SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    /* Automated launcher checks (LNG_SCRIPT + LNG_TEST_HIDDEN, as on SDL2)
     * must not steal the user's desktop/focus. */
    if (s_hidden_window || (getenv("LNG_SCRIPT") && getenv("LNG_TEST_HIDDEN"))) flags |= SDL_WINDOW_HIDDEN;
    // One window per request: a later window (the loading window, say) must
    // not inherit a frameless request it can't draw a title strip for.
    if (s_want_frameless) flags |= SDL_WINDOW_BORDERLESS;   // see launcher_platform_request_frameless
    s_want_frameless = false;

    int win_w = logical_w;
    int win_h = logical_h;
    fit_initial_window_to_display(&win_w, &win_h);

    p->window = SDL_CreateWindow(title ? title : "Launcher",
                                 win_w, win_h, flags);
    if (!p->window) {
        fprintf(stderr, "[launcher] SDL_CreateWindow failed: %s\n", SDL_GetError());
        release_sdl();
        return false;
    }

    p->gl = SDL_GL_CreateContext(p->window);
    if (!p->gl) {
        fprintf(stderr, "[launcher] SDL_GL_CreateContext failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(p->window);
        p->window = NULL;
        release_sdl();
        return false;
    }

    SDL_GL_MakeCurrent(p->window, p->gl);
    SDL_GL_SetSwapInterval(1);   // vsync — a launcher has no reason to spin

    launcher_platform_refresh_metrics(p);

    // The title's size policy (launcher_platform_request_window_policy): a
    // bigger opening size on a roomy display, and a floor under resizing.
    p->min_logical_w = s_policy_min_w;
    p->min_logical_h = s_policy_min_h;
    {
        const int fill = s_policy_fill;
        SDL_Rect usable = {0};
        int frame_w = 0, frame_h = 0;
        const bool have = policy_bounds(p, &usable, &frame_w, &frame_h);
        s_policy_min_w = s_policy_min_h = s_policy_fill = 0;
        lng_policy_opening_size(&logical_w, &logical_h, fill, p->min_logical_w, p->min_logical_h,
                                have ? &usable : NULL, frame_w, frame_h, p->input_scale);
        lng_policy_apply_min(p, have ? &usable : NULL, frame_w, frame_h);
    }

    // The window was created `logical_w` PIXELS wide. Where the point/pixel
    // split is synthesized (Windows, X11) that is only logical_w/scale logical
    // units — a 1100-unit layout arriving in 733 of them drops straight to the
    // narrow one-column breakpoint on a 150% desktop — so this asks for the
    // pixels the requested logical size really needs, and keeps the result
    // reachable on displays that cannot show them all.
    if (!(flags & SDL_WINDOW_HIDDEN)) fit_window_to_display(p, logical_w, logical_h);
    launcher_boot_timing_mark("rui:platform_open:window+gl_ready");
    return true;
}

void launcher_platform_set_icon(LauncherPlatform* p, const char* image_path) {
    if (!p || !p->window || !image_path || !image_path[0]) return;
    int w = 0, h = 0;
    unsigned char* pixels = launcher_image_load_rgba(image_path, &w, &h);
    if (!pixels) return;
    /* SDL copies the pixels into its own icon storage, so the decoded buffer
     * is ours to free as soon as SetWindowIcon returns. */
    SDL_Surface* surf =
        SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_RGBA32, pixels, w * 4);
    if (surf) {
        SDL_SetWindowIcon(p->window, surf);
        SDL_DestroySurface(surf);
    }
    launcher_image_free(pixels);
}

// Test hook: LNG_FORCE_SCALE=<1..4> pins the display scale, so the HiDPI path
// can be exercised end to end on a 100% display. 0 when unset or out of range.
static float forced_display_scale(void) {
    const char* fs = getenv("LNG_FORCE_SCALE");
    float v;
    if (!fs || !fs[0]) return 0.0f;
    v = (float)atof(fs);
    return (v > 1.0f && v <= 4.0f) ? v : 0.0f;
}

void launcher_platform_refresh_metrics(LauncherPlatform* p) {
    int win_w = 0, win_h = 0;
    float s, forced;
    if (!p || !p->window) return;

    SDL_GetWindowSize(p->window, &win_w, &win_h);
    SDL_GetWindowSizeInPixels(p->window, &p->pixel_w, &p->pixel_h);

    s = SDL_GetWindowDisplayScale(p->window);
    if (s <= 0.0f) s = 1.0f;
    forced = forced_display_scale();
    if (forced > 0.0f) s = forced;

    p->logical_w = win_w;
    p->logical_h = win_h;
    p->display_scale = s;
    p->input_scale = 1.0f;

    // Where SDL reports a point/pixel split of its own — macOS retina, Wayland
    // under HIGH_PIXEL_DENSITY — the window size already IS the logical size
    // and the density is carried by the pixel size. Windows and X11 report
    // both in pixels, so there is no split to read and the launcher drew at
    // 100% on a 150% desktop. Synthesize one: the layout gets pixels/scale
    // logical units and the backend renders it at pixel density, which is the
    // same shape as the Retina model rather than a second scaling scheme.
    if (s > 1.0f && win_w > 0 && p->pixel_w == win_w) {
        p->logical_w = (int)((float)p->pixel_w / s);
        p->logical_h = (int)((float)p->pixel_h / s);
    }
    lng_policy_apply_menu_size(p, win_w, win_h);
    if (p->logical_w > 0)
        p->input_scale = (float)win_w / (float)p->logical_w;
    // A move to a monitor with another scale: the floor is in window
    // coordinates, so it is set again for the new one.
    if ((p->min_logical_w > 0 || p->min_logical_h > 0) &&
        (p->input_scale > p->min_applied_scale + 0.01f || p->input_scale < p->min_applied_scale - 0.01f)) {
        SDL_Rect usable = {0};
        int frame_w = 0, frame_h = 0;
        const bool have = policy_bounds(p, &usable, &frame_w, &frame_h);
        lng_policy_apply_min(p, have ? &usable : NULL, frame_w, frame_h);
    }
}

void launcher_platform_present(LauncherPlatform* p) {
    if (p && p->window) SDL_GL_SwapWindow(p->window);
}

static void frameless_release(LauncherPlatform* p);

void launcher_platform_close(LauncherPlatform* p) {
    if (!p) return;
    frameless_release(p);
    if (p->borrowed_window) {
        if (p->previous_gl)
            SDL_GL_MakeCurrent(p->previous_gl_window, p->previous_gl);
        else if (p->gl)
            SDL_GL_MakeCurrent(p->window, NULL);
        if (p->gl) SDL_GL_DestroyContext(p->gl);
        if (p->borrowed_subsystems) SDL_QuitSubSystem(p->borrowed_subsystems);
        SDL_zerop(p);
        return;
    }
    if (p->gl)     { SDL_GL_DestroyContext(p->gl); p->gl = NULL; }
    if (p->window) { SDL_DestroyWindow(p->window); p->window = NULL; }
    /* Soft-return rematch hosts that skip SDL_Quit (s_quit_sdl=false) keep the
     * subsystem alive across launcher↔game transitions. When we do quit, hosts
     * MUST re-SDL_Init (video+audio+gamecontroller) before recreating the game
     * window — see docs/HOST_NETPLAY.md. */
    release_sdl();
}

// ---- frameless window -------------------------------------------------------
// One launcher window per process, so the drag state lives here rather than in
// LauncherPlatform (whose layout hosts may already depend on).
#define LNG_NO_DRAG_MAX 32
static struct {
    bool on;
    bool was_bordered;                // a borrowed (host) window's frame, put back on close
    float band;                       // logical units
    int count;
    float r[LNG_NO_DRAG_MAX][4];      // x0 y0 x1 y1, logical units
} s_frame;

static SDL_HitTestResult SDLCALL frameless_hit(SDL_Window* win, const SDL_Point* pt, void* data) {
    const LauncherPlatform* p = (const LauncherPlatform*)data;
    int w = 0, h = 0;
    SDL_GetWindowSize(win, &w, &h);
    const bool maxed = (SDL_GetWindowFlags(win) & SDL_WINDOW_MAXIMIZED) != 0;
    const float k = (p && p->input_scale > 0.0f) ? p->input_scale : 1.0f;
    if (!maxed) {
        const int e = (int)(6.0f * k + 0.5f);   // resize border, window coordinates
        const bool l = pt->x < e, r = pt->x >= w - e, t = pt->y < e, b = pt->y >= h - e;
        if (t && l) return SDL_HITTEST_RESIZE_TOPLEFT;
        if (t && r) return SDL_HITTEST_RESIZE_TOPRIGHT;
        if (b && l) return SDL_HITTEST_RESIZE_BOTTOMLEFT;
        if (b && r) return SDL_HITTEST_RESIZE_BOTTOMRIGHT;
        if (t) return SDL_HITTEST_RESIZE_TOP;
        if (b) return SDL_HITTEST_RESIZE_BOTTOM;
        if (l) return SDL_HITTEST_RESIZE_LEFT;
        if (r) return SDL_HITTEST_RESIZE_RIGHT;
    }
    const float x = (float)pt->x / k, y = (float)pt->y / k;
    if (y >= s_frame.band) return SDL_HITTEST_NORMAL;
    for (int i = 0; i < s_frame.count; ++i)
        if (x >= s_frame.r[i][0] && x < s_frame.r[i][2] && y >= s_frame.r[i][1] && y < s_frame.r[i][3])
            return SDL_HITTEST_NORMAL;
    return SDL_HITTEST_DRAGGABLE;
}

/* A borrowed window is the game's own: it gets its frame and normal hit
 * testing back when the launcher closes, so the game plays in the window the
 * player is used to. */
/* Windows keeps a maximized window's geometry from when it was maximized, so
 * giving a host's window its frame back while maximized would leave the client
 * area shifted. Restore, add the frame, then maximize again. Only the hand-back
 * of a borrowed window can reach this; a launcher window never changes frame. */
static bool set_bordered_keeping_max(SDL_Window* w, bool bordered) {
    const bool maxed = (SDL_GetWindowFlags(w) & SDL_WINDOW_MAXIMIZED) != 0;
    if (maxed) { SDL_RestoreWindow(w); SDL_SyncWindow(w); }
    const bool ok = SDL_SetWindowBordered(w, bordered);
    if (maxed) { SDL_MaximizeWindow(w); SDL_SyncWindow(w); }
    return ok;
}

static void frameless_release(LauncherPlatform* p) {
    if (!s_frame.on || !p || !p->window) return;
    SDL_SetWindowHitTest(p->window, NULL, NULL);
    if (s_frame.was_bordered) set_bordered_keeping_max(p->window, true);
    s_frame.on = false;
    s_frame.count = 0;
    s_frame.band = 0.0f;
}

bool launcher_platform_set_frameless(LauncherPlatform* p, bool on) {
    if (!p || !p->window) return false;
    if (!on) { frameless_release(p); return true; }
    if (s_frame.on) return true;
    const SDL_WindowFlags flags = SDL_GetWindowFlags(p->window);
    if (flags & SDL_WINDOW_FULLSCREEN) return false;   // nothing to remove
    const bool bordered = !(flags & SDL_WINDOW_BORDERLESS);
    // A launcher window is born frameless (launcher_platform_request_frameless).
    // A host's window that is already maximized keeps its frame: dropping it
    // there leaves Windows' maximized layout stale.
    if (bordered && (flags & SDL_WINDOW_MAXIMIZED)) return false;
    if (bordered && !SDL_SetWindowBordered(p->window, false)) return false;
    s_frame.was_bordered = bordered;
    if (!SDL_SetWindowHitTest(p->window, frameless_hit, p)) {
        if (bordered) SDL_SetWindowBordered(p->window, true);
        return false;
    }
    s_frame.on = true;
    s_frame.band = 0.0f;
    s_frame.count = 0;
    return true;
}

bool launcher_platform_frameless(const LauncherPlatform* p) { return p && s_frame.on; }

void launcher_platform_set_drag_band(LauncherPlatform* p, float height) {
    (void)p;
    s_frame.band = height > 0.0f ? height : 0.0f;
}

void launcher_platform_clear_no_drag(LauncherPlatform* p) { (void)p; s_frame.count = 0; }

void launcher_platform_add_no_drag(LauncherPlatform* p, float x0, float y0, float x1, float y1) {
    (void)p;
    if (s_frame.count >= LNG_NO_DRAG_MAX) return;
    float* r = s_frame.r[s_frame.count++];
    r[0] = x0; r[1] = y0; r[2] = x1; r[3] = y1;
}

void launcher_platform_minimize(LauncherPlatform* p) { if (p && p->window) SDL_MinimizeWindow(p->window); }

void launcher_platform_toggle_maximize(LauncherPlatform* p) {
    if (!p || !p->window) return;
    if (SDL_GetWindowFlags(p->window) & SDL_WINDOW_MAXIMIZED) SDL_RestoreWindow(p->window);
    else SDL_MaximizeWindow(p->window);
}

bool launcher_platform_maximized(const LauncherPlatform* p) {
    return p && p->window && (SDL_GetWindowFlags(p->window) & SDL_WINDOW_MAXIMIZED) != 0;
}
