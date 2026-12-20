// launcher_platform.h — shared SDL3 window + OpenGL + high-DPI plumbing.
//
// This layer is where the launcher's #1 requirement lives: crisp fractional /
// per-monitor DPI on Windows, macOS, and Linux (Wayland + X11). It is the SAME
// for both render backends. The key move (vs the old SDL2 launcher) is
// SDL_WINDOW_HIGH_PIXEL_DENSITY + treating window size (logical) and drawable
// size (physical pixels) as distinct, and tracking SDL's display scale so the
// backend can render at native resolution instead of letting the compositor
// upscale a low-res buffer (the root cause of the Wayland blur).

#ifndef LAUNCHER_NG_PLATFORM_H
#define LAUNCHER_NG_PLATFORM_H

// One switch selects the windowing backend for the whole launcher. SDL3 is used
// by current PSXRecomp hosts; SDL2 remains available to older consumers.
// Everything above this header is identical either way.
#if defined(LNG_SDL3)
  #include <SDL3/SDL.h>
  #include <SDL3/SDL_main.h>
#else
  #include <SDL.h>
#endif

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct LauncherPlatform {
    SDL_Window*   window;
    SDL_GLContext gl;
    // A composed host may lend its persistent window. Only our GL context and
    // SDL subsystems initialized for this call are released on that path.
    bool borrowed_window;
    Uint32 borrowed_subsystems;
    SDL_Window* previous_gl_window;
    SDL_GLContext previous_gl;

    // Logical (DPI-independent) UI size — what layout & hit-testing use.
    int   logical_w, logical_h;
    // Physical framebuffer size in pixels — what glViewport uses.
    int   pixel_w, pixel_h;
    // Content scale from SDL (1.0, 1.25, 1.5, 1.75, 2.0, ...). Backends multiply
    // font raster sizes and any physical dimensions by this.
    float display_scale;

    // SDL window coordinates per logical unit. 1.0 where SDL reports the
    // density through the pixel size (macOS retina, Wayland under
    // HIGH_PIXEL_DENSITY): the window size IS the logical size there. On
    // Windows and X11 window coordinates ARE pixels, so logical_w/h above is
    // synthesized as pixels/display_scale and this carries the factor that
    // mouse input — which always arrives in window coordinates — needs.
    float input_scale;

    bool  scale_changed;   // set for one frame after a DPI/monitor change
    bool  size_changed;    // set for one frame after a resize
    bool  should_quit;     // window close requested

    // Smallest size the window may be dragged to, in logical units (0 = no
    // floor beyond the system's). Set from launcher_platform_request_window_policy;
    // kept in window coordinates for the scale it was last applied at.
    int   min_logical_w, min_logical_h;
    float min_applied_scale;
} LauncherPlatform;

// Create the window (RESIZABLE + HIGH_PIXEL_DENSITY) and a GL 3.3 core context.
// Returns false if SDL/GL initialization fails (caller boots as if skipped).
bool launcher_platform_open(LauncherPlatform* p, const char* title,
                            int logical_w, int logical_h);

// Attach to a host-owned, already initialized SDL OpenGL window without
// changing its caption, size, visibility or focus. Creates our own GL context.
bool launcher_platform_open_on_window(LauncherPlatform* p, SDL_Window* window);

// Apply an image file as the window / taskbar icon. The launcher and the game
// it boots are one product to the player, so the launcher must not sit in the
// task switcher under the toolkit's default placeholder while the game beside
// it carries the real art. The HOST supplies the path — the same file its own
// runtime applies — because the icon's name and location are the host's
// convention, not something a console-neutral launcher should guess.
//
// No-op for a NULL/empty path or an image that fails to decode: an icon is
// decoration, never a reason to fail opening the launcher. Safe to call any
// time after launcher_platform_open() returns true.
void launcher_platform_set_icon(LauncherPlatform* p, const char* image_path);

// Refresh logical/pixel sizes and display scale from the live window. Called
// once per frame (and after resize / scale-change events).
void launcher_platform_refresh_metrics(LauncherPlatform* p);

// Present the current GL framebuffer.
void launcher_platform_present(LauncherPlatform* p);

// Tear down our GL context + owned window and reset GL attributes, so the game runtime's
// SDL layer starts from a clean slate afterward.
// A borrowed window is never destroyed and SDL_Quit is never called for it;
// any previous host GL context is restored after releasing the launcher's.
// By default this also calls SDL_Quit(). Hosts that already initialized SDL and
// will continue using it after the launcher (typical in-process game boot)
// should call launcher_platform_set_quit_sdl(false) first so subsystems stay up.
void launcher_platform_close(LauncherPlatform* p);

// When quit_sdl is false, launcher_platform_close destroys only the launcher
// window/GL context and leaves SDL initialized for the host. Default is true
// (standalone launcher harnesses expect a full teardown).
void launcher_platform_set_quit_sdl(bool quit_sdl);

// Frameless window (SDL3 only): no system title bar, so a launcher can draw its
// own header flush to the window's edge. The header then tells the platform
// which band of the window drags it (and double-clicks to maximize, and snaps,
// like a title bar), which rectangles inside that band are its own buttons,
// and asks for minimize / maximize / close through the calls below. The window
// edges keep resizing. Returns false where unsupported (the system bar stays).
// On a host's borrowed window (the game's own) the frame comes back when the
// launcher closes, so the game itself keeps the window it always had.
bool launcher_platform_set_frameless(LauncherPlatform* p, bool on);
// Ask for the NEXT launcher_platform_open window to be created frameless.
// Changing the frame of a window that is already shown (worst: maximized)
// leaves Windows' layout stale; a window born without one never has to change.
// The request is used up by that one window.
void launcher_platform_request_frameless(bool on);
bool launcher_platform_frameless(const LauncherPlatform* p);
// Size policy for the NEXT launcher_platform_open window; used up by it, like
// the frameless request. All zero (the default) changes nothing.
//   min_w, min_h   the smallest logical size the window can be resized to,
//                  for a layout that cannot hold together below it. Never
//                  more than the work area, and kept across monitor changes.
//   fill_percent   open bigger than the size asked for on a roomy display:
//                  grow it, keeping its shape, until it fills this share of
//                  the work area. Pass 0 to restore a size the player chose.
// The size asked for is still the starting point and is raised to the minimum.
void launcher_platform_request_window_policy(int min_w, int min_h, int fill_percent);
// Logical units from the window's top: the band that drags the window.
void launcher_platform_set_drag_band(LauncherPlatform* p, float height);
// Rectangles (logical units) inside the band that are buttons, not the bar.
// Cleared and re-added every frame by whoever draws the header.
void launcher_platform_clear_no_drag(LauncherPlatform* p);
void launcher_platform_add_no_drag(LauncherPlatform* p, float x0, float y0, float x1, float y1);
void launcher_platform_minimize(LauncherPlatform* p);
void launcher_platform_toggle_maximize(LauncherPlatform* p);
bool launcher_platform_maximized(const LauncherPlatform* p);
void launcher_platform_set_hidden_window(bool hidden);

#ifdef __cplusplus
}
#endif

#endif // LAUNCHER_NG_PLATFORM_H
