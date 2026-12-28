// launcher_shell_support.inc -- [support]: a small button in the title strip
// that opens the project's donation page in the player's browser. Drawn here:
// nothing is fetched, and nothing leaves the launcher until it is pressed.
void shell_transform_since(ImDrawList* dl, int start, ImVec2 c, float angle, float scale);

LngColor shell_support_color(const LauncherTheme& th) {
    const LauncherSupport* s = launcher_theme_game_support();
    return s->has_color ? s->color : th.accent2;
}
LngColor shell_mix(const LngColor& a, const LngColor& b, float t) {
    return lng_rgba(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t);
}

// The mark standing on `foot`, `h` tall: a mug, or a diaper ([support] art), and
// what rises off it. `lift`, 0 to 1, is how far it is pointed at.
void shell_support_art(ImDrawList* dl, const LauncherTheme& th, ImVec2 foot, float h, float lift) {
    const bool still = ui_motion::reduced(), diaper = launcher_theme_game_support()->diaper != 0;
    const float now = still ? 0.0f : (float)ImGui::GetTime();
    const LngColor glaze = shell_support_color(th), white = lng_rgba(1, 1, 1, 1), ink = shell_mix(th.background, lng_rgba(0, 0, 0, 1), 0.3f);
    const float line = std::max(px(1.2f), h * 0.045f);

    // Steam: soft puffs along a slow wave, thinning out as it climbs. A diaper's is green.
    const LngColor mist = diaper ? lng_rgba(0.76f, 0.90f, 0.36f, 1.0f) : shell_mix(white, glaze, 0.15f);
    const int wisps = diaper ? 3 : 2, puffs = 18;
    for (int s = 0; s < wisps; ++s) {
        const float x0 = foot.x + (s - (wisps - 1) * 0.5f) * h * (diaper ? 0.42f : 0.27f), top = foot.y - h * (diaper ? 0.88f : 0.87f);
        const float reach = h * (0.72f + 0.16f * lift) * (s == 1 ? 1.12f : 1.0f);
        for (int i = 0; i < puffs; ++i) {
            const float t = (i + 0.5f) / puffs, fade = std::sin(3.14159f * std::pow(t, 0.7f));
            const float wave = std::sin(t * 6.0f - now * 2.0f + s * 2.1f) * h * 0.09f * (0.4f + t);
            dl->AddCircleFilled(ImVec2(x0 + wave, top - t * reach), h * (0.045f + 0.04f * t), imcol(mist, (diaper ? 0.34f + 0.16f * lift : 0.18f + 0.10f * lift) * fade), 10);
        }
    }

    if (diaper) {
        const auto at = [&](float x, float y) { return ImVec2(foot.x + x * h, foot.y + y * h); };
        const auto shape = [&] {   // the waist, a leg, the seat, the other leg
            dl->PathClear();
            dl->PathLineTo(at(-0.70f, -0.95f));
            dl->PathBezierQuadraticCurveTo(at(0.0f, -0.80f), at(0.70f, -0.95f), 12);
            dl->PathLineTo(at(0.74f, -0.56f));
            dl->PathBezierQuadraticCurveTo(at(0.42f, -0.48f), at(0.40f, -0.16f), 10);
            dl->PathBezierQuadraticCurveTo(at(0.34f, 0.0f), at(0.0f, 0.0f), 8);
            dl->PathBezierQuadraticCurveTo(at(-0.34f, 0.0f), at(-0.40f, -0.16f), 8);
            dl->PathBezierQuadraticCurveTo(at(-0.42f, -0.48f), at(-0.74f, -0.56f), 10);
        };
        shape(); dl->PathStroke(imcol(ink), ImDrawFlags_Closed, line * 2.4f);
        shape(); dl->PathFillConcave(imcol(lng_rgba(0.98f, 0.97f, 0.94f, 1.0f)));
        for (int side = -1; side <= 1; side += 2) {   // the tapes, and a fold by each leg
            dl->AddLine(at(side * 0.72f, -0.75f), at(side * 0.40f, -0.70f), imcol(glaze), h * 0.17f);
            dl->AddBezierQuadratic(at(side * 0.55f, -0.44f), at(side * 0.29f, -0.38f), at(side * 0.27f, -0.12f), imcol(ink, 0.30f), h * 0.05f, 10);
        }
        if (!still) ui_motion::mark_busy();
        return;
    }

    // The mug: its handle, then the body over the handle's ends.
    const float rw = h * 0.50f, bw = h * 0.42f, ry = h * 0.13f, bend = h * 0.15f;
    const ImVec2 rim(foot.x, foot.y - h + ry), grip(foot.x + rw * 0.92f, foot.y - h * 0.47f);
    for (int pass = 0; pass < 2; ++pass) {
        dl->PathEllipticalArcTo(grip, ImVec2(h * 0.24f, h * 0.23f), 0.0f, -1.9f, 1.9f, 24);
        dl->PathStroke(imcol(pass ? shell_mix(glaze, ink, 0.12f) : ink), 0, h * 0.13f + (pass ? 0.0f : line * 2.0f));
    }
    const auto body = [&](float grow, const LngColor& c) {
        dl->PathClear();
        dl->PathLineTo(ImVec2(rim.x - rw - grow, rim.y));
        dl->PathLineTo(ImVec2(foot.x - bw - grow, foot.y - bend));
        dl->PathBezierQuadraticCurveTo(ImVec2(foot.x - bw - grow, foot.y + grow), ImVec2(foot.x - bw + bend, foot.y + grow), 8);
        dl->PathLineTo(ImVec2(foot.x + bw - bend, foot.y + grow));
        dl->PathBezierQuadraticCurveTo(ImVec2(foot.x + bw + grow, foot.y + grow), ImVec2(foot.x + bw + grow, foot.y - bend), 8);
        dl->PathLineTo(ImVec2(rim.x + rw + grow, rim.y));
        dl->PathFillConvex(imcol(c));
    };
    body(line, ink);
    dl->AddEllipseFilled(rim, ImVec2(rw + line, ry + line), imcol(ink), 0.0f, 32);
    body(0.0f, glaze);
    dl->AddEllipseFilled(rim, ImVec2(rw, ry), imcol(shell_mix(glaze, white, 0.45f)), 0.0f, 32);
    dl->AddEllipseFilled(ImVec2(rim.x, rim.y + ry * 0.12f), ImVec2(rw * 0.84f, ry * 0.70f), imcol(lng_rgba(0.24f, 0.13f, 0.09f, 1.0f)), 0.0f, 32);
    if (!still) ui_motion::mark_busy();
}

const char* shell_support_label() {
    const LauncherSupport* s = launcher_theme_game_support();
    return s->label[0] ? s->label : ui_text("Support this project");
}
bool shell_support_offered() { return launcher_theme_game_support()->link[0] != 0; }

// The only way out to the page: a press. A scripted, hidden run only says so.
void shell_support_open(ImVec2 at) {
    const LauncherSupport* s = launcher_theme_game_support();
    ui_ambient::launcher_field().burst(at, 24);
    if (SDL_getenv("LNG_TEST_HIDDEN")) fprintf(stderr, "[support] %s\n", s->link);
    else SDL_OpenURL(s->link);
}
// Where a press leads, by the item just drawn.
void shell_support_tip() {
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    if (!ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) return;
    const char* host = launcher_theme_game_support()->link + 8;   // past https://
    ImGui::SetTooltip("%s %.*s", ui_text("Opens in your browser:"), (int)std::strcspn(host, "/"), host);
}

// The mark, with its words while there is room.
float shell_support_header_width(bool words) {
    if (!shell_support_offered()) return 0.0f;
    return px(46.0f) + (words ? shell_text_size(g_shell_strong, shell_support_label()).x + px(12.0f) : 0.0f);
}
void shell_draw_support_header(const LauncherTheme& th, LauncherPlatform* drag, float x, float mid, float h, float strip_h, bool words) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const char* label = shell_support_label();
    const ImVec2 a(x, mid - h * 0.5f), b(x + shell_support_header_width(words), mid + h * 0.5f);
    const bool pressed = shell_strip_button("##shell_support", ImVec2(a.x, mid - strip_h * 0.5f), ImVec2(b.x, mid + strip_h * 0.5f), a, b);
    if (drag) launcher_platform_add_no_drag(drag, a.x, mid - strip_h * 0.5f, b.x, mid + strip_h * 0.5f);
    const float lift = ui_motion::fade(ImGui::GetItemID(), ImGui::IsItemHovered() || ImGui::IsItemFocused());
    shell_support_tip();
    const LngColor c = shell_support_color(th);
    dl->AddRectFilled(a, b, imcol(th.panel, 0.75f), shell_corner(h * 0.5f));
    dl->AddRectFilled(a, b, imcol(c, 0.12f + 0.20f * lift), shell_corner(h * 0.5f));
    dl->AddRect(a, b, imcol(c, 0.55f + 0.45f * lift), shell_corner(h * 0.5f), 0, px(1.0f));
    const int from = dl->VtxBuffer.Size;
    const ImVec2 foot(a.x + px(21.0f), mid + px(10.0f));
    shell_support_art(dl, th, foot, px(18.0f), lift);
    const float sway = ui_motion::reduced() ? 0.0f : 0.10f * std::sin((float)ImGui::GetTime() * 9.0f);   // pointed at, it waddles
    shell_transform_since(dl, from, foot, sway * lift, 1.0f + 0.12f * lift);
    if (words) {
        const ImVec2 ts = shell_text_size(g_shell_strong, label);
        shell_text(dl, g_shell_strong, ImVec2(a.x + px(42.0f), mid - ts.y * 0.5f), imcol(shell_mix(shell_mix(c, th.text, 0.35f), th.text, lift)), label);
    }
    if (pressed) shell_support_open(foot);
}
