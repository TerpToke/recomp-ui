// launcher_window_policy.h — the opening size and minimum size of the
// launcher's own window, shared by the SDL2 and SDL3 platform layers.
//
// Included by launcher_platform_sdl2.c and launcher_platform_sdl3.c only, after
// they have included SDL. Everything here works in window coordinates, which
// are pixels on Windows and X11 and points where SDL reports a split, so
// `scale` is LauncherPlatform.input_scale: window coordinates per logical unit.

#ifndef LAUNCHER_WINDOW_POLICY_H
#define LAUNCHER_WINDOW_POLICY_H

static int s_policy_min_w = 0, s_policy_min_h = 0, s_policy_fill = 0;

void launcher_platform_request_window_policy(int min_w, int min_h, int fill_percent) {
    s_policy_min_w = min_w > 0 ? min_w : 0;
    s_policy_min_h = min_h > 0 ? min_h : 0;
    s_policy_fill = fill_percent > 0 ? (fill_percent > 100 ? 100 : fill_percent) : 0;
}

// The opening logical size. A roomy display grows the requested size, keeping
// its shape, to `fill` percent of the work area that is left once the window's
// frame is paid for; it is never shrunk here (fit_window_to_display handles a
// display that is too small). Then the minimum is applied.
static void lng_policy_opening_size(int* logical_w, int* logical_h, int fill,
                                    int min_w, int min_h, const SDL_Rect* usable,
                                    int frame_w, int frame_h, float scale) {
    if (fill > 0 && usable && usable->w > frame_w && usable->h > frame_h &&
        scale > 0.0f && *logical_w > 0 && *logical_h > 0) {
        const float room_w = (float)(usable->w - frame_w) / scale * (float)fill / 100.0f;
        const float room_h = (float)(usable->h - frame_h) / scale * (float)fill / 100.0f;
        const float aspect = (float)*logical_w / (float)*logical_h;
        float w = room_w, h = room_w / aspect;
        if (h > room_h) { h = room_h; w = room_h * aspect; }
        if (w > (float)*logical_w) {
            *logical_w = (int)w;
            *logical_h = (int)h;
        }
    }
    if (*logical_w < min_w) *logical_w = min_w;
    if (*logical_h < min_h) *logical_h = min_h;
}

// SDL's minimum is in window coordinates, so it is set again whenever the
// scale changes (a move to another monitor), and never asks for more than the
// work area can hold, which would leave the window unable to fit at all.
static void lng_policy_apply_min(LauncherPlatform* p, const SDL_Rect* usable,
                                 int frame_w, int frame_h) {
    int w, h;
    const float scale = p->input_scale > 0.0f ? p->input_scale : 1.0f;
    if (!p->window || (p->min_logical_w <= 0 && p->min_logical_h <= 0)) return;
    w = (int)((float)p->min_logical_w * scale + 0.5f);
    h = (int)((float)p->min_logical_h * scale + 0.5f);
    if (usable && usable->w > frame_w && w > usable->w - frame_w) w = usable->w - frame_w;
    if (usable && usable->h > frame_h && h > usable->h - frame_h) h = usable->h - frame_h;
    SDL_SetWindowMinimumSize(p->window, w > 0 ? w : 0, h > 0 ? h : 0);
    p->min_applied_scale = scale;
}

// The player's Menu size (launcher_menu_size.h) on top of the display's own
// scale. A bigger layout needs more room, so it is held back where the screen
// (a borrowed window: that window) would hold less than the title's smallest
// layout. Called with logical_w/h and display_scale set for the display alone.
static void lng_policy_apply_menu_size(LauncherPlatform* p, int win_w, int win_h) {
    float size = launcher_menu_size_scale();
    const float need_w = p->min_logical_w > 0 ? (float)p->min_logical_w : 960.0f;
    const float need_h = p->min_logical_h > 0 ? (float)p->min_logical_h : 640.0f;
    float room_w = (float)p->logical_w, room_h = (float)p->logical_h;
    SDL_Rect usable = {0};
    int frame_w = 0, frame_h = 0;
    if (size <= 1.0f || win_w <= 0 || win_h <= 0 || room_w <= 0.0f || room_h <= 0.0f) return;
    if (!p->borrowed_window && policy_bounds(p, &usable, &frame_w, &frame_h)) {
        // Window coordinates to logical units, at the display's own scale. A
        // window already bigger than the work area counts as it is.
        const float fit_w = (float)(usable.w - frame_w) * (float)p->logical_w / (float)win_w;
        const float fit_h = (float)(usable.h - frame_h) * (float)p->logical_h / (float)win_h;
        if (fit_w > room_w) room_w = fit_w;
        if (fit_h > room_h) room_h = fit_h;
    }
    if (size > room_w / need_w) size = room_w / need_w;
    if (size > room_h / need_h) size = room_h / need_h;
    if (size <= 1.0f) return;
    p->logical_w = (int)((float)p->logical_w / size);
    p->logical_h = (int)((float)p->logical_h / size);
    p->display_scale *= size;
}

#endif
