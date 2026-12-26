// Modern in-game presentation for the renderer-independent runtime UI model.
// The host owns the ImGui context/frame/submission. This file only draws.

#include "recomp_runtime_ui_internal.h"
#include "launcher_theme.h"
#include "launcher_theme_overrides.h"

#include "imgui.h"
#include "ui_motion.h"   // eased fades and slides (public ImGui API only)
#include "ui_ambient.h"  // the title's living background, over the dimmed game
#include "ui_sound.h"    // cues; the host installs the engine (no SDL here)
#include "ui_switch.h"   // the launcher's on/off switch
#include "runtime_ui_skin.h"  // a title's own typefaces, logo and scene

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <unordered_map>

namespace {

/* True on the frame the menu opens: the pills start in place instead of
 * sliding in from wherever they were when it last closed. */
bool g_menu_opened = false;

/* Body text size on a desktop window 720 lines tall; it grows with the window
 * (desktop_scale). The host should raster its font near this size times the
 * scale (psx_menu_provider_imgui.cpp does) so the text is drawn 1:1. */
constexpr float kMenuBodyPx = 15.0f;

/* The title's own look (runtime_ui_skin.h), when the host set one. */
RecompRuntimeUiSkin g_skin_data;
const RecompRuntimeUiSkin *g_skin = nullptr;

ImU32 fade_u32(const LngColor &c, float alpha) {
    return ImGui::GetColorU32(ImVec4(c.r, c.g, c.b, c.a * alpha));
}

/* A skin font by its size at scale 1, or the menu's own font stretched to it. */
ImVec2 skin_text_size(ImFont *font, float px, const char *text) {
    return (font ? font : ImGui::GetFont())->CalcTextSizeA(px, FLT_MAX, 0.0f, text);
}
void skin_text(ImDrawList *draw, ImFont *font, float px, ImVec2 at, ImU32 color, const char *text) {
    draw->AddText(font ? font : ImGui::GetFont(), px, at, color, text);
}

/* A full-width hairline, with a little air above and below. */
void hairline(const LauncherTheme &theme) {
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float y = std::floor(p.y + theme.spacing_sm * 0.25f);   // one whole pixel row
    if (g_skin) {   // the launcher's: gold at both ends
        const float w = ImGui::GetContentRegionAvail().x;
        const ImU32 gold = fade_u32(theme.accent2, 0.55f), rest = fade_u32(theme.border, 0.6f);
        ImGui::GetWindowDrawList()->AddRectFilledMultiColor(
            ImVec2(p.x, y), ImVec2(p.x + w * 0.5f, y + 1.0f), gold, rest, rest, gold);
        ImGui::GetWindowDrawList()->AddRectFilledMultiColor(
            ImVec2(p.x + w * 0.5f, y), ImVec2(p.x + w, y + 1.0f), rest, gold, gold, rest);
        ImGui::Dummy(ImVec2(0.0f, theme.spacing_sm * 0.5f));
        return;
    }
    ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(p.x, y),
                                              ImVec2(p.x + ImGui::GetContentRegionAvail().x, y + 1.0f),
                                              ImGui::ColorConvertFloat4ToU32(ImVec4(
                                                  theme.border.r, theme.border.g, theme.border.b,
                                                  theme.border.a * 0.7f)));
    ImGui::Dummy(ImVec2(0.0f, theme.spacing_sm * 0.5f));
}

ImU32 mix_u32(const LngColor &a, const LngColor &b, float t, float alpha = 1.0f) {
    return ImGui::ColorConvertFloat4ToU32(ImVec4(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t,
                                                 a.b + (b.b - a.b) * t,
                                                 (a.a + (b.a - a.a) * t) * alpha));
}

ImVec4 col(const LngColor &c, float alpha = 1.0f) {
    return ImVec4(c.r, c.g, c.b, c.a * alpha);
}

ImU32 u32(const LngColor &c, float alpha = 1.0f) {
    return ImGui::ColorConvertFloat4ToU32(col(c, alpha));
}

void value_text(RecompRuntimeUi *ui, const RecompRuntimeUiItem *item,
                char *out, size_t out_size) {
    if (item->type == RECOMP_RUNTIME_UI_ACTION) {
        std::snprintf(out, out_size, "OPEN");
        return;
    }
    if (item->type == RECOMP_RUNTIME_UI_TEXT) {
        char buf[128];
        recomp_runtime_ui_current_text(ui, item, buf, sizeof(buf));
        std::snprintf(out, out_size, "%s", buf[0] ? buf : "(not set)");
        return;
    }
    int value = 0;
    if (!recomp_runtime_ui_current_value(ui, item, &value)) {
        std::snprintf(out, out_size, "Unavailable");
    } else if (item->type == RECOMP_RUNTIME_UI_BOOL) {
        std::snprintf(out, out_size, "%s", value ? "On" : "Off");
    } else if (item->type == RECOMP_RUNTIME_UI_CHOICE && item->choices) {
        size_t index = item->choice_count;
        if (item->choice_values) {
            for (size_t i = 0; i < item->choice_count; ++i)
                if (item->choice_values[i] == value) { index = i; break; }
        } else if (value >= item->minimum &&
                   static_cast<size_t>(value - item->minimum) < item->choice_count) {
            index = static_cast<size_t>(value - item->minimum);
        }
        if (index < item->choice_count)
            std::snprintf(out, out_size, "%s", item->choices[index]);
        else
            std::snprintf(out, out_size, "Unavailable");
    } else if (item->key &&
               std::strcmp(item->key,
                           RECOMP_RUNTIME_UI_KEY_GYRO_SENSITIVITY) == 0) {
        std::snprintf(out, out_size, "%.2fx",
                      static_cast<float>(value) / 100.0f);
    } else {
        std::snprintf(out, out_size, "%d", value);
    }
}

/* The accent tick the launcher puts beside a chosen entry and a heading. */
void accent_tick(ImDrawList *draw, ImVec2 min, ImVec2 max,
                 const LauncherTheme &theme) {
    const float h = max.y - min.y;
    const float w = std::max(3.0f, theme.spacing_sm * 0.4f);
    // A selectable's box reaches into the window padding, past the clip edge;
    // the tick sits at the visible edge of the fill.
    const float x = std::max(min.x, draw->GetClipRectMin().x);
    draw->AddRectFilled(ImVec2(x, min.y + h * 0.24f),
                        ImVec2(x + w, min.y + h * 0.76f),
                        u32(theme.accent), w * 0.5f);
}

/* A page title as the launcher's settings draw one: the accent tick, then the
 * title in letter-spaced capitals. */
void tracked_title(const char *text, const LauncherTheme &theme) {
    ImDrawList *draw = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    if (g_skin) {   // the launcher's: handwritten, with a line running out of it
        const float px = theme.spacing_sm / 8.0f * RecompRuntimeUiSkin::kKickerPx;
        const ImVec2 size = skin_text_size(g_skin->kicker, px, text);
        const float w = ImGui::GetContentRegionAvail().x;
        skin_text(draw, g_skin->kicker, px, p, fade_u32(theme.accent2, 1.0f), text);
        const float x = p.x + size.x + theme.spacing_md * 0.75f;
        const float y = std::floor(p.y + size.y * 0.56f);
        if (x < p.x + w)
            draw->AddRectFilledMultiColor(ImVec2(x, y), ImVec2(p.x + w, y + 1.0f),
                                          fade_u32(theme.accent2, 0.6f), fade_u32(theme.accent2, 0.0f),
                                          fade_u32(theme.accent2, 0.0f), fade_u32(theme.accent2, 0.6f));
        ImGui::Dummy(ImVec2(size.x, size.y));
        return;
    }
    const float h = ImGui::GetTextLineHeight();
    const float tick = std::max(3.0f, theme.spacing_sm * 0.4f);
    draw->AddRectFilled(ImVec2(p.x, p.y + h * 0.12f), ImVec2(p.x + tick, p.y + h * 0.9f),
                        u32(theme.accent2), tick * 0.5f);
    float x = p.x + tick + theme.spacing_sm;
    const float track = std::max(1.0f, theme.spacing_sm * 0.28f);
    char glyph[2] = {0, 0};
    for (const char *q = text; *q; ++q) {
        glyph[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(*q)));
        draw->AddText(ImVec2(x, p.y), u32(theme.accent2), glyph);
        x += ImGui::CalcTextSize(glyph).x + track;
    }
    ImGui::Dummy(ImVec2(x - p.x, h));
}

/* The control at the right of a skinned row. A setting with values sits in a
 * box of one width, so every value on the page lines up, with an arrow at each
 * end for left and right. Returns the box's left edge. */
constexpr float kValueBoxW = 196.0f;   // at scale 1
struct ValueBox { ImVec2 min, max; float arrow; };
ValueBox value_box(ImVec2 row_max, float row_top, const LauncherTheme &theme) {
    const float unit = theme.spacing_sm / 8.0f;
    const float h = 32.0f * unit, mid = (row_top + row_max.y) * 0.5f;
    const float right = row_max.x - theme.spacing_md;
    return {ImVec2(right - kValueBoxW * unit, std::floor(mid - h * 0.5f)),
            ImVec2(right, std::floor(mid - h * 0.5f) + h), 30.0f * unit};
}
void draw_arrow(ImDrawList *draw, ImVec2 c, float r, int direction, ImU32 color) {
    const float d = r * (direction < 0 ? -1.0f : 1.0f);
    // Wound one way for both, or the fill's soft edge turns inside out.
    if (direction < 0)
        draw->AddTriangleFilled(ImVec2(c.x + d * 0.8f, c.y), ImVec2(c.x - d * 0.5f, c.y - r),
                                ImVec2(c.x - d * 0.5f, c.y + r), color);
    else
        draw->AddTriangleFilled(ImVec2(c.x + d * 0.8f, c.y), ImVec2(c.x - d * 0.5f, c.y + r),
                                ImVec2(c.x - d * 0.5f, c.y - r), color);
}
/* The arrow the pointer is on: -1, 1, or 0 for neither. */
int hovered_arrow(const ValueBox &box) {
    if (!ImGui::IsMouseHoveringRect(box.min, box.max)) return 0;
    const float x = ImGui::GetIO().MousePos.x;
    return x < box.min.x + box.arrow ? -1 : x >= box.max.x - box.arrow ? 1 : 0;
}
void draw_value_box(ImDrawList *draw, const ValueBox &box, const char *text, const RecompRuntimeUiItem *item,
                    int value, bool selected, bool enabled, int arrow, float flash, const LauncherTheme &theme) {
    const float r = theme.radius_sm, alpha = enabled ? 1.0f : 0.45f;
    draw->AddRectFilled(box.min, box.max, fade_u32(selected ? theme.background : theme.control, 0.85f * alpha), r);
    if (item->type == RECOMP_RUNTIME_UI_INT && item->maximum - item->minimum >= 10) {
        // A level (volume): the box fills up with it.
        const float t = std::clamp((float)(value - item->minimum) / (float)(item->maximum - item->minimum), 0.0f, 1.0f);
        const float x0 = box.min.x + box.arrow, x1 = box.max.x - box.arrow;
        const float y0 = box.max.y - (box.max.y - box.min.y) * 0.18f;
        const float y1 = y0 + std::max(2.0f, r * 0.4f);
        draw->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y1), fade_u32(theme.border, alpha), r);
        if (t > 0.0f)
            draw->AddRectFilled(ImVec2(x0, y0), ImVec2(x0 + (x1 - x0) * t, y1), fade_u32(theme.accent, alpha), r);
    }
    if (flash > 0.0f) draw->AddRectFilled(box.min, box.max, fade_u32(theme.accent2, 0.22f * flash), r);
    draw->AddRect(box.min, box.max, fade_u32(selected && enabled ? theme.accent2 : theme.border,
                                             (selected && enabled ? 0.55f : 1.0f) * alpha), r, 0, 1.0f);
    const float mid = (box.min.y + box.max.y) * 0.5f, size = theme.spacing_sm * 0.6f;
    for (int side = -1; side <= 1; side += 2) {
        // A level stops at its ends; a list of choices goes round.
        const bool stop = item->type == RECOMP_RUNTIME_UI_INT &&
                          value == (side < 0 ? item->minimum : item->maximum);
        const LngColor &c = arrow == side ? theme.accent : selected ? theme.accent2 : theme.text_muted;
        draw_arrow(draw, ImVec2(side < 0 ? box.min.x + box.arrow * 0.5f : box.max.x - box.arrow * 0.5f, mid),
                   size, side, fade_u32(c, (stop ? 0.25f : 0.9f) * alpha));
    }
    // A value too long for the box is drawn smaller rather than cut.
    float px = ImGui::GetFontSize();
    ImVec2 text_size = ImGui::CalcTextSize(text);
    const float room = box.max.x - box.min.x - box.arrow * 2.0f;
    if (text_size.x > room) {
        px *= room / text_size.x;
        text_size = ImGui::GetFont()->CalcTextSizeA(px, FLT_MAX, 0.0f, text);
    }
    draw->AddText(ImGui::GetFont(), px,
                  ImVec2((box.min.x + box.max.x - text_size.x) * 0.5f, mid - text_size.y * 0.5f),
                  fade_u32(theme.text, alpha), text);
}

/* Scrolling that follows the selection glides there (the window's own
 * glide; a wheel or scrollbar drag in the meantime takes over). */
void apply_scroll_glide(ImGuiID key) {
    float &on = ui_motion::value(key, 0.0f);
    if (on == 0.0f) return;
    float &target = ui_motion::value(key + 1, 0.0f);
    float &applied = ui_motion::value(key + 2, ImGui::GetScrollY());
    if (std::fabs(ImGui::GetScrollY() - applied) > 1.5f) { on = 0.0f; return; }
    target = std::min(target, ImGui::GetScrollMaxY());
    // ImGui keeps the scroll in whole pixels: within one, land on the target.
    const float next = ui_motion::approach(ImGui::GetScrollY(), target, 18.0f, 1.0f);
    ImGui::SetScrollY(next);
    applied = std::round(std::max(next, 0.0f));   // ImGui rounds the scroll
    if (next == target) on = 0.0f;
}

void stop_scroll_glide(ImGuiID key) {
    ui_motion::value(key, 0.0f) = 0.0f;
}

/* Host navigation owns selection, so ImGui's keyboard focus cannot reveal it.
 * Reveal a changed selection once; an unchanged row must not fight mouse scroll. */
void reveal_changed_row(bool reveal, ImGuiID key) {
    if (!reveal) return;
    const float top = ImGui::GetWindowPos().y + ImGui::GetStyle().WindowPadding.y;
    const float bottom = ImGui::GetWindowPos().y + ImGui::GetWindowHeight() -
                         ImGui::GetStyle().WindowPadding.y;
    float delta = 0.0f;
    if (ImGui::GetItemRectMin().y < top)
        delta = ImGui::GetItemRectMin().y - top;
    else if (ImGui::GetItemRectMax().y > bottom)
        delta = ImGui::GetItemRectMax().y - bottom;
    if (delta == 0.0f) return;
    float &on = ui_motion::value(key, 0.0f);
    float &target = ui_motion::value(key + 1, 0.0f);
    float &applied = ui_motion::value(key + 2, 0.0f);
    target = std::clamp(ImGui::GetScrollY() + delta, 0.0f, ImGui::GetScrollMaxY());
    applied = ImGui::GetScrollY();
    on = 1.0f;
}

/* The section list, drawn like the launcher's settings sidebar: each entry is
 * one button, the chosen one filled with the accent tick beside it, the others
 * muted until pointed at. The fill is fainter while the rows have the focus.
 * The chosen fill is one pill that slides from entry to entry; a hover fill
 * fades in and out. */
void draw_sections(RecompRuntimeUi *ui, const LauncherTheme &theme,
                   bool enter_on_click, float entry_h = 0.0f) {
    if (entry_h <= 0.0f) entry_h = theme.row_height;
    ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(0, 0, 0, 0));
    ImDrawList *list = ImGui::GetWindowDrawList();
    list->ChannelsSplit(2);   // 0: fills and the pill, 1: labels
    // The chosen entry's top in content space (its box reaches half an item
    // gap above the list, so it can be negative).
    bool have_pill = false;
    float pill_y = 0.0f;
    ImVec2 pill_size(0.0f, 0.0f);
    float pill_x = 0.0f;
    // A list too long for the window follows the selection, as the rows do.
    const ImGuiID glide_key = ImGui::GetID("##section-scroll");
    float &shown_section = ui_motion::value(glide_key + 3, -1.0f);
    const bool moved = shown_section != (float)ui->section_index;
    shown_section = (float)ui->section_index;
    apply_scroll_glide(glide_key);
    static int note_entry = -1;   // the entry the pointer is on, for its note
    int pointed = -1;
    for (size_t index = 0; index < ui->section_count; ++index) {
        ImGui::PushID(static_cast<int>(index));
        const bool selected = index == ui->section_index;
        const bool clicked = ImGui::Selectable("##section", selected, 0,
                                               ImVec2(0.0f, entry_h));
        const bool hovered = ImGui::IsItemHovered();
        reveal_changed_row(moved && selected, glide_key);
        {
            const ImVec2 min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
            const ImGuiID id = ImGui::GetItemID();
            const float hover = ui_motion::fade(id, hovered && !selected);
            const float lit = ui_motion::fade(id + 1, selected || hovered);
            list->ChannelsSetCurrent(0);
            if (hover > 0.0f)
                list->AddRectFilled(min, max, u32(theme.control_hovered, 0.6f * hover),
                                    theme.radius_sm);
            list->ChannelsSetCurrent(1);
            if (selected) {
                have_pill = true;
                pill_y = min.y - ImGui::GetWindowPos().y + ImGui::GetScrollY();
                pill_size = ImVec2(max.x - min.x, max.y - min.y);
                pill_x = min.x;
            }
            list->AddText(g_skin && g_skin->bold ? g_skin->bold : ImGui::GetFont(), ImGui::GetFontSize(),
                          ImVec2(min.x + theme.spacing_md,
                                 min.y + (max.y - min.y - ImGui::GetTextLineHeight()) * 0.5f),
                          mix_u32(theme.text_muted, theme.text, lit),
                          ui->sections[index]);
        }
        // Skinned, a page opens on a click, as the launcher's tabs do: opening
        // it on hover swaps the page on the pointer's way across to the rows.
        if ((clicked || (hovered && !g_skin)) &&
            (index != ui->section_index || (clicked && enter_on_click))) {
            const int was_in_section = ui->in_section;
            recomp_runtime_ui_enter_section(ui, index);
            if (!(clicked && enter_on_click)) ui->in_section = was_in_section;
        }
        if (hovered) pointed = (int)index;
        ImGui::PopID();
    }
    // Each entry has its note as the pointer reaches it, higher up, higher.
    // Unskinned, the page opening there plays it.
    if (g_skin && pointed >= 0 && pointed != note_entry && ui->section_count > 1 && !g_menu_opened)
        ui_sound::emit(ui_sound::Cue::Nav, 1.0f - (float)pointed / (float)(ui->section_count - 1));
    note_entry = pointed;
    if (have_pill) {
        const float y = ui_motion::glide(ImGui::GetID("##section-pill"), pill_y, g_menu_opened) -
                        ImGui::GetScrollY() + ImGui::GetWindowPos().y;
        const float strength = ui_motion::glide(ImGui::GetID("##section-pill-a"),
                                                ui->in_section ? 0.7f : 1.0f, g_menu_opened);
        const ImVec2 min(pill_x, y), max(pill_x + pill_size.x, y + pill_size.y);
        list->ChannelsSetCurrent(0);
        list->AddRectFilled(min, max, u32(theme.control, strength), theme.radius_sm);
        accent_tick(list, min, max, theme);
        if (g_skin) {   // the firefly under the launcher's open tab
            const ImVec2 c(max.x - theme.spacing_md, (min.y + max.y) * 0.5f);
            const float dot = theme.spacing_sm * 0.36f;
            const float pulse = ui_motion::reduced()
                ? 1.0f : 0.75f + 0.25f * std::sin((float)ImGui::GetTime() * 2.2f);
            for (int i = 4; i >= 1; --i)
                list->AddCircleFilled(c, dot + dot * 0.8f * i, fade_u32(theme.accent2, 0.06f * (5 - i) * pulse), 20);
            list->AddCircleFilled(c, dot, fade_u32(theme.accent2, 0.95f), 16);
        }
    }
    list->ChannelsMerge();
    ImGui::PopStyleColor(3);
}

void draw_items(RecompRuntimeUi *ui, const LauncherTheme &theme,
                bool touch_friendly, float desktop_scale = 1.0f) {
    ImGuiStorage *storage = ImGui::GetStateStorage();
    ImGui::PushID(ui);
    const ImGuiID row_key = ImGui::GetID("last-selected-row");
    const ImGuiID page_key = ImGui::GetID("last-selected-page");
    ImGui::PushID(static_cast<int>(ui->section_index));
    const int page = static_cast<int>(ImGui::GetID(ui->page));
    ImGui::PopID();
    ImGui::PopID();
    const int row = ui->in_section ? static_cast<int>(ui->row_index) : -1;
    const bool page_changed = storage->GetInt(page_key, ~page) != page;
    const bool changed = storage->GetInt(row_key, -2) != row || page_changed;
    storage->SetInt(row_key, row);
    storage->SetInt(page_key, page);
    const size_t count = recomp_runtime_ui_page_entry_count(ui);
    // One scroll for every page: a new page starts at its top.
    // (The glide's keys belong to this window, not to a row's ID scope.)
    const ImGuiID glide_key = ImGui::GetID("##nav-scroll");
    if (page_changed) { stop_scroll_glide(glide_key); ImGui::SetScrollY(0.0f); }
    else apply_scroll_glide(glide_key);
    const float line_h = ImGui::GetTextLineHeight();
    const float min_row_h = touch_friendly ? theme.row_height : theme.row_height * 0.82f;
    // A new page's rows fade up into place.
    const float page_in = ui_motion::ease_out(
        ui_motion::intro(ImGui::GetID("##page-intro"), static_cast<ImGuiID>(page)));
    if (page_in < 1.0f)
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (1.0f - page_in) * theme.spacing_md * 0.6f);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * (0.2f + 0.8f * page_in));
    // The chosen row: a plain fill with the accent tick, as in the launcher.
    // It is one pill that slides from row to row (drawn after the rows, on the
    // channel under them); a hover fill fades in and out.
    ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(0, 0, 0, 0));
    ImDrawList *list = ImGui::GetWindowDrawList();
    list->ChannelsSplit(2);   // 0: fills and the pill, 1: everything else
    list->ChannelsSetCurrent(1);
    bool have_pill = false;   // a row is chosen (the focus is on the rows)
    float pill_y = 0.0f, pill_x = 0.0f;
    ImVec2 pill_size(0.0f, 0.0f);
    auto row_fills = [&](bool selected) {
        const ImVec2 min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
        const float hover = ui_motion::fade(ImGui::GetItemID(),
                                            ImGui::IsItemHovered() && !selected);
        if (hover > 0.0f) {
            list->ChannelsSetCurrent(0);
            list->AddRectFilled(min, max, u32(theme.control_hovered, 0.6f * hover),
                                theme.radius_sm);
            list->ChannelsSetCurrent(1);
        }
        if (selected) {
            have_pill = true;
            pill_y = min.y - ImGui::GetWindowPos().y + ImGui::GetScrollY();
            pill_x = min.x;
            pill_size = ImVec2(max.x - min.x, max.y - min.y);
        }
    };
    static std::unordered_map<ImGuiID, ImGuiID> shown_values;
    ImFont *name_font = g_skin && g_skin->bold ? g_skin->bold : ImGui::GetFont();
    for (size_t index = 0; index < count; ++index) {
        char folder[96];
        const RecompRuntimeUiItem *item = recomp_runtime_ui_page_entry(
            ui, index, folder, sizeof(folder));
        if (!item) {
            /* Folder row: opens a nested page. */
            if (!folder[0]) continue;
            ImGui::PushID(static_cast<int>(index));
            const bool selected = ui->in_section && index == ui->row_index;
            const ImVec2 folder_at = ImGui::GetCursorScreenPos();
            const float folder_w = ImGui::GetContentRegionAvail().x;
            list->AddText(name_font, ImGui::GetFontSize(), ImVec2(folder_at.x + theme.spacing_md,
                                 folder_at.y + (min_row_h - line_h) * 0.5f),
                          u32(theme.text), folder);
            const char *chevron = ">";
            if (g_skin)
                draw_arrow(list, ImVec2(folder_at.x + folder_w - theme.spacing_md * 1.5f, folder_at.y + min_row_h * 0.5f),
                           theme.spacing_sm * 0.6f, 1, u32(selected ? theme.accent2 : theme.text_muted));
            else list->AddText(ImVec2(folder_at.x + folder_w - theme.spacing_md -
                                     ImGui::CalcTextSize(chevron).x,
                                 folder_at.y + (min_row_h - line_h) * 0.5f),
                          u32(selected ? theme.accent2 : theme.text_muted), chevron);
            if (ImGui::Selectable("##folder", selected, 0,
                                  ImVec2(0.0f, min_row_h))) {
                ui->row_index = index;
                ui->in_section = 1;
                if (recomp_runtime_ui_enter_folder(ui, index)) {
                    /* The remaining rows and hover belong to the parent page.
                     * Draw the new page on the next frame. */
                    ImGui::PopID();
                    list->ChannelsMerge();
                    ImGui::PopStyleColor(3);
                    ImGui::PopStyleVar();
                    return;
                }
            }
            row_fills(selected);
            reveal_changed_row(changed && static_cast<int>(index) == row, glide_key);
            if (ImGui::IsItemHovered()) {
                ui->row_index = index;
                ui->in_section = 1;
            }
            ImGui::PopID();
            continue;
        }

        const bool enabled = recomp_runtime_ui_item_enabled(ui, item) != 0;
        const bool selected = ui->in_section && index == ui->row_index;
        char value[128];
        value_text(ui, item, value, sizeof(value));

        ImGui::PushID(static_cast<int>(index));
        if (!enabled) ImGui::BeginDisabled();
        const ImVec2 start = ImGui::GetCursorScreenPos();
        /* A hairline between rows, as the launcher's settings draw them. None
         * touches the selected row: its highlight already sets it apart. */
        const bool after_selected =
            ui->in_section && index > 0 && index - 1 == ui->row_index;
        if (index > 0 && !selected && !after_selected) {
            const float y = start.y - ImGui::GetStyle().ItemSpacing.y * 0.5f;
            ImGui::GetWindowDrawList()->AddLine(
                ImVec2(start.x + theme.spacing_md, y),
                ImVec2(start.x + ImGui::GetContentRegionAvail().x - theme.spacing_md, y),
                u32(theme.border, 0.55f), 1.0f);
        }
        /* The row: the label with its description under it on the left, the
         * value (or a - value + stepper) on the right, both centred in the
         * row's height. The description wraps in the room the value leaves,
         * a little smaller and muted, and the row grows to hold it. */
        const bool has_desc = item->description && item->description[0];
        /* Skinned: a switch for on/off, an arrow for an action, and one box
         * width for every value (value_box). */
        const bool skinned = g_skin && !touch_friendly && item->type != RECOMP_RUNTIME_UI_TEXT;
        const bool stepped_value = item->type == RECOMP_RUNTIME_UI_INT && !skinned;
        const float row_w = ImGui::GetContentRegionAvail().x;
        const ImVec2 value_size = ImGui::CalcTextSize(value);
        const float step_button_w =
            touch_friendly ? std::max(76.0f, theme.row_height * 0.90f) : ImGui::GetFrameHeight() * 1.3f;
        const float step_gap = touch_friendly ? 12.0f : 6.0f * desktop_scale;
        const float slot_w = std::max(value_size.x, ImGui::CalcTextSize("0000").x) +
                             theme.spacing_sm;
        const float control_w = stepped_value
                                    ? step_button_w * 2.0f + step_gap * 2.0f + slot_w
                                    : skinned
                                          ? (item->type == RECOMP_RUNTIME_UI_ACTION
                                                 ? theme.spacing_md
                                                 : kValueBoxW * desktop_scale)
                                          : value_size.x;
        const float text_w = std::max(1.0f, row_w - theme.spacing_md * 3.0f - control_w);
        const float desc_px = ImGui::GetFontSize() * (touch_friendly ? 1.0f : 0.88f);
        const float desc_gap = touch_friendly ? 4.0f : 3.0f * desktop_scale;
        const float desc_h = has_desc
            ? ImGui::GetFont()->CalcTextSizeA(desc_px, FLT_MAX, text_w, item->description).y
            : 0.0f;
        const float content_h = line_h + (has_desc ? desc_gap + desc_h : 0.0f);
        const float pad_y = theme.spacing_sm * (touch_friendly ? 1.0f : 1.25f);
        const float row_h = std::max(min_row_h, content_h + pad_y * 2.0f);
        // INT rows carry -/+ buttons and TEXT rows an edit field, both drawn on
        // top of the row selectable; without AllowOverlap the selectable would
        // swallow the clicks meant for them.
        const ImGuiSelectableFlags row_flags =
            (stepped_value || item->type == RECOMP_RUNTIME_UI_TEXT)
                ? ImGuiSelectableFlags_AllowOverlap : 0;
        if (ImGui::Selectable("##setting", selected, row_flags,
                              ImVec2(0.0f, row_h))) {
            ui->row_index = index;
            ui->in_section = 1;
            const bool boxed = skinned && (item->type == RECOMP_RUNTIME_UI_INT ||
                                           item->type == RECOMP_RUNTIME_UI_CHOICE);
            const int arrow = boxed ? hovered_arrow(value_box(ImGui::GetItemRectMax(), start.y, theme)) : 0;
            // A click on a row takes its next value; on an arrow, that way.
            // A level only moves by its arrows.
            if (arrow || item->type != RECOMP_RUNTIME_UI_INT)
                recomp_runtime_ui_adjust_current(ui, arrow ? arrow : 1, 1, 0);
        }
        row_fills(selected);
        reveal_changed_row(changed && static_cast<int>(index) == row, glide_key);
        if (ImGui::IsItemHovered()) {
            ui->row_index = index;
            ui->in_section = 1;
        }

        ImDrawList *draw = list;
        // A value that just changed glows and settles, so a press of left or
        // right (or -/+) visibly lands.
        float flash = 0.0f;
        {
            const ImGuiID row_id = ImGui::GetItemID();
            const ImGuiID value_id = ImGui::GetID(value);
            auto seen = shown_values.find(row_id);
            float &glow = ui_motion::value(row_id + 2, 0.0f);
            if (seen == shown_values.end()) {
                shown_values.emplace(row_id, value_id);
            } else if (seen->second != value_id) {
                seen->second = value_id;
                if (!page_changed) {
                    glow = 1.0f;
                    // Up or down when the value reads as a number or On/Off.
                    float pitch = 0.7f;
                    if (!std::strcmp(value, "Off")) pitch = 0.2f;
                    else if (!std::strcmp(value, "On")) pitch = 0.8f;
                    ui_sound::emit(ui_sound::Cue::Value, pitch);
                }
            }
            glow = ui_motion::approach(glow, 0.0f, 7.0f);
            flash = glow;
        }
        const ImVec2 end = ImGui::GetItemRectMax();
        const ImVec2 next = ImGui::GetCursorScreenPos();
        const ImU32 label_color = u32(enabled ? theme.text : theme.text_muted,
                                      enabled ? 1.0f : 0.65f);
        const float text_top = start.y + (row_h - content_h) * 0.5f;
        draw->AddText(name_font, ImGui::GetFontSize(), ImVec2(start.x + theme.spacing_md, text_top),
                      label_color, item->label ? item->label : "");
        const bool editing_this = item->type == RECOMP_RUNTIME_UI_TEXT &&
                                  ui->editing_text && selected;
        const float minus_x = end.x - theme.spacing_md - control_w;
        if (skinned) {
            const ValueBox box = value_box(end, start.y, theme);
            const bool pointed = enabled && ImGui::IsItemHovered();
            if (item->type == RECOMP_RUNTIME_UI_ACTION) {
                draw_arrow(draw, ImVec2(end.x - theme.spacing_md * 1.5f, (start.y + end.y) * 0.5f),
                           theme.spacing_sm * 0.6f, 1,
                           u32(selected && enabled ? theme.accent2 : theme.text_muted, enabled ? 1.0f : 0.5f));
            } else if (item->type == RECOMP_RUNTIME_UI_BOOL) {
                const float h = theme.spacing_sm * 2.75f, w = ui_switch::width(h);
                int on = 0;
                const bool known = recomp_runtime_ui_current_value(ui, item, &on) != 0;
                const float slide = ui_motion::fade(ImGui::GetID("##switch"), known && on != 0);
                const float lift = ui_motion::fade(ImGui::GetID("##switch-hover"), pointed);
                ui_switch::draw(draw, ImVec2(box.max.x - w, std::floor((start.y + end.y - h) * 0.5f)), h,
                                slide, lift, theme);
                draw->AddText(ImVec2(box.max.x - w - theme.spacing_sm * 1.25f - value_size.x,
                                     start.y + (row_h - line_h) * 0.5f),
                              mix_u32(theme.text_muted, theme.text, slide, enabled ? 1.0f : 0.5f), value);
            } else {
                int current = 0;
                recomp_runtime_ui_current_value(ui, item, &current);
                draw_value_box(draw, box, value, item, current, selected, enabled,
                               pointed ? hovered_arrow(box) : 0, flash, theme);
            }
        } else if (!editing_this) {
            const float value_y = start.y + (row_h - line_h) * 0.5f;
            const ImVec2 at = stepped_value
                ? ImVec2(minus_x + step_button_w + step_gap + (slot_w - value_size.x) * 0.5f,
                         value_y)
                : ImVec2(end.x - theme.spacing_md - value_size.x, value_y);
            if (flash > 0.0f) {
                const float pad = theme.spacing_sm * 0.6f;
                list->ChannelsSetCurrent(0);
                list->AddRectFilled(ImVec2(at.x - pad, at.y - pad * 0.5f),
                                    ImVec2(at.x + value_size.x + pad,
                                           at.y + value_size.y + pad * 0.5f),
                                    u32(theme.accent2, 0.22f * flash), theme.radius_sm);
                list->ChannelsSetCurrent(1);
            }
            const LngColor &rest = selected && enabled ? theme.accent2 : theme.text_muted;
            draw->AddText(at, mix_u32(rest, theme.text, flash * 0.8f), value);
        }
        if (has_desc) {
            draw->AddText(ImGui::GetFont(), desc_px,
                          ImVec2(start.x + theme.spacing_md, text_top + line_h + desc_gap),
                          u32(theme.text_muted, enabled ? 0.9f : 0.6f), item->description,
                          nullptr, text_w);
        }
        if (editing_this && enabled) {
            const float field_w = touch_friendly
                ? std::clamp((end.x - start.x) * 0.42f, 240.0f, 520.0f)
                : 200.0f * desktop_scale;
            const float field_h = touch_friendly
                ? std::max(ImGui::GetFrameHeight(), row_h * 0.72f)
                : ImGui::GetFrameHeight();
            ImGui::SetCursorScreenPos(
                ImVec2(end.x - theme.spacing_md - field_w,
                       start.y + (row_h - field_h) * 0.5f));
            ImGui::SetNextItemWidth(field_w);
            // Nothing is active on the first frame of an edit, which is exactly
            // when focus should land in the field.
            if (!ImGui::IsAnyItemActive()) ImGui::SetKeyboardFocusHere();
            const bool submitted = ImGui::InputText(
                "##edit", ui->edit_buffer, sizeof(ui->edit_buffer),
                ImGuiInputTextFlags_EnterReturnsTrue |
                    ImGuiInputTextFlags_AutoSelectAll);
            const bool cancelled = ImGui::IsKeyPressed(ImGuiKey_Escape);
            if (submitted) {
                recomp_runtime_ui_commit_text(ui, item, ui->edit_buffer);
                ui->editing_text = 0;
            } else if (cancelled) {
                ui->editing_text = 0;
            } else if (!ImGui::IsItemActive() && ImGui::IsAnyItemActive()) {
                // Focus moved elsewhere (a click on another row): treat it as
                // abandoning the edit rather than silently committing.
                ui->editing_text = 0;
            }
            ImGui::SetCursorScreenPos(next);
        }
        if (stepped_value && enabled) {
            const float button_h = touch_friendly
                ? std::max(ImGui::GetFrameHeight(), row_h * 0.72f)
                : ImGui::GetFrameHeight();
            const float button_y = start.y + (row_h - button_h) * 0.5f;
            ImGui::SetCursorScreenPos(ImVec2(minus_x, button_y));
            // On the chosen row the buttons would share its fill; lift them.
            if (selected) ImGui::PushStyleColor(ImGuiCol_Button, col(theme.control_hovered));
            if (ImGui::Button("-", ImVec2(step_button_w, button_h))) {
                ui->row_index = index;
                ui->in_section = 1;
                recomp_runtime_ui_adjust_current(ui, -1, 1, 0);
            }
            ImGui::SetCursorScreenPos(
                ImVec2(minus_x + step_button_w + step_gap * 2.0f + slot_w, button_y));
            if (ImGui::Button("+", ImVec2(step_button_w, button_h))) {
                ui->row_index = index;
                ui->in_section = 1;
                recomp_runtime_ui_adjust_current(ui, 1, 1, 0);
            }
            if (selected) ImGui::PopStyleColor();
            ImGui::SetCursorScreenPos(next);
        }
        if (!enabled) ImGui::EndDisabled();
        ImGui::PopID();
    }
    if (have_pill || ui_motion::value(ImGui::GetID("##row-pill-a"), 0.0f) > 0.0f) {
        // Fades out when the focus goes back to the sections, and jumps
        // (rather than slides) to a row on a new page or after fading out.
        float &shown = ui_motion::value(ImGui::GetID("##row-pill-a"), 0.0f);
        const bool snap = have_pill && (page_changed || g_menu_opened || shown < 0.05f);
        shown = ui_motion::approach(shown, have_pill ? 1.0f : 0.0f, ui_motion::kFast);
        float &last_x = ui_motion::value(ImGui::GetID("##row-pill-x"), pill_x);
        float &last_w = ui_motion::value(ImGui::GetID("##row-pill-w"), pill_size.x);
        if (have_pill) { last_x = pill_x; last_w = pill_size.x; }
        // With no row chosen the pill holds where it was while it fades.
        float &held_y = ui_motion::value(ImGui::GetID("##row-pill-y"), pill_y);
        float &held_h = ui_motion::value(ImGui::GetID("##row-pill-h"), pill_size.y);
        const float y = ui_motion::glide(ImGui::GetID("##row-pill-y"),
                                         have_pill ? pill_y : held_y, snap) -
                        ImGui::GetScrollY() + ImGui::GetWindowPos().y;
        const float h = ui_motion::glide(ImGui::GetID("##row-pill-h"),
                                         have_pill ? pill_size.y : held_h, snap);
        if (shown > 0.0f && h > 0.0f) {
            const ImVec2 min(last_x, y), max(last_x + last_w, y + h);
            list->ChannelsSetCurrent(0);
            list->AddRectFilled(min, max, u32(theme.control, shown), theme.radius_sm);
            if (shown > 0.5f) accent_tick(list, min, max, theme);
        }
    }
    list->ChannelsMerge();
    ImGui::PopStyleColor(3);
    ImGui::PopStyleVar();
}

/* Up one page. Skinned: an arrow in a round button beside the page's name. */
bool back_button(const LauncherTheme &theme) {
    if (!g_skin) return ImGui::SmallButton("< Back");
    const float h = skin_text_size(g_skin->kicker, theme.spacing_sm / 8.0f * RecompRuntimeUiSkin::kKickerPx, "A").y;
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const bool clicked = ImGui::InvisibleButton("##back", ImVec2(h, h));
    const float lift = ui_motion::fade(ImGui::GetItemID(), ImGui::IsItemHovered());
    const ImVec2 c(at.x + h * 0.5f, at.y + h * 0.5f);
    ImDrawList *draw = ImGui::GetWindowDrawList();
    draw->AddCircleFilled(c, h * 0.46f, mix_u32(theme.control, theme.accent, lift), 24);
    draw_arrow(draw, ImVec2(c.x - h * 0.04f, c.y), h * 0.2f, -1, mix_u32(theme.text, theme.accent_text, lift));
    return clicked;
}

/* The skinned header: the scene behind the head of the panel, the handwritten
 * line over a big title as on the launcher's pages, and the logo at the right,
 * standing a little out of the panel's top where the window has the room.
 * Compact, for a short window or a big Menu size, is one line of it. */
void skin_header(const RecompRuntimeUi *ui, const LauncherTheme &theme, bool compact) {
    const RecompRuntimeUiSkin &skin = *g_skin;
    const float unit = theme.spacing_sm / 8.0f;
    ImDrawList *draw = ImGui::GetWindowDrawList();
    const ImVec2 win = ImGui::GetWindowPos(), size = ImGui::GetWindowSize();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x;
    const ImTextureID atlas = ImGui::GetIO().Fonts->TexID;
    if (skin.scene) {
        // Fades out downward, so the rows keep a plain ground: the picture's
        // corners carry the fade, and a straight edge blends across them.
        const float h = std::min(size.x / skin.scene.aspect, size.y);
        const int first = draw->VtxBuffer.Size;
        draw->AddImageRounded(atlas, ImVec2(win.x + 1.0f, win.y + 1.0f), ImVec2(win.x + size.x - 1.0f, win.y + h),
                              skin.scene.uv0, skin.scene.uv1, fade_u32({1.0f, 1.0f, 1.0f, 1.0f}, 0.6f * ui->opacity),
                              theme.radius_lg, ImDrawFlags_RoundCornersTop);
        for (int i = first; i < draw->VtxBuffer.Size; ++i) {
            ImDrawVert &v = draw->VtxBuffer[i];
            v.col = ui_motion::with_alpha(v.col, std::clamp(1.0f - (v.pos.y - win.y) / h, 0.0f, 1.0f));
        }
        // And darker toward the left, under the words, the same way.
        const int shade = draw->VtxBuffer.Size;
        const float reach = size.x * 0.55f;
        draw->AddRectFilled(ImVec2(win.x + 1.0f, win.y + 1.0f), ImVec2(win.x + reach, win.y + h),
                            fade_u32(theme.background, 0.8f * ui->opacity), theme.radius_lg,
                            ImDrawFlags_RoundCornersTopLeft);
        for (int i = shade; i < draw->VtxBuffer.Size; ++i) {
            ImDrawVert &v = draw->VtxBuffer[i];
            v.col = ui_motion::with_alpha(v.col, std::clamp(1.0f - (v.pos.x - win.x) / reach, 0.0f, 1.0f));
        }
    }
    const char *heading = skin.heading ? skin.heading : ui->config.title ? ui->config.title : "Settings";
    // The game's own line (which disc is in) wins over the title's.
    const char *over = ui->config.subtitle && ui->config.subtitle[0] ? ui->config.subtitle
                     : skin.kicker_text ? skin.kicker_text : "";
    const float over_px = RecompRuntimeUiSkin::kKickerPx * unit;
    const float title_px = RecompRuntimeUiSkin::kTitlePx * unit * (compact ? 0.75f : 1.0f);
    const float over_h = compact ? 0.0f : over_px * 0.86f;
    const float over_w = skin_text_size(skin.kicker, over_px, over).x;
    const float title_w = skin_text_size(skin.title, title_px, heading).x;
    const ImVec2 over_at = compact ? ImVec2(p.x + title_w + theme.spacing_md * 0.75f, p.y + title_px * 0.25f)
                                   : ImVec2(p.x, p.y - over_px * 0.2f);
    skin_text(draw, skin.title, title_px, ImVec2(p.x, p.y + over_h), fade_u32(theme.text, 1.0f), heading);
    const float h = over_h + title_px * 1.08f;
    float room = w;
    if (skin.logo) {
        const float lh = RecompRuntimeUiSkin::kLogoH * unit * (compact ? 0.6f : 1.0f), lw = lh * skin.logo.aspect;
        room = w - lw - theme.spacing_md;
        if ((compact ? title_w : std::max(over_w, title_w)) <= room) {
            const float top = std::max(p.y + h - lh - 4.0f * unit, 4.0f);
            const ImVec2 at(std::floor(p.x + w - lw), std::floor(top));
            draw->PushClipRectFullScreen();
            draw->AddImage(atlas, at, ImVec2(at.x + lw, at.y + lh), skin.logo.uv0, skin.logo.uv1,
                           fade_u32({1.0f, 1.0f, 1.0f, 1.0f}, 1.0f));
            draw->PopClipRect();
        }
    }
    if (over_at.x - p.x + over_w <= room)
        skin_text(draw, skin.kicker, over_px, over_at, fade_u32(theme.accent, 1.0f), over);
    ImGui::Dummy(ImVec2(w, h));
    hairline(theme);
}

void push_runtime_style(const LauncherTheme &theme, bool touch_friendly,
                        float opacity, float desktop_scale = 1.0f) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, theme.radius_lg);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, theme.radius_sm);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, theme.radius_sm);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,
                        ImVec2(theme.spacing_lg, theme.spacing_lg));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,
                        ImVec2(theme.spacing_sm, theme.spacing_sm));
    ImGui::PushStyleVar(
        ImGuiStyleVar_ScrollbarSize,
        touch_friendly ? std::max(30.0f, theme.spacing_lg * 1.5f)
                       : ImGui::GetStyle().ScrollbarSize * desktop_scale);
    ImGui::PushStyleVar(
        ImGuiStyleVar_GrabMinSize,
        touch_friendly ? std::max(30.0f, theme.spacing_lg * 1.5f)
                       : ImGui::GetStyle().GrabMinSize * desktop_scale);
    const ImVec2 frame_padding = ImGui::GetStyle().FramePadding;
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
                        ImVec2(frame_padding.x * desktop_scale,
                               frame_padding.y * desktop_scale));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, col(theme.background, 0.98f * opacity));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, col(theme.panel, 0.96f * opacity));
    ImGui::PushStyleColor(ImGuiCol_Border, col(theme.border));
    ImGui::PushStyleColor(ImGuiCol_Text, col(theme.text));
    ImGui::PushStyleColor(ImGuiCol_TextDisabled, col(theme.text_muted));
    ImGui::PushStyleColor(ImGuiCol_Header, col(theme.control_hovered));
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, col(theme.panel_hovered));
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, col(theme.accent_dim));
    ImGui::PushStyleColor(ImGuiCol_Button, col(theme.control));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, col(theme.control_hovered));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, col(theme.accent_dim));
}

void pop_runtime_style() {
    ImGui::PopStyleColor(11);
    ImGui::PopStyleVar(8);
}

// The toast: a borderless panel centred near the top of the display, drawn
// with or without the menu. It takes no input and no focus.
void draw_toast(RecompRuntimeUi *ui, const LauncherTheme &theme) {
    ImGuiIO &io = ImGui::GetIO();
    const ImVec2 display = io.DisplaySize;
    if (display.x <= 0.0f || display.y <= 0.0f) return;
    // A toast drops in and fades up when it appears.
    static int toast_last_frame = -100;
    static float toast_t = 1.0f;
    const int frame = ImGui::GetFrameCount();
    if (frame != toast_last_frame + 1 && frame != toast_last_frame) toast_t = 0.0f;
    if (frame != toast_last_frame) toast_t = ui_motion::approach(toast_t, 1.0f, ui_motion::kMed);
    toast_last_frame = frame;
    const float toast_in = ui_motion::ease_out(toast_t);
    ImGui::SetNextWindowPos(ImVec2(display.x * 0.5f,
                                   theme.spacing_lg - (1.0f - toast_in) * theme.spacing_md),
                            ImGuiCond_Always, ImVec2(0.5f, 0.0f));
    ImGui::SetNextWindowBgAlpha(0.92f * ui->opacity);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, theme.radius_lg);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,
                        ImVec2(theme.spacing_lg, theme.spacing_md));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * toast_in);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, col(theme.panel));
    ImGui::PushStyleColor(ImGuiCol_Border, col(theme.accent2, 0.85f));
    ImGui::PushStyleColor(ImGuiCol_Text, col(theme.text));
    const ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoInputs |
        ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav |
        ImGuiWindowFlags_AlwaysAutoResize;
    if (ImGui::Begin("##recomp-runtime-ui-toast", nullptr, flags)) {
        if (ui->toast_title[0]) {
            ImGui::PushStyleColor(ImGuiCol_Text, col(theme.accent2));
            ImGui::TextUnformatted(ui->toast_title);
            ImGui::PopStyleColor();
        }
        if (ui->toast_body[0]) {
            if (ui->toast_title[0]) ImGui::Separator();
            ImGui::TextUnformatted(ui->toast_body);
        }
    }
    ImGui::End();
    ImGui::PopStyleColor(3);
    ImGui::PopStyleVar(4);
}

} // namespace

void recomp_runtime_ui_set_skin(const RecompRuntimeUiSkin *skin) {
    if (skin) g_skin_data = *skin;
    g_skin = skin ? &g_skin_data : nullptr;
}

extern "C" void recomp_runtime_ui_render_imgui(RecompRuntimeUi *ui) {
    if (!ui || ImGui::GetCurrentContext() == nullptr) return;
    if (!ui->open) {
        if (recomp_runtime_ui_toast_visible(ui))
            draw_toast(ui, launcher_theme_for_game(ui->config.theme));
        return;
    }

    LauncherTheme theme = launcher_theme_for_game(ui->config.theme);
    ImGuiIO &io = ImGui::GetIO();
    const ImVec2 display = io.DisplaySize;
    if (display.x <= 0.0f || display.y <= 0.0f) return;
    const bool touch_friendly =
        (ui->config.presentation_flags &
         RECOMP_RUNTIME_UI_PRESENTATION_TOUCH_FRIENDLY) != 0;

    // Reduced motion (the title's [ambient] motion, or the OS's switch): fades
    // and slides land at once and the background holds still.
    ui_motion::set_reduced(launcher_reduced_motion() != 0);
    // Opening: the backdrop dims in and the panel fades up into place. A gap in
    // frames (or a quarter second) since the menu was last drawn is an open.
    static int last_frame = -100;
    static double last_time = -1.0;
    static float open_t = 1.0f;
    const int frame = ImGui::GetFrameCount();
    const double now = ImGui::GetTime();
    g_menu_opened = frame != last_frame + 1 || now - last_time > 0.25;
    last_frame = frame;
    last_time = now;
    if (g_menu_opened) open_t = 0.0f;
    {   // Sound: a note when the selection moves (higher up, higher the note);
        // a confirm going into a section or page, a soft fall coming out.
        static size_t last_section = 0, last_row = 0, last_depth = 0;
        static int last_in = 0;
        const size_t count = recomp_runtime_ui_page_entry_count(ui);
        if (!g_menu_opened) {
            if (ui->page_depth > last_depth || (ui->in_section && !last_in))
                ui_sound::emit(ui_sound::Cue::Select);
            else if (ui->page_depth < last_depth || (!ui->in_section && last_in))
                ui_sound::emit(ui_sound::Cue::Back);
            else if (ui->section_index != last_section && ui->section_count > 1)
                ui_sound::emit(ui_sound::Cue::Nav,
                               1.0f - (float)ui->section_index / (float)(ui->section_count - 1));
            else if (ui->in_section && ui->row_index != last_row && count > 1)
                ui_sound::emit(ui_sound::Cue::Nav,
                               1.0f - (float)ui->row_index / (float)(count - 1));
        }
        last_section = ui->section_index;
        last_row = ui->row_index;
        last_depth = ui->page_depth;
        last_in = ui->in_section;
    }
    open_t = ui_motion::approach(open_t, 1.0f, ui_motion::kMed);
    const float open_in = ui_motion::ease_out(open_t);

    ImGui::GetBackgroundDrawList()->AddRectFilled(
        ImVec2(0.0f, 0.0f), display,
        IM_COL32(0, 0, 0, static_cast<int>(255.0f * ui->dim * open_in + 0.5f)));
    {   // The title's [ambient] look drifts over the dimmed game, behind the
        // panel, fading in with the menu (theme_game.ini, ui_ambient.h).
        const LauncherAmbient *a = launcher_theme_game_ambient();
        ui_ambient::Style s;
        s.preset = ui_ambient::preset_from_name(a->style);
        s.density = a->density;
        const LngColor &mote = (a->set_mask & LAUNCHER_AMBIENT_MOTE) ? a->mote : theme.text;
        const LngColor &glow = (a->set_mask & LAUNCHER_AMBIENT_GLOW) ? a->glow : theme.accent2;
        const LngColor &beam = (a->set_mask & LAUNCHER_AMBIENT_BEAM) ? a->beam : theme.text;
        s.mote = col(mote);
        s.glow = col(glow);
        s.beam = col(beam);
        s.hour = a->hour;
        ui_ambient::Field &field = ui_ambient::menu_field();
        const ImVec2 pointer = ImGui::IsMousePosValid() ? io.MousePos : ImVec2(-FLT_MAX, -FLT_MAX);
        field.step(ImVec2(0.0f, 0.0f), display, s, pointer, io.DeltaTime);
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && ImGui::IsMousePosValid())
            field.ripple(io.MousePos, 0.6f);
        field.draw_back(ImGui::GetBackgroundDrawList(), 0.7f * open_in, 0.55f);
    }

    const float short_axis = std::min(display.x, display.y);
    // The host owns framebuffer/DPI coordinates. Size the desktop menu in
    // that same space, so a 1800-line game does not retain a 680-line panel
    // and tiny controls. Keep ordinary and small-window layouts unchanged.
    const float desktop_scale = touch_friendly
        ? 1.0f : recomp_runtime_ui_desktop_scale(display.x, display.y, ui->scale);
    const float touch_row_height =
        std::clamp(short_axis * 0.085f, 92.0f, 124.0f);
    const float metric_scale =
        touch_friendly ? touch_row_height / theme.row_height : desktop_scale;
    if (metric_scale != 1.0f) {
        theme.row_height *= metric_scale;
        theme.spacing_sm *= metric_scale;
        theme.spacing_md *= metric_scale;
        theme.spacing_lg *= metric_scale;
        theme.radius_sm *= metric_scale;
        theme.radius_lg *= metric_scale;
    }
    // A short window, or a big Menu size: spend the height on the rows.
    const bool compact = g_skin && !touch_friendly && display.y < 560.0f * desktop_scale;
    const float margin = touch_friendly
        ? std::max(20.0f, short_axis * 0.025f)
        : (compact ? 12.0f : 24.0f) * desktop_scale;
    // A skin's bigger header and boxed values need a little more room.
    const float max_width = touch_friendly ? display.x : (g_skin ? 900.0f : 780.0f) * desktop_scale;
    const float max_height = touch_friendly ? display.y : (g_skin ? 640.0f : 560.0f) * desktop_scale;
    const float width = display.x - margin * 2.0f < max_width
                            ? display.x - margin * 2.0f
                            : max_width;
    const float height = display.y - margin * 2.0f < max_height
                             ? display.y - margin * 2.0f
                             : max_height;
    const bool wide = width >= (touch_friendly ? 900.0f : 640.0f * desktop_scale);
    ImGui::SetNextWindowPos(ImVec2(display.x * 0.5f,
                                   display.y * 0.5f + (1.0f - open_in) * theme.spacing_lg),
                            ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(width, height), ImGuiCond_Always);

    push_runtime_style(theme, touch_friendly, ui->opacity, desktop_scale);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * open_in);
    if (g_skin) {   // a slim scrollbar in the title's own colours
        ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, touch_friendly ? ImGui::GetStyle().ScrollbarSize
                                                                        : 10.0f * desktop_scale);
        ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, col(theme.border));
        ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered, col(theme.accent, 0.7f));
        ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabActive, col(theme.accent));
    }
    // The host drives selection through recomp_runtime_ui_handle_input. ImGui's
    // own keyboard/gamepad navigation would move a second, hidden cursor over
    // the same rows, and Enter / A would activate whichever row that one is
    // on. A text row being edited still needs the keyboard.
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration |
                                   ImGuiWindowFlags_NoMove |
                                   ImGuiWindowFlags_NoSavedSettings |
                                   (ui->editing_text ? 0 : ImGuiWindowFlags_NoNavInputs);
    if (ImGui::Begin("##recomp-runtime-ui", nullptr, flags)) {
        float menu_font_scale = 1.0f;
        if (touch_friendly) {
            // Scale toward a phone-readable physical size regardless of any
            // host-wide DPI scale already applied to the ImGui context.
            const float target_font_px =
                std::clamp(short_axis * 0.036f, 34.0f, 48.0f);
            const float base_font_px =
                ImGui::GetFont()->FontSize * ImGui::GetFont()->Scale *
                io.FontGlobalScale;
            menu_font_scale =
                std::clamp(target_font_px / base_font_px, 1.0f, 4.0f);
        } else {
            // Text at kMenuBodyPx x the window's scale, whatever size the
            // host's font was rastered at and whatever global scale it already
            // applies. Assigned absolutely every frame, so resizing cannot
            // accumulate it.
            const float base_font_px =
                ImGui::GetFont()->FontSize * ImGui::GetFont()->Scale *
                (io.FontGlobalScale > 0.0f ? io.FontGlobalScale : 1.0f);
            menu_font_scale = kMenuBodyPx * desktop_scale / base_font_px;
        }
        ImGui::SetWindowFontScale(menu_font_scale);
        // Header: the title larger, beside the accent tick; the subtitle
        // muted at the right on the same line; a hairline under both.
        if (g_skin) {
            skin_header(ui, theme, compact);
        } else {
            const ImVec2 p = ImGui::GetCursorScreenPos();
            const float body_h = ImGui::GetTextLineHeight();
            ImGui::SetWindowFontScale(menu_font_scale * 1.3f);
            const float title_h = ImGui::GetTextLineHeight();
            const float tick = std::max(3.0f, theme.spacing_sm * 0.45f);
            ImGui::GetWindowDrawList()->AddRectFilled(
                ImVec2(p.x, p.y + title_h * 0.16f), ImVec2(p.x + tick, p.y + title_h * 0.86f),
                u32(theme.accent), tick * 0.5f);
            ImGui::SetCursorScreenPos(ImVec2(p.x + tick + theme.spacing_sm, p.y));
            ImGui::TextUnformatted(ui->config.title ? ui->config.title : "Settings");
            ImGui::SetWindowFontScale(menu_font_scale);
            if (ui->config.subtitle && ui->config.subtitle[0]) {
                const float subtitle_w = ImGui::CalcTextSize(ui->config.subtitle).x;
                ImGui::SetCursorScreenPos(ImVec2(
                    p.x + ImGui::GetContentRegionAvail().x - subtitle_w,
                    p.y + (title_h - body_h) * 0.5f));
                ImGui::TextDisabled("%s", ui->config.subtitle);
            }
            ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + title_h + theme.spacing_sm * 0.75f));
            hairline(theme);
            ImGui::Dummy(ImVec2(0.0f, theme.spacing_sm * 0.25f));
        }

        // The footer's control hints, each a key cap and what it does. They
        // fall back to one wrapped line when the caps would not fit.
        struct Hint { const char *key; const char *what; };
        const Hint hints[] = {
            {ui->config.accept_label ? ui->config.accept_label : "Select", "Select"},
            {ui->config.back_label ? ui->config.back_label : "Back", "Back"},
            {"D-pad / Arrows", "Navigate"},
        };
        const float cap_pad_x = theme.spacing_sm * 0.75f;
        const float cap_pad_y = theme.spacing_sm * 0.35f;
        const float cap_gap = theme.spacing_sm * 0.6f;
        const float hint_gap = theme.spacing_md;
        const float cap_h = ImGui::GetTextLineHeight() + cap_pad_y * 2.0f;
        float caps_w = 0.0f;
        for (const Hint &h : hints)
            caps_w += ImGui::CalcTextSize(h.key).x + cap_pad_x * 2.0f + cap_gap +
                      ImGui::CalcTextSize(h.what).x + hint_gap;
        caps_w -= hint_gap;
        const float close_h = touch_friendly
            ? std::max(ImGui::GetFrameHeight(), theme.row_height * 0.82f)
            : g_skin ? theme.row_height * 0.86f
            : std::max(ImGui::GetFrameHeight(), cap_h);
        const char *close_label = "Resume";
        const float available_w = ImGui::GetContentRegionAvail().x;
        const float wanted_close_w = touch_friendly
            ? std::max(320.0f, ImGui::CalcTextSize(close_label).x + theme.spacing_lg * 2.0f)
            : ImGui::CalcTextSize(close_label).x + theme.spacing_lg * (g_skin ? 3.0f : 2.0f);
        const float close_w = std::min(wanted_close_w, available_w * 0.4f);
        const float text_w = std::max(1.0f, available_w - close_w - ImGui::GetStyle().ItemSpacing.x);
        char hint[384];
        if (touch_friendly) {
            std::snprintf(hint, sizeof hint, "Tap a section or setting");
        } else {
            std::snprintf(hint, sizeof hint, "%s  Select    %s  Back    D-pad / Arrows  Navigate",
                ui->config.accept_label ? ui->config.accept_label : "Select",
                ui->config.back_label ? ui->config.back_label : "Back");
        }
        const bool caps = !touch_friendly && caps_w <= text_w;
        float text_h = caps ? cap_h : ImGui::CalcTextSize(hint, nullptr, false, text_w).y;
        if (ui->status_frames)
            text_h += ImGui::GetStyle().ItemSpacing.y +
                      ImGui::CalcTextSize(ui->status, nullptr, false, text_w).y;
        // Skinned, a status takes the hints' place, so the page keeps still.
        if (g_skin) text_h = caps ? cap_h : ImGui::CalcTextSize(hint, nullptr, false, text_w).y;
        const float footer_content_h = std::max(text_h, close_h);
        const float footer_h = footer_content_h + theme.spacing_lg + 2.0f;
        const float content_h = std::max(1.0f, ImGui::GetContentRegionAvail().y - footer_h);
        if (wide) {
            const float sidebar_w = touch_friendly
                ? std::clamp(width * 0.20f, 280.0f, 520.0f)
                : 190.0f * desktop_scale;
            // As the launcher's settings: no boxes, the section list on the
            // left, a hairline, then the rows under a tracked title.
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
            ImGui::BeginChild("##sections", ImVec2(sidebar_w, content_h), false);
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,
                                ImVec2(ImGui::GetStyle().ItemSpacing.x, theme.spacing_sm * 0.4f));
            float entry_h = touch_friendly ? theme.row_height : theme.row_height * 0.8f;
            if (g_skin && !touch_friendly && ui->section_count) {
                // Closer together before the list has to scroll.
                const float fit = content_h / (float)ui->section_count - ImGui::GetStyle().ItemSpacing.y;
                entry_h = std::clamp(std::floor(fit), theme.row_height * 0.6f, entry_h);
            }
            draw_sections(ui, theme, false, entry_h);
            ImGui::PopStyleVar();
            ImGui::EndChild();
            ImGui::SameLine(0.0f, theme.spacing_lg);
            {
                const ImVec2 p = ImGui::GetCursorScreenPos();
                const float x = p.x - theme.spacing_lg * 0.5f;
                ImGui::GetWindowDrawList()->AddLine(ImVec2(x, p.y), ImVec2(x, p.y + content_h),
                                                    u32(theme.border, 0.7f), 1.0f);
            }
            ImGui::BeginChild("##items", ImVec2(0.0f, content_h), false);
            char page_title[256];
            recomp_runtime_ui_page_title(ui, page_title, sizeof(page_title));
            if (ui->page[0]) {
                if (back_button(theme)) recomp_runtime_ui_leave_folder(ui);
                ImGui::SameLine();
            }
            tracked_title(page_title, theme);
            ImGui::Dummy(ImVec2(0.0f, theme.spacing_sm * 0.5f));
            draw_items(ui, theme, touch_friendly, desktop_scale);
            ImGui::EndChild();
            ImGui::PopStyleColor();
        } else {
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
            ImGui::BeginChild("##content", ImVec2(0.0f, content_h), false);
            if (ui->in_section) {
                if (back_button(theme) &&
                    !recomp_runtime_ui_leave_folder(ui))
                    recomp_runtime_ui_leave_section(ui);
                ImGui::SameLine();
                char page_title[256];
                recomp_runtime_ui_page_title(ui, page_title, sizeof(page_title));
                if (g_skin) {
                    tracked_title(page_title, theme);
                } else {
                    ImGui::TextUnformatted(page_title);
                    ImGui::Separator();
                }
                draw_items(ui, theme, touch_friendly, desktop_scale);
            } else {
                draw_sections(ui, theme, true, theme.row_height);
            }
            ImGui::EndChild();
            ImGui::PopStyleColor();
        }

        hairline(theme);
        // Text owns its own wrapping region; it cannot run behind Resume.
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
        ImGui::BeginChild("##footer", ImVec2(text_w, footer_content_h), false,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        ImGui::PushTextWrapPos(0.0f);
        if (g_skin && ui->status_frames) {
            float px = RecompRuntimeUiSkin::kKickerPx * theme.spacing_sm / 8.0f;
            const float w = skin_text_size(g_skin->kicker, px, ui->status).x;
            if (w > text_w) px *= text_w / w;
            const ImVec2 at = ImGui::GetCursorScreenPos();
            skin_text(ImGui::GetWindowDrawList(), g_skin->kicker, px,
                      ImVec2(at.x, at.y + (footer_content_h - skin_text_size(g_skin->kicker, px, "A").y) * 0.5f),
                      fade_u32(theme.accent2, 1.0f), ui->status);
        } else if (caps) {
            ImDrawList *draw = ImGui::GetWindowDrawList();
            ImVec2 at = ImGui::GetCursorScreenPos();
            if (g_skin) at.y += (footer_content_h - cap_h) * 0.5f;
            for (const Hint &h : hints) {
                const ImVec2 key_size = ImGui::CalcTextSize(h.key);
                const ImVec2 cap_max(at.x + key_size.x + cap_pad_x * 2.0f, at.y + cap_h);
                draw->AddRectFilled(at, cap_max, u32(theme.control), theme.radius_sm);
                draw->AddRect(at, cap_max, u32(theme.border, 0.8f), theme.radius_sm, 0, 1.0f);
                draw->AddText(ImVec2(at.x + cap_pad_x, at.y + cap_pad_y), u32(theme.text), h.key);
                draw->AddText(ImVec2(cap_max.x + cap_gap, at.y + cap_pad_y),
                              u32(theme.text_muted), h.what);
                at.x = cap_max.x + cap_gap + ImGui::CalcTextSize(h.what).x + hint_gap;
            }
            ImGui::Dummy(ImVec2(caps_w, cap_h));
        } else {
            ImGui::TextDisabled("%s", hint);
        }
        if (ui->status_frames) {
            if (!g_skin) {
                ImGui::PushStyleColor(ImGuiCol_Text, col(theme.accent2));
                ImGui::TextUnformatted(ui->status);
                ImGui::PopStyleColor();
            }
            recomp_runtime_ui_advance_status(ui, ImGui::GetIO().DeltaTime * 60.0f);
        }
        ImGui::PopTextWrapPos();
        ImGui::EndChild();
        ImGui::PopStyleColor();
        ImGui::SameLine();
        // Resume is the menu's one primary action: the accent fill.
        {
            const ImVec4 accent = col(theme.accent);
            const float resume_r = std::max(theme.radius_sm, theme.radius_lg * 0.7f);
            ImGui::PushStyleColor(ImGuiCol_Button, accent);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
                                  ImVec4(accent.x + (1.0f - accent.x) * 0.14f,
                                         accent.y + (1.0f - accent.y) * 0.14f,
                                         accent.z + (1.0f - accent.z) * 0.14f, accent.w));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, col(theme.accent_dim));
            ImGui::PushStyleColor(ImGuiCol_Text, col(theme.accent_text));
            ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0, 0, 0, 0));
            if (g_skin) ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, resume_r);
            if (ImGui::Button(g_skin ? "##resume" : close_label, ImVec2(close_w, close_h)))
                recomp_runtime_ui_close(ui);
            if (g_skin) {   // the launcher's PLAY: the big face, a gold line just inside
                ImGui::PopStyleVar();
                const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
                const float in = theme.spacing_sm * 0.4f, px = theme.spacing_sm * 2.4f;
                const ImVec2 size = skin_text_size(g_skin->title, px, close_label);
                ImDrawList *draw = ImGui::GetWindowDrawList();
                draw->AddRect(ImVec2(a.x + in, a.y + in), ImVec2(b.x - in, b.y - in),
                              fade_u32(theme.accent2, 0.65f), std::max(0.0f, resume_r - in), 0,
                              std::max(1.0f, theme.spacing_sm * 0.16f));
                skin_text(draw, g_skin->title, px,
                          ImVec2((a.x + b.x - size.x) * 0.5f, (a.y + b.y - size.y) * 0.5f),
                          fade_u32(theme.accent_text, 1.0f), close_label);
            }
            ImGui::PopStyleColor(5);
        }
    }
    ImGui::End();
    if (g_skin) {
        ImGui::PopStyleColor(4);
        ImGui::PopStyleVar();
    }
    ImGui::PopStyleVar();   // the opening fade
    pop_runtime_style();
    // Over the menu too: a shortcut can still answer while it is open.
    if (recomp_runtime_ui_toast_visible(ui)) draw_toast(ui, theme);
}
