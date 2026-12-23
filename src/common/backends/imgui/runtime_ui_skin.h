// runtime_ui_skin.h -- the title's own look for the in-game menu, on top of
// its colours: the launcher's typefaces, its logo and its scene.
//
// The host builds it with its font atlas and hands it over before drawing;
// recomp_runtime_ui_render_imgui then lays the menu out like the launcher's
// "expedition" pages ([shell] in theme_game.ini). Without one the menu keeps
// its stock look.
#pragma once

#include "imgui.h"

struct RecompRuntimeUiSkin {
    // Rastered at these sizes times recomp_runtime_ui_desktop_scale(). Any may
    // be null: the menu's own font stands in.
    static constexpr float kTitlePx = 40.0f, kKickerPx = 24.0f, kBoldPx = 15.0f;
    ImFont* title = nullptr;    // page titles and Resume
    ImFont* kicker = nullptr;   // the handwritten lines
    ImFont* bold = nullptr;     // sections and row names

    const char* heading = nullptr;       // null: the menu's own title
    const char* kicker_text = nullptr;   // the line over it

    // Pictures live in the font atlas, so the menu needs no textures of its
    // own. uv0 == uv1: not there.
    struct Picture {
        ImVec2 uv0, uv1;
        float aspect = 0.0f;   // width / height
        explicit operator bool() const { return aspect > 0.0f; }
    };
    Picture logo;    // drawn kLogoH tall
    Picture scene;   // drawn across the head of the panel
    static constexpr float kLogoH = 88.0f;
};

// Copied; NULL goes back to the stock look. The strings and fonts must stay
// valid until the next call. GL/render thread, like the drawing itself.
void recomp_runtime_ui_set_skin(const RecompRuntimeUiSkin* skin);
