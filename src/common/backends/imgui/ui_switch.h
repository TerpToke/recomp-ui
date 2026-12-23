// ui_switch.h -- the on/off switch the launcher and the in-game menu share: a
// sliding toggle with a round knob. It only draws; whoever calls it owns the
// click, the focus and the easing.
//
// Colours go through ImGui's style alpha, so a switch inside BeginDisabled()
// or a page that is fading in dims with everything around it.
//
// Public ImGui API only.
#pragma once

#include "launcher_theme.h"

#include "imgui.h"

#include <cmath>

namespace ui_switch {

// How wide a switch `height` tall is.
inline float width(float height) { return std::floor(height * 1.85f + 0.5f); }

// Draws a switch with its top left at `at`. `on` is how far the knob has slid,
// 0 (off) to 1 (on); `hover` is how lit it is, 0 to 1. Ease both (ui_motion.h
// fade()) or pass plain 0 and 1.
inline void draw(ImDrawList* dl, ImVec2 at, float height, float on, float hover,
                 const LauncherTheme& th) {
    const auto mix = [](const LngColor& a, const LngColor& b, float t, float alpha = 1.0f) {
        return ImGui::GetColorU32(ImVec4(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t,
                                         a.b + (b.b - a.b) * t, (a.a + (b.a - a.a) * t) * alpha));
    };
    const float w = width(height), r = height * 0.5f;
    const ImVec2 end(at.x + w, at.y + height);
    if (hover > 0.0f) {   // a soft ring around it
        const float g = height * 0.14f;
        dl->AddRectFilled(ImVec2(at.x - g, at.y - g), ImVec2(end.x + g, end.y + g),
                          mix(th.border, th.accent, on, 0.35f * hover), r + g);
    }
    // Off: a hollow, dark track. On: filled with the accent.
    dl->AddRectFilled(at, end, mix(th.background, th.accent, on), r);
    dl->AddRect(at, end, mix(th.border, th.accent, on), r, 0, std::fmax(1.0f, height * 0.06f));
    const float inset = height * 0.16f;
    const ImVec2 knob(at.x + r + (w - height) * on, at.y + r);
    dl->AddCircleFilled(knob, r - inset, mix(th.text_muted, th.text, on > hover ? on : hover), 24);
}

}  // namespace ui_switch
