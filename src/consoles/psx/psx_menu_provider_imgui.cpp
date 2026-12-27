// psx_menu_provider_imgui.cpp -- SDL input and Dear ImGui presentation for
// recomp-ui's psxrecomp menu provider (recomp_ui_psx_menu.h). The model and
// its wiring to the runtime live in psx_menu_provider.cpp.
#if defined(__has_include)
#if __has_include("psx_menu_host.h")
#define RUI_PSX_HAS_MENU_HOST 1
#endif
#endif

#if defined(RUI_PSX_HAS_MENU_HOST)
#include "psx_menu_cursor.h"
#include "psx_menu_provider_internal.h"

#include "imgui.h"
#include "imgui_impl_opengl3.h"

#if defined(LNG_SDL3)
#include <SDL3/SDL.h>
#else
#include <SDL.h>
#endif

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "common/launcher_gl.h"         // launcher_image_load_rgba
#include "common/recomp_runtime_ui_internal.h"
#include "backends/imgui/runtime_ui_skin.h"
#include "launcher_theme_overrides.h"   // the title's [sound] palette and [shell]
#define UI_SOUND_ENGINE                 // SDL is included above
#include "backends/imgui/ui_sound.h"

namespace rui_psx {
namespace {

ImGuiContext *g_ctx = nullptr;   // GL thread
bool g_gl_ready = false;
uint64_t g_last_ns = 0;

// The menu's text: the launcher's own Lato (assets/fonts next to the exe),
// rastered at the size the menu draws it in this window, so it is sharp
// rather than ImGui's pixel font scaled up. When the window changes size class
// (windowed <-> fullscreen) or the player changes Menu size, the atlas is
// rebuilt at the new size. Without the font file the menu keeps ImGui's
// built-in font, as before.
//
// A title with a launcher shell ([shell] in theme_game.ini) also gets the
// shell's typefaces, logo and scene here: runtime_ui_skin.h. The pictures go
// into the same atlas, scaled to the size they are drawn at.
constexpr float kMenuBodyPx = 15.0f;   // at a 720-line window (runtime_ui_imgui.cpp)
float g_font_px = 0.0f;                // GL thread; 0 = not built yet

float menu_font_px(const RecompRuntimeUi *ui, int w, int h) {
    return std::round(kMenuBodyPx * recomp_runtime_ui_desktop_scale((float)w, (float)h, ui->scale));
}

std::string menu_asset(const char *rel) {
    std::string dir;
#if defined(LNG_SDL3)
    if (const char *base = SDL_GetBasePath()) dir = base;   // SDL keeps this one
#else
    if (char *base = SDL_GetBasePath()) { dir = base; SDL_free(base); }
#endif
    return dir + "assets/" + rel;
}

// Files loaded for the atlas, which reads the fonts again until it is rebuilt.
std::vector<void *> g_font_files;
void free_font_files() {
    for (void *p : g_font_files) SDL_free(p);
    g_font_files.clear();
}

ImFont *add_font(const char *rel, float px, const ImWchar *ranges = nullptr) {
    if (!rel[0]) return nullptr;
    size_t size = 0;
    void *data = SDL_LoadFile(menu_asset(rel).c_str(), &size);
    if (!data) return nullptr;
    if (!size) { SDL_free(data); return nullptr; }
    g_font_files.push_back(data);
    ImFontConfig cfg;
    cfg.FontDataOwnedByAtlas = false;
    cfg.OversampleH = 2;
    cfg.OversampleV = 1;
    return ImGui::GetIO().Fonts->AddFontFromMemoryTTF(data, (int)size, px, &cfg, ranges);
}

// A picture for the atlas, averaged down to w x h: RGBA, colour weighted by
// alpha so a cut-out keeps clean edges.
struct Picture {
    int w = 0, h = 0, rect = -1;
    std::vector<unsigned char> rgba;
};
// `rel` to fit `want_h` rows (never enlarged). crop_aspect > 0 keeps only a
// centred band of that shape.
Picture load_picture(const char *rel, int want_h, float crop_aspect = 0.0f) {
    Picture out;
    int iw = 0, ih = 0;
    unsigned char *src = rel[0] ? launcher_image_load_rgba(menu_asset(rel).c_str(), &iw, &ih) : nullptr;
    if (!src) return out;
    int y0 = 0, sh = ih;
    if (crop_aspect > 0.0f && (float)iw / crop_aspect < (float)ih) {
        sh = (int)((float)iw / crop_aspect);
        y0 = (ih - sh) / 2;
    }
    out.h = want_h < sh ? want_h : sh;
    out.w = (int)((float)iw * (float)out.h / (float)sh + 0.5f);
    if (out.h < 1) out.h = 1;
    if (out.w < 1) out.w = 1;
    out.rgba.resize((size_t)out.w * out.h * 4);
    for (int y = 0; y < out.h; ++y) {
        const int sy0 = y0 + (int)((int64_t)y * sh / out.h);
        const int sy1 = std::max(sy0 + 1, y0 + (int)((int64_t)(y + 1) * sh / out.h));
        for (int x = 0; x < out.w; ++x) {
            const int sx0 = (int)((int64_t)x * iw / out.w);
            const int sx1 = std::max(sx0 + 1, (int)((int64_t)(x + 1) * iw / out.w));
            uint64_t c[3] = {0, 0, 0}, a = 0;
            for (int sy = sy0; sy < sy1; ++sy)
                for (int sx = sx0; sx < sx1; ++sx) {
                    const unsigned char *p = src + ((size_t)sy * iw + sx) * 4;
                    for (int i = 0; i < 3; ++i) c[i] += (uint64_t)p[i] * p[3];
                    a += p[3];
                }
            unsigned char *q = &out.rgba[((size_t)y * out.w + x) * 4];
            for (int i = 0; i < 3; ++i) q[i] = a ? (unsigned char)(c[i] / a) : 0;
            q[3] = (unsigned char)(a / ((uint64_t)(sy1 - sy0) * (sx1 - sx0)));
        }
    }
    launcher_image_free(src);
    out.rect = ImGui::GetIO().Fonts->AddCustomRectRegular(out.w, out.h);
    return out;
}

RecompRuntimeUiSkin::Picture place_picture(const Picture &p) {
    RecompRuntimeUiSkin::Picture at;
    ImFontAtlas *atlas = ImGui::GetIO().Fonts;
    const ImFontAtlasCustomRect *r = p.rect >= 0 ? atlas->GetCustomRectByIndex(p.rect) : nullptr;
    unsigned char *pixels = nullptr;
    int tw = 0, th = 0;
    if (!r || !r->IsPacked()) return at;
    atlas->GetTexDataAsRGBA32(&pixels, &tw, &th);
    if (!pixels) return at;
    for (int y = 0; y < p.h; ++y)
        std::memcpy(pixels + ((size_t)(r->Y + y) * tw + r->X) * 4, &p.rgba[(size_t)y * p.w * 4], (size_t)p.w * 4);
    // Half a texel in, so filtering never reaches a neighbour in the atlas.
    at.uv0 = ImVec2((r->X + 0.5f) / tw, (r->Y + 0.5f) / th);
    at.uv1 = ImVec2((r->X + p.w - 0.5f) / tw, (r->Y + p.h - 0.5f) / th);
    at.aspect = (float)p.w / (float)p.h;
    return at;
}

void build_fonts(const RecompUiPsxTitleRows *title, float px) {
    ImGuiIO &io = ImGui::GetIO();
    io.Fonts->Clear();
    free_font_files();
    const LauncherShell *shell = launcher_theme_game_shell();
    const bool skinned = std::strcmp(shell->style, "expedition") == 0;
    const float grow = launcher_theme_game_text_scale();
    ImFont *own_text = skinned && shell->text_font[0] ? add_font(shell->text_font, px * grow) : nullptr;
    if (!own_text) add_font("fonts/LatoLatin-Regular.ttf", px);
    // Then the title's own fonts (its HUD keeps the ones it asks for).
    if (title && title->hud_setup) title->hud_setup(title->context, io.Fonts);
    g_font_px = px;

    if (!skinned) {
        recomp_runtime_ui_set_skin(nullptr);
        return;
    }
    // The HUD may have added nothing; the atlas must still start with a font.
    if (io.Fonts->Fonts.empty()) io.Fonts->AddFontDefault();
    const float scale = px / kMenuBodyPx;
    static const ImWchar kRanges[] = {0x0020, 0x00FF, 0x2010, 0x2027, 0};
    RecompRuntimeUiSkin skin;
    skin.title = add_font(shell->display_font, std::round(skin.kTitlePx * scale), kRanges);
    skin.kicker = add_font(shell->kicker_font, std::round(skin.kKickerPx * scale), kRanges);
    ImFont *own_bold = shell->bold_font[0] ? add_font(shell->bold_font, std::round(skin.kBoldPx * scale) * grow, kRanges) : nullptr;
    skin.bold = own_bold;
    if (!skin.bold) skin.bold = add_font("fonts/LatoLatin-Bold.ttf", std::round(skin.kBoldPx * scale), kRanges);
    skin.heading = shell->menu_title[0] ? shell->menu_title : nullptr;
    skin.kicker_text = shell->menu_kicker[0] ? shell->menu_kicker : nullptr;
    const Picture logo = load_picture(shell->logo, (int)(skin.kLogoH * scale + 0.5f));
    const Picture scene = load_picture(shell->scene, 200, 5.0f);   // only ever seen faintly
    io.Fonts->Build();
    // [shell] text_scale: larger letters in the lines the layout expects.
    for (ImFont *f : {own_text, own_bold}) {
        if (!f || grow == 1.0f) continue;
        const float line = f->FontSize / grow, up = (f->FontSize - line) * 0.5f;
        for (ImFontGlyph &g : f->Glyphs) { g.Y0 -= up; g.Y1 -= up; }
        f->FontSize = line;
    }
    skin.logo = place_picture(logo);
    skin.scene = place_picture(scene);
    recomp_runtime_ui_set_skin(&skin);
}
unsigned g_pad_held = 0;         // main thread

// Mouse, while the menu is open. Events arrive on the main thread and are
// replayed into ImGui on the GL thread (under lock()). Positions are stored
// as fractions of the window, so HiDPI drawables map correctly. The pointer
// only counts while it is being used: any keyboard or controller navigation
// parks it, so a resting cursor's hover never pulls the selection back from
// the arrow keys.
struct MouseEvent { enum Kind { POS, BUTTON, WHEEL, PARK } kind; float x, y; int button; bool down; };
std::vector<MouseEvent> g_mouse_events;  // lock()
bool g_mouse_active = false;             // lock()

void mouse_park() {
    if (g_mouse_active) g_mouse_events.push_back({MouseEvent::PARK, 0, 0, 0, false});
    g_mouse_active = false;
}

#if defined(LNG_SDL3)
constexpr unsigned kBack = 1u << SDL_GAMEPAD_BUTTON_BACK;
constexpr unsigned kL3 = 1u << SDL_GAMEPAD_BUTTON_LEFT_STICK;
#endif

int key_input(int key) {
    switch (key) {
    case SDLK_UP: return RECOMP_RUNTIME_UI_INPUT_UP;
    case SDLK_DOWN: return RECOMP_RUNTIME_UI_INPUT_DOWN;
    case SDLK_LEFT: return RECOMP_RUNTIME_UI_INPUT_LEFT;
    case SDLK_RIGHT: return RECOMP_RUNTIME_UI_INPUT_RIGHT;
    case SDLK_RETURN: case SDLK_SPACE: case SDLK_KP_ENTER: return RECOMP_RUNTIME_UI_INPUT_ACCEPT;
    case SDLK_ESCAPE: case SDLK_BACKSPACE: return RECOMP_RUNTIME_UI_INPUT_BACK;
#if defined(LNG_SDL3)
    // WASD as arrows: compact keyboards put the arrows behind Fn.
    case SDLK_W: return RECOMP_RUNTIME_UI_INPUT_UP;
    case SDLK_S: return RECOMP_RUNTIME_UI_INPUT_DOWN;
    case SDLK_A: return RECOMP_RUNTIME_UI_INPUT_LEFT;
    case SDLK_D: return RECOMP_RUNTIME_UI_INPUT_RIGHT;
#endif
    default: return -1;
    }
}

#if defined(LNG_SDL3)
// psx_menu_cursor.h has the rule. Main thread (SDL events), lock() held.
MenuCursor g_cursor;
void sync_cursor(bool open) {
    if (!open && !g_cursor.shown_by_menu) return;
    switch (g_cursor.step(open, SDL_CursorVisible(), open || host_fullscreen())) {
    case CursorStep::Show: SDL_ShowCursor(); break;
    case CursorStep::Hide: SDL_HideCursor(); break;
    case CursorStep::None: break;
    }
}
#endif

int sdl_event_locked(const SDL_Event &e, RecompRuntimeUi *ui, bool open);

}  // namespace

int sdl_event(const void *p) {
    if (!p) return 0;
    const SDL_Event &e = *static_cast<const SDL_Event *>(p);
    std::lock_guard<std::mutex> lk(lock());
    RecompRuntimeUi *ui = model();
    if (!ui) return 0;
    const int handled = sdl_event_locked(e, ui, recomp_runtime_ui_is_open(ui) != 0);
#if defined(LNG_SDL3)
    // After the event: it may have opened or closed the menu.
    sync_cursor(recomp_runtime_ui_is_open(ui) != 0);
#endif
    return handled;
}

namespace {
int sdl_event_locked(const SDL_Event &e, RecompRuntimeUi *ui, bool open) {
#if defined(LNG_SDL3)
    if (e.type == SDL_EVENT_KEY_DOWN) {
        const SDL_Keycode k = e.key.key;
        const bool ctrl = (e.key.mod & SDL_KMOD_CTRL) != 0;
        if (!e.key.repeat && (k == SDLK_F10 || (ctrl && k == SDLK_L))) {
            input(RECOMP_RUNTIME_UI_INPUT_TOGGLE);
            return 1;
        }
        if (!open) return 0;
        // (WASD is safe here: this provider forwards no typed text to ImGui,
        // so the menu has no text field for the letters to land in.)
        const int in = key_input((int)k);
        if (in >= 0) {
            mouse_park();
            recomp_runtime_ui_handle_input(ui, (RecompRuntimeUiInput)in, 1, e.key.repeat ? 1 : 0);
        }
        return 1;
    }
    if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || e.type == SDL_EVENT_GAMEPAD_BUTTON_UP) {
        const unsigned bit = 1u << e.gbutton.button;
        const bool down = e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
        const unsigned before = g_pad_held;
        g_pad_held = down ? (g_pad_held | bit) : (g_pad_held & ~bit);
        if (down && (g_pad_held & (kBack | kL3)) == (kBack | kL3) && (before & (kBack | kL3)) != (kBack | kL3)) {
            input(RECOMP_RUNTIME_UI_INPUT_TOGGLE);
            return 1;
        }
        if (!open) return 0;
        if (down) {
            mouse_park();
            int in = -1;
            switch (e.gbutton.button) {
            case SDL_GAMEPAD_BUTTON_DPAD_UP: in = RECOMP_RUNTIME_UI_INPUT_UP; break;
            case SDL_GAMEPAD_BUTTON_DPAD_DOWN: in = RECOMP_RUNTIME_UI_INPUT_DOWN; break;
            case SDL_GAMEPAD_BUTTON_DPAD_LEFT: in = RECOMP_RUNTIME_UI_INPUT_LEFT; break;
            case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: in = RECOMP_RUNTIME_UI_INPUT_RIGHT; break;
            case SDL_GAMEPAD_BUTTON_SOUTH: in = RECOMP_RUNTIME_UI_INPUT_ACCEPT; break;
            case SDL_GAMEPAD_BUTTON_EAST: in = RECOMP_RUNTIME_UI_INPUT_BACK; break;
            default: break;
            }
            if (in >= 0) recomp_runtime_ui_handle_input(ui, (RecompRuntimeUiInput)in, 1, 0);
        }
        return 1;
    }
    if (!open) {
        if (!g_mouse_events.empty() || g_mouse_active) { g_mouse_events.clear(); g_mouse_active = false; }
        return 0;
    }
    // Mouse: point, click, scroll; right-click or the mouse's back button
    // goes back a level, like Escape.
    if (e.type == SDL_EVENT_MOUSE_MOTION || e.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
        e.type == SDL_EVENT_MOUSE_BUTTON_UP || e.type == SDL_EVENT_MOUSE_WHEEL) {
        const SDL_WindowID id = e.type == SDL_EVENT_MOUSE_MOTION ? e.motion.windowID
                              : e.type == SDL_EVENT_MOUSE_WHEEL  ? e.wheel.windowID
                                                                 : e.button.windowID;
        int ww = 0, wh = 0;
        SDL_Window *win = SDL_GetWindowFromID(id);
        if (!win || !SDL_GetWindowSize(win, &ww, &wh) || ww <= 0 || wh <= 0) return 1;
        if (e.type == SDL_EVENT_MOUSE_WHEEL) {
            if (g_mouse_active) g_mouse_events.push_back({MouseEvent::WHEEL, 0, e.wheel.y, 0, false});
            return 1;
        }
        const bool button = e.type != SDL_EVENT_MOUSE_MOTION;
        const bool down = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
        if (button && (e.button.button == SDL_BUTTON_RIGHT || e.button.button == SDL_BUTTON_X1)) {
            // Back. Park the pointer too, or its resting hover would step
            // straight back into the row it is sitting on next frame.
            if (down) {
                recomp_runtime_ui_handle_input(ui, RECOMP_RUNTIME_UI_INPUT_BACK, 1, 0);
                mouse_park();
            }
            return 1;
        }
        const float mx = button ? e.button.x : e.motion.x;
        const float my = button ? e.button.y : e.motion.y;
        g_mouse_active = true;
        g_mouse_events.push_back({MouseEvent::POS, mx / (float)ww, my / (float)wh, 0, false});
        if (button && e.button.button == SDL_BUTTON_LEFT)
            g_mouse_events.push_back({MouseEvent::BUTTON, 0, 0, ImGuiMouseButton_Left, down});
        if (g_mouse_events.size() > 256)  // a long stall: keep only the newest
            g_mouse_events.erase(g_mouse_events.begin(), g_mouse_events.end() - 64);
        return 1;
    }
    switch (e.type) {  // the game sees no input while the menu is open
    case SDL_EVENT_KEY_UP: case SDL_EVENT_TEXT_INPUT: case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        return 1;
    default:
        return 0;
    }
#else
    (void)e; (void)ui; (void)open;
    return 0;  // SDL2 hosts: drive it with recomp_ui_psx_menu_input()
#endif
}
}  // namespace

void draw(int w, int h) {
    std::lock_guard<std::mutex> lk(lock());
    RecompRuntimeUi *ui = model();
    if (!ui || w <= 0 || h <= 0) return;
    const bool open = recomp_runtime_ui_is_open(ui) != 0;
    // The title's HUD draws in the same frame, under the menu, while it asks to.
    const RecompUiPsxTitleRows *title = title_rows_locked();
    const bool hud = title && title->hud_draw &&
                     (!title->hud_active || title->hud_active(title->context));
    // The game fades up from black over its first moments, where the
    // launcher's PLAY transition left off. Timed from the first frame drawn.
    static uint64_t boot_ns = 0;
    const uint64_t frequency_now = SDL_GetPerformanceFrequency();
    if (!boot_ns) boot_ns = SDL_GetPerformanceCounter();
    const double since_boot = frequency_now
        ? (double)(SDL_GetPerformanceCounter() - boot_ns) / (double)frequency_now : 10.0;
    const float boot_fade = since_boot < 0.9 ? (float)(1.0 - since_boot / 0.9) : 0.0f;
    // The menu breathes in when it opens and out when it closes.
    static bool was_open = false;
    if (open != was_open) {
        static bool sound_ready = false;
        if (!sound_ready) {
            sound_ready = true;
            const LauncherSound *snd = launcher_theme_game_sound();
            ui_sound::install(ui_sound::palette_from_name(snd->palette), snd->volume);
        }
        ui_sound::emit(open ? ui_sound::Cue::Open : ui_sound::Cue::Close);
        was_open = open;
    }
    if (!open && !hud && boot_fade <= 0.0f) return;
    ImGuiContext *prev = ImGui::GetCurrentContext();
    if (!g_ctx) {
        g_ctx = ImGui::CreateContext();
        ImGui::SetCurrentContext(g_ctx);
        ImGui::GetIO().IniFilename = nullptr;
        g_font_px = 0.0f;
    }
    ImGui::SetCurrentContext(g_ctx);
    if (!g_gl_ready) g_gl_ready = ImGui_ImplOpenGL3_Init(nullptr);
    if (!g_gl_ready) { ImGui::SetCurrentContext(prev); return; }
    {   // Fonts before the atlas is built (NewFrame builds it when missing).
        const float want = menu_font_px(ui, w, h);
        if (g_font_px == 0.0f || std::fabs(want - g_font_px) > 0.5f) {
            if (g_font_px != 0.0f) ImGui_ImplOpenGL3_DestroyFontsTexture();
            build_fonts(title, want);
        }
    }
    ImGuiIO &io = ImGui::GetIO();
    io.DisplaySize = ImVec2((float)w, (float)h);
    io.DisplayFramebufferScale = ImVec2(1, 1);
    // Mouse events since the last frame, in order; with no pointer in use the
    // position stays parked, so hover never moves the selection under the
    // keyboard or controller.
    for (const MouseEvent &m : g_mouse_events) {
        switch (m.kind) {
        case MouseEvent::POS: io.AddMousePosEvent(m.x * (float)w, m.y * (float)h); break;
        case MouseEvent::BUTTON: io.AddMouseButtonEvent(m.button, m.down); break;
        case MouseEvent::WHEEL: io.AddMouseWheelEvent(0.0f, m.y); break;
        case MouseEvent::PARK: io.AddMousePosEvent(-FLT_MAX, -FLT_MAX); break;
        }
    }
    g_mouse_events.clear();
    if (!g_mouse_active) io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
    const uint64_t now = SDL_GetPerformanceCounter();
    const uint64_t frequency = SDL_GetPerformanceFrequency();
    io.DeltaTime = g_last_ns && now > g_last_ns && frequency
        ? (float)((double)(now - g_last_ns) / (double)frequency) : 1.0f / 60.0f;
    g_last_ns = now;
    ImGui_ImplOpenGL3_NewFrame();
    ImGui::NewFrame();
#if defined(IMGUI_HAS_RECOMP_SMOOTH_SCROLL)
    ImGui::RecompSmoothWheelScroll();   // the wheel glides, as in the launcher
#endif
    if (hud) title->hud_draw(title->context, w, h);
    if (open) recomp_runtime_ui_render_imgui(ui);
    if (boot_fade > 0.0f) {
        const float a = boot_fade * boot_fade * (3.0f - 2.0f * boot_fade);
        ImGui::GetForegroundDrawList()->AddRectFilled(
            ImVec2(0.0f, 0.0f), ImVec2((float)w, (float)h),
            IM_COL32(0, 0, 0, (int)(255.0f * a)));
    }
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    ImGui::SetCurrentContext(prev);
}

void release_gl() {
    std::lock_guard<std::mutex> lk(lock());
    if (!g_ctx) return;
    ImGuiContext *prev = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(g_ctx);
    if (g_gl_ready) ImGui_ImplOpenGL3_Shutdown();
    ImGui::DestroyContext(g_ctx);
    ImGui::SetCurrentContext(prev == g_ctx ? nullptr : prev);
    g_ctx = nullptr;
    g_gl_ready = false;
    g_last_ns = 0;
    g_font_px = 0.0f;
    recomp_runtime_ui_set_skin(nullptr);   // its fonts went with the context
    free_font_files();
}

}  // namespace rui_psx

#endif  // RUI_PSX_HAS_MENU_HOST
