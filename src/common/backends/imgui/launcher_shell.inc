/* launcher_shell.inc -- an opt-in launcher layout drawn around a title's own art.
 *
 * Included by launcher_imgui.cpp, inside its anonymous namespace, just before
 * draw_ui(). Nothing here runs unless the title's theme_game.ini names a layout:
 *
 *   [shell]
 *   style = expedition
 *
 * Without it every console keeps the stock launcher, byte for byte, and an
 * upstream merge only ever meets the few hooks that call in here.
 *
 * "expedition" replaces the marquee header with a brand, a row of tabs and a
 * status pill; puts the title's scene art behind the page; and turns the
 * dashboard into a Play page (headline, a large PLAY, the picture preset and,
 * with a [map] section, a map of the game's progress read from its own save). Controls and Memory Cards become tabs of
 * their own, holding the dashboard's existing panels; Mods, Settings and the
 * other views are reached from the same tabs and draw as they always have.
 */

// ---- fonts ------------------------------------------------------------------
// Built in apply_scale(), after the body font and its merges. Each is null when
// the title names no such font or the file is missing; every user falls back
// to the body font.
ImFont* g_shell_display = nullptr;    // headline and page titles
ImFont* g_shell_brand = nullptr;      // the brand name and PLAY
ImFont* g_shell_kicker = nullptr;     // the handwritten line over the headline
ImFont* g_shell_kicker_sm = nullptr;  // the handwritten line under the brand
ImFont* g_shell_bold = nullptr;       // tabs and card headings
ImFont* g_shell_strong = nullptr;     // bold body text: setting names, lead words
ImFont* g_shell_button = nullptr;     // button labels, when the title names a heading font

bool shell_on() {
    return std::strcmp(launcher_theme_game_shell()->style, "expedition") == 0;
}

std::string shell_asset(const char* rel) {
    return asset((std::string("assets/") + rel).c_str());
}

bool shell_file_exists(const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    std::fclose(f);
    return true;
}

static void shell_add_fonts(float density) {
    g_shell_display = g_shell_brand = g_shell_kicker = g_shell_kicker_sm = g_shell_bold = nullptr;
    g_shell_strong = g_shell_button = nullptr;
    if (!shell_on()) return;
    const LauncherShell* s = launcher_theme_game_shell();
    static const ImWchar kShellRanges[] = {0x0020, 0x00FF, 0x2010, 0x2027, 0};
    auto add = [density](const std::string& path, float size) -> ImFont* {
        if (path.empty() || !shell_file_exists(path)) return nullptr;
        ImFontConfig cfg;
        cfg.OversampleH = 2;
        cfg.OversampleV = 2;
        set_raster_density(cfg, density);
        return ImGui::GetIO().Fonts->AddFontFromFileTTF(path.c_str(), size, &cfg, kShellRanges);
    };
    if (s->display_font[0]) {
        const std::string display = shell_asset(s->display_font);
        g_shell_display = add(display, 54.0f);
        g_shell_brand = add(display, 28.0f);
    }
    if (s->kicker_font[0]) {
        const std::string kicker = shell_asset(s->kicker_font);
        g_shell_kicker = add(kicker, 30.0f);
        g_shell_kicker_sm = add(kicker, 20.0f);
    }
    if (s->bold_font[0]) g_shell_strong = add(shell_asset(s->bold_font), 17.0f * launcher_theme_game_text_scale());
    if (!g_shell_strong) g_shell_strong = add(asset("assets/fonts/LatoLatin-Bold.ttf"), 17.0f);
    if (s->heading_font[0]) g_shell_button = add(shell_asset(s->heading_font), 17.0f);
    g_shell_bold = g_shell_button ? g_shell_button : g_shell_strong;
}

// Handwritten faces often sit high or low in their line. When the title names a
// heading font, its capitals (and the display font's) are moved to the middle of
// the line, so labels are centred in buttons. Run once, after the atlas is built.
static void shell_center_headings() {
    if (!g_shell_button) return;
    for (ImFont* f : {g_shell_button, g_shell_display, g_shell_brand}) {
        const ImFontGlyph* h = f ? f->FindGlyphNoFallback((ImWchar)'H') : nullptr;
        if (!h) continue;
        const float move = f->FontSize * 0.5f - (h->Y0 + h->Y1) * 0.5f;
        for (ImFontGlyph& g : f->Glyphs) { g.Y0 += move; g.Y1 += move; }
    }
}

// [shell] text_scale: the body face and its bold were built this much larger;
// they keep the line height the layout expects. Run once, after the build.
static void shell_fit_text_scale(ImFont* body) {
    const LauncherShell* s = launcher_theme_game_shell();
    const float k = launcher_theme_game_text_scale();
    if (!shell_on() || k == 1.0f) return;
    for (ImFont* f : {s->text_font[0] ? body : nullptr, s->bold_font[0] ? g_shell_strong : nullptr}) {
        if (!f) continue;
        const float line = f->FontSize / k, up = (f->FontSize - line) * 0.5f;
        for (ImFontGlyph& g : f->Glyphs) { g.Y0 -= up; g.Y1 -= up; }
        f->FontSize = line;
    }
}

// The body font's file: the title's own when it names one that is there.
static std::string shell_text_font() {
    const LauncherShell* s = launcher_theme_game_shell();
    if (shell_on() && s->text_font[0]) {
        const std::string own = shell_asset(s->text_font);
        if (shell_file_exists(own)) return own;
    }
    return asset("assets/fonts/LatoLatin-Regular.ttf");
}

// Draws `text` at `p` in `font` (the current font when null); returns its size.
ImVec2 shell_text(ImDrawList* dl, ImFont* font, ImVec2 p, ImU32 c, const char* text,
                  const char* end = nullptr, float scale = 1.0f) {
    ImFont* f = font ? font : ImGui::GetFont();
    const float size = (font ? font->FontSize : ImGui::GetFontSize()) * scale;
    dl->AddText(f, size, p, c, text, end);
    return f->CalcTextSizeA(size, FLT_MAX, 0.0f, text, end);
}

ImVec2 shell_text_size(ImFont* font, const char* text, const char* end = nullptr,
                       float scale = 1.0f) {
    ImFont* f = font ? font : ImGui::GetFont();
    const float size = (font ? font->FontSize : ImGui::GetFontSize()) * scale;
    return f->CalcTextSizeA(size, FLT_MAX, 0.0f, text, end);
}

// ---- art ------------------------------------------------------------------
// Loaded on first use, from the draw: the GL context is current there.
struct ShellArt {
    bool loaded = false;
    LauncherTexture scene{}, calm{}, logo{}, icon{}, map{};
};
ShellArt g_shell_art;

/* The scene small and soft: colour and light without shapes, for behind the
 * pages of rows. A quarter of its size, box-blurred three times each way. */
LauncherTexture shell_soft_picture(const std::string& path) {
    int w = 0, h = 0;
    unsigned char* full = launcher_image_load_rgba(path.c_str(), &w, &h);
    if (!full) return LauncherTexture{};
    const int step = std::max(1, w / 320), sw = w / step, sh = h / step;
    std::vector<unsigned char> a((size_t)sw * sh * 4u, 255), b(a);
    for (int y = 0; y < sh; ++y) for (int x = 0; x < sw; ++x) for (int c = 0; c < 3; ++c) {
        int sum = 0;
        for (int v = 0; v < step; ++v) for (int u = 0; u < step; ++u) sum += full[((size_t)(y * step + v) * w + x * step + u) * 4u + c];
        a[((size_t)y * sw + x) * 4u + c] = (unsigned char)(sum / (step * step));
    }
    launcher_image_free(full);
    const int r = std::max(2, sw / 64);
    // Along the rows into `b` turned on its side; twice that is both ways.
    const auto pass = [r](const std::vector<unsigned char>& from, std::vector<unsigned char>& to, int fw, int fh) {
        for (int y = 0; y < fh; ++y) for (int c = 0; c < 3; ++c) {
            const auto at = [&](int x) { return (int)from[((size_t)y * fw + std::clamp(x, 0, fw - 1)) * 4u + c]; };
            int sum = 0;
            for (int x = -r; x <= r; ++x) sum += at(x);
            for (int x = 0; x < fw; ++x) {
                to[((size_t)x * fh + y) * 4u + c] = (unsigned char)(sum / (2 * r + 1));
                sum += at(x + r + 1) - at(x - r);
            }
        }
    };
    for (int i = 0; i < 3; ++i) { pass(a, b, sw, sh); pass(b, a, sh, sw); }
    return launcher_texture_from_rgba(a.data(), sw, sh);
}

void shell_load_art() {
    if (g_shell_art.loaded) return;
    g_shell_art.loaded = true;
    const LauncherShell* s = launcher_theme_game_shell();
    if (s->scene[0]) {
        g_shell_art.scene = launcher_texture_load(shell_asset(s->scene).c_str());
        g_shell_art.calm = shell_soft_picture(shell_asset(s->scene));
    }
    if (s->logo[0]) g_shell_art.logo = launcher_texture_load(shell_asset(s->logo).c_str());
    if (s->icon[0]) g_shell_art.icon = launcher_texture_load(shell_asset(s->icon).c_str());
    const LauncherMap* map = launcher_theme_game_map();
    if (map->image[0]) g_shell_art.map = launcher_texture_load(shell_asset(map->image).c_str());
}

// `t` scaled to cover [mn, mx] (cropped, centred), into `dl`.
void shell_image_cover(ImDrawList* dl, const LauncherTexture& t, ImVec2 mn, ImVec2 mx,
                       ImU32 tint = IM_COL32_WHITE, float rounding = 0.0f) {
    if (!t.id || t.w <= 0 || t.h <= 0) return;
    const float bw = mx.x - mn.x, bh = mx.y - mn.y;
    if (bw <= 0 || bh <= 0) return;
    const float box = bw / bh, img = (float)t.w / (float)t.h;
    ImVec2 uv0(0, 0), uv1(1, 1);
    if (img > box) {   // wider than the box: crop the sides
        const float keep = box / img;
        uv0.x = (1.0f - keep) * 0.5f;
        uv1.x = 1.0f - uv0.x;
    } else {           // taller: crop top and bottom
        const float keep = img / box;
        uv0.y = (1.0f - keep) * 0.5f;
        uv1.y = 1.0f - uv0.y;
    }
    if (rounding > 0.0f)
        dl->AddImageRounded(tid(t), mn, mx, uv0, uv1, tint, rounding);
    else
        dl->AddImage(tid(t), mn, mx, uv0, uv1, tint);
}

// `t` scaled to fit inside [mn, mx] (whole image, centred); returns where it went.
void shell_image_fit(ImDrawList* dl, const LauncherTexture& t, ImVec2 mn, ImVec2 mx,
                     ImVec2* out_mn = nullptr, ImVec2* out_mx = nullptr) {
    if (!t.id || t.w <= 0 || t.h <= 0) return;
    const float bw = mx.x - mn.x, bh = mx.y - mn.y;
    const float s = std::min(bw / (float)t.w, bh / (float)t.h);
    const float w = t.w * s, h = t.h * s;
    const ImVec2 a(mn.x + (bw - w) * 0.5f, mn.y + (bh - h) * 0.5f), b(a.x + w, a.y + h);
    dl->AddImage(tid(t), a, b);
    if (out_mn) *out_mn = a;
    if (out_mx) *out_mx = b;
}

// The scene behind the whole window, darkened so text over it stays readable:
// most on the left, where the Play page's words sit, and along both edges.
// A page of rows and small print gets the soft scene, darker still.
int shell_active_tab(const LauncherModel* m);
bool shell_scene_calm(const LauncherModel* m);
void shell_draw_scene(const LauncherModel* m, const LauncherTheme& th, ImVec2 pos, ImVec2 size) {
    shell_load_art();
    if (!g_shell_art.scene.id) return;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const ImVec2 mx(pos.x + size.x, pos.y + size.y);
    const LngColor& bg = th.background;
    const float calm = g_shell_art.calm.id
        ? ui_motion::fade(ImGui::GetID("##shell-calm"), shell_scene_calm(m), ui_motion::kSlow) : 0.0f;
    if (calm < 1.0f) shell_image_cover(dl, g_shell_art.scene, pos, mx);
    if (calm > 0.0f) {
        shell_image_cover(dl, g_shell_art.calm, pos, mx, imcol(lng_rgba(1, 1, 1, 1), calm));
        dl->AddRectFilled(pos, mx, imcol(bg, 0.45f * calm));
    }
    // [shell] scene_shade lightens all of it; small print gives back half.
    const float shade = launcher_theme_game_scene_shade();
    const float k = shade + (1.0f - shade) * 0.5f * calm;
    const float mid = pos.x + size.x * 0.62f;
    dl->AddRectFilledMultiColor(pos, ImVec2(mid, mx.y), imcol(bg, 0.94f * k), imcol(bg, 0.72f * k),
                                imcol(bg, 0.72f * k), imcol(bg, 0.94f * k));
    dl->AddRectFilledMultiColor(ImVec2(mid, pos.y), mx, imcol(bg, 0.72f * k), imcol(bg, 0.50f * k),
                                imcol(bg, 0.50f * k), imcol(bg, 0.72f * k));
    const float band = size.y * 0.22f;
    dl->AddRectFilledMultiColor(pos, ImVec2(mx.x, pos.y + band), imcol(bg, 0.85f * k), imcol(bg, 0.85f * k),
                                imcol(bg, 0.0f), imcol(bg, 0.0f));
    dl->AddRectFilledMultiColor(ImVec2(pos.x, mx.y - band), mx, imcol(bg, 0.0f), imcol(bg, 0.0f),
                                imcol(bg, 0.9f * k), imcol(bg, 0.9f * k));
}

// ---- tabs -----------------------------------------------------------------
enum ShellTab {
    SHELL_TAB_PLAY = 0,
    SHELL_TAB_CONTROLS,
    SHELL_TAB_CARDS,
    SHELL_TAB_MODS,
    SHELL_TAB_SETTINGS,
    SHELL_TAB_CONTENT,
    SHELL_TAB_ASSIST,
    SHELL_TAB_NETPLAY,
    SHELL_TAB_CREDITS,
    SHELL_TAB_DISC,    // [disc]
    SHELL_TAB_FINDS,   // [finds]; last, so the narrowest window gives it up first
    SHELL_TAB__COUNT,
};

// The dashboard is split: Play, Controls, Memory Cards, the disc and the finds
// all draw in the dashboard view, and this says which.
int g_shell_dash_tab = SHELL_TAB_PLAY;

int shell_active_tab(const LauncherModel* m) {
    switch (m->view) {
        case LNG_VIEW_DASHBOARD: return g_shell_dash_tab;
        case LNG_VIEW_CONTROLLER: return SHELL_TAB_CONTROLS;
        case LNG_VIEW_MODS: return SHELL_TAB_MODS;
        case LNG_VIEW_SETTINGS: return SHELL_TAB_SETTINGS;
        case LNG_VIEW_CUSTOM_CONTENT: return SHELL_TAB_CONTENT;
        case LNG_VIEW_ASSIST_TOOLS: return SHELL_TAB_ASSIST;
        case LNG_VIEW_CREDITS: return SHELL_TAB_CREDITS;
        case LNG_VIEW_NETPLAY:
        case LNG_VIEW_NETPLAY_MODE:
        case LNG_VIEW_NETPLAY_SIGNIN:
        case LNG_VIEW_LOBBY: return SHELL_TAB_NETPLAY;
        default: return SHELL_TAB_PLAY;
    }
}

// Every page but Play, the disc and the finds, which are pictures themselves.
bool shell_scene_calm(const LauncherModel* m) {
    const int tab = shell_active_tab(m);
    return tab != SHELL_TAB_PLAY && tab != SHELL_TAB_FINDS && tab != SHELL_TAB_DISC;
}

bool shell_disc_offered();   // launcher_shell_disc.inc
bool shell_tab_offered(const LauncherModel* m, int tab) {
    const SystemProfile* prof = (const SystemProfile*)m->profile;
    switch (tab) {
        case SHELL_TAB_CONTROLS: return prof && find_composed(prof->panels_dashboard, "controller", (LauncherModel*)m);
        case SHELL_TAB_CARDS: return prof && find_composed(prof->panels_dashboard, "save", (LauncherModel*)m);
        case SHELL_TAB_MODS: return m->mods != nullptr;
        case SHELL_TAB_CONTENT: return launcher_model_custom_content_available(m);
        case SHELL_TAB_ASSIST: return m->has_assist_tools;
        case SHELL_TAB_NETPLAY: return m->netplay_supported;
        case SHELL_TAB_CREDITS: return m->credits_text && m->credits_text[0];
        case SHELL_TAB_DISC: return shell_disc_offered();
        case SHELL_TAB_FINDS: return launcher_theme_game_finds()->count + launcher_theme_game_finds()->pictures + launcher_theme_game_finds()->sounds + launcher_theme_game_finds()->notes > 0;
        default: return true;
    }
}

const char* shell_tab_label(int tab) {
    switch (tab) {
        case SHELL_TAB_PLAY: return "Play";
        case SHELL_TAB_CONTROLS: return "Controls";
        case SHELL_TAB_CARDS: return "Memory Cards";
        case SHELL_TAB_MODS: return "Mods";
        case SHELL_TAB_SETTINGS: return "Settings";
        case SHELL_TAB_CONTENT: return "Custom Content";
        case SHELL_TAB_ASSIST: return "Assist Tools";
        case SHELL_TAB_NETPLAY: return "Netplay";
        case SHELL_TAB_CREDITS: return "Credits";
        case SHELL_TAB_DISC: return launcher_theme_game_disc()->title[0] ? launcher_theme_game_disc()->title : "On the Disc";
        case SHELL_TAB_FINDS: return launcher_theme_game_finds()->title[0] ? launcher_theme_game_finds()->title : "Hidden Finds";
        default: return "";
    }
}

void shell_open_tab(LauncherModel* m, int tab) {
    switch (tab) {
        case SHELL_TAB_PLAY:
        case SHELL_TAB_CONTROLS:
        case SHELL_TAB_CARDS:
        case SHELL_TAB_DISC:
        case SHELL_TAB_FINDS:
            g_shell_dash_tab = tab;
            launcher_model_set_view(m, LNG_VIEW_DASHBOARD);
            break;
        case SHELL_TAB_MODS:
            if (launcher_model_can_open_mods(m)) launcher_model_set_view(m, LNG_VIEW_MODS);
            break;
        case SHELL_TAB_SETTINGS: launcher_model_set_view(m, LNG_VIEW_SETTINGS); break;
        case SHELL_TAB_CONTENT: launcher_model_set_view(m, LNG_VIEW_CUSTOM_CONTENT); break;
        case SHELL_TAB_ASSIST: launcher_model_set_view(m, LNG_VIEW_ASSIST_TOOLS); break;
        case SHELL_TAB_NETPLAY: launcher_model_set_view(m, LNG_VIEW_NETPLAY_MODE); break;
        case SHELL_TAB_CREDITS: launcher_model_set_view(m, LNG_VIEW_CREDITS); break;
        default: break;
    }
}

static void psx_open_controls_page(LauncherModel* m) { shell_open_tab(m, SHELL_TAB_CONTROLS); }

// ---- moving by controller ----------------------------------------------------
// Dear ImGui moves to whatever is nearest on screen, which is right among rows
// and wrong between regions: from the last tab, Down led to whatever happened to
// be under it. The shell gives every page the same few rules over that:
//   L1/R1        the tab before or after, from anywhere
//   L2/R2        the same for the open page's own tabs
//   Start, B     PLAY; B on a page inside a page goes back out of it first
//   Down         from the title strip: the page's main item
//   Up           into a row of tabs: the open one, not the nearest
//   Play page    two columns: Up and Down run down the left one, Right goes to
//                the map's chips and Left comes back to PLAY
//   A long list  (everything on the disc) Right from its right edge goes to the
//                stage, and Left from there back to what is chosen
// and a page opened with the pad starts on its main item. The arrow keys share
// all of it but the shoulder buttons.
struct ShellNavSpot {
    ImGuiID id = 0, scope = 0;
    ImGuiWindow* window = nullptr;
    ImRect rel;
    int frame = -10;
    bool live() const { return id && frame >= ImGui::GetFrameCount() - 1; }
};
ShellNavSpot g_nav_tab, g_nav_sub, g_nav_play, g_nav_list;   // the open tab, the page's own open tab, PLAY, the find on show
ShellNavSpot g_nav_stage;                           // the stage's first control
std::vector<ImGuiID> g_nav_edge;                    // a long list's right edge
std::vector<ImGuiID> g_nav_strip, g_nav_subs;       // everything in the title strip, and in the page's own row
std::vector<ShellNavSpot> g_nav_column, g_nav_chips, g_nav_foot;   // the Play page: its left column from PLAY down, the chips, the preset under them
bool g_nav_home = false;                            // go to the page's main item once it is drawn
bool g_nav_back = false;                            // this frame's B was used up
bool shell_nav_took_back() { return g_nav_back; }
int g_nav_sub_step = 0;                             // L2/R2, for the page to take

// Notes the item just drawn.
void shell_nav_note(ShellNavSpot& s) {
    const ImGuiContext& g = *ImGui::GetCurrentContext();
    s.id = g.LastItemData.ID;
    s.scope = g.CurrentFocusScopeId;
    s.window = g.CurrentWindow;
    s.rel = ImGui::WindowRectAbsToRel(g.CurrentWindow, g.LastItemData.NavRect);
    s.frame = ImGui::GetFrameCount();
}
void shell_nav_note_sub(bool open) {
    if (!shell_on()) return;
    g_nav_subs.push_back(ImGui::GetItemID());
    if (open) shell_nav_note(g_nav_sub);
}
void shell_nav_note(std::vector<ShellNavSpot>& row) { row.emplace_back(); shell_nav_note(row.back()); }
int shell_nav_find(const std::vector<ShellNavSpot>& row, ImGuiID id) {
    for (size_t i = 0; i < row.size(); ++i) if (id && row[i].id == id) return (int)i;
    return -1;
}
bool shell_nav_go(const ShellNavSpot& s) {
    if (!s.live()) return false;
    ImGui::FocusWindow(s.window);
    ImGui::SetNavID(s.id, ImGuiNavLayer_Main, s.scope, s.rel);
    ImGui::ScrollToRectEx(s.window, ImGui::WindowRectRelToAbs(s.window, s.rel));   // Dear ImGui lets go of a focus out of view
    return true;
}
bool shell_nav_has(const std::vector<ImGuiID>& ids, ImGuiID id) { return id && std::find(ids.begin(), ids.end(), id) != ids.end(); }
// The next item drawn is the page's main one.
void shell_nav_first_here() {
    if (!g_nav_home) return;
    g_nav_home = false;
    ImGui::SetKeyboardFocusHere();
}
int shell_nav_take_step() {
    const int step = g_nav_sub_step;
    g_nav_sub_step = 0;
    return step;
}
// Which of a page's own tabs L2 or R2 asks for, from the one open now.
int shell_nav_sub_step(int open, int count, const std::function<bool(int)>& offered) {
    const int step = shell_nav_take_step();
    if (step) for (int i = open + step; i >= 0 && i < count; i += step) {
        if (!offered(i)) continue;
        g_nav_home = true;   // onto its name
        return i;
    }
    return open;
}
// Whether to name the shoulder buttons: only while a controller is steering.
bool shell_nav_hints() {
    const ImGuiContext& g = *ImGui::GetCurrentContext();
    return g.NavInputSource == ImGuiInputSource_Gamepad && ImGui::GetIO().NavVisible && (g.IO.ConfigFlags & ImGuiConfigFlags_NavEnableGamepad);
}
// A shoulder button's name on a small key, centred on `c`. Returns its width.
float shell_nav_key(ImDrawList* dl, const LngColor& ink, ImVec2 c, const char* name) {
    ImFont* f = ImGui::GetFont();
    const float size = ImGui::GetFontSize() * 0.72f;
    const ImVec2 ts = f->CalcTextSizeA(size, FLT_MAX, 0.0f, name);
    const ImVec2 half(ts.x * 0.5f + px(5.0f), ts.y * 0.5f + px(2.0f));
    dl->AddRect(ImVec2(c.x - half.x, c.y - half.y), ImVec2(c.x + half.x, c.y + half.y), imcol(ink, 0.7f), px(4.0f), 0, px(1.0f));
    dl->AddText(f, size, ImVec2(c.x - ts.x * 0.5f, c.y - ts.y * 0.5f), imcol(ink), name);
    return half.x * 2.0f;
}

bool shell_play_page(const LauncherModel* m);
bool shell_tab_enabled(const LauncherModel* m, int tab) {
    if (m->view == LNG_VIEW_LOBBY && tab != shell_active_tab(m)) return false;   // a seat is left from the footer
    return tab != SHELL_TAB_MODS || launcher_model_can_open_mods(m);
}

// Where the Play page's own rules send a press, or null to leave it to Dear ImGui.
const ShellNavSpot* shell_nav_play_page(ImGuiDir dir, ImGuiID now) {
    const int row = shell_nav_find(g_nav_column, now), chip = shell_nav_find(g_nav_chips, now), foot = shell_nav_find(g_nav_foot, now);
    if (row >= 0) {
        const bool last = row + 1 == (int)g_nav_column.size();
        if (dir == ImGuiDir_Up) return row > 0 ? &g_nav_column[row - 1] : &g_nav_tab;   // not over to what stands higher beside it
        if (dir == ImGuiDir_Down) return !last ? &g_nav_column[row + 1] : g_nav_foot.empty() ? nullptr : &g_nav_foot[0];
        if (dir == ImGuiDir_Right && row > 0 && last && !g_nav_foot.empty()) return &g_nav_foot[0];   // level with it
        if (dir == ImGuiDir_Right && !g_nav_chips.empty()) return &g_nav_chips[0];
    }
    if ((chip == 0 || foot == 0) && dir == ImGuiDir_Left && !g_nav_column.empty()) return chip == 0 ? &g_nav_column[0] : &g_nav_column.back();
    if (chip >= 0 && dir == ImGuiDir_Up) return &g_nav_tab;   // the map, over them, is the mouse's
    return nullptr;
}

// Before anything is drawn. Dear ImGui has moved the focus for the last press
// by now, and has only asked for this one's.
void shell_nav_begin(LauncherModel* m) {
    static ImGuiID was = 0;
    static ImGuiDir was_dir = ImGuiDir_None;
    static int was_page = -1;
    static bool was_visible = false;
    ImGuiContext& g = *ImGui::GetCurrentContext();
    g_nav_back = false;
    g_nav_sub_step = 0;
    const int page = (int)m->view * 64 + (m->view == LNG_VIEW_DASHBOARD ? g_shell_dash_tab : 0);
    // Opened from the page before: with the pad it starts on its main item. So
    // does the launcher itself, unseen until a pad or the keyboard is used.
    if (page != was_page && (was_page < 0 || ImGui::GetIO().NavVisible)) g_nav_home = true;
    was_page = page;
    const bool busy = ImGui::GetIO().WantTextInput || ImGui::IsAnyItemActive() || m->capturing || m->hk_capturing ||
        ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
    if (!busy) {
        const ImGuiID now = g.NavId;
        // With face-left down, Dear ImGui reads L1 and R1 as its window switcher.
        if ((g.IO.ConfigFlags & ImGuiConfigFlags_NavEnableGamepad) && !ImGui::IsKeyDown(ImGuiKey_GamepadFaceLeft)) {
            const int step = (int)ImGui::IsKeyPressed(ImGuiKey_GamepadR1, false) - (int)ImGui::IsKeyPressed(ImGuiKey_GamepadL1, false);
            const int open = shell_active_tab(m);
            if (step) for (int i = open + step; i >= 0 && i < SHELL_TAB__COUNT; i += step) {
                if (!shell_tab_offered(m, i) || !shell_tab_enabled(m, i)) continue;
                shell_open_tab(m, i);
                g_nav_home = true;
                break;
            }
            g_nav_sub_step = (int)ImGui::IsKeyPressed(ImGuiKey_GamepadR2, false) - (int)ImGui::IsKeyPressed(ImGuiKey_GamepadL2, false);
        }
        if (m->view == LNG_VIEW_CONTROLLER && !ImGui::IsKeyPressed(ImGuiKey_GamepadStart, false) && rui_nav_rehome_to_play()) {
            shell_open_tab(m, SHELL_TAB_CONTROLS);
            g_nav_home = g_nav_back = true;
        } else if (shell_play_page(m) && rui_nav_rehome_to_play()) {
            g_nav_home = true;
        }
        const ImGuiDir dir = g.NavMoveSubmitted ? g.NavMoveDir : ImGuiDir_None;
        const ShellNavSpot* to = nullptr;
        if (dir == ImGuiDir_Down && shell_nav_has(g_nav_strip, now)) g_nav_home = true;
        else if (dir == ImGuiDir_Down && shell_nav_has(g_nav_subs, now)) to = &g_nav_list;
        else if (dir == ImGuiDir_Right && shell_nav_has(g_nav_edge, now)) to = &g_nav_stage;
        else if (dir == ImGuiDir_Left && g_nav_stage.live() && now == g_nav_stage.id) to = &g_nav_list;
        else if (dir != ImGuiDir_None && shell_play_page(m)) to = shell_nav_play_page(dir, now);
        if (dir != ImGuiDir_None && !was_visible) {   // the first press only shows where the focus is
            to = nullptr;
            g_nav_home = !now;
            ImGui::NavMoveRequestCancel();
            ImGui::SetNavCursorVisible(true);
        }
        if (g_nav_home || (to && shell_nav_go(*to))) {
            if (g.NavMoveSubmitted) ImGui::NavMoveRequestCancel();
        } else if (was_dir == ImGuiDir_Up) {
            if (shell_nav_has(g_nav_strip, now) && !shell_nav_has(g_nav_strip, was)) shell_nav_go(g_nav_tab);
            else if (shell_nav_has(g_nav_subs, now) && !shell_nav_has(g_nav_subs, was)) shell_nav_go(g_nav_sub);
        }
    }
    was = g.NavId;
    was_dir = g.NavMoveSubmitted ? g.NavMoveDir : ImGuiDir_None;
    was_visible = g.NavCursorVisible;
    g_nav_column.clear();
    g_nav_chips.clear();
    g_nav_foot.clear();
    g_nav_strip.clear();
    g_nav_subs.clear();
    g_nav_edge.clear();
}
// Under the title strip. A page that was drawn whole and named no main item
// gets its first one.
bool g_nav_unnamed = false;
void shell_nav_page() {
    if (g_nav_unnamed) shell_nav_first_here();
    g_nav_unnamed = false;
}
// After the page, once it has said what its main item is.
void shell_nav_end() {
    if (!g_nav_home) return;
    const int frame = ImGui::GetFrameCount();
    if (g_nav_play.frame == frame ? shell_nav_go(g_nav_play) : g_nav_sub.frame == frame && shell_nav_go(g_nav_sub)) g_nav_home = false;
    else g_nav_unnamed = true;
}

// A glowing dot, the firefly under the open tab.
void shell_firefly(ImDrawList* dl, ImVec2 c, const LauncherTheme& th, float pulse) {
    const float r = px(3.0f);
    for (int i = 4; i >= 1; --i)
        dl->AddCircleFilled(c, r + px(2.5f) * i, imcol(th.accent2, 0.06f * (5 - i) * pulse), 20);
    dl->AddCircleFilled(c, r, imcol(th.accent2, 0.95f), 16);
}

// The finds tab is a lantern among the plain ones: a gold pill that breathes,
// with fireflies circling it. `lift` is how far it is hovered, 0 to 1.
void shell_lantern(ImDrawList* dl, ImVec2 a, ImVec2 b, const LauncherTheme& th, bool on, float lift) {
    const bool still = ui_motion::reduced();
    const float now = still ? 0.0f : (float)ImGui::GetTime();
    const float breath = still ? 0.6f : 0.5f + 0.5f * std::sin(now * 1.9f);
    const float half = (b.y - a.y) * 0.5f, r = shell_corner(half);
    const float glow = 0.55f + 0.45f * breath + 0.6f * lift;
    for (int i = 6; i >= 1; --i) {
        const float g = px(1.6f) * i;
        dl->AddRectFilled(ImVec2(a.x - g, a.y - g), ImVec2(b.x + g, b.y + g), imcol(th.accent2, 0.045f * glow), r + g);
    }
    dl->AddRectFilled(a, b, imcol(th.accent2, on ? 0.95f : 0.16f + 0.06f * breath + 0.14f * lift), r);
    dl->AddRect(a, b, imcol(th.accent2, 0.7f + 0.3f * std::max(breath, lift)), r, 0, px(1.4f));
    // Each firefly rounds the pill at its own pace, bobbing and winking.
    const ImVec2 c((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
    const float rx = (b.x - a.x) * 0.5f + px(3.0f), ry = half + px(3.0f);
    for (int i = 0; i < 4; ++i) {
        const float t = now * (0.55f + 0.13f * i) + 1.7f * i + 0.5f;
        const float wink = still ? 0.8f : 0.45f + 0.55f * std::sin(now * (2.3f + 0.6f * i) + 2.0f * i);
        if (wink <= 0.0f) continue;
        const ImVec2 p(c.x + rx * std::cos(t), c.y + ry * std::sin(t) + px(1.5f) * std::sin(now * 3.0f + i));
        for (int k = 3; k >= 1; --k) dl->AddCircleFilled(p, px(1.3f + 1.7f * k), imcol(th.accent2, 0.13f * wink), 14);
        dl->AddCircleFilled(p, px(1.5f), IM_COL32(255, 250, 205, (int)(255.0f * wink * ImGui::GetStyle().Alpha)), 10);
    }
    if (!still) ui_motion::mark_busy();
}

// ---- header -----------------------------------------------------------------
// Brand on the left, the tabs after it, and the disc and version on the right.
LauncherPlatform* shell_platform();   // launcher_imgui.cpp: the running window

// A button for the title strip. The mouse gets all of [a, b], which runs to the
// window's edge so a flick into the corner still hits; the focus ring goes
// around [ring_a, ring_b], what is drawn, which has room for it.
bool shell_strip_button(const char* id, ImVec2 a, ImVec2 b, ImVec2 ring_a, ImVec2 ring_b) {
    ImGui::SetCursorScreenPos(a);
    const ImGuiID key = ImGui::GetID(id);
    const ImRect box(a, b), ring(ring_a, ring_b);
    ImGui::ItemSize(box.GetSize());
    if (!ImGui::ItemAdd(box, key, &ring)) return false;
    bool hovered = false, held = false;
    const bool pressed = ImGui::ButtonBehavior(box, key, &hovered, &held);
    ImGuiContext& g = *ImGui::GetCurrentContext();
    IMGUI_TEST_ENGINE_ITEM_INFO(key, id, g.LastItemData.StatusFlags);
    (void)g;
    g_nav_strip.push_back(key);
    return pressed;
}

// Minimize, maximize/restore and close, flush in the window's top-right
// corner like a caption bar's, as tall as the strip. Returns the x where
// they begin.
float shell_window_buttons(LauncherPlatform* plat, const LauncherTheme& th, float strip_h) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float bw = px(46.0f), bh = strip_h, gap = 0.0f;
    const float x0 = vp->Pos.x + vp->Size.x - bw * 3.0f;
    const float y0 = vp->Pos.y;
    const bool maxed = launcher_platform_maximized(plat);
    for (int i = 0; i < 3; ++i) {
        const ImVec2 a(x0 + i * (bw + gap), y0), b(a.x + bw, a.y + bh);
        const ImVec2 c((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
        const float chip = px(12.0f);
        ImGui::PushID(i);
        const bool clicked = shell_strip_button("##shell_win", a, b, ImVec2(c.x - chip, c.y - chip), ImVec2(c.x + chip, c.y + chip));
        const bool hov = ImGui::IsItemHovered();
        ImGui::PopID();
        launcher_platform_add_no_drag(plat, a.x, a.y, b.x, b.y);
        if (hov) {
            const LngColor fill = i == 2 ? lng_rgba(0.77f, 0.17f, 0.15f, 1.0f) : th.panel;   // close: the usual red
            dl->AddRectFilled(a, b, imcol(fill, i == 2 ? 0.95f : 0.8f));
        }
        const ImU32 ink = imcol(hov || ImGui::IsItemFocused() ? th.text : th.text_muted);
        const float r = px(4.5f), t = px(1.2f);
        if (i == 0) {
            dl->AddLine(ImVec2(c.x - r, c.y + px(1.0f)), ImVec2(c.x + r, c.y + px(1.0f)), ink, t);
        } else if (i == 1) {
            if (maxed) {   // restore: a square with another peeking out behind it
                const float q = r * 0.8f, d = px(2.5f);
                dl->AddLine(ImVec2(c.x - q + d, c.y - q - d), ImVec2(c.x + q + d, c.y - q - d), ink, t);
                dl->AddLine(ImVec2(c.x + q + d, c.y - q - d), ImVec2(c.x + q + d, c.y + q - d), ink, t);
                dl->AddRect(ImVec2(c.x - q - d, c.y - q + d), ImVec2(c.x + q - d, c.y + q + d), ink, px(1.5f), 0, t);
            } else {
                dl->AddRect(ImVec2(c.x - r, c.y - r), ImVec2(c.x + r, c.y + r), ink, px(1.5f), 0, t);
            }
        } else {
            dl->AddLine(ImVec2(c.x - r, c.y - r), ImVec2(c.x + r, c.y + r), ink, t);
            dl->AddLine(ImVec2(c.x - r, c.y + r), ImVec2(c.x + r, c.y - r), ink, t);
        }
        if (clicked) {
            if (i == 0) launcher_platform_minimize(plat);
            else if (i == 1) launcher_platform_toggle_maximize(plat);
            else plat->should_quit = true;
        }
    }
    return x0;
}

#include "launcher_shell_support.inc"   // the [support] button

void shell_draw_header(LauncherModel* m, const LauncherTheme& th) {
    shell_load_art();
    const LauncherShell* s = launcher_theme_game_shell();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    // Frameless window ([shell] frame = borderless): the header is the title
    // bar. It rides up to the window's top edge as one slim strip: brand,
    // tabs, pill and the window buttons all on one line, and the rest drags.
    LauncherPlatform* plat = shell_platform();
    const bool frameless = plat && launcher_platform_frameless(plat);
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImVec2 o = ImGui::GetCursorScreenPos();
    if (frameless) {
        o.y = std::min(o.y, vp->Pos.y);
        ImGui::PushClipRect(vp->Pos, ImVec2(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y), false);
    }
    const float w = ImGui::GetContentRegionAvail().x;
    const float h = px(frameless ? 46.0f : 64.0f);
    const float mid = o.y + h * 0.5f;

    // Everything on the strip is measured first, so a narrow window can give
    // up the extras in order, rather than the tabs: first the handwritten
    // line beside the brand, then the words in the status pill (its dot and
    // the version stay, and hovering it says the rest), then some padding
    // between the tabs. Only a window narrower than all of that cuts tabs.
    const char* brand = s->brand[0] ? s->brand : (m->game_name ? m->game_name : "");
    const float bscale = frameless ? 0.78f : 1.0f;
    const ImVec2 bsz = shell_text_size(g_shell_brand, brand, nullptr, bscale);
    const ImVec2 ksz = s->kicker[0] ? shell_text_size(g_shell_kicker_sm, s->kicker) : ImVec2(0, 0);
    const float icon_side = g_shell_art.icon.id ? px(frameless ? 30.0f : 44.0f) : 0.0f;
    const float icon_w = g_shell_art.icon.id ? icon_side + px(frameless ? 10.0f : 12.0f) : 0.0f;
    auto brand_width = [&](bool kicker) {
        if (frameless) return icon_w + bsz.x + (kicker && s->kicker[0] ? px(10.0f) + ksz.x : 0.0f) + px(36.0f);
        return icon_w + std::max(bsz.x, kicker ? ksz.x : 0.0f) + px(40.0f);
    };

    const int verdict = m->profile && m->profile->verify.mode == 1 ? m->verify.verdict : -1;
    const char* disc = verdict == 1 ? "Disc verified"
                     : verdict == 2 ? "Disc: check details"
                     : verdict == 3 ? "Disc not verified"
                     : verdict == 0 ? "No disc yet" : nullptr;
    const LngColor& dot = verdict == 1 ? th.good : verdict == 0 ? th.text_muted : th.warn;
    char pill[96], pill_short[48];
    const char* ver = recomp_launcher_get_game_version();
    if (disc && ver && ver[0]) snprintf(pill, sizeof pill, "%s  \xC2\xB7  v%s", ui_text(disc), ver);
    else if (disc) snprintf(pill, sizeof pill, "%s", ui_text(disc));
    else if (ver && ver[0]) snprintf(pill, sizeof pill, "v%s", ver);
    else pill[0] = '\0';
    if (ver && ver[0]) snprintf(pill_short, sizeof pill_short, "v%s", ver);
    else snprintf(pill_short, sizeof pill_short, "%s", pill);
    const float pill_h = px(frameless ? 28.0f : 32.0f), pill_pad = px(14.0f), dot_w = disc ? px(14.0f) : 0.0f;
    auto pill_width = [&](const char* text) {
        return text[0] ? ImGui::CalcTextSize(text).x + pill_pad * 2.0f + dot_w : 0.0f;
    };

    ImFont* tf = g_shell_bold;
    float tabs_text = 0.0f;
    int tabs_n = 0;
    for (int tab = 0; tab < SHELL_TAB__COUNT; ++tab) {
        if (!shell_tab_offered(m, tab)) continue;
        tabs_text += shell_text_size(tf, ui_text(shell_tab_label(tab))).x;
        ++tabs_n;
    }
    const float lantern_gap = shell_tab_offered(m, SHELL_TAB_FINDS) ? px(10.0f) : 0.0f;   // room for its glow

    float right_edge = o.x + w;
    if (frameless) {
        launcher_platform_clear_no_drag(plat);
        launcher_platform_set_drag_band(plat, o.y + h);
        right_edge = std::min(right_edge, shell_window_buttons(plat, th, h) - px(16.0f));
    }
    bool show_kicker = true, short_pill = false, support_words = true;
    float tab_pad = px(14.0f);
    auto tabs_fit = [&] {
        float pw = pill_width(short_pill ? pill_short : pill);
        if (const float sw = shell_support_header_width(support_words)) pw += sw + px(10.0f);
        return o.x + brand_width(show_kicker) + tabs_text + tabs_n * tab_pad * 2.0f + lantern_gap <= right_edge - pw - px(16.0f);
    };
    if (!tabs_fit()) support_words = false;
    if (!tabs_fit()) show_kicker = false;
    if (!tabs_fit()) short_pill = true;
    if (!tabs_fit()) tab_pad = px(8.0f);

    // Brand: icon, name, and the handwritten line under it (beside it in
    // the slim strip).
    float x = o.x;
    if (g_shell_art.icon.id) {
        dl->AddImageRounded(tid(g_shell_art.icon), ImVec2(x, mid - icon_side * 0.5f),
                            ImVec2(x + icon_side, mid + icon_side * 0.5f), ImVec2(0, 0), ImVec2(1, 1),
                            IM_COL32_WHITE, px(frameless ? 7.0f : 10.0f));
    }
    const float brand_x = x + icon_w;
    if (frameless) {
        shell_text(dl, g_shell_brand, ImVec2(brand_x, mid - bsz.y * 0.5f), imcol(th.accent), brand, nullptr, bscale);
        if (show_kicker && s->kicker[0])
            shell_text(dl, g_shell_kicker_sm, ImVec2(brand_x + bsz.x + px(10.0f), mid - ksz.y * 0.5f + px(2.0f)),
                       imcol(th.text_muted), s->kicker);
    } else {
        const bool kick = show_kicker && s->kicker[0];
        const float block = bsz.y + (kick ? ksz.y - px(4.0f) : 0.0f);
        const float y = mid - block * 0.5f;
        shell_text(dl, g_shell_brand, ImVec2(brand_x, y), imcol(th.accent), brand);
        if (kick)
            shell_text(dl, g_shell_kicker_sm, ImVec2(brand_x, y + bsz.y - px(4.0f)), imcol(th.text_muted), s->kicker);
    }
    x += brand_width(show_kicker);

    // Status pill, at the right, before the tabs so they know where to stop.
    const char* pill_text = short_pill ? pill_short : pill;
    float pill_x = right_edge;
    if (pill_text[0]) {
        const ImVec2 psz = ImGui::CalcTextSize(pill_text);
        pill_x = right_edge - pill_width(pill_text);
        const ImVec2 a(pill_x, mid - pill_h * 0.5f), b(right_edge, mid + pill_h * 0.5f);
        dl->AddRectFilled(a, b, imcol(th.panel, 0.75f), shell_corner(pill_h * 0.5f));
        dl->AddRect(a, b, imcol(th.border), shell_corner(pill_h * 0.5f), 0, px(1.0f));
        if (disc) dl->AddCircleFilled(ImVec2(a.x + pill_pad + px(3.0f), mid), px(3.5f), imcol(dot), 12);
        dl->AddText(ImVec2(a.x + pill_pad + dot_w, mid - psz.y * 0.5f), imcol(th.text_muted), pill_text);
        if (short_pill && strcmp(pill_text, pill) != 0) {   // the words it gave up, on hover
            if (frameless) launcher_platform_add_no_drag(plat, a.x, a.y, b.x, b.y);
            if (ImGui::IsMouseHoveringRect(a, b)) ImGui::SetTooltip("%s", pill);
        }
    }
    const float support_w = shell_support_header_width(support_words);
    if (support_w > 0.0f) pill_x -= support_w + (pill_text[0] ? px(10.0f) : 0.0f);   // drawn after the tabs, to come after them in the nav order

    // Tabs. Each is a button in the nav order, so a pad or the keyboard walks
    // them like the stock header's buttons.
    const int active = shell_active_tab(m);
    const float now = (float)ImGui::GetTime();
    const float pulse = ui_motion::reduced() ? 1.0f : 0.75f + 0.25f * std::sin(now * 2.2f);
    const bool hints = shell_nav_hints();
    if (hints) shell_nav_key(dl, th.text_muted, ImVec2(x - px(14.0f), mid), "L1");
    for (int tab = 0; tab < SHELL_TAB__COUNT; ++tab) {
        if (!shell_tab_offered(m, tab)) continue;
        const char* label = ui_text(shell_tab_label(tab));
        const ImVec2 tsz = shell_text_size(tf, label);
        const float pad = tab_pad;
        const float tw = tsz.x + pad * 2.0f;
        const bool lantern = tab == SHELL_TAB_FINDS;
        const float tab_ring = tsz.y * 0.5f + px(6.0f);   // as tall as the finds tab's pill
        if (lantern) x += lantern_gap;
        if (x + tw > pill_x - px(16.0f)) break;   // narrow window: the rest are cut
        ImGui::PushID(tab);
        const bool off = !shell_tab_enabled(m, tab);
        ImGui::BeginDisabled(off);
        const bool clicked = shell_strip_button("##shell_tab", ImVec2(x, o.y), ImVec2(x + tw, o.y + h),
                                                ImVec2(x, mid - tab_ring), ImVec2(x + tw, mid + tab_ring));
        if (tab == active) shell_nav_note(g_nav_tab);
        if (frameless) launcher_platform_add_no_drag(plat, x, o.y, x + tw, o.y + h);
        const bool hov = ImGui::IsItemHovered(), foc = ImGui::IsItemFocused();
        ImGui::EndDisabled();
        ImGui::PopID();
        if (clicked && tab != active) shell_open_tab(m, tab);
        const bool on = tab == active;
        const float lift = ui_motion::fade(ImGui::GetID(label), hov || foc);
        LngColor c = on ? th.text : th.text_muted;
        if (off) c.a *= 0.45f;
        else if (!on) {
            c.r += (th.text.r - c.r) * lift;
            c.g += (th.text.g - c.g) * lift;
            c.b += (th.text.b - c.b) * lift;
        }
        if (lantern) {
            shell_lantern(dl, ImVec2(x, mid - tab_ring), ImVec2(x + tw, mid + tab_ring), th, on, lift);
            c = on ? th.accent_text : th.accent2;
            if (off) c.a *= 0.45f;
            if (clicked && !on) ui_ambient::launcher_field().burst(ImVec2(x + tw * 0.5f, mid), 28);
        }
        shell_text(dl, tf, ImVec2(x + pad, mid - tsz.y * 0.5f), imcol(c), label);
        if (on && !lantern) shell_firefly(dl, ImVec2(x + tw * 0.5f, mid + tsz.y * 0.5f + px(frameless ? 6.0f : 9.0f)), th, pulse);
        if (on && !ui_motion::reduced()) ui_motion::mark_busy();
        x += tw;
    }
    if (hints && x + px(34.0f) <= pill_x - px(8.0f)) shell_nav_key(dl, th.text_muted, ImVec2(x + px(20.0f), mid), "R1");

    if (support_w > 0.0f) shell_draw_support_header(th, frameless ? plat : nullptr, pill_x, mid, pill_h, h, support_words);

    if (frameless) ImGui::PopClipRect();
    ImGui::SetCursorScreenPos(o);
    ImGui::Dummy(ImVec2(w, h));
    // A hairline under it, brightest where the brand sits.
    const ImVec2 u = ImGui::GetCursorScreenPos();
    dl->AddRectFilledMultiColor(u, ImVec2(u.x + w, u.y + px(1.0f)),
                                imcol(th.accent2, 0.55f), imcol(th.border, 0.4f),
                                imcol(th.border, 0.4f), imcol(th.accent2, 0.55f));
    ImGui::Dummy(ImVec2(0, px(frameless ? 14.0f : 18.0f)));
}

// ---- page column ------------------------------------------------------------
// Every tab sits in one centred column, at most this wide, so the pages line
// up with each other on a wide window.
float shell_page_width(float avail) { return std::min(avail, px(1560.0f)); }

// ---- page titles ------------------------------------------------------------
// The handwritten kicker over a big title, for every tab but Play.
void shell_page_title(const LauncherTheme& th, const char* kicker, const char* title) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 o = ImGui::GetCursorScreenPos();
    float y = o.y;
    if (kicker && kicker[0]) y += shell_text(dl, g_shell_kicker_sm, ImVec2(o.x, y), imcol(th.accent), kicker).y - px(2.0f);
    y += shell_text(dl, g_shell_display, ImVec2(o.x, y), imcol(th.text), title).y;
    ImGui::Dummy(ImVec2(1.0f, y - o.y + px(10.0f)));
}

// ---- the shaped PLAY --------------------------------------------------------
// A leaf: big rounding on two opposite corners, small on the others.
void shell_leaf_path(ImDrawList* dl, ImVec2 a, ImVec2 b, float big, float small) {
    const float pi = 3.14159265f;
    const float hh = (b.y - a.y) * 0.5f;
    big = std::min(big, hh);
    small = std::min(small, hh);
    dl->PathArcTo(ImVec2(a.x + big, a.y + big), big, pi, pi * 1.5f, 12);
    dl->PathArcTo(ImVec2(b.x - small, a.y + small), small, pi * 1.5f, pi * 2.0f, 6);
    dl->PathArcTo(ImVec2(b.x - big, b.y - big), big, 0.0f, pi * 0.5f, 12);
    dl->PathArcTo(ImVec2(a.x + small, b.y - small), small, pi * 0.5f, pi, 6);
}

// Fills the current path with a vertical gradient, keeping the antialiased
// fringe's alpha.
void shell_fill_gradient(ImDrawList* dl, float y0, float y1, const LngColor& top, const LngColor& bot) {
    const int start = dl->VtxBuffer.Size;
    dl->PathFillConvex(IM_COL32_WHITE);
    const float span = std::max(1.0f, y1 - y0);
    for (int i = start; i < dl->VtxBuffer.Size; ++i) {
        ImDrawVert& v = dl->VtxBuffer[i];
        float t = (v.pos.y - y0) / span;
        t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
        const float r = top.r + (bot.r - top.r) * t, g = top.g + (bot.g - top.g) * t,
                    bl = top.b + (bot.b - top.b) * t, al = top.a + (bot.a - top.a) * t;
        const float fringe = (float)((v.col >> IM_COL32_A_SHIFT) & 0xFF) / 255.0f;
        v.col = IM_COL32((int)(r * 255.0f), (int)(g * 255.0f), (int)(bl * 255.0f),
                         (int)(al * fringe * 255.0f));
    }
}

bool shell_play_cta(const char* id, const char* label, ImVec2 size, bool enabled) {
    const LauncherTheme& th = *g_th;
    if (!enabled) ImGui::BeginDisabled();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const bool clk = ImGui::InvisibleButton(id, size, ImGuiButtonFlags_EnableNav);
    if (enabled) {
        shell_nav_note(g_nav_play);
        shell_nav_note(g_nav_column);
    }
    const bool hov = ImGui::IsItemHovered(), act = ImGui::IsItemActive(), foc = ImGui::IsItemFocused();
    const ImVec2 mn = p, mx(p.x + size.x, p.y + size.y);
    const float big = px(42.0f), small = px(16.0f);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImGuiID item = ImGui::GetItemID();
    const float lift = ui_motion::fade(item, enabled && (hov || foc));
    const float press = ui_motion::fade(item + 1, enabled && act && hov, 40.0f);
    const bool still = ui_motion::reduced();
    const float now = (float)ImGui::GetTime();
    const float breathe = enabled && !still ? 0.5f + 0.5f * std::sin(now * 1.7f) : 0.0f;
    const ImVec2 centre((mn.x + mx.x) * 0.5f, (mn.y + mx.y) * 0.5f);
    if (enabled && (hov || foc)) ui_ambient::launcher_field().attract(centre);

    if (enabled) {   // glow: the leaf, grown and faint, a few times over
        const float glow = 0.55f + 0.45f * lift + 0.15f * breathe * (1.0f - lift);
        for (int i = 6; i >= 1; --i) {
            const float g = px(3.0f) * i;
            shell_leaf_path(dl, ImVec2(mn.x - g, mn.y - g), ImVec2(mx.x + g, mx.y + g), big + g, small + g);
            dl->PathFillConvex(imcol(th.accent, glow * 0.05f * (7 - i) / 6.0f * 2.0f));
        }
        if (!still) ui_motion::mark_busy();
    }
    shell_leaf_path(dl, mn, mx, big, small);
    if (enabled) {
        LngColor top = th.accent, bot = th.accent_dim;
        top.r += (1.0f - top.r) * 0.10f * lift;
        top.g += (1.0f - top.g) * 0.10f * lift;
        top.b += (1.0f - top.b) * 0.10f * lift;
        shell_fill_gradient(dl, mn.y, mx.y, top, bot);
    } else {
        shell_fill_gradient(dl, mn.y, mx.y, th.panel_hovered, th.panel);
    }
    // The gold ring just inside the edge.
    const float in = px(5.0f);
    shell_leaf_path(dl, ImVec2(mn.x + in, mn.y + in), ImVec2(mx.x - in, mx.y - in), big - in, small - in * 0.5f);
    dl->PathStroke(enabled ? imcol(th.accent2, 0.55f + 0.35f * lift) : imcol(th.border), ImDrawFlags_Closed, px(1.5f));
    shell_leaf_path(dl, mn, mx, big, small);
    dl->PathStroke(enabled ? imcol(th.accent, 0.9f) : imcol(th.border), ImDrawFlags_Closed, px(1.0f));
    if (press > 0.0f) {
        shell_leaf_path(dl, mn, mx, big, small);
        dl->PathFillConvex(IM_COL32(0, 0, 0, (int)(50.0f * press)));
    }
    if (clk && enabled) ui_ambient::launcher_field().burst(centre, 36);
#if !defined(IMGUI_HAS_RECOMP_NAV_RECT)
    if (foc) {
        const float g = px(3.0f);
        shell_leaf_path(dl, ImVec2(mn.x - g, mn.y - g), ImVec2(mx.x + g, mx.y + g), big + g, small + g);
        dl->PathStroke(imcol(th.focus_ring), ImDrawFlags_Closed, px(th.focus_ring_width));
    }
#endif

    // "▶ PLAY", the label in the brand face.
    ImFont* f = g_shell_brand;
    const ImVec2 tsz = shell_text_size(f, label);
    const float tri = px(16.0f), gap = px(14.0f);
    const float total = tri + gap + tsz.x;
    const float cx = centre.x - total * 0.5f, cy = centre.y;
    const ImU32 fg = imcol(enabled ? th.accent_text : th.text_muted);
    dl->AddTriangleFilled(ImVec2(cx, cy - tri * 0.6f), ImVec2(cx, cy + tri * 0.6f), ImVec2(cx + tri, cy), fg);
    shell_text(dl, f, ImVec2(cx + tri + gap, cy - tsz.y * 0.5f), fg, label);
    if (enabled && !foc && shell_nav_hints()) shell_nav_key(dl, th.accent_text, ImVec2(mx.x - px(38.0f), cy), "START");
    if (!enabled) ImGui::EndDisabled();
    return clk && enabled;
}

// ---- cards and frames ------------------------------------------------------------
// `text` cut to `width` with an ellipsis, in the current font.
std::string shell_fit_text(const char* text, float width) {
    std::string t = text;
    if (ImGui::CalcTextSize(t.c_str()).x <= width) return t;
    while (!t.empty()) {
        size_t at = t.size() - 1;
        while (at && ((unsigned char)t[at] & 0xC0) == 0x80) --at;   // whole UTF-8 characters
        t.resize(at);
        while (!t.empty() && t.back() == ' ') t.pop_back();
        if (ImGui::CalcTextSize((t + "\xE2\x80\xA6").c_str()).x <= width) break;
    }
    return t + "\xE2\x80\xA6";
}
// The text on up to `lines` lines, broken at spaces; only the last is cut short.
std::vector<std::string> shell_wrap_text(std::string text, float width, int lines) {
    std::vector<std::string> out;
    while (--lines > 0 && ImGui::CalcTextSize(text.c_str()).x > width) {
        size_t cut = 0;   // the last space that still fits
        for (size_t at = text.find(' '); at != std::string::npos; at = text.find(' ', at + 1)) {
            if (ImGui::CalcTextSize(text.c_str(), text.c_str() + at).x > width) break;
            cut = at;
        }
        if (!cut) break;
        std::string line = text.substr(0, cut);
        const size_t end = line.find_last_not_of(" \xC2\xB7");   // no dangling dot separator
        line.resize(end == std::string::npos ? 0 : end + 1);
        out.push_back(line);
        text.erase(0, text.find_first_not_of(' ', cut));
    }
    out.push_back(shell_fit_text(text.c_str(), width));
    return out;
}


// A card: the panel colour a touch translucent so the scene shows through.
void shell_card_rect(ImDrawList* dl, const LauncherTheme& th, ImVec2 a, ImVec2 b) {
    dl->AddRectFilled(a, b, imcol(th.panel, 0.82f), shell_corner(px(14.0f)));
    dl->AddRect(a, b, imcol(th.border), shell_corner(px(14.0f)), 0, px(1.0f));
}


// Gold brackets at the four corners of a frame. They stand a little outside
// it, so a frame flush with the page's edge needs the clip widened sideways to
// match; up and down, the page still clips them.
void shell_corners(ImDrawList* dl, const LauncherTheme& th, ImVec2 a, ImVec2 b) {
    const float l = px(22.0f), t = px(2.5f), o = px(6.0f);
    const ImU32 c = imcol(th.accent2, 0.9f);
    const ImVec2 A(a.x - o, a.y - o), B(b.x + o, b.y + o);
    const ImVec2 cmin = dl->GetClipRectMin(), cmax = dl->GetClipRectMax();
    dl->PushClipRect(ImVec2(cmin.x - o, cmin.y), ImVec2(cmax.x + o, cmax.y));
    dl->AddRectFilled(A, ImVec2(A.x + l, A.y + t), c);
    dl->AddRectFilled(A, ImVec2(A.x + t, A.y + l), c);
    dl->AddRectFilled(ImVec2(B.x - l, A.y), ImVec2(B.x, A.y + t), c);
    dl->AddRectFilled(ImVec2(B.x - t, A.y), ImVec2(B.x, A.y + l), c);
    dl->AddRectFilled(ImVec2(A.x, B.y - t), ImVec2(A.x + l, B.y), c);
    dl->AddRectFilled(ImVec2(A.x, B.y - l), ImVec2(A.x + t, B.y), c);
    dl->AddRectFilled(ImVec2(B.x - l, B.y - t), B, c);
    dl->AddRectFilled(ImVec2(B.x - t, B.y - l), B, c);
    dl->PopClipRect();
}


void shell_draw_picture_card(LauncherModel* m, const LauncherTheme& th, float w) {
    if (!psx_preset_available(m)) return;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 o = ImGui::GetCursorScreenPos();
    const float h = px(92.0f), pad = px(18.0f);
    shell_card_rect(dl, th, o, ImVec2(o.x + w, o.y + h));
    bool best_but_mods = false;
    const int cur = psx_current_preset(m, &best_but_mods);
    shell_text(dl, g_shell_bold, ImVec2(o.x + pad, o.y + pad - px(2.0f)), imcol(th.text), ui_text("Picture"));
    const std::string mods = psx_preset_mod_names(m);   // what the title adds to Best, by name
    std::string note = ui_text(cur == 0 ? "Native resolution, as the PlayStation drew it."
                             : cur == 1 ? "High resolution, corrected geometry and filtering."
                                        : "Custom: set in Settings.");
    if (!mods.empty() && cur == 0) note = ui_text("Native resolution and frame rate, as the PlayStation drew it.");
    if (!mods.empty() && cur == 1) note = mods + ui_text(", high resolution, corrected geometry and filtering.");
    if (best_but_mods) note = std::string(ui_text("Best, without")) + " " + mods + ". " + ui_text("Press Best to add it.");
    // Faithful | Best, a segmented control on the right.
    const char* names[2] = {ui_text("Faithful"), ui_text("Best")};
    bool tip = false;
    const float seg_w = px(104.0f), seg_h = px(36.0f);
    // The note keeps clear of the control: it wraps onto a second line where
    // the card is narrow, and only then is cut short.
    const float note_w = std::max(px(40.0f), w - pad * 2.0f - seg_w * 2.0f - px(16.0f));
    const std::vector<std::string> lines = shell_wrap_text(note, note_w, 2);
    float note_y = o.y + pad + px(22.0f) - (lines.size() > 1 ? px(8.0f) : 0.0f);
    for (const std::string& line : lines) {
        shell_text(dl, nullptr, ImVec2(o.x + pad, note_y), imcol(th.text_muted), line.c_str());
        note_y += ImGui::GetTextLineHeight();
    }
    const ImVec2 sa(o.x + w - pad - seg_w * 2.0f, o.y + (h - seg_h) * 0.5f);
    dl->AddRectFilled(sa, ImVec2(sa.x + seg_w * 2.0f, sa.y + seg_h), imcol(th.background, 0.6f), shell_corner(seg_h * 0.5f));
    for (int i = 0; i < 2; ++i) {
        const ImVec2 a(sa.x + seg_w * i, sa.y), b(a.x + seg_w, a.y + seg_h);
        ImGui::SetCursorScreenPos(a);
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("##shell_preset", ImVec2(seg_w, seg_h), ImGuiButtonFlags_EnableNav) && cur != i)
            psx_apply_preset(m, i == 1);
        shell_nav_note(g_nav_foot);
        const bool hov = ImGui::IsItemHovered() || ImGui::IsItemFocused();
        tip |= ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal);
        ImGui::PopID();
        if (cur == i) dl->AddRectFilled(ImVec2(a.x + px(3), a.y + px(3)), ImVec2(b.x - px(3), b.y - px(3)),
                                        imcol(th.accent), std::max(0.0f, shell_corner(seg_h * 0.5f) - px(3)));
        else if (hov) dl->AddRectFilled(ImVec2(a.x + px(3), a.y + px(3)), ImVec2(b.x - px(3), b.y - px(3)),
                                        imcol(th.control_hovered), std::max(0.0f, shell_corner(seg_h * 0.5f) - px(3)));
        const ImVec2 tsz = ImGui::CalcTextSize(names[i]);
        dl->AddText(ImVec2((a.x + b.x - tsz.x) * 0.5f, (a.y + b.y - tsz.y) * 0.5f),
                    imcol(cur == i ? th.accent_text : th.text), names[i]);
    }
    if (tip)
        ImGui::SetTooltip("%s", ui_text("Applies next launch. Audio, bindings, cards and game tuning are kept."));
    ImGui::SetCursorScreenPos(o);
    ImGui::Dummy(ImVec2(w, h));
}


// The disc is not ready: the dashboard's own game panel, where it is chosen.
bool shell_disc_needed(const LauncherModel* m) {
    if (m->profile && m->profile->verify.mode == 1) return m->verify.verdict != 1;
    return !launcher_model_rom_sources_ready(m);
}


// ---- the game's save, read from the card file ---------------------------------
// A PS1 card file is 128 KiB: a directory block of 15 frames, then 15 blocks
// of 8 KiB. The Play page needs one save (the [map] section names it), its
// icon and title, and the bytes the map reads progress from, so it reads the
// file itself, read-only, again only when the file's size or time changes.
struct ShellSave {
    bool found = false;
    int slot = 0;                       // which card: 0 or 1
    std::string title;
    unsigned blocks = 0;
    int more = 0;                       // the game's other saves, on both cards
    bool has_icon = false;
    uint32_t icon[256] = {};            // RGBA, low byte red; the first frame
    std::vector<unsigned char> block;   // the save's first block
};
// Every save on one card, as the Memory Cards page lists them.
struct ShellCardSave {
    std::string name;    // the file name in the card's directory
    std::string title;   // the game's own words for it, from its first block
    unsigned blocks = 1;
    int frames = 0;      // icon frames, 0 to 3
    uint32_t icon[3][256] = {};
};
struct ShellCardFile {
    bool valid = false;   // a 128 KiB "MC" image
    int used = 0;         // blocks in use, of 15
    uint16_t occupied = 0;   // which of the 15 blocks are in use
    std::vector<ShellCardSave> saves;
};

struct ShellCards {
    std::string path[2];
    long long stamp[2] = {0, 0};
    bool exists[2] = {false, false};
    double next_check = 0.0;
    ShellSave save;
    ShellCardFile file[2];   // every save on each card (shell_card_list)
};
ShellCards g_shell_cards;

// The card file's size and time folded into one number; false when it is not there.
bool shell_card_stamp(const std::string& path, long long* stamp) {
    std::error_code ec;
    const std::filesystem::path p = std::filesystem::u8path(path);
    const auto size = std::filesystem::file_size(p, ec);
    if (ec) return false;
    const auto t = std::filesystem::last_write_time(p, ec);
    if (ec) return false;
    *stamp = (long long)t.time_since_epoch().count() ^ ((long long)size << 40);
    return true;
}

// The title in the save's header is Shift-JIS, usually full-width letters.
// Keeps what reads as Latin text; anything else becomes a space.
std::string shell_card_title(const unsigned char* t, size_t n) {
    std::string out;
    for (size_t i = 0; i < n && t[i];) {
        const unsigned c = t[i];
        if (c < 0x80) { out += (char)c; ++i; continue; }
        if (i + 1 >= n) break;
        const unsigned d = t[i + 1];
        char ch = ' ';
        if (c == 0x82 && d >= 0x4F && d <= 0x58) ch = (char)('0' + d - 0x4F);
        else if (c == 0x82 && d >= 0x60 && d <= 0x79) ch = (char)('A' + d - 0x60);
        else if (c == 0x82 && d >= 0x81 && d <= 0x9A) ch = (char)('a' + d - 0x81);
        else if (c == 0x81) {
            static const struct { unsigned char code; char ch; } kPunct[] = {
                {0x40, ' '}, {0x43, ','}, {0x44, '.'}, {0x46, ':'}, {0x47, ';'}, {0x48, '?'}, {0x49, '!'},
                {0x5E, '/'}, {0x69, '('}, {0x6A, ')'}, {0x7B, '+'}, {0x7C, '-'}, {0x93, '%'}, {0x95, '&'},
                {0x66, '\''}, {0x68, '"'}};
            for (const auto& p : kPunct) if (p.code == d) ch = p.ch;
        }
        out += ch;
        i += 2;
    }
    std::string tidy;   // one space between words, none at the ends
    for (char ch : out) {
        if (ch == ' ' && (tidy.empty() || tidy.back() == ' ')) continue;
        tidy += ch;
    }
    while (!tidy.empty() && tidy.back() == ' ') tidy.pop_back();
    return tidy;
}

// A 16-colour icon frame of a save's first block: palette at 0x60, frame `f`
// at 0x80 + 0x80 * f. RGBA, low byte red; colour 0 is clear.
void shell_card_icon(const unsigned char* b, int f, uint32_t* out) {
    uint32_t pal[16];
    for (int i = 0; i < 16; ++i) {
        const unsigned v = b[0x60 + 2 * i] | b[0x61 + 2 * i] << 8;
        const unsigned r = (v & 31) << 3, g = ((v >> 5) & 31) << 3, bl = ((v >> 10) & 31) << 3;
        pal[i] = v == 0 ? 0u : (0xFFu << 24 | (bl | bl >> 5) << 16 | (g | g >> 5) << 8 | (r | r >> 5));
    }
    const unsigned char* px = b + 0x80 + 0x80 * f;
    for (int p = 0; p < 256; ++p) out[p] = pal[(p & 1) ? px[p / 2] >> 4 : px[p / 2] & 15];
}

// Reads the directory of a card image into `out`; false when it is not a card.
bool shell_card_list(const std::vector<unsigned char>& card, ShellCardFile* out) {
    *out = ShellCardFile();
    if (card.size() != 128u * 1024u || card[0] != 'M' || card[1] != 'C') return false;
    out->valid = true;
    for (int frame = 1; frame <= 15; ++frame) {
        const unsigned char* d = card.data() + frame * 128;
        const uint32_t state = (uint32_t)d[0] | (uint32_t)d[1] << 8 | (uint32_t)d[2] << 16 | (uint32_t)d[3] << 24;
        if (state == 0x51 || state == 0x52 || state == 0x53) {   // first, middle, last block of a file
            ++out->used;
            out->occupied |= (uint16_t)(1u << (frame - 1));
        }
        if (state != 0x51) continue;
        ShellCardSave e;
        e.name.assign((const char*)d + 0x0A, strnlen((const char*)d + 0x0A, 20));
        const uint32_t size = (uint32_t)d[4] | (uint32_t)d[5] << 8 | (uint32_t)d[6] << 16 | (uint32_t)d[7] << 24;
        e.blocks = size / 8192u ? size / 8192u : 1u;
        const unsigned char* b = card.data() + frame * 8192;
        if (b[0] == 'S' && b[1] == 'C') {
            e.title = shell_card_title(b + 4, 64);
            if (b[2] >= 0x11 && b[2] <= 0x13) {
                e.frames = b[2] - 0x10;
                for (int f = 0; f < e.frames; ++f) shell_card_icon(b, f, e.icon[f]);
            }
        }
        if (e.title.empty()) e.title = e.name;
        out->saves.push_back(std::move(e));
    }
    return true;
}

// Is this one of the game's saves? `want` is the name [map] gives: the whole
// name, or its beginning and a `*` for a game that numbers its saves.
bool shell_save_is_ours(const std::string& name, const char* want) {
    const size_t n = std::strlen(want);
    if (n > 1 && want[n - 1] == '*') return name.compare(0, n - 1, want, n - 1) == 0;
    return n > 0 && name == want;
}

// Finds the game's save (shell_save_is_ours) in a card image; fills `out` with
// the first one.
bool shell_card_find(const std::vector<unsigned char>& card, const char* name, int slot, ShellSave* out) {
    if (card.size() != 128u * 1024u || card[0] != 'M' || card[1] != 'C' || !name || !name[0]) return false;
    for (int frame = 1; frame <= 15; ++frame) {
        const unsigned char* d = card.data() + frame * 128;
        const uint32_t state = (uint32_t)d[0] | (uint32_t)d[1] << 8 | (uint32_t)d[2] << 16 | (uint32_t)d[3] << 24;
        if (state != 0x51) continue;   // the first block of a file in use
        if (!shell_save_is_ours(std::string((const char*)d + 0x0A, strnlen((const char*)d + 0x0A, 20)), name)) continue;
        const unsigned char* b = card.data() + frame * 8192;
        if (b[0] != 'S' || b[1] != 'C') continue;
        out->found = true;
        out->slot = slot;
        const uint32_t size = (uint32_t)d[4] | (uint32_t)d[5] << 8 | (uint32_t)d[6] << 16 | (uint32_t)d[7] << 24;
        out->blocks = size / 8192u ? size / 8192u : 1u;
        out->title = shell_card_title(b + 4, 64);
        out->block.assign(b, b + 8192);
        if (b[2] >= 0x11 && b[2] <= 0x13) {   // a 16-colour icon
            shell_card_icon(b, 0, out->icon);
            out->has_icon = true;
        }
        return true;
    }
    return false;
}

void shell_cards_poll(LauncherModel* m) {
    ShellCards& c = g_shell_cards;
    const double now = ImGui::GetTime();
    if (now < c.next_check) return;
    c.next_check = now + 1.5;
    bool changed = false;
    for (int slot = 0; slot < 2; ++slot) {
        const std::string path = m->s.memcard_path[slot];
        long long stamp = 0;
        const bool exists = !path.empty() && shell_card_stamp(path, &stamp);
        if (path == c.path[slot] && exists == c.exists[slot] && stamp == c.stamp[slot]) continue;
        c.path[slot] = path;
        c.exists[slot] = exists;
        c.stamp[slot] = stamp;
        changed = true;
    }
    if (!changed) return;
    c.save = ShellSave();
    const LauncherMap* map = launcher_theme_game_map();
    for (int slot = 0; slot < 2; ++slot) {
        c.file[slot] = ShellCardFile();
        if (!c.exists[slot]) continue;
        std::ifstream f(std::filesystem::u8path(c.path[slot]), std::ios::binary);
        std::vector<unsigned char> card(128u * 1024u + 1u);
        f.read((char*)card.data(), (std::streamsize)card.size());
        card.resize((size_t)f.gcount());
        shell_card_list(card, &c.file[slot]);
        if (!c.save.found) shell_card_find(card, map->save, slot, &c.save);
    }
    int ours = 0;
    for (const ShellCardFile& file : c.file)
        for (const ShellCardSave& e : file.saves) ours += shell_save_is_ours(e.name, map->save);
    c.save.more = std::max(0, ours - 1);
}

// How many of a stop's parts the save marks done.
int shell_stop_done(const LauncherMapStop& stop) {
    const ShellSave& s = g_shell_cards.save;
    const int base = launcher_theme_game_map()->offset;
    int done = 0;
    for (int k = 0; k < stop.flag_count; ++k) {
        const size_t at = (size_t)base + stop.byte[k];
        if (s.found && at < s.block.size() && (s.block[at] >> stop.bit[k] & 1)) ++done;
    }
    return done;
}
bool shell_part_done(const LauncherMapStop& stop, int k) {
    const ShellSave& s = g_shell_cards.save;
    const size_t at = (size_t)launcher_theme_game_map()->offset + stop.byte[k];
    return s.found && at < s.block.size() && (s.block[at] >> stop.bit[k] & 1);
}

// The save's icon, 16x16 pixels drawn as squares.
void shell_save_icon(ImDrawList* dl, ImVec2 p, float side) {
    const ShellSave& s = g_shell_cards.save;
    if (!s.has_icon) return;
    const float cell = side / 16.0f;
    for (int i = 0; i < 256; ++i) {
        const uint32_t c = s.icon[i];
        if (!(c >> 24)) continue;
        const ImVec2 a(p.x + (i % 16) * cell, p.y + (i / 16) * cell);
        dl->AddRectFilled(a, ImVec2(a.x + cell + 0.5f, a.y + cell + 0.5f), c);
    }
}

// ---- pictures from the player's disc -------------------------------------------
// [map] can name pictures that live on the game's disc (a part's postcard, the
// map). They are read from the disc the player chose, once it is verified,
// and kept only as textures: nothing is copied or written anywhere.
struct ShellDiscPic {
    LauncherTexture tex{};
    float aspect = 4.0f / 3.0f;   // as shown, not as stored
};
struct ShellDiscArt {
    std::string disc;   // what they were read from; empty = none
    ShellDiscPic map;
    ShellDiscPic cards[LAUNCHER_MAP_CARDS];
};
ShellDiscArt g_shell_disc_art;

ShellDiscPic shell_disc_picture(PsxDisc* d, const LauncherDiscPicture& p) {
    ShellDiscPic out;
    std::vector<uint8_t> bs(0x40000);   // larger than any still frame
    const size_t n = psx_disc_read_file(d, p.file, p.offset, bs.data(), bs.size());
    std::vector<uint8_t> rgba((size_t)p.w * (size_t)p.h * 4u);
    if (!n || !psx_bs_decode(bs.data(), n, p.w, p.h, rgba.data())) return out;
    const bool cut = p.crop[2] > 0;
    const int x0 = cut ? p.crop[0] : 0, y0 = cut ? p.crop[1] : 0;
    const int cw = (cut ? p.crop[2] : p.w) - x0, ch = (cut ? p.crop[3] : p.h) - y0;
    std::vector<uint8_t> part((size_t)cw * (size_t)ch * 4u);
    for (int y = 0; y < ch; ++y)
        std::memcpy(&part[(size_t)y * cw * 4u], &rgba[((size_t)(y0 + y) * p.w + x0) * 4u], (size_t)cw * 4u);
    out.tex = launcher_texture_from_rgba(part.data(), cw, ch);
    // The frame fills a 4:3 screen, so its pixels are not square.
    out.aspect = (float)cw / (float)ch * ((float)p.h * 4.0f / 3.0f) / (float)p.w;
    return out;
}

void shell_disc_art_poll(LauncherModel* m) {
    ShellDiscArt& a = g_shell_disc_art;
    const std::string disc = shell_disc_needed(m) ? std::string() : std::string(m->rom_full);
    if (disc == a.disc) return;
    launcher_texture_free(&a.map.tex);
    for (ShellDiscPic& c : a.cards) launcher_texture_free(&c.tex);
    a = ShellDiscArt();
    a.disc = disc;
    const LauncherMap* map = launcher_theme_game_map();
    if (disc.empty() || (!map->has_disc_image && !map->card_count)) return;
    PsxDisc* d = psx_disc_open(disc.c_str());
    if (!d) return;
    // The disc's map only when every stop has a place on it.
    bool placed = map->has_disc_image && map->stop_count > 0;
    for (int i = 0; placed && i < map->stop_count; ++i) placed = map->has_disc_pos[i] != 0;
    if (placed) a.map = shell_disc_picture(d, map->disc_image);
    for (int i = 0; i < map->card_count; ++i) a.cards[i] = shell_disc_picture(d, map->cards[i].pic);
    psx_disc_close(d);
}

// The postcard a stop's part `k` earns; null when there is none to show.
const ShellDiscPic* shell_part_card(const LauncherMapStop& stop, int k) {
    const LauncherMap* map = launcher_theme_game_map();
    for (int i = 0; i < map->card_count; ++i)
        if (map->cards[i].byte == stop.byte[k] && map->cards[i].bit == stop.bit[k])
            return g_shell_disc_art.cards[i].tex.id ? &g_shell_disc_art.cards[i] : nullptr;
    return nullptr;
}

// The map's picture: the disc's, when it was read, else the theme's.
const LauncherTexture& shell_map_tex() {
    return g_shell_disc_art.map.tex.id ? g_shell_disc_art.map.tex : g_shell_art.map;
}
float shell_map_aspect() {
    if (g_shell_disc_art.map.tex.id) return g_shell_disc_art.map.aspect;
    return g_shell_art.map.h > 0 ? (float)g_shell_art.map.w / (float)g_shell_art.map.h : 1.0f;
}
// A stop's place on the map shown, 0 to 1 across and down.
ImVec2 shell_stop_xy(const LauncherMap* map, int i) {
    if (g_shell_disc_art.map.tex.id && map->has_disc_pos[i]) return ImVec2(map->disc_x[i], map->disc_y[i]);
    return ImVec2(map->stops[i].x, map->stops[i].y);
}

// ---- the expedition map ---------------------------------------------------------
// Turns the vertices drawn since `start` about `c`: by `angle` radians, and
// scaled by `scale`. For the tilted, landing stamps.
void shell_transform_since(ImDrawList* dl, int start, ImVec2 c, float angle, float scale) {
    const float co = std::cos(angle) * scale, si = std::sin(angle) * scale;
    for (int i = start; i < dl->VtxBuffer.Size; ++i) {
        ImVec2& p = dl->VtxBuffer[i].pos;
        const float dx = p.x - c.x, dy = p.y - c.y;
        p = ImVec2(c.x + dx * co - dy * si, c.y + dx * si + dy * co);
    }
}

// Ink on paper: the text with a soft parchment halo so it reads over the map.
void shell_ink_text(ImDrawList* dl, ImFont* f, float size, ImVec2 p, const char* text, ImU32 ink, ImU32 paper) {
    if (!f) f = ImGui::GetFont();
    const float halo = size * 0.08f;
    static const float kHalo[8][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}, {-1, -1}, {1, 1}, {-1, 1}, {1, -1}};
    for (const auto& o : kHalo) dl->AddText(f, size, ImVec2(p.x + o[0] * halo, p.y + o[1] * halo), paper, text);
    dl->AddText(f, size, p, ink, text);
}

#include "launcher_shell_puzzle.inc"   // the [puzzle] jigsaw

// The stop that is hovered or focused, on the map or in the chip row. The
// map and the chips draw at different times, so each frame reads what the
// last frame noted and notes the next.
int g_shell_hot_prev = -1, g_shell_hover_next = -1, g_shell_focus_next = -1;
// The stop chosen by a press. Its card stays up while the pointer goes
// elsewhere, until another stop, the same one or empty ground is pressed.
int g_shell_chosen = -1;
void shell_choose_stop(int i) { g_shell_chosen = g_shell_chosen == i ? -1 : i; }
// Notes what an item says this frame. The pointer wins over focus, and focus
// counts only while a pad or the keyboard is steering: a mouse click leaves
// its item focused, and that must not keep it lit while the pointer is on
// another stop.
void shell_note_hot(int i) {
    if (ImGui::IsItemHovered()) { g_shell_hover_next = i; ImGui::SetMouseCursor(ImGuiMouseCursor_Hand); }
    else if (ImGui::IsItemFocused() && ImGui::GetIO().NavVisible) g_shell_focus_next = i;
}
// When each stop was first drawn as done in this run, for its landing.
double g_shell_stamped_at[LAUNCHER_MAP_STOPS];
bool g_shell_stamp_seen[LAUNCHER_MAP_STOPS];

const ImU32 kShellInk = IM_COL32(59, 44, 27, 255);
const ImU32 kShellPaper = IM_COL32(239, 227, 196, 235);
const ImU32 kShellStampInk = IM_COL32(168, 54, 14, 240);

void shell_draw_map(LauncherModel* m, const LauncherTheme& th, ImVec2 a, ImVec2 b) {
    const LauncherMap* map = launcher_theme_game_map();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const bool still = ui_motion::reduced();
    const float now = (float)ImGui::GetTime();
    const float w = b.x - a.x, h = b.y - a.y;

    // The sheet: a shadow under it, the map a shade darker than drawn so it
    // sits in the dusk of the page, and its edges burnt.
    for (int i = 6; i >= 1; --i) {
        const float g = px(3.0f) * i;
        dl->AddRectFilled(ImVec2(a.x - g, a.y - g + px(10)), ImVec2(b.x + g, b.y + g + px(10)),
                          IM_COL32(0, 0, 0, 18), px(6.0f) + g);
    }
    dl->AddImageRounded(tid(shell_map_tex()), a, b, ImVec2(0, 0), ImVec2(1, 1), IM_COL32(232, 226, 214, 255), shell_picture_corner(px(6.0f)));
    const float burn = std::min(w, h) * 0.10f;
    const ImU32 edge = IM_COL32(40, 28, 12, 110), clear = IM_COL32(40, 28, 12, 0);
    dl->AddRectFilledMultiColor(a, ImVec2(b.x, a.y + burn), edge, edge, clear, clear);
    dl->AddRectFilledMultiColor(ImVec2(a.x, b.y - burn), b, clear, clear, edge, edge);
    dl->AddRectFilledMultiColor(a, ImVec2(a.x + burn, b.y), edge, clear, clear, edge);
    dl->AddRectFilledMultiColor(ImVec2(b.x - burn, a.y), b, clear, edge, edge, clear);
    shell_corners(dl, th, a, b);

    // Everything on the map grows and shrinks with it: drawn for a map 378 units
    // tall, so a big window does not leave specks on a big sheet, nor a small
    // one a heap.
    const float ms = std::min(std::max(h / px(378.0f), 0.75f), 2.6f);
    auto mp = [ms](float v) { return px(v) * ms; };
    const int n = map->stop_count;
    ImVec2 pos[LAUNCHER_MAP_STOPS];
    int done[LAUNCHER_MAP_STOPS];
    for (int i = 0; i < n; ++i) {
        const ImVec2 xy = shell_stop_xy(map, i);
        pos[i] = ImVec2(a.x + xy.x * w, a.y + xy.y * h);
        done[i] = shell_stop_done(map->stops[i]);
    }
    const float pin_r = mp(8.0f), stamp_r = mp(40.0f);
    auto complete = [&](int i) { return map->stops[i].flag_count > 0 && done[i] == map->stops[i].flag_count; };
    // Earned postcards stand in for the stamp: a stop with any is drawn as its
    // cards pinned to the map, and takes the room a stamp would.
    int cards[LAUNCHER_MAP_STOPS];
    for (int i = 0; i < n; ++i) {
        cards[i] = 0;
        for (int k = 0; k < map->stops[i].flag_count; ++k)
            if (shell_part_card(map->stops[i], k) && shell_part_done(map->stops[i], k)) ++cards[i];
    }
    auto big = [&](int i) { return complete(i) || cards[i] > 0; };
    // Half the room each stop takes; a fanned pair is wider than it is tall.
    const float card_tall = h * 0.112f;
    float ex[LAUNCHER_MAP_STOPS], ey[LAUNCHER_MAP_STOPS];
    for (int i = 0; i < n; ++i) {
        ex[i] = ey[i] = complete(i) ? stamp_r : pin_r + mp(4.0f);
        if (!cards[i]) continue;
        int slots = 0;
        float wide = 0.0f;
        for (int k = 0; k < map->stops[i].flag_count; ++k)
            if (const ShellDiscPic* pc = shell_part_card(map->stops[i], k)) {
                ++slots;
                wide = std::max(wide, card_tall * pc->aspect);
            }
        ex[i] = wide * (0.5f + 0.225f * (slots - 1)) + mp(3.0f);
        ey[i] = card_tall * (0.5f + 0.11f * (slots - 1)) + mp(5.0f);
    }
    // Stamps are bigger than pins: two close places (Belize and Colombia)
    // would overlap. Each pushes the other away until they part, all stay
    // inside the sheet, and a stamp moved off its place keeps a line to it.
    ImVec2 at[LAUNCHER_MAP_STOPS];
    for (int i = 0; i < n; ++i) at[i] = pos[i];
    for (int pass = 0; pass < 24; ++pass) {
        for (int i = 0; i < n; ++i) {
            for (int j = i + 1; j < n; ++j) {
                if (cards[i] || cards[j]) {
                    // Postcards are boxes: they part the short way, and keep
                    // off a plain pin, which stays where it is.
                    const float bx = at[j].x - at[i].x, by = at[j].y - at[i].y;
                    const float ox = ex[i] + ex[j] + mp(4.0f) - std::fabs(bx), oy = ey[i] + ey[j] + mp(4.0f) - std::fabs(by);
                    if (ox <= 0.0f || oy <= 0.0f) continue;
                    const float mi = !big(i) ? 0.0f : big(j) ? 0.5f : 1.0f, mj = big(j) ? 1.0f - mi : 0.0f;
                    if (ox < oy) {
                        const float s = bx < 0.0f ? -ox : ox;
                        at[i].x -= s * mi; at[j].x += s * mj;
                    } else {
                        const float s = by < 0.0f ? -oy : oy;
                        at[i].y -= s * mi; at[j].y += s * mj;
                    }
                    continue;
                }
                if (!big(i) || !big(j)) continue;
                float dx = at[j].x - at[i].x, dy = at[j].y - at[i].y;
                float d = std::sqrt(dx * dx + dy * dy);
                const float need = stamp_r * 2.0f + mp(4.0f);
                if (d >= need) continue;
                if (d < 0.01f) { dx = 1.0f; dy = 0.0f; d = 1.0f; }
                const float push = (need - d) * 0.5f;
                at[i].x -= dx / d * push; at[i].y -= dy / d * push;
                at[j].x += dx / d * push; at[j].y += dy / d * push;
            }
        }
        for (int i = 0; i < n; ++i) {
            const float edge_x = (cards[i] ? ex[i] : stamp_r) + mp(6.0f), edge_y = (cards[i] ? ey[i] : stamp_r) + mp(6.0f);
            at[i].x = std::min(std::max(at[i].x, a.x + edge_x), b.x - edge_x);
            at[i].y = std::min(std::max(at[i].y, a.y + edge_y), b.y - edge_y);
        }
    }

    // Hit areas first, so hovering any stop is known before anything draws.
    int hot = g_shell_hot_prev;
    for (int i = 0; i < n; ++i) {
        const ImVec2 r = cards[i] ? ImVec2(ex[i], ey[i]) : complete(i) ? ImVec2(stamp_r, stamp_r) : ImVec2(mp(16.0f), mp(16.0f));
        if (big(i)) pos[i] = at[i];   // from here on a stamp is where it was pushed to
        ImGui::SetCursorScreenPos(ImVec2(pos[i].x - r.x, pos[i].y - r.y));
        ImGui::PushID(1000 + i);
        // For the mouse alone: a controller has the same stops in the chips below, in a row.
        if (ImGui::InvisibleButton("##shell_stop", ImVec2(r.x * 2.0f, r.y * 2.0f))) shell_choose_stop(i);
        shell_note_hot(i);
        if (ImGui::IsItemHovered() && g_shell_chosen < 0) hot = i;   // the pointer shows at once, not a frame late
        ImGui::PopID();
    }
    if (hot >= 0 && hot < n) ui_ambient::launcher_field().attract(pos[hot]);

    // Labels: each tries beside its pin, then the other side, above, below,
    // and further out, and takes the first place clear of every pin, stamp
    // and label already placed. A label set apart from its pin gets a leader.
    struct Box { ImVec2 a, b; };
    std::vector<Box> taken;
    for (int i = 0; i < n; ++i) {
        taken.push_back({ImVec2(pos[i].x - ex[i], pos[i].y - ey[i]), ImVec2(pos[i].x + ex[i], pos[i].y + ey[i])});
    }
    ImFont* lf = ms > 1.2f && g_shell_kicker ? g_shell_kicker : g_shell_kicker_sm;   // the nearer raster, so big names stay sharp
    if (!lf) lf = ImGui::GetFont();
    const float ls = (g_shell_kicker_sm ? g_shell_kicker_sm->FontSize : ImGui::GetFontSize()) * ms;
    for (int i = 0; i < n; ++i) {
        if (complete(i) && !cards[i]) continue;   // a stamp carries its own name
        const char* name = map->stops[i].name;
        const ImVec2 ts = lf->CalcTextSizeA(ls, FLT_MAX, 0.0f, name);
        const float gap = mp(12.0f);
        const ImVec2 p = pos[i];
        // Clear of the pin, or of its postcards.
        const float gx = cards[i] ? ex[i] + mp(1.0f) : gap, gy = cards[i] ? ey[i] + mp(1.0f) : gap;
        const float fx = gx + gap * 1.2f, up = cards[i] ? gy : 0.0f;
        const ImVec2 tries[] = {
            {p.x + gx, p.y - ts.y * 0.5f}, {p.x - gx - ts.x, p.y - ts.y * 0.5f},
            {p.x - ts.x * 0.5f, p.y - gy - ts.y}, {p.x - ts.x * 0.5f, p.y + gy},
            {p.x + fx, p.y - up - ts.y - gap * 0.6f}, {p.x - fx - ts.x, p.y - up - ts.y - gap * 0.6f},
            {p.x + fx, p.y + up + gap * 0.6f}, {p.x - fx - ts.x, p.y + up + gap * 0.6f},
            {p.x - ts.x * 0.5f, p.y - gy - gap * 2.0f - ts.y}, {p.x - ts.x * 0.5f, p.y + gy + gap * 2.0f}};
        int pick = 0;
        float least = FLT_MAX;   // no place is clear: the one that covers least
        for (int t = 0; t < (int)(sizeof tries / sizeof tries[0]); ++t) {
            const Box box{tries[t], ImVec2(tries[t].x + ts.x, tries[t].y + ts.y)};
            bool clear_here = box.a.x >= a.x + mp(4) && box.b.x <= b.x - mp(4) && box.a.y >= a.y + mp(4) && box.b.y <= b.y - mp(4);
            float over = clear_here ? 0.0f : ts.x * ts.y;   // off the sheet is as bad as covered
            for (const Box& q : taken) {
                const float ix = std::min(box.b.x, q.b.x) - std::max(box.a.x, q.a.x), iy = std::min(box.b.y, q.b.y) - std::max(box.a.y, q.a.y);
                if (ix <= 0.0f || iy <= 0.0f) continue;
                clear_here = false;
                over += ix * iy;
            }
            if (clear_here) { pick = t; break; }
            if (over < least) { least = over; pick = t; }
        }
        const ImVec2 at = tries[pick];
        taken.push_back({at, ImVec2(at.x + ts.x, at.y + ts.y)});
        if (pick >= 4) {   // set apart: a short ink leader from the pin to the label
            const ImVec2 to(std::min(std::max(p.x, at.x), at.x + ts.x), std::min(std::max(p.y, at.y + ts.y * 0.5f), at.y + ts.y));
            dl->AddLine(p, to, IM_COL32(59, 44, 27, 150), mp(1.2f));
        }
        const bool lit = i == hot;
        shell_ink_text(dl, lf, ls, at, name, lit ? kShellStampInk : kShellInk, kShellPaper);
    }

    // Pins and stamps.
    bool moving = false;
    for (int i = 0; i < n; ++i) {
        const ImVec2 p = pos[i];
        const LauncherMapStop& stop = map->stops[i];
        const bool lit = i == hot;
        if (cards[i]) {
            // Its postcards, pinned up and fanned: earned ones in full, a
            // faint outline where one is still to come. Unlike a stamp, cards
            // pushed off their place get no dot there: it looks just like
            // their own pins, so it reads as one with its card missing.
            const float ch = card_tall * (lit ? 1.12f : 1.0f);
            int slots = 0;
            for (int k = 0; k < stop.flag_count; ++k) slots += shell_part_card(stop, k) ? 1 : 0;
            for (int pass = 0; pass < 2; ++pass)   // outlines first, so they never cover an earned one
            for (int k = 0, slot = -1; k < stop.flag_count; ++k) {
                const ShellDiscPic* pc = shell_part_card(stop, k);
                if (!pc) continue;
                ++slot;
                if (shell_part_done(stop, k) != (pass == 1)) continue;
                const float cw = ch * pc->aspect;
                const float spread = slots > 1 ? (slot - (slots - 1) * 0.5f) : 0.0f;
                const ImVec2 c(p.x + spread * cw * 0.45f, p.y + spread * ch * 0.22f);
                const ImVec2 p0(c.x - cw * 0.5f, c.y - ch * 0.5f), p1(c.x + cw * 0.5f, c.y + ch * 0.5f);
                const int start = dl->VtxBuffer.Size;
                if (shell_part_done(stop, k)) {
                    dl->AddRectFilled(ImVec2(p0.x + mp(2), p0.y + mp(4)), ImVec2(p1.x + mp(2), p1.y + mp(4)), IM_COL32(0, 0, 0, 90), mp(2.0f));
                    dl->AddImage(tid(pc->tex), p0, p1);
                    dl->AddCircleFilled(ImVec2(c.x, p0.y + mp(5.0f)), mp(3.5f), kShellStampInk, 12);   // the pin
                } else {
                    dl->AddRectFilled(p0, p1, IM_COL32(239, 227, 196, 90), mp(2.0f));
                    dl->AddRect(p0, p1, IM_COL32(91, 70, 48, 170), mp(2.0f), 0, mp(1.5f));
                }
                shell_transform_since(dl, start, c, spread * 0.16f - 0.05f, 1.0f);
            }
            continue;
        }
        if (complete(i)) {
            // The stamp lands the first time this run shows it done.
            if (!g_shell_stamp_seen[i]) { g_shell_stamp_seen[i] = true; g_shell_stamped_at[i] = now; }
            const float t = still ? 1.0f : std::min(1.0f, (now - (float)g_shell_stamped_at[i]) / 0.42f);
            const float ease = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
            const float scale = 1.0f + (1.0f - ease) * 0.7f + (lit ? 0.06f : 0.0f);
            const float alpha = std::min(1.0f, t * 1.6f);
            if (t < 1.0f) moving = true;
            else if (!still && now - (float)g_shell_stamped_at[i] < 0.5f)
                ui_ambient::launcher_field().burst(p, 18);
            const ImVec2 xy = shell_stop_xy(map, i);
            const ImVec2 home(a.x + xy.x * w, a.y + xy.y * h);
            const float moved = std::sqrt((p.x - home.x) * (p.x - home.x) + (p.y - home.y) * (p.y - home.y));
            if (moved > mp(6.0f) && alpha > 0.5f) {   // its true place: a dot, and a line to the stamp
                dl->AddLine(home, p, IM_COL32(168, 54, 14, 170), mp(1.5f));
                dl->AddCircleFilled(home, mp(3.5f), kShellStampInk, 12);
            }
            const int start = dl->VtxBuffer.Size;
            const ImU32 ink = (kShellStampInk & 0x00FFFFFF) | ((ImU32)(240 * alpha) << 24);
            dl->AddCircleFilled(p, stamp_r, IM_COL32(243, 233, 206, (int)(215 * alpha)), 40);
            dl->AddCircle(p, stamp_r - mp(2.0f), ink, 40, mp(3.5f));
            dl->AddCircle(p, stamp_r - mp(7.5f), ink, 40, mp(1.5f));
            char line2[32];   // a tick is drawn before it: the stamp's faces have no tick glyph
            snprintf(line2, sizeof line2, "%d of %d", done[i], stop.flag_count);
            std::string upper = stop.name;
            for (char& ch : upper) ch = (char)std::toupper((unsigned char)ch);
            ImFont* sf = g_shell_brand ? g_shell_brand : ImGui::GetFont();
            float s1 = mp(17.0f);
            const float s2 = mp(12.5f), inner = (stamp_r - mp(9.0f)) * 2.0f;
            ImVec2 t1 = sf->CalcTextSizeA(s1, FLT_MAX, 0.0f, upper.c_str());
            if (t1.x > inner) {   // a long name shrinks to fit the ring
                s1 *= inner / t1.x;
                t1 = sf->CalcTextSizeA(s1, FLT_MAX, 0.0f, upper.c_str());
            }
            ImFont* bf = g_shell_bold ? g_shell_bold : ImGui::GetFont();
            const ImVec2 t2 = bf->CalcTextSizeA(s2, FLT_MAX, 0.0f, line2);
            dl->AddText(sf, s1, ImVec2(p.x - t1.x * 0.5f, p.y - t1.y + mp(2.0f)), ink, upper.c_str());
            const float tick = mp(9.0f), tx = p.x - (t2.x + tick + mp(4.0f)) * 0.5f, ty = p.y + mp(3.0f) + t2.y * 0.5f;
            dl->PathLineTo(ImVec2(tx, ty));
            dl->PathLineTo(ImVec2(tx + tick * 0.35f, ty + tick * 0.35f));
            dl->PathLineTo(ImVec2(tx + tick, ty - tick * 0.45f));
            dl->PathStroke(ink, 0, mp(2.0f));
            dl->AddText(bf, s2, ImVec2(tx + tick + mp(4.0f), p.y + mp(3.0f)), ink, line2);
            shell_transform_since(dl, start, p, -0.21f, scale);
            continue;
        }
        // Unfinished: a ripple goes out now and then, each pin in its own time.
        if (!still) {
            const float period = 2.8f;
            const float t = std::fmod(now + i * 0.37f * period, period) / period;
            if (t < 0.6f) {
                const float k = t / 0.6f;
                const ImU32 ring = done[i] ? imcol(th.accent_dim, (1.0f - k) * 0.85f) : IM_COL32(91, 70, 48, (int)((1.0f - k) * 190.0f));
                dl->AddCircle(p, pin_r + k * mp(22.0f), ring, 32, mp(2.5f));
            }
            moving = true;
        }
        const float r = pin_r * (lit ? 1.35f : 1.0f);
        if (done[i]) {   // part done: orange, glowing, filled for the share done
            const float glow = still ? 0.6f : 0.45f + 0.25f * std::sin(now * 2.4f + i);
            for (int g = 3; g >= 1; --g) dl->AddCircleFilled(p, r + mp(3.0f) * g, imcol(th.accent, glow * 0.12f * (4 - g)), 24);
            dl->AddCircleFilled(p, r, IM_COL32(239, 227, 196, 235), 24);
            const float pi = 3.14159265f, share = (float)done[i] / (float)stop.flag_count;
            dl->PathLineTo(p);
            dl->PathArcTo(p, r, -pi * 0.5f, -pi * 0.5f + share * 2.0f * pi, 24);
            dl->PathFillConvex(imcol(th.accent_dim));
            dl->AddCircle(p, r, imcol(th.accent_dim), 24, mp(2.5f));
        } else {
            dl->AddCircleFilled(p, r, IM_COL32(239, 227, 196, lit ? 250 : 215), 24);
            dl->AddCircle(p, r, lit ? kShellStampInk : IM_COL32(91, 70, 48, 255), 24, mp(2.5f));
        }
    }

    // The hovered stop's card: its parts, ticked or not.
    if (hot >= 0 && hot < n) {
        const LauncherMapStop& stop = map->stops[hot];
        // Its words never go below their usual size, its pictures follow the map.
        const float hs = std::min(std::max(ms, 1.0f), 1.8f);
        auto hp = [hs](float v) { return px(v) * hs; };
        ImFont* tf = ImGui::GetFont();
        const float tz = ImGui::GetFontSize() * hs;
        ImFont* nf = g_shell_brand ? g_shell_brand : ImGui::GetFont();
        const float ns = hp(20.0f);
        const ImVec2 nsz = nf->CalcTextSizeA(ns, FLT_MAX, 0.0f, stop.name);
        float cw = nsz.x;
        const float line = tz + hp(4.0f);
        for (int k = 0; k < stop.flag_count; ++k)
            cw = std::max(cw, tf->CalcTextSizeA(tz, FLT_MAX, 0.0f, stop.part[k][0] ? stop.part[k] : "Part").x + hp(22.0f));
        const float pad = hp(12.0f);
        // Postcards: one slot per part that has one, the picture once earned.
        const float card_h = h * (ms < 1.0f ? 0.30f : 0.25f), card_gap = hp(10.0f);
        float cards_w = 0.0f;
        int card_slots = 0;
        for (int k = 0; k < stop.flag_count; ++k)
            if (const ShellDiscPic* pc = shell_part_card(stop, k)) {
                cards_w += (card_slots ? card_gap : 0.0f) + card_h * pc->aspect;
                ++card_slots;
            }
        cw = std::max(cw, cards_w);
        const float cards_block = card_slots ? card_h + hp(12.0f) : 0.0f;
        const ImVec2 size(cw + pad * 2.0f, nsz.y + line * stop.flag_count + cards_block + pad * 2.0f);
        const float off = big(hot) ? ex[hot] + hp(8.0f) : hp(18.0f);
        ImVec2 ca(pos[hot].x + off, pos[hot].y - size.y * 0.5f);
        if (ca.x + size.x > b.x - hp(6)) ca.x = pos[hot].x - off - size.x;
        if (card_slots) ca.x = std::max(ca.x, a.x + hp(6));   // a wide card stays on the map
        ca.y = std::min(std::max(ca.y, a.y + hp(6)), b.y - hp(6) - size.y);
        const ImVec2 cb(ca.x + size.x, ca.y + size.y);
        dl->AddRectFilled(ImVec2(ca.x + hp(3), ca.y + hp(5)), ImVec2(cb.x + hp(3), cb.y + hp(5)), IM_COL32(0, 0, 0, 70), hp(8.0f));
        dl->AddRectFilled(ca, cb, IM_COL32(246, 238, 214, 250), hp(8.0f));
        dl->AddRect(ca, cb, IM_COL32(91, 70, 48, 255), hp(8.0f), 0, hp(1.5f));
        dl->AddText(nf, ns, ImVec2(ca.x + pad, ca.y + pad), kShellInk, stop.name);
        float y = ca.y + pad + nsz.y + hp(2.0f);
        for (int k = 0; k < stop.flag_count; ++k) {
            const bool ok = shell_part_done(stop, k);
            const ImVec2 c(ca.x + pad + hp(6.0f), y + line * 0.5f - hp(1.0f));
            if (ok) dl->AddCircleFilled(c, hp(5.0f), kShellStampInk, 16);
            else dl->AddCircle(c, hp(5.0f), IM_COL32(91, 70, 48, 255), 16, hp(1.5f));
            char label[48];
            snprintf(label, sizeof label, "%s", stop.part[k][0] ? stop.part[k] : "Part");
            dl->AddText(tf, tz, ImVec2(ca.x + pad + hp(18.0f), y), ok ? kShellInk : IM_COL32(110, 92, 68, 255), label);
            y += line;
        }
        float x = ca.x + pad + (cw - cards_w) * 0.5f;
        y += hp(10.0f);
        for (int k = 0, shown = 0; k < stop.flag_count; ++k) {
            const ShellDiscPic* pc = shell_part_card(stop, k);
            if (!pc) continue;
            const float cw_k = card_h * pc->aspect;
            const ImVec2 p0(x, y), p1(x + cw_k, y + card_h);
            if (shell_part_done(stop, k)) {   // pinned up, a little askew
                const int start = dl->VtxBuffer.Size;
                dl->AddRectFilled(ImVec2(p0.x + hp(2), p0.y + hp(3)), ImVec2(p1.x + hp(2), p1.y + hp(3)), IM_COL32(0, 0, 0, 80), hp(2.0f));
                dl->AddImage(tid(pc->tex), p0, p1);
                shell_transform_since(dl, start, ImVec2((p0.x + p1.x) * 0.5f, (p0.y + p1.y) * 0.5f),
                                      (shown % 2 ? 0.035f : -0.03f), 1.0f);
            } else {                          // an empty space on the board
                dl->AddRectFilled(p0, p1, IM_COL32(222, 204, 168, 255), hp(3.0f));
                dl->AddRect(p0, p1, IM_COL32(150, 124, 88, 200), hp(3.0f), 0, hp(1.2f));
                const char* q = "?";
                const ImVec2 qs = tf->CalcTextSizeA(tz, FLT_MAX, 0.0f, q);
                dl->AddText(tf, tz, ImVec2((p0.x + p1.x - qs.x) * 0.5f, (p0.y + p1.y - qs.y) * 0.5f), IM_COL32(150, 124, 88, 220), q);
            }
            x += cw_k + card_gap;
            ++shown;
        }
    }
    if (moving) ui_motion::mark_busy();
}

// One chip per stop under the map: the name, and a dot per part.
void shell_draw_stop_chips(LauncherModel* m, const LauncherTheme& th, ImVec2 o, float w) {
    (void)m;
    const LauncherMap* map = launcher_theme_game_map();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const int n = map->stop_count;
    if (n <= 0) return;
    const float gap = px(8.0f), h = px(56.0f);
    const float cw = (w - gap * (n - 1)) / n;
    for (int i = 0; i < n; ++i) {
        const LauncherMapStop& stop = map->stops[i];
        const int d = shell_stop_done(stop);
        const bool full = stop.flag_count > 0 && d == stop.flag_count;
        const ImVec2 a(o.x + (cw + gap) * i, o.y), b(a.x + cw, a.y + h);
        ImGui::SetCursorScreenPos(a);
        ImGui::PushID(2000 + i);
        if (ImGui::InvisibleButton("##shell_chip", ImVec2(cw, h), ImGuiButtonFlags_EnableNav)) shell_choose_stop(i);
        shell_nav_note(g_nav_chips);
        shell_note_hot(i);
        ImGui::PopID();
        const bool lit = g_shell_hot_prev == i;
        dl->AddRectFilled(a, b, full ? imcol(th.accent, 0.16f) : imcol(lit ? th.panel_hovered : th.panel, 0.82f), shell_corner(px(10.0f)));
        dl->AddRect(a, b, full || lit ? imcol(th.accent, lit ? 1.0f : 0.85f) : imcol(th.border), shell_corner(px(10.0f)), 0, px(lit ? 1.5f : 1.0f));
        ImFont* f = g_shell_bold;
        // A name a little too long for its chip is set smaller before it is cut.
        const ImVec2 full_ts = shell_text_size(f, stop.name);
        const float fit = full_ts.x > 0.0f ? std::min(1.0f, (cw - px(8.0f)) / full_ts.x) : 1.0f;
        if (fit >= 0.65f) {
            ImFont* cf = f ? f : ImGui::GetFont();
            const float cs = (f ? f->FontSize : ImGui::GetFontSize()) * fit;
            dl->AddText(cf, cs, ImVec2(a.x + (cw - full_ts.x * fit) * 0.5f, a.y + px(9.0f) + full_ts.y * (1.0f - fit) * 0.5f), imcol(th.text), stop.name);
        } else {
            std::string name = shell_fit_text(stop.name, cw - px(10.0f));
            const ImVec2 ts = shell_text_size(f, name.c_str());
            shell_text(dl, f, ImVec2(a.x + (cw - ts.x) * 0.5f, a.y + px(9.0f)), imcol(th.text), name.c_str());
        }
        const float r = px(4.5f), step = px(14.0f);
        float x = a.x + cw * 0.5f - step * (stop.flag_count - 1) * 0.5f;
        for (int k = 0; k < stop.flag_count; ++k, x += step) {
            const ImVec2 c(x, b.y - px(14.0f));
            if (shell_part_done(stop, k)) dl->AddCircleFilled(c, r, imcol(th.accent), 16);
            else dl->AddCircle(c, r, imcol(th.text_muted), 16, px(1.5f));
        }
    }
    ImGui::SetCursorScreenPos(o);
    ImGui::Dummy(ImVec2(w, h));
}

// The save, small: its icon and title, which card, and the way to the cards.
void shell_draw_save_card(LauncherModel* m, const LauncherTheme& th, ImVec2 o, float w, float h) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ShellSave& s = g_shell_cards.save;
    shell_card_rect(dl, th, o, ImVec2(o.x + w, o.y + h));
    const float side = px(48.0f), pad = px(18.0f);
    const ImVec2 ip(o.x + pad, o.y + (h - side) * 0.5f);
    dl->AddRectFilled(ip, ImVec2(ip.x + side, ip.y + side), imcol(th.background, 0.8f), shell_picture_corner(px(6.0f)));
    if (s.has_icon) shell_save_icon(dl, ip, side);
    else dl->AddRect(ip, ImVec2(ip.x + side, ip.y + side), imcol(th.border), shell_picture_corner(px(6.0f)), 0, px(1.0f));
    const float tx = ip.x + side + px(14.0f), tw = o.x + w - pad - tx;
    const float y = o.y + h * 0.5f - ImGui::GetTextLineHeight() - px(1.0f);
    const char* title = s.found ? (s.title.empty() ? "Your save" : s.title.c_str())
                                : (m->s.memcard_path[0][0] || m->s.memcard_path[1][0] ? "No save yet" : "No memory card yet");
    shell_text(dl, g_shell_bold, ImVec2(tx, y), imcol(th.text), shell_fit_text(title, tw).c_str());
    char meta[96];
    if (s.found && s.more)
        snprintf(meta, sizeof meta, "%s %d  \xC2\xB7  %d %s", ui_text("Card"), s.slot + 1, s.more, ui_text(s.more == 1 ? "more save" : "more saves"));
    else if (s.found)
        snprintf(meta, sizeof meta, "%s %d  \xC2\xB7  %u %s", ui_text("Card"), s.slot + 1, s.blocks, ui_text(s.blocks == 1 ? "block" : "blocks"));
    else
        snprintf(meta, sizeof meta, "%s", ui_text("Save in the game and it shows here"));
    const float my = y + ImGui::GetTextLineHeight() + px(4.0f);
    dl->AddText(ImVec2(tx, my), imcol(th.text_muted), meta);
    if (shell_tab_offered(m, SHELL_TAB_CARDS)) {   // "Memory Cards" after the line, as a link
        const char* link = ui_text("Memory Cards");
        const ImVec2 ms = ImGui::CalcTextSize(meta), ls = ImGui::CalcTextSize(link);
        const ImVec2 la(tx + ms.x + px(14.0f), my);
        if (la.x + ls.x <= o.x + w - pad) {
            ImGui::SetCursorScreenPos(la);
            if (ImGui::InvisibleButton("##shell_save_cards", ls, ImGuiButtonFlags_EnableNav)) shell_open_tab(m, SHELL_TAB_CARDS);
            shell_nav_note(g_nav_column);
            const bool hov = ImGui::IsItemHovered() || ImGui::IsItemFocused();
            shell_text(dl, g_shell_bold, la, imcol(hov ? th.accent : th.text), link);
        }
    }
}

// The line under the headline: what the save says, in a few words.
std::string shell_progress_line(const LauncherMap* map) {
    std::string complete, partial;
    int whole = 0;
    for (int i = 0; i < map->stop_count; ++i) {
        const LauncherMapStop& stop = map->stops[i];
        const int d = shell_stop_done(stop);
        if (stop.flag_count && d == stop.flag_count) ++whole, complete += (complete.empty() ? "" : ", ") + std::string(stop.name);
        else if (d > 0 && partial.empty()) {
            char buf[64];
            snprintf(buf, sizeof buf, "%s %d of %d", stop.name, d, stop.flag_count);
            partial = buf;
        }
    }
    // All of them: the list would only repeat the map beside it.
    if (whole > 1 && whole == map->stop_count) return ui_text("The whole map is complete");
    std::string out = complete.empty() ? "" : complete + " " + ui_text("complete");
    if (!partial.empty()) out += (out.empty() ? "" : "  \xC2\xB7  ") + partial;
    return out;
}

// The launcher's switch (ui_switch.h) with its label beside it. Both are one
// button, in the nav order like any other.
bool shell_checkbox(const LauncherTheme& th, const char* label, bool* on) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float side = px(20.0f), wide = ui_switch::width(side), gap = px(12.0f);
    const ImVec2 ls = ImGui::CalcTextSize(label);
    const float h = std::max(px(22.0f), ls.y);
    const bool clicked = ImGui::InvisibleButton(label, ImVec2(wide + gap + ls.x, h), ImGuiButtonFlags_EnableNav);
    if (clicked) *on = !*on;
    const float lift = ui_motion::fade(ImGui::GetItemID(), ImGui::IsItemHovered() || ImGui::IsItemFocused());
    ui_switch::draw(dl, ImVec2(p.x, p.y + (h - side) * 0.5f), side, ui_motion::fade(ImGui::GetItemID() + 1, *on), lift, th);
    LngColor c = th.text_muted;
    c.r += (th.text.r - c.r) * lift; c.g += (th.text.g - c.g) * lift; c.b += (th.text.b - c.b) * lift;
    dl->AddText(ImVec2(p.x + wide + gap, p.y + (h - ls.y) * 0.5f), imcol(c), label);
    return clicked;
}

// Where that switch starts to stand in the middle of a column `w` wide.
float shell_checkbox_centred(const char* label, float w) {
    return std::max(0.0f, (w - ui_switch::width(px(20.0f)) - px(12.0f) - ImGui::CalcTextSize(label).x) * 0.5f);
}

// ---- what's new ([news]) --------------------------------------------------------
// A few lines about this version over the save card, from the theme that ships
// with the build: nothing is fetched. What stands before a line's colon is bold.
float shell_news_height(const LauncherNews* news, float w, int lines, bool draw, const LauncherTheme& th, ImVec2 o) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float pad = px(18.0f), inner = w - pad * 2.0f, text_x = px(18.0f), line_h = ImGui::GetTextLineHeight();
    float y = o.y + px(12.0f);
    const std::string title = news->version[0] ? std::string(ui_text("New in")) + " " + news->version : std::string(ui_text("New in this version"));
    const float title_h = shell_text_size(g_shell_kicker_sm, title.c_str()).y;
    if (draw) {
        shell_text(dl, g_shell_kicker_sm, ImVec2(o.x + pad, y), imcol(th.accent), title.c_str());
        if (news->more[0]) {
            const char* link = ui_text("All changes");
            const ImVec2 ls = shell_text_size(g_shell_bold, link);
            const ImVec2 at(o.x + w - pad - ls.x, y + (title_h - ls.y) * 0.5f);
            ImGui::SetCursorScreenPos(at);
            if (ImGui::InvisibleButton("##shell_news_more", ls, ImGuiButtonFlags_EnableNav)) SDL_OpenURL(news->more);
            shell_nav_note(g_nav_column);
            const bool hov = ImGui::IsItemHovered() || ImGui::IsItemFocused();
            if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            shell_text(dl, g_shell_bold, at, imcol(hov ? th.accent : th.text), link);
        }
    }
    y += title_h + px(6.0f);
    for (int i = 0; i < lines; ++i) {
        const std::string line = news->line[i];
        const size_t colon = line.find(':');
        const std::string lead = colon == std::string::npos ? "" : line.substr(0, colon + 1);
        const float lead_w = lead.empty() ? 0.0f : shell_text_size(g_shell_strong, lead.c_str()).x + px(6.0f);
        std::string rest = colon == std::string::npos ? line : line.substr(colon + 1);
        while (!rest.empty() && rest[0] == ' ') rest.erase(0, 1);
        if (draw) {   // a small gold diamond, as the map's stamps
            const ImVec2 c(o.x + pad + px(4.0f), y + line_h * 0.5f);
            const float r = px(4.0f);
            dl->AddQuadFilled(ImVec2(c.x, c.y - r), ImVec2(c.x + r, c.y), ImVec2(c.x, c.y + r), ImVec2(c.x - r, c.y), imcol(th.accent2));
            if (!lead.empty()) shell_text(dl, g_shell_strong, ImVec2(o.x + pad + text_x, y), imcol(th.text), lead.c_str());
        }
        // The words run on after the lead, then under it.
        float room = inner - text_x - lead_w, x = o.x + pad + text_x + lead_w;
        std::string row;
        size_t at = 0;
        while (at < rest.size()) {
            size_t next = rest.find(' ', at);
            if (next == std::string::npos) next = rest.size();
            const std::string word = rest.substr(at, next - at), longer = row.empty() ? word : row + " " + word;
            if (ImGui::CalcTextSize(longer.c_str()).x > room && !row.empty()) {
                if (draw) dl->AddText(ImVec2(x, y), imcol(th.text_muted), row.c_str());
                y += line_h; x = o.x + pad + text_x; room = inner - text_x; row = word;
            } else row = longer;
            at = next + 1;
        }
        if (draw) dl->AddText(ImVec2(x, y), imcol(th.text_muted), row.c_str());
        y += line_h + px(5.0f);
    }
    return y + px(9.0f) - o.y;
}

// ---- Play page ----------------------------------------------------------------
void rui_play_cta(LauncherModel* m, ImVec2 size, bool shaped);   // launcher_imgui.cpp

// The cover in a bracketed frame: the right column of a title with no [map].
constexpr float kShellCoverInset = 22.0f;
void shell_draw_cover_frame(ImDrawList* dl, const LauncherTheme& th, ImVec2 fa, ImVec2 fb) {
    dl->AddRectFilled(fa, fb, imcol(th.background, 0.9f), shell_corner(px(12.0f)));
    if (g_shell_art.scene.id) shell_image_cover(dl, g_shell_art.scene, fa, fb, IM_COL32(255, 255, 255, 90), px(12.0f));
    if (g_boxart.id) {
        const float in = px(kShellCoverInset);
        ImVec2 cmn, cmx;
        shell_image_fit(dl, g_boxart, ImVec2(fa.x + in, fa.y + in), ImVec2(fb.x - in, fb.y - in), &cmn, &cmx);
        dl->AddRect(cmn, cmx, imcol(th.border), 0.0f, 0, px(1.0f));
    }
    dl->AddRect(fa, fb, imcol(th.border), shell_corner(px(12.0f)), 0, px(1.0f));
    shell_corners(dl, th, fa, fb);
}

// ---- updates ([update], launcher_update.h) ----------------------------------
// Under the PLAY row: the player's "check for updates" switch, then one line
// saying what the last check found, with the button that moves it on.
bool shell_update_offered() { return launcher_update_supported() && launcher_update_configured(); }

float shell_update_height() {
    return shell_update_offered() ? ImGui::GetFrameHeight() + ImGui::GetTextLineHeight() + px(18.0f) : 0.0f;
}

void shell_draw_update(LauncherModel* m, const LauncherTheme& th, ImVec2 at, float width) {
    if (!shell_update_offered()) return;
    const char* check = ui_text("Check for updates when the launcher opens");
    ImGui::SetCursorScreenPos(ImVec2(at.x + shell_checkbox_centred(check, width), at.y));
    bool on = launcher_update_enabled() != 0;
    if (shell_checkbox(th, check, &on)) {
        launcher_update_set_enabled(on ? 1 : 0);
        if (on) launcher_update_check();
    }
    shell_nav_note(g_nav_column);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
        ImGui::SetTooltip("%s", ui_text("Asks GitHub for a newer release. Nothing is downloaded until you choose to update."));
    LauncherUpdateStatus st;
    launcher_update_get_status(&st);
    // Centred on the width this line had last frame: its buttons come and go.
    static float s_line_w = 0.0f;
    ImGui::SetCursorScreenPos(ImVec2(at.x + std::max(0.0f, (width - s_line_w) * 0.5f), at.y + ImGui::GetFrameHeight() + px(8.0f)));
    char line[256];
    auto muted = [&](const char* t) {
        ImGui::PushStyleColor(ImGuiCol_Text, col(th.text_muted));
        ImGui::TextUnformatted(t);
        ImGui::PopStyleColor();
    };
    // Turned off: say nothing more, unless a download is under way or ready.
    if (!on && st.state != LAUNCHER_UPDATE_DOWNLOADING && st.state != LAUNCHER_UPDATE_READY) return;
    ImGui::BeginGroup();
    switch (st.state) {
    case LAUNCHER_UPDATE_IDLE:
        if (on) muted(ui_text("Looking for updates..."));
        break;
    case LAUNCHER_UPDATE_CHECKING:
        muted(ui_text("Looking for updates..."));
        break;
    case LAUNCHER_UPDATE_CURRENT:
        muted(ui_text("You have the newest version."));
        break;
    case LAUNCHER_UPDATE_AVAILABLE:
        snprintf(line, sizeof line, "%s %s %s", ui_text("Version"), st.latest, ui_text("is out."));
        ImGui::PushStyleColor(ImGuiCol_Text, col(th.accent));
        ImGui::TextUnformatted(line);
        ImGui::PopStyleColor();
        ImGui::SameLine(0, px(12.0f));
        if (ImGui::SmallButton(ui_text("Update"))) launcher_update_download();
        if (st.notes_url[0]) {
            ImGui::SameLine(0, px(12.0f));
            ImGui::TextLinkOpenURL(ui_text("What's new"), st.notes_url);
        }
        break;
    case LAUNCHER_UPDATE_DOWNLOADING:
        if (st.progress >= 0.0f)
            snprintf(line, sizeof line, "%s %s...  %d%%", ui_text("Downloading version"), st.latest, (int)(st.progress * 100.0f + 0.5f));
        else
            snprintf(line, sizeof line, "%s %s...", ui_text("Downloading version"), st.latest);
        muted(line);
        if (!ui_motion::reduced()) ui_motion::mark_busy();
        break;
    case LAUNCHER_UPDATE_READY:
        snprintf(line, sizeof line, "%s %s %s", ui_text("Version"), st.latest, ui_text("is ready."));
        ImGui::PushStyleColor(ImGuiCol_Text, col(th.good));
        ImGui::TextUnformatted(line);
        ImGui::PopStyleColor();
        ImGui::SameLine(0, px(12.0f));
        if (ImGui::SmallButton(ui_text("Restart to update")) && launcher_update_apply_and_restart())
            m->action = LNG_ACTION_QUIT;   // the new copy is starting; this one closes
        break;
    case LAUNCHER_UPDATE_FAILED:
        ImGui::PushStyleColor(ImGuiCol_Text, col(th.warn));
        ImGui::TextUnformatted(st.error[0] ? st.error : ui_text("The update didn't work."));
        ImGui::PopStyleColor();
        ImGui::SameLine(0, px(12.0f));
        // Back to the start: a fresh check, then Update again. (Retrying the
        // download directly did nothing when the check itself had failed.)
        if (ImGui::SmallButton(ui_text("Try again"))) launcher_update_check();
        break;
    }
    ImGui::EndGroup();
    const float line_w = ImGui::GetItemRectSize().x;
    if (std::fabs(line_w - s_line_w) > 0.5f) ui_motion::mark_busy();   // one more frame, in its place
    s_line_w = line_w;
    // Keep polling while a worker thread may change the line.
    if (st.state == LAUNCHER_UPDATE_CHECKING || st.state == LAUNCHER_UPDATE_DOWNLOADING) ui_motion::mark_busy();
}

void shell_draw_play(LauncherModel* m, const LauncherTheme& th) {
    shell_load_art();
    shell_cards_poll(m);
    shell_disc_art_poll(m);
    shell_puzzle_poll(m);
    static int last_frame = -1;
    const int frame = ImGui::GetFrameCount();
    // Off the page, or a press on empty ground, lets the chosen stop go.
    if (frame != last_frame + 1 || (g_shell_hover_next < 0 && ImGui::IsMouseClicked(ImGuiMouseButton_Left))) g_shell_chosen = -1;
    last_frame = frame;
    if (g_shell_chosen >= 0) g_shell_hot_prev = g_shell_focus_next >= 0 ? g_shell_focus_next : g_shell_chosen;
    else g_shell_hot_prev = g_shell_hover_next >= 0 ? g_shell_hover_next : g_shell_focus_next;
    g_shell_hover_next = g_shell_focus_next = -1;
    const LauncherShell* s = launcher_theme_game_shell();
    const LauncherMap* map = launcher_theme_game_map();
    const SystemProfile* prof = (const SystemProfile*)m->profile;
    const ShellSave& save = g_shell_cards.save;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    // On a very wide window the page keeps a readable width, centred, rather
    // than pinning PLAY to the left edge and the map or disc to the right.
    ImVec2 o = ImGui::GetCursorScreenPos();
    ImVec2 avail = ImGui::GetContentRegionAvail();
    const float page_max = shell_page_width(avail.x);
    if (avail.x > page_max) {
        o.x += (avail.x - page_max) * 0.5f;
        avail.x = page_max;
    }
    const float gap = px(44.0f);
    const float left_w = std::min(px(470.0f), avail.x * 0.36f);
    const float right_x = o.x + left_w + gap, right_w = o.x + avail.x - right_x;
    const float bottom_h = px(92.0f), bottom_y = o.y + avail.y - bottom_h;
    const bool has_map = shell_map_tex().id && map->stop_count > 0;
    const bool disc_panel = shell_disc_needed(m) && prof;
    const bool puzzle = !has_map && !disc_panel && shell_has_puzzle();

    // Left: kicker, headline, what the save says, PLAY, all on the middle of
    // the column the cards below fill. The logo stands in
    // for the cover only while the right column shows neither a map nor a
    // cover (the disc is still to choose), so the page never shows its mark twice.
    // [shell] logo_title: the logo is the title instead, always, where the headline would be.
    const bool logo_title = g_shell_art.logo.id && launcher_theme_game_logo_title();
    const bool show_logo = !logo_title && g_shell_art.logo.id && (disc_panel || (!has_map && !puzzle && !g_boxart.id));
    int total = 0, done_total = 0;
    for (int i = 0; i < map->stop_count; ++i) {
        total += map->stops[i].flag_count;
        done_total += shell_stop_done(map->stops[i]);
    }
    const char* unit = map->unit[0] ? map->unit : "parts";
    char kicker[96];
    if (m->in_session) snprintf(kicker, sizeof kicker, "%s", ui_text("Paused"));
    else if (has_map && save.found) snprintf(kicker, sizeof kicker, "%s  \xC2\xB7  %d %s %d %s", ui_text("Continue"), done_total, ui_text("of"), total, unit);
    else if (puzzle && save.found) {
        const LauncherPuzzleState st = shell_puzzle_state();
        if (st.found && st.name[0]) snprintf(kicker, sizeof kicker, "%s  \xC2\xB7  %s", ui_text("Continue"), st.name);
        else snprintf(kicker, sizeof kicker, "%s", ui_text(st.found ? "Continue" : "Ready when you are"));
    }
    else snprintf(kicker, sizeof kicker, "%s", ui_text("Ready when you are"));
    const std::string progress = has_map && save.found ? shell_progress_line(map) : std::string();
    const char* head = s->headline[0] ? s->headline : (m->game_name ? m->game_name : "");
    // The headline shrinks to fit its column, so a narrow window never runs it
    // under the disc panel or the map beside it.
    float head_scale = 1.0f;
    for (const char* line = head; line && *line;) {
        const char* bar = std::strchr(line, '|');
        const char* end = bar ? bar : line + std::strlen(line);
        while (line < end && *line == ' ') ++line;
        const char* trim = end;
        while (trim > line && trim[-1] == ' ') --trim;
        const float w = shell_text_size(g_shell_display, line, trim).x;
        if (w > left_w) head_scale = std::min(head_scale, left_w / w);
        line = bar ? bar + 1 : nullptr;
    }
    const float play_h = px(84.0f);
    auto column = [&](float y, bool draw) -> float {   // laid out twice: to measure, then to draw centred
        auto put = [&](ImFont* f, float at, ImU32 c, const char* t, const char* e = nullptr, float k = 1.0f) {
            const ImVec2 size = shell_text_size(f, t, e, k);
            if (!draw) return size;
            const ImVec2 p(o.x + std::floor((left_w - size.x) * 0.5f), at);
            // Over a lightened scene the words carry their own soft shadow.
            if (g_shell_art.scene.id && launcher_theme_game_scene_shade() < 1.0f) {
                for (const auto& ring : {ImVec2(px(1.5f), 0.34f), ImVec2(px(3.5f), 0.16f)})
                    for (int i = 0; i < 12; ++i) {
                        const float a = (float)i * (6.2831853f / 12.0f);
                        shell_text(dl, f, ImVec2(p.x + std::cos(a) * ring.x, p.y + std::sin(a) * ring.x), imcol(th.background, ring.y), t, e, k);
                    }
            }
            return shell_text(dl, f, p, c, t, e, k);
        };
        if (show_logo) {
            const float lw = std::min(left_w, px(360.0f)), lh = px(150.0f);
            const float k = std::min(lw / g_shell_art.logo.w, lh / g_shell_art.logo.h);
            const float x = o.x + (left_w - g_shell_art.logo.w * k) * 0.5f;
            if (draw) dl->AddImage(tid(g_shell_art.logo), ImVec2(x, y), ImVec2(x + g_shell_art.logo.w * k, y + g_shell_art.logo.h * k));
            y += g_shell_art.logo.h * k + px(14.0f);
        }
        y += put(g_shell_kicker, y, imcol(th.accent), kicker).y - px(4.0f);
        if (logo_title) {
            const float k = std::min(left_w * 0.92f / g_shell_art.logo.w, std::min(px(270.0f), avail.y * 0.36f) / g_shell_art.logo.h);
            const float x = o.x + (left_w - g_shell_art.logo.w * k) * 0.5f;
            y += px(10.0f);
            if (draw) dl->AddImage(tid(g_shell_art.logo), ImVec2(x, y), ImVec2(x + g_shell_art.logo.w * k, y + g_shell_art.logo.h * k));
            y += g_shell_art.logo.h * k - px(14.0f);
        }
        for (const char* line = logo_title ? nullptr : head; line && *line;) {   // | breaks the headline
            const char* bar = std::strchr(line, '|');
            const char* end = bar ? bar : line + std::strlen(line);
            while (line < end && *line == ' ') ++line;
            const char* trim = end;
            while (trim > line && trim[-1] == ' ') --trim;
            y += put(g_shell_display, y, imcol(th.text), line, trim, head_scale).y - px(6.0f) * head_scale;
            line = bar ? bar + 1 : nullptr;
        }
        y += px(10.0f);
        if (!progress.empty()) {
            for (const std::string& line : shell_wrap_text(progress, left_w, 2)) {
                if (draw) dl->AddText(ImVec2(o.x + std::floor((left_w - ImGui::CalcTextSize(line.c_str()).x) * 0.5f), y), imcol(th.text_muted), line.c_str());
                y += ImGui::GetTextLineHeight();
            }
        }
        y += px(30.0f);
        if (draw) {
            const float play_w = std::min(px(340.0f), left_w);
            ImGui::SetCursorScreenPos(ImVec2(o.x + (left_w - play_w) * 0.5f, y));
            rui_play_cta(m, ImVec2(play_w, play_h), true);
        }
        y += play_h + px(18.0f);
        return y + ImGui::GetFrameHeight() + shell_update_height();
    };
    float room = bottom_y - o.y - px(24.0f);
    const float tall = column(0.0f, false);
    // What's new sits at the foot of this column, with as many of its lines as
    // the window has height for; the words above keep the middle of the rest.
    const LauncherNews* news = launcher_theme_game_news();
    int news_lines = news->count;
    float news_h = 0.0f;
    for (; news_lines > 0; --news_lines) {
        news_h = shell_news_height(news, left_w, news_lines, false, th, ImVec2(0, 0));
        if (tall + news_h + px(20.0f) <= room) break;
    }
    const ImVec2 news_at(o.x, bottom_y - px(24.0f) - news_h);
    if (news_lines > 0) room -= news_h + px(20.0f);
    float y = o.y + std::max(0.0f, (room - tall) * 0.5f);   // centred, level with the map beside it
    y = column(y, true) - ImGui::GetFrameHeight() - shell_update_height();
    // PLAY was pressed: the launch is queued, and nothing after it may call
    // into the model, the mods or the card service this frame (draw_ui's rule
    // for the footer PLAY, which used to draw after everything else).
    if (launch_commit_pending()) {
        ImGui::Dummy(ImVec2(1.0f, 1.0f));
        return;
    }
    const bool skip_row = !is_ps2_host(m) && (!s_host_controls || !s_host_controls->hide_skip_launcher);
    const bool replay_row = launcher_model_record_replay_available(m);
    const char* skip_text = ui_text("Skip the launcher next time");
    float skip_x = shell_checkbox_centred(skip_row ? skip_text : ui_text("Record replay"), left_w);
    if (skip_row && replay_row)   // side by side: half of what the second adds
        skip_x = std::max(0.0f, skip_x - (px(24.0f + 12.0f) + ui_switch::width(px(20.0f)) + ImGui::CalcTextSize(ui_text("Record replay")).x) * 0.5f);
    if ((skip_row || replay_row) && g_shell_art.scene.id && launcher_theme_game_scene_shade() < 1.0f) {
        const float pad = px(14.0f), h = ImGui::GetFrameHeight();   // a lightened scene is too busy for small print
        dl->AddRectFilled(ImVec2(o.x + skip_x - pad, y - px(3.0f)), ImVec2(o.x + left_w - skip_x + pad, y + h + px(3.0f)),
                          imcol(th.panel, 0.82f), h * 0.5f + px(3.0f));
    }
    ImGui::SetCursorScreenPos(ImVec2(o.x + skip_x, y));
    if (skip_row) {
        bool skip = m->s.skip_launcher != 0;
        if (shell_checkbox(th, skip_text, &skip)) launcher_model_request_skip_toggle(m);
        shell_nav_note(g_nav_column);
    }
    if (replay_row) {
        if (skip_row) ImGui::SameLine(0, px(24.0f));
        bool rec = m->s.record_replay != 0;
        if (shell_checkbox(th, ui_text("Record replay"), &rec)) launcher_model_toggle_record_replay(m);
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) {
            const char* host = launcher_model_record_replay_tooltip(m);
            ImGui::SetTooltip("%s", host ? host : ui_text(LAUNCHER_RECORD_REPLAY_TOOLTIP_DEFAULT));
        }
    }

    shell_draw_update(m, th, ImVec2(o.x, y + ImGui::GetFrameHeight() + px(10.0f)), left_w);
    if (news_lines > 0) {
        shell_card_rect(dl, th, news_at, ImVec2(news_at.x + left_w, news_at.y + news_h));
        shell_news_height(news, left_w, news_lines, true, th, news_at);
        room += news_h + px(20.0f);   // the right column's middle is its own
    }

    // Right: the disc while it still needs choosing; else the map (or, for a
    // title without one, the cover), the line under it, and the chips.
    const float right_top = o.y + px(8.0f), right_bottom = bottom_y - px(24.0f);
    if (disc_panel) {
        if (const LauncherPanel* game_p = find_composed(prof->panels_dashboard, "game", m)) {
            // A card no wider than its rows need, centred in the right column and
            // level with the left one (its height is last frame's: it sizes to fit).
            static float s_disc_h = 0.0f;
            const float pw = std::min(right_w, px(720.0f));
            const float px0 = right_x + (right_w - pw) * 0.5f;
            const float mid = o.y + room * 0.5f;
            const float py0 = std::max(right_top, std::min(mid - s_disc_h * 0.5f, right_bottom - s_disc_h));
            ImGui::SetCursorScreenPos(ImVec2(px0, py0));
            g_game_fill_h = false;
            begin_container("shell_disc", ImVec2(pw, 0.0f), ImGuiChildFlags_AutoResizeY);
            if (g_nav_play.frame != ImGui::GetFrameCount()) shell_nav_first_here();   // PLAY waits for the disc
            game_p->draw(m, &th);
            end_container();
            s_disc_h = ImGui::GetItemRectSize().y;
        }
    } else if (has_map) {
        const float chips_h = px(56.0f), caption_h = px(30.0f), gaps = px(14.0f) + px(10.0f);
        const float aspect = shell_map_aspect();
        float mh = right_bottom - right_top - chips_h - caption_h - gaps;
        float mw = std::min(right_w, mh * aspect);
        mh = mw / aspect;
        // Narrower than tall: the map is as wide as the column, and the block
        // (map, line, chips) sits in the middle of the height it was given.
        const float block = mh + chips_h + caption_h + gaps;
        const float drop = std::max(0.0f, (right_bottom - right_top - block) * 0.5f);
        const ImVec2 ma(o.x + avail.x - mw, right_top + drop), mb(ma.x + mw, ma.y + mh);
        shell_draw_map(m, th, ma, mb);
        const float cy = mb.y + px(14.0f);
        shell_text(dl, g_shell_kicker_sm, ImVec2(ma.x, cy), imcol(th.accent), ui_text("Your expedition"));
        char note[128];
        if (save.found) snprintf(note, sizeof note, "%s %d  \xC2\xB7  %s %s", ui_text("Read from your save on Card"), save.slot + 1, ui_text("each dot is one of the"), unit);
        else snprintf(note, sizeof note, "%s", ui_text("Each place is stamped as your save finishes it"));
        // A narrow map has no room for both: the line keeps its first half, or goes.
        const float note_w = mw - shell_text_size(g_shell_kicker_sm, ui_text("Your expedition")).x - px(16.0f);
        if (save.found && ImGui::CalcTextSize(note).x > note_w)
            snprintf(note, sizeof note, "%s %d", ui_text("Read from your save on Card"), save.slot + 1);
        const ImVec2 ns = ImGui::CalcTextSize(note);
        if (ns.x <= note_w) dl->AddText(ImVec2(mb.x - ns.x, cy + px(6.0f)), imcol(th.text_muted), note);
        shell_draw_stop_chips(m, th, ImVec2(ma.x, cy + caption_h), mw);
    } else if (puzzle) {
        shell_draw_puzzle(th, ImVec2(right_x + px(6.0f), right_top), ImVec2(o.x + avail.x - px(6.0f), right_bottom), o.y + room * 0.5f);
    } else {
        // The frame follows the cover's shape, so its margin is even, and sits
        // level with the title and PLAY beside it at any window height.
        const float fx0 = right_x + px(6.0f), fx1 = o.x + avail.x - px(6.0f), in = px(kShellCoverInset);
        const float shape = g_boxart.id && g_boxart.w > 0 ? (float)g_boxart.h / (float)g_boxart.w : 0.62f;
        const float frame_h = std::min((fx1 - fx0 - in * 2.0f) * shape + in * 2.0f, right_bottom - right_top);
        const float fy0 = std::max(right_top, std::min(o.y + (room - frame_h) * 0.5f, right_bottom - frame_h));
        shell_draw_cover_frame(dl, th, ImVec2(fx0, fy0), ImVec2(fx1, fy0 + frame_h));
    }

    // Along the bottom: the save, and the picture preset beside it.
    shell_draw_save_card(m, th, ImVec2(o.x, bottom_y), left_w, bottom_h);
    if (psx_preset_available(m)) {
        ImGui::SetCursorScreenPos(ImVec2(right_x, bottom_y));
        shell_draw_picture_card(m, th, right_w);
    }
    ImGui::SetCursorScreenPos(ImVec2(o.x, bottom_y));
    ImGui::Dummy(ImVec2(avail.x, bottom_h));
}

// ---- Memory Cards page ---------------------------------------------------------
// Both cards side by side, each with every save on it, read from the card
// file the same way the Play page reads the game's own save. The [map] save is
// marked, with how far it has got.

// One save's icon at `p`, `side` square; it animates like the console's own
// card screen does (2 frames at 16/50 s, 3 at 11/50 s).
void shell_card_save_icon(ImDrawList* dl, const LauncherTheme& th, const ShellCardSave& e, ImVec2 p, float side) {
    dl->AddRectFilled(p, ImVec2(p.x + side, p.y + side), imcol(th.background, 0.8f), shell_picture_corner(px(6.0f)));
    if (e.frames <= 0) {
        dl->AddRect(p, ImVec2(p.x + side, p.y + side), imcol(th.border), shell_picture_corner(px(6.0f)), 0, px(1.0f));
        return;
    }
    const double dt = e.frames == 2 ? 16.0 / 50.0 : 11.0 / 50.0;
    const int f = e.frames == 1 ? 0 : (int)(ImGui::GetTime() / dt) % e.frames;
    const float cell = side / 16.0f;
    for (int i = 0; i < 256; ++i) {
        const uint32_t c = e.icon[f][i];
        if (!(c >> 24)) continue;
        const ImVec2 a(p.x + (i % 16) * cell, p.y + (i / 16) * cell);
        dl->AddRectFilled(a, ImVec2(a.x + cell + 0.5f, a.y + cell + 0.5f), c);
    }
}

// A card's column above its list: picture, blocks, "On this card".
float shell_card_head_height() {
    return px(24.0f) + px(104.0f) + px(18.0f) + px(16.0f) + px(26.0f) + px(36.0f);
}
// One row of the list: a save, or a free block. Rows grow to fill the column,
// as the console's own card screen always shows all 15 places.
float shell_card_row_height(float h) {
    const float least = std::max(px(44.0f), ImGui::GetTextLineHeight() * 2.0f + px(16.0f));   // two lines of text
    return std::clamp((h - shell_card_head_height() - px(24.0f)) / 15.0f, least, std::max(least, px(62.0f)));
}
// Height of one card's column: its saves and free blocks at the smallest row.
float shell_card_column_height(const ShellCardFile& f) {
    const int rows = f.valid ? 15 : 1;
    return shell_card_head_height() + rows * shell_card_row_height(0.0f) + px(24.0f);
}

// One memory card: its picture, name and switch, Browse and New, the 15
// blocks, then its saves. `h` is the height to fill.
void shell_draw_card_column(LauncherModel* m, const LauncherTheme& th, int slot, ImVec2 o, float w, float h) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ShellCardFile& file = g_shell_cards.file[slot];
    const ShellSave& game = g_shell_cards.save;
    const LauncherMap* map = launcher_theme_game_map();
    const bool enabled = m->s.memcard_enabled[slot] != 0;
    const bool has_path = m->s.memcard_path[slot][0] != 0;
    const float pad = px(24.0f);
    shell_card_rect(dl, th, o, ImVec2(o.x + w, o.y + h));
    ImGui::PushID(slot);

    // The card's picture, then its name, what it holds and the switch.
    const float art_h = px(104.0f);
    float art_w = art_h * (148.0f / 164.0f);
    const ImVec2 ap(o.x + pad, o.y + pad);
    if (g_memcard.id && g_memcard.w > 0 && g_memcard.h > 0) {
        art_w = g_memcard.w * (art_h / (float)g_memcard.h);
        dl->AddImage(tid(g_memcard), ap, ImVec2(ap.x + art_w, ap.y + art_h), ImVec2(0, 0), ImVec2(1, 1),
                     enabled ? IM_COL32_WHITE : IM_COL32(255, 255, 255, 110));
    }
    const float tx = ap.x + art_w + px(20.0f);
    char heading[48];
    snprintf(heading, sizeof heading, "%s %d", ui_text("Memory Card"), slot + 1);
    float y = ap.y + px(2.0f);
    // Browse and New sit top right. In a narrow window they give up their spare
    // width first, then the heading shrinks to what is left beside them.
    const float bh = px(34.0f), right = o.x + w - pad;
    const ImVec2 full = shell_text_size(g_shell_display, heading, nullptr, 0.52f);
    const auto room = [&](float each) { return right - each * 2.0f - px(th.spacing_sm) - px(14.0f) - tx; };
    float bw = px(108.0f);
    if (full.x > room(bw)) bw = std::max(px(76.0f), bw - (full.x - room(bw)) * 0.5f);
    const float fit = std::min(1.0f, std::max(0.5f, room(bw) / full.x));
    shell_text(dl, g_shell_display, ImVec2(tx, y + full.y * (1.0f - fit) * 0.5f), imcol(th.text), heading, nullptr, 0.52f * fit);
    y += full.y + px(2.0f);
    const uint16_t bits = file.valid ? file.occupied : 0;   // no card read: nothing to show as used
    int used = 0;
    for (int i = 0; i < 15; ++i) used += (bits >> i) & 1;
    char what[160];
    char name[40];
    memcard_slot_name(m, slot, name, sizeof name);
    if (!has_path) snprintf(what, sizeof what, "%s", ui_text("No card file yet"));
    else if (!g_shell_cards.exists[slot]) snprintf(what, sizeof what, "%s  \xC2\xB7  %s", name, ui_text("made when the game first saves"));
    else snprintf(what, sizeof what, "%s  \xC2\xB7  %d %s 15 %s", name, used, ui_text("of"), ui_text("blocks used"));
    dl->AddText(ImVec2(tx, y), imcol(th.text_muted), shell_fit_text(what, o.x + w - pad - tx).c_str());
    y += ImGui::GetTextLineHeight() + px(12.0f);
    ImGui::SetCursorScreenPos(ImVec2(tx, y));
    bool on = enabled;
    if (shell_checkbox(th, ui_text("In the console"), &on)) launcher_model_toggle_memcard(m, slot);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
        ImGui::SetTooltip("%s", ui_text("Off: the game finds this slot empty. The file is kept."));

    // Browse and New, top right.
    ImGui::SetCursorScreenPos(ImVec2(right - bw * 2.0f - px(th.spacing_sm), ap.y));
    ImGui::BeginDisabled(m->in_session);
    memcard_browse_new(m, th, slot, bw, bh);
    ImGui::EndDisabled();

    // The 15 blocks, across the card.
    y = ap.y + art_h + px(18.0f);
    {
        const float x0 = o.x + pad, span = w - pad * 2.0f, g = px(5.0f);
        const float cell = (span - g * 14.0f) / 15.0f, ch = px(16.0f);
        for (int i = 0; i < 15; ++i) {
            const ImVec2 a(x0 + i * (cell + g), y), b(a.x + cell, y + ch);
            const bool full = (bits >> i) & 1;
            dl->AddRectFilled(a, b, full ? imcol(th.accent, enabled ? 0.9f : 0.4f) : imcol(th.control, 0.8f), px(4.0f));
            dl->AddRect(a, b, imcol(th.border), px(4.0f), 0, px(1.0f));
        }
        y += ch + px(26.0f);
    }

    // The saves.
    shell_text(dl, g_shell_kicker_sm, ImVec2(o.x + pad, y - px(4.0f)), imcol(th.accent), ui_text("On this card"));
    y += px(36.0f);
    dl->AddLine(ImVec2(o.x + pad, y - px(8.0f)), ImVec2(o.x + w - pad, y - px(8.0f)), imcol(th.border, 0.7f), px(1.0f));
    const float body_alpha = enabled ? 1.0f : 0.45f;
    if (!file.valid) {   // a valid card with nothing on it shows 15 free places instead
        const char* note = !has_path ? "Browse for a card file, or make a new one."
                         : !g_shell_cards.exists[slot] ? "Nothing on it yet. Save in the game and it shows here."
                                       : "This file isn't a PlayStation memory card.";
        dl->AddText(ImVec2(o.x + pad, y + px(14.0f)), imcol(th.text_muted, body_alpha), ui_text(note));
    }
    int total = 0, done = 0;
    for (int i = 0; i < map->stop_count; ++i) {
        total += map->stops[i].flag_count;
        done += shell_stop_done(map->stops[i]);
    }
    const char* unit = map->unit[0] ? map->unit : "parts";
    const float row = shell_card_row_height(h), side = std::min(px(40.0f), row - px(12.0f));
    for (size_t i = 0; i < file.saves.size(); ++i) {
        const ShellCardSave& e = file.saves[i];
        const bool ours = shell_save_is_ours(e.name, map->save);
        // A save takes as many places as it has blocks, as on the console.
        const float rh = row * (float)std::clamp(e.blocks, 1u, 15u);
        const ImVec2 ra(o.x + pad - px(8.0f), y), rb(o.x + w - pad + px(8.0f), y + rh - px(6.0f));
        if (ours) {
            dl->AddRectFilled(ra, rb, imcol(th.accent, 0.10f * body_alpha), shell_corner(px(10.0f)));
            dl->AddRect(ra, rb, imcol(th.accent, 0.55f * body_alpha), shell_corner(px(10.0f)), 0, px(1.0f));
        }
        else {
            dl->AddRectFilled(ra, rb, imcol(th.panel_hovered, 0.45f * body_alpha), shell_corner(px(10.0f)));
            dl->AddRect(ra, rb, imcol(th.border, 0.8f * body_alpha), shell_corner(px(10.0f)), 0, px(1.0f));
        }
        const ImVec2 ip(o.x + pad, y + (rh - px(6.0f) - side) * 0.5f);
        const float ty = y + (rh - px(6.0f)) * 0.5f - ImGui::GetTextLineHeight() - px(1.0f);
        shell_card_save_icon(dl, th, e, ip, side);
        const float lx = ip.x + side + px(14.0f);
        float rx = o.x + w - pad;
        char right[64] = "";
        if (ours && total > 0 && game.found && game.slot == slot)
            snprintf(right, sizeof right, "%d %s %d %s", done, ui_text("of"), total, ui_text(unit));
        if (right[0]) {
            const ImVec2 rs = shell_text_size(g_shell_strong, right);
            shell_text(dl, g_shell_strong, ImVec2(rx - rs.x, y + (rh - px(6.0f) - rs.y) * 0.5f), imcol(th.accent, body_alpha), right);
            rx -= rs.x + px(18.0f);
        }
        shell_text(dl, g_shell_strong, ImVec2(lx, ty), imcol(th.text, body_alpha),
                   shell_fit_text(e.title.c_str(), rx - lx).c_str());
        char meta[96];
        snprintf(meta, sizeof meta, "%u %s  \xC2\xB7  %s", e.blocks, ui_text(e.blocks == 1 ? "block" : "blocks"), e.name.c_str());
        dl->AddText(ImVec2(lx, ty + ImGui::GetTextLineHeight() + px(4.0f)), imcol(th.text_muted, body_alpha), shell_fit_text(meta, rx - lx).c_str());
        y += rh;
    }
    // The free blocks, faint, so the card reads as 15 places like the console shows it.
    for (int i = file.valid ? used : 15; i < 15; ++i) {   // none when there is no card to show
        const ImVec2 ra(o.x + pad - px(8.0f), y), rb(o.x + w - pad + px(8.0f), y + row - px(6.0f));
        dl->AddRect(ra, rb, imcol(th.border, 0.3f * body_alpha), shell_corner(px(10.0f)), 0, px(1.0f));
        const float ty = y + (row - px(6.0f) - ImGui::GetTextLineHeight()) * 0.5f;
        dl->AddText(ImVec2(o.x + pad + side + px(14.0f), ty), imcol(th.text_muted, 0.45f * body_alpha), ui_text("Free"));
        y += row;
    }
    ImGui::PopID();
}

void shell_draw_cards_page(LauncherModel* m, const LauncherTheme& th) {
    shell_cards_poll(m);
    const ImVec2 title_at = ImGui::GetCursorScreenPos();
    const float avail_w = ImGui::GetContentRegionAvail().x;
    shell_page_title(th, ui_text("Where the game keeps your progress"), ui_text("Memory Cards"));
    const ImVec2 after_title = ImGui::GetCursorScreenPos();
    // The card manager (copy, delete, import), level with the title.
    if (card_manager_ui::available(m)) {
        const char* label = ui_text("Copy and delete saves");
        const float bw = ImGui::CalcTextSize(label).x + px(36.0f), bh = px(36.0f);
        ImGui::SetCursorScreenPos(ImVec2(title_at.x + avail_w - bw, after_title.y - px(10.0f) - bh - px(8.0f)));
        ImGui::BeginDisabled(m->in_session);
        if (ImGui::Button(label, ImVec2(bw, bh))) card_manager_ui::start(m);
        ImGui::EndDisabled();
        if (m->in_session && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("%s", ui_text("Close the game before editing memory cards."));
        ImGui::SetCursorScreenPos(after_title);
    }
    const SystemProfile* prof = (const SystemProfile*)m->profile;
    const int slots = launcher_model_memcard_slot_count(
        m, (prof->save.slots > 0 && prof->save.slots <= 2) ? prof->save.slots : 2);
    const float gap = px(24.0f);
    const ImVec2 o = ImGui::GetCursorScreenPos();
    const bool psx = prof->id && !std::strcmp(prof->id, "psx");
    const float folder_h = psx ? psx_cards_row_height(m) : 0.0f;
    const float avail_h = ImGui::GetContentRegionAvail().y - px(4.0f) - folder_h;
    const bool side_by_side = slots == 2 && avail_w >= px(440.0f) * 2.0f + gap;
    const float cw = side_by_side ? (avail_w - gap) * 0.5f : avail_w;
    float need = 0.0f;
    for (int slot = 0; slot < slots; ++slot)
        need = std::max(need, shell_card_column_height(g_shell_cards.file[slot]));
    float y = o.y;
    for (int slot = 0; slot < slots; ++slot) {
        const float x = side_by_side ? o.x + slot * (cw + gap) : o.x;
        const float h = side_by_side ? std::max(need, avail_h)
                                     : shell_card_column_height(g_shell_cards.file[slot]);
        shell_draw_card_column(m, th, slot, ImVec2(x, y), cw, h);
        if (!side_by_side) y += h + gap;
        else if (slot == slots - 1) y += h;
    }
    ImGui::SetCursorScreenPos(o);
    ImGui::Dummy(ImVec2(avail_w, y - o.y));
    if (folder_h > 0.0f) {
        ImGui::Dummy(ImVec2(0.0f, px(4.0f)));
        begin_container("cards_folder", ImVec2(std::min(avail_w, px(860.0f)), 0), ImGuiChildFlags_AutoResizeY);
        draw_psx_cards_row(m);
        end_container();
    }
}

// ---- the finds page ([finds]) ---------------------------------------------------
// What sits unused on the game's disc, in up to six lists: models to turn
// on a stage, moves on models the game does use, whole levels, pictures, sounds to play, and notes on finds with nothing to
// show. All but the notes are read from the disc the player chose when the page is first
// opened, and kept only in memory: nothing is copied or written.
// The first three are LAUNCHER_FIND_MODEL, _MOVE and _PLACE.
enum { SHELL_FINDS_MODELS, SHELL_FINDS_MOVES, SHELL_FINDS_PLACES, SHELL_FINDS_PICTURES, SHELL_FINDS_SOUNDS, SHELL_FINDS_NOTES, SHELL_FINDS_LISTS };
struct ShellFindClip {
    ui_sound::Engine::Clip samples;   // null: couldn't be read
    int sides = 1, rate = 1;
    float seconds = 0.0f;
    std::vector<float> shape;         // how loud, start to end, 0..1
    std::vector<ShellFindClip> pads;  // a kit's sounds; it has none itself
    int pad = 0;                      // the one on the stage
    int track = 0;                    // a CD audio track, read when it is first looked at
    bool tried = false;               // ...and it was
    const ShellFindClip& on_stage() const { return pads.empty() ? *this : pads[pad]; }
    bool found() const { return on_stage().samples || track; }
};
struct ShellFind {
    PsxModel* actor = nullptr;
    bool shared = false;   // an earlier find's, from the same file
    LauncherTexture thumb{};
};
struct ShellFinds {
    std::string disc;   // what they were read from; empty = none
    ShellFind model[LAUNCHER_FINDS];
    int open[LAUNCHER_FIND_LISTS] = {}, loaded[LAUNCHER_FIND_LISTS] = {};   // the models', the moves' and the places'
    LauncherTexture stage{};
    std::vector<uint8_t> pixels;
    double drawn_at = -1.0;   // when the stage was last redrawn
    float pose = 0.0f;        // poses since the first
    float worn = 0.0f;        // seconds of turning through its textures
    float yaw = 0.0f, pitch = 0.0f, zoom = 1.0f, rise = 0.0f, aside = 0.0f, ahead = 0.0f;
    bool spin = true, play = true, console = false;
    int list = SHELL_FINDS_MODELS;
    ShellFindClip clip[LAUNCHER_FIND_SOUNDS];
    int clip_open = 0, clip_playing = -1, clips = 0, note_open = 0;
    LauncherTexture picture[LAUNCHER_FIND_PICTURES];
    int picture_open = 0, pictures = 0;
    std::vector<std::string> page[LAUNCHER_FIND_NOTES];   // the lines of a text file; empty: none, or couldn't be read
    int seen = 0;             // the last frame the page was drawn in
    bool silent = false;      // no sound device
};
ShellFinds g_shell_finds;

constexpr float kShellFindPitch = 0.12f;       // from a little above
constexpr float kShellFindPitchFlat = 1.3f, kShellFindYawFlat = 3.1416f;   // the way a level's camera sees the ground
constexpr float kShellFindPitchPlace = 0.85f;   // a whole level: over the walls, into the rooms
constexpr float kShellFindPosesPerSecond = 15.0f;
constexpr float kShellFindLookSeconds = 1.8f;  // with each texture of a sign that changes
constexpr int kShellFindBars = 96;             // in a sound's picture

// A sign or a puddle, lying on the ground: looked at from above.
bool shell_find_flat(PsxModel* actor, const LauncherFind& e) { return actor && psx_model_aspect(actor, e.first, e.last, e.in_place) > 8.0f; }

void shell_finds_face_front(ShellFinds& f, bool flat = false, bool place = false) {
    f.yaw = flat ? kShellFindYawFlat : -0.45f;
    f.pitch = place ? kShellFindPitchPlace : flat ? kShellFindPitchFlat : kShellFindPitch;
    f.zoom = 1.0f;
    f.rise = f.aside = f.ahead = 0.0f;
}

void shell_finds_hush() {
    ShellFinds& f = g_shell_finds;
    if (f.clip_playing >= 0) ui_sound::engine().stop_clip();
    f.clip_playing = -1;
}

// Every frame, whatever page is up: a sound doesn't outlive a look at its page.
void shell_finds_tick() {
    if (g_shell_finds.clip_playing >= 0 && ImGui::GetFrameCount() > g_shell_finds.seen + 1) shell_finds_hush();
}

ShellFindClip shell_find_clip(PsxXaSound& s);

// A CD track is a whole song, about 20 MB: read when it comes on the stage,
// and only the last one is kept.
void shell_finds_fetch(int i) {
    ShellFinds& f = g_shell_finds;
    ShellFindClip& c = f.clip[i];
    if (!c.track || c.samples || c.tried) return;
    for (ShellFindClip& other : f.clip)
        if (other.track) { other.samples.reset(); other.tried = false; }
    c.tried = true;
    PsxDisc* d = psx_disc_open(f.disc.c_str());
    PsxXaSound s;
    if (d && psx_cdda_read(d, c.track, &s)) {
        const int track = c.track;
        c = shell_find_clip(s);
        c.track = track;
        c.tried = true;
    }
    psx_disc_close(d);
}

void shell_finds_play(int i, double at = 0.0) {
    ShellFinds& f = g_shell_finds;
    shell_finds_fetch(i);
    const ShellFindClip& c = f.clip[i].on_stage();
    if (!c.samples) return;
    f.silent = !ui_sound::engine().play_clip(c.samples, c.sides, c.rate, at);
    f.clip_playing = f.silent ? -1 : i;
}

void shell_finds_release() {
    ShellFinds& f = g_shell_finds;
    shell_finds_hush();
    for (ShellFindClip& c : f.clip) c = ShellFindClip();
    f.clips = 0;
    for (ShellFind& s : f.model) {
        if (!s.shared) psx_model_free(s.actor);
        launcher_texture_free(&s.thumb);
        s = ShellFind();
    }
    for (LauncherTexture& t : f.picture) launcher_texture_free(&t);
    f.pictures = 0;
    for (std::vector<std::string>& p : f.page) p.clear();
    launcher_texture_free(&f.stage);
    f.disc.clear();
    std::fill(std::begin(f.loaded), std::end(f.loaded), 0);
    f.drawn_at = -1.0;
}

// Takes over a sound read off the disc, and frees it.
ShellFindClip shell_find_clip(PsxXaSound& s) {
    ShellFindClip c;
    c.samples = std::make_shared<const std::vector<int16_t>>(s.samples, s.samples + (size_t)s.frames * s.channels);
    c.sides = s.channels;
    c.rate = s.rate;
    c.seconds = (float)s.frames / (float)s.rate;
    c.shape.assign(kShellFindBars, 0.0f);
    const size_t count = c.samples->size();
    for (int b = 0; b < kShellFindBars; ++b) {
        const size_t from = count * b / kShellFindBars, to = count * (b + 1) / kShellFindBars;
        double sum = 0.0;
        for (size_t k = from; k < to; ++k) sum += (double)(*c.samples)[k] * (*c.samples)[k];
        c.shape[b] = to > from ? (float)(std::sqrt(sum / (double)(to - from)) / 32768.0) : 0.0f;
    }
    const float most = *std::max_element(c.shape.begin(), c.shape.end());
    for (float& v : c.shape) v = most > 0.0f ? v / most : 0.0f;
    psx_xa_free(&s);
    return c;
}

// A kit line with the name of the one before it adds its sounds to that one, and
// so does a line of speech out of a long file.
bool shell_find_goes_on(const LauncherFinds* finds, int i) {
    const LauncherFindSound* s = finds->sound;
    return i > 0 && s[i].kind == s[i - 1].kind && (s[i].kind == LAUNCHER_FIND_KIT || (s[i].sectors && s[i - 1].sectors)) &&
           strcmp(s[i].name, s[i - 1].name) == 0;
}

// Where a tune's bank is: in the tune's own file, or in the ones named after it.
const char* shell_find_bank(const LauncherFindSound& e) {
    const char* plus = e.kind == LAUNCHER_FIND_TUNE ? strchr(e.file, '+') : nullptr;
    return plus ? plus + 1 : e.file;
}

// Part of a file on the disc, or all of it for a size of 0. Empty when it isn't there.
std::vector<uint8_t> shell_find_file(PsxDisc* d, const char* name, unsigned offset, unsigned size) {
    if (const char* plus = size ? nullptr : strchr(name, '+')) {   // two files, one after the other
        std::vector<uint8_t> both = shell_find_file(d, std::string(name, plus).c_str(), 0, 0);
        const std::vector<uint8_t> second = shell_find_file(d, plus + 1, 0, 0);
        if (both.empty() || second.empty()) return {};
        both.insert(both.end(), second.begin(), second.end());
        return both;
    }
    uint32_t lba = 0, whole = 0;
    if (!size && (!psx_disc_find_file(d, name, &lba, &whole) || whole > 16u * 1024 * 1024)) return {};
    std::vector<uint8_t> file(size ? size : whole);
    if (psx_disc_read_file(d, name, offset, file.data(), file.size()) != file.size()) file.clear();
    return file;
}

// A text file's lines. A gap or a tab that lined words up in the file's own
// lettering is two spaces; what isn't plain text is left out.
std::vector<std::string> shell_find_lines(const std::vector<uint8_t>& file) {
    std::vector<std::string> lines(1);
    for (uint8_t c : file) {
        std::string& l = lines.back();
        if (c == '\n') { lines.emplace_back(); continue; }
        if (c == '\t') l += "  ";
        else if (c >= 32 && c < 127) l += (char)c;
        while (l.size() > 2 && l.compare(l.size() - 3, 3, "   ") == 0) l.pop_back();
    }
    for (std::string& l : lines) l.erase(l.find_last_not_of(' ') + 1);
    while (!lines.empty() && lines.back().empty()) lines.pop_back();
    return lines;
}

void shell_finds_poll(LauncherModel* m) {
    ShellFinds& f = g_shell_finds;
    const std::string disc = shell_disc_needed(m) ? std::string() : std::string(m->rom_full);
    if (disc == f.disc) return;
    shell_finds_release();
    f.disc = disc;
    f.pose = 0.0f;
    f.spin = f.play = !ui_motion::reduced();
    shell_finds_face_front(f);
    PsxDisc* d = disc.empty() ? nullptr : psx_disc_open(disc.c_str());
    if (!d) return;
    const LauncherFinds* finds = launcher_theme_game_finds();
    for (int i = 0; i < finds->count; ++i) {
        const LauncherFind& e = finds->model[i];
        ShellFind& s = f.model[i];
        for (int k = 0; k < i && !s.actor; ++k)   // one model can have many moves
            if (finds->model[k].offset == e.offset && finds->model[k].size == e.size && finds->model[k].item == e.item &&
                finds->model[k].part_first == e.part_first && finds->model[k].part_last == e.part_last && finds->model[k].in_row == e.in_row &&
                strcmp(finds->model[k].file, e.file) == 0) s.actor = f.model[k].actor;
        s.shared = s.actor != nullptr;
        if (!s.actor) {
            const std::vector<uint8_t> file = shell_find_file(d, e.file, e.offset, e.size);
            if (file.empty()) continue;
            s.actor = psx_model_parse_parts(file.data(), file.size(), e.item, e.part_first, e.part_last, e.in_row);
        }
        if (!s.actor) continue;
        ++f.loaded[e.list];
        const int side = 192;   // sharp at twice the size it is shown
        PsxModelView v{};
        v.first = v.from = v.to = e.first;
        v.last = e.last;
        v.in_place = e.in_place;
        if (e.small) {   // one pose in mid-move, as large as the tile lets it be
            v.first = v.last = v.from = v.to = (e.first + e.last) / 2;
            v.pitch = 0.3f;
        }
        const bool flat = shell_find_flat(s.actor, e);
        v.yaw = flat ? kShellFindYawFlat : -0.45f;
        if (flat) v.pitch = kShellFindPitchFlat;
        if (psx_model_is_place(s.actor)) v.pitch = kShellFindPitchPlace;
        v.zoom = 1.0f;
        v.texture = e.texture_last + 1;
        std::vector<uint8_t> rgba((size_t)side * side * 4u);
        if (psx_model_render(s.actor, &v, rgba.data(), side, side)) s.thumb = launcher_texture_from_rgba(rgba.data(), side, side);
    }
    for (int i = 0; i < finds->sounds; ++i) {
        const LauncherFindSound& e = finds->sound[i];
        int into = i;
        while (shell_find_goes_on(finds, into)) --into;
        ShellFindClip& c = f.clip[into];
        const bool begun = c.on_stage().samples != nullptr;
        PsxXaSound s;
        if (e.kind == LAUNCHER_FIND_CHANNEL) {
            if (e.sectors) {
                const bool many = into < i || (i + 1 < finds->sounds && shell_find_goes_on(finds, i + 1));
                if (!psx_xa_read_sectors(d, e.file, e.channel, e.from, e.sectors, &s)) continue;
                if (many) c.pads.push_back(shell_find_clip(s));
                else c = shell_find_clip(s);
            } else if (psx_xa_read(d, e.file, e.channel, &s)) c = shell_find_clip(s);
        } else if (e.kind == LAUNCHER_FIND_TRACK) {
            if (const uint32_t sectors = psx_disc_audio_sectors(d, e.channel)) {
                c.track = e.channel;
                c.seconds = (float)sectors / 75.0f;
                c.shape.assign(kShellFindBars, 0.0f);
            }
        } else if (e.kind == LAUNCHER_FIND_SAMPLE) {
            const std::vector<uint8_t> file = shell_find_file(d, e.file, 0, 0);
            if (!file.empty() && psx_bzz_sound(file.data(), file.size(), e.channel, &s)) c = shell_find_clip(s);
        } else if (PsxVab* bank = psx_vab_open(d, shell_find_bank(e), e.vh, e.vb)) {
            if (e.kind == LAUNCHER_FIND_TUNE) {
                const std::string tune(e.file, strcspn(e.file, "+"));
                if (psx_vab_tune(bank, d, tune.c_str(), e.seq, (unsigned)e.only, e.tempo, &s)) c = shell_find_clip(s);
            } else {
                for (int k = 0; k < psx_vab_sounds(bank); ++k)
                    if ((!e.only || (k < 64 && (e.only >> k & 1))) && psx_vab_sound(bank, k, &s)) c.pads.push_back(shell_find_clip(s));
            }
            psx_vab_free(bank);
        }
        if (begun || !c.found()) continue;
        ++f.clips;
    }
    if (f.clips && !f.clip[f.clip_open].found())
        for (int i = finds->sounds - 1; i >= 0; --i)
            if (f.clip[i].found()) f.clip_open = i;
    for (int i = 0; i < finds->pictures; ++i) {
        const LauncherFindPicture& e = finds->picture[i];
        const std::vector<uint8_t> file = shell_find_file(d, e.file, e.offset, e.size);
        std::vector<uint8_t> rgba((size_t)e.w * (size_t)e.h * 4u);
        if (file.empty() || !(e.parts[0] ? psx_bzz_screen(file.data(), file.size(), e.parts, e.w, e.h, rgba.data())
                                         : psx_bs_decode(file.data(), file.size(), e.w, e.h, rgba.data()))) continue;
        f.picture[i] = launcher_texture_from_rgba(rgba.data(), e.w, e.h);
        if (f.picture[i].id) ++f.pictures;
    }
    if (f.pictures && !f.picture[f.picture_open].id)
        for (int i = finds->pictures - 1; i >= 0; --i)
            if (f.picture[i].id) f.picture_open = i;
    for (int i = 0; i < finds->notes; ++i)
        if (finds->note[i].file[0]) {
            const std::vector<uint8_t> file = shell_find_file(d, finds->note[i].file, 0, 0);
            if (file.size() <= 256u * 1024) f.page[i] = shell_find_lines(file);
        }
    psx_disc_close(d);
    for (int list = 0; list < LAUNCHER_FIND_LISTS; ++list)
        for (int i = finds->count - 1; i >= 0; --i)
            if (f.model[i].actor && finds->model[i].list == list) f.open[list] = i;
}

// Shares a picture's bands between up to four threads, this one included. They
// live only as long as the picture takes, so nothing is left running behind
// the page or the game. A thread that can't start leaves its bands to the rest.
void shell_find_share(void (*band)(void* job, int i), void* job, int bands) {
    std::atomic<int> next{0};
    const auto work = [&] { for (int i; (i = next.fetch_add(1)) < bands;) band(job, i); };
    std::thread helper[3];
    const int helpers = std::min({3, (int)std::thread::hardware_concurrency() - 1, bands - 1});
    try {
        for (int i = 0; i < helpers; ++i) helper[i] = std::thread(work);
    } catch (const std::system_error&) {}
    work();
    for (std::thread& t : helper) if (t.joinable()) t.join();
}

// Whether the stage is due a new picture: evenly spaced, at the rate nearest
// 60 a second that doesn't fall short of it. 60 and 120 Hz screens get 60,
// 75 Hz gets 75, 144 Hz 72.
bool shell_find_due(double now, double drawn_at) {
    const float fps = ImGui::GetIO().Framerate;   // the launcher's own, over its last 60 frames
    const int apart = (int)(fps / 58.0f);         // in those; 58, as screens are 59.94 Hz and timing wavers
    return drawn_at < 0.0 || apart < 2 || now - drawn_at >= (apart - 0.5) / fps;
}

// The chosen model in [a, b]: drag turns it, right-drag slides it up and
// down (a place: over the ground), the wheel zooms, a double-click puts it back. With `steps` it goes
// through those poses; first and last are then the ones among them.
void shell_draw_find(const LauncherTheme& th, const LauncherFind& e, PsxModel* actor, ImVec2 a, ImVec2 b,
                     const PsxModelStep* steps = nullptr, int step_count = 0) {
    ShellFinds& f = g_shell_finds;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImGuiIO& io = ImGui::GetIO();
    const float w = b.x - a.x, h = b.y - a.y;
    if (w < 8.0f || h < 8.0f) return;
    const bool flat = shell_find_flat(actor, e), place = psx_model_is_place(actor) != 0;
    ImGui::SetCursorScreenPos(a);
    ImGui::InvisibleButton("##shell_find_stage", ImVec2(w, h), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
#if defined(IMGUI_VERSION_NUM) && IMGUI_VERSION_NUM >= 19140
    ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);   // zooming doesn't scroll the page
#endif
    const bool held = ImGui::IsItemActive(), hov = ImGui::IsItemHovered();
    if (hov || held) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
    if (held && ImGui::IsMouseDown(ImGuiMouseButton_Right) && place) {
        const float across = 2.0f / (std::min(w, h / std::max(0.3f, std::sin(f.pitch))) * f.zoom);   // the ground stays under the pointer, near enough
        f.aside -= io.MouseDelta.x * across;
        f.ahead += io.MouseDelta.y * across / std::max(0.3f, std::sin(f.pitch));
        const float far_out = std::max(1.0f, std::hypot(f.aside, f.ahead));   // not past its edge
        f.aside /= far_out;
        f.ahead /= far_out;
        if (io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f) f.spin = false;
    } else if (held && ImGui::IsMouseDown(ImGuiMouseButton_Right)) {
        f.rise = std::clamp(f.rise + io.MouseDelta.y / (h * 0.5f * f.zoom), -1.0f, 1.0f);
    } else if (held && (io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f)) {
        f.yaw += io.MouseDelta.x / px(110.0f);
        f.pitch = std::clamp(f.pitch + io.MouseDelta.y / px(160.0f), -0.6f, 1.3f);
        f.spin = false;
    }
    if (hov && io.MouseWheel != 0.0f) f.zoom = std::clamp(f.zoom * std::pow(1.12f, io.MouseWheel), 0.6f, place ? 10.0f : 4.0f);
    if (hov && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) shell_finds_face_front(f, flat, place);
    if (f.spin) f.yaw = flat ? kShellFindYawFlat + 0.25f * std::sin((float)ImGui::GetTime() * 0.6f) : f.yaw + io.DeltaTime * 0.55f;   // words stay the right way up
    f.yaw = std::remainder(f.yaw, 6.2831853f);

    PsxModelView v{};
    v.first = e.first;
    v.last = e.last;
    const int poses = steps ? step_count : e.last - e.first + 1;
    const int looks = e.texture_last - e.texture_first + 1;
    if (f.play && poses > 1) f.pose += io.DeltaTime * (psx_model_rate(actor) > 0.0f ? psx_model_rate(actor) : kShellFindPosesPerSecond);
    if (f.play && looks > 1) f.worn = std::fmod(f.worn + io.DeltaTime, looks * kShellFindLookSeconds);
    f.pose = std::fmod(f.pose, (float)poses);   // the last pose runs on into the first
    const int at = std::min((int)f.pose, poses - 1);
    v.from = steps ? steps[at].pose : e.first + at;
    v.to = steps ? steps[(at + 1) % poses].pose : e.first + (at + 1) % poses;
    if (steps) v.skin = steps[at].skin;
    v.blend = f.console ? 0.0f : f.pose - (float)at;   // the console held each pose
    v.yaw = f.yaw;
    v.pitch = f.pitch;
    v.zoom = f.zoom;
    v.rise = f.rise;
    v.aside = f.aside;
    v.ahead = f.ahead;
    v.in_place = e.in_place;
    v.console = f.console;
    if (e.texture_first >= 0) v.texture = 1 + e.texture_first + std::min((int)(f.worn / kShellFindLookSeconds), looks - 1);
    if (f.spin || (f.play && (poses > 1 || looks > 1)) || held) ui_motion::mark_busy();

    // A pool of light on the ground under it.
    float ground[4];
    psx_model_floor(actor, &v, w, h, ground);
    const float grx = std::min(ground[2] * 1.25f, w * 0.48f), gry = std::min(std::max(ground[3] * 1.25f, px(5.0f)), h * 0.48f);
    const ImVec2 gc(a.x + ground[0], a.y + ground[1]);
    dl->PushClipRect(a, b, true);
    for (int i = place ? 0 : 7; i >= 1; --i) {   // a place is its own ground
        const float k = 0.35f + 0.65f * i / 7.0f;
        dl->AddEllipseFilled(gc, ImVec2(grx * k, gry * k), imcol(th.accent2, 0.035f), 0.0f, 48);
    }
    if (!place) dl->AddEllipseFilled(gc, ImVec2(grx * 0.55f, gry * 0.55f), IM_COL32(0, 0, 0, 70), 0.0f, 40);
    if (!place) dl->AddEllipse(gc, ImVec2(grx, gry), imcol(th.accent2, 0.30f), 0.0f, 64, px(1.2f));

    // At no more than about a 900-pixel-high picture; a bigger window stretches that.
    const double now = ImGui::GetTime();
    if (shell_find_due(now, f.drawn_at)) {
        const float density = std::max(1.0f, io.DisplayFramebufferScale.y);
        const float most = std::min(1.0f, std::sqrt(900000.0f / (w * h * density * density)));
        const int tw = std::max(1, (int)(w * density * most)), tall = std::max(1, (int)(h * density * most));
        f.pixels.resize((size_t)tw * (size_t)tall * 4u);
        if (psx_model_render_shared(actor, &v, f.pixels.data(), tw, tall, shell_find_share)) launcher_texture_update(&f.stage, f.pixels.data(), tw, tall);
        f.drawn_at = now;
    }
    if (f.stage.id) dl->AddImage(tid(f.stage), a, b);
    dl->PopClipRect();
}

// One of the list's buttons, with its card and highlight.
struct ShellFindSpot {
    ImVec2 a, b;
    bool hovered, pressed;
};
// A `bare` one draws nothing: a picture covers it (shell_find_photo).
ShellFindSpot shell_find_button(const LauncherTheme& th, int id, bool on, ImVec2 a, ImVec2 b, bool bare = false) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImGui::SetCursorScreenPos(a);
    ImGui::PushID(3000 + id);
    const bool pressed = ImGui::InvisibleButton("##shell_find", ImVec2(b.x - a.x, b.y - a.y), ImGuiButtonFlags_EnableNav);
    const bool hov = ImGui::IsItemHovered();
    const float lift = ui_motion::fade(ImGui::GetItemID(), hov || ImGui::IsItemFocused());
    ImGui::PopID();
    if (bare) return {a, b, hov, pressed};
    shell_card_rect(dl, th, a, b);
    if (on) dl->AddRectFilled(a, b, imcol(th.accent, 0.14f), shell_corner(px(14.0f)));
    if (on || lift > 0.0f) dl->AddRect(a, b, imcol(on ? th.accent : th.accent2, on ? 1.0f : 0.6f * lift), shell_corner(px(14.0f)), 0, px(1.5f));
    return {a, b, hov, pressed};
}

// A picture to choose, in [a, b] with no card around it: only the open one, and
// the one pointed at, has an outline.
void shell_find_photo(ImDrawList* dl, const LauncherTheme& th, const LauncherTexture& t, bool on, bool hovered, ImVec2 a, ImVec2 b,
                      ImVec2 uv0 = ImVec2(0, 0), ImVec2 uv1 = ImVec2(1, 1), ImU32 tint = IM_COL32_WHITE) {
    const float r = shell_picture_corner(px(6.0f));
    if (t.id) dl->AddImageRounded(tid(t), a, b, uv0, uv1, tint, r);
    else dl->AddRectFilled(a, b, imcol(th.panel, 0.82f), r);
    if (on || hovered) dl->AddRect(a, b, imcol(on ? th.accent : th.accent2, on ? 1.0f : 0.7f), r, 0, px(on ? 2.5f : 1.5f));
}

// Puts model `i` on the stage.
void shell_find_show(int i) {
    ShellFinds& f = g_shell_finds;
    const LauncherFind& e = launcher_theme_game_finds()->model[i];
    int& open = f.open[e.list];
    if (open == i) return;
    open = i;
    f.pose = f.worn = 0.0f;
    f.drawn_at = -1.0;
    shell_finds_face_front(f, shell_find_flat(f.model[i].actor, e), psx_model_is_place(f.model[i].actor));
}

std::string shell_find_time(float seconds) {
    char t[24];
    const int s = (int)(seconds + 0.5f);
    snprintf(t, sizeof t, "%d:%02d", s / 60, s % 60);
    return t;
}

// The words under a list.
void shell_finds_words(const LauncherTheme& th, const char* words, ImVec2 at, float w, float bottom) {
    const float line = ImGui::GetTextLineHeight();
    for (const std::string& t : shell_wrap_text(words, w, std::max(1, (int)((bottom - at.y) / line)))) {
        ImGui::GetWindowDrawList()->AddText(at, imcol(th.text_muted), t.c_str());
        at.y += line;
    }
}

// The theme's picture frame, if it has one. The launcher draws pictures without
// mipmaps, so halved copies are kept and the closest one is used: a finely
// carved frame stays clean at any size.
struct ShellFindFrame {
    bool loaded = false;
    int count = 0;
    LauncherTexture size[4]{};
    float side = 0.0f;   // how wide its sides are on this page, in pixels
};
ShellFindFrame g_shell_find_frame;

bool shell_find_framed() {
    ShellFindFrame& f = g_shell_find_frame;
    if (f.loaded) return f.count > 0;
    f.loaded = true;
    const LauncherFinds* finds = launcher_theme_game_finds();
    if (!finds->frame[0]) return false;
    int w = 0, h = 0;
    unsigned char* file = launcher_image_load_rgba(shell_asset(finds->frame).c_str(), &w, &h);
    if (!file) return false;
    std::vector<uint8_t> at(file, file + (size_t)w * (size_t)h * 4u);
    launcher_image_free(file);
    if (std::min(w, h) < finds->frame_corner * 2 + 1) return false;   // no side left between the corners
    while (f.count < 4 && w > 1 && h > 1) {
        f.size[f.count] = launcher_texture_from_rgba(at.data(), w, h);
        if (!f.size[f.count].id) break;
        ++f.count;
        const int hw = w / 2, hh = h / 2;
        std::vector<uint8_t> half((size_t)hw * (size_t)hh * 4u);
        for (int y = 0; y < hh; ++y) {
            for (int x = 0; x < hw; ++x) {
                int c[4] = {0, 0, 0, 0};   // colours count by how solid they are
                for (int k = 0; k < 4; ++k) {
                    const uint8_t* p = &at[((size_t)(y * 2 + k / 2) * w + (size_t)(x * 2 + k % 2)) * 4u];
                    for (int j = 0; j < 3; ++j) c[j] += p[j] * p[3];
                    c[3] += p[3];
                }
                uint8_t* q = &half[((size_t)y * hw + x) * 4u];
                for (int j = 0; j < 3; ++j) q[j] = c[3] ? (uint8_t)(c[j] / c[3]) : at[((size_t)y * 2 * w + (size_t)x * 2) * 4u + j];
                q[3] = (uint8_t)(c[3] / 4);
            }
        }
        at.swap(half);
        w = hw;
        h = hh;
    }
    return f.count > 0;
}

// Where the stage goes beside the list; a frame's sides sit just outside it.
std::pair<ImVec2, ImVec2> shell_find_box(ImVec2 o, float w, float h, float list_w, float gap) {
    if (!shell_find_framed()) return {ImVec2(o.x + list_w + gap, o.y + px(6.0f)), ImVec2(o.x + w - px(6.0f), o.y + h - px(6.0f))};
    // As wide as the theme says, but slimmer around a small stage: what's on
    // show needs the room, and the corners have to clear each other.
    const LauncherFinds* finds = launcher_theme_game_finds();
    const float out_w = w - list_w - gap * 0.5f, corners = (float)finds->frame_corner / (float)finds->frame_side;
    const float side = std::floor(std::min({px((float)finds->frame_shown), h * 0.06f, std::min(out_w, h) / (corners * 2.4f)}));
    g_shell_find_frame.side = side;
    return {ImVec2(o.x + list_w + gap * 0.5f + side, o.y + side), ImVec2(o.x + w - side, o.y + h - side)};
}

// The frame around [a, b]: corners as they are, and between them one stretch
// of side over and over, every other one mirrored so the joins don't show.
void shell_find_frame(ImDrawList* dl, ImVec2 a, ImVec2 b) {
    const ShellFindFrame& f = g_shell_find_frame;
    const LauncherFinds* finds = launcher_theme_game_finds();
    const float side = f.side, scale = side / (float)finds->frame_side;
    const float dense = scale * std::max(1.0f, ImGui::GetIO().DisplayFramebufferScale.y);
    int use = 0;
    while (use + 1 < f.count && 1.0f / (float)(2 << use) >= dense * 0.99f) ++use;
    const ImTextureID t = tid(f.size[use]);
    const float iw = (float)f.size[0].w, ih = (float)f.size[0].h, cut = (float)finds->frame_corner;
    const ImVec2 A(std::floor(a.x - side), std::floor(a.y - side)), B(std::ceil(b.x + side), std::ceil(b.y + side));
    const float c = std::round(cut * scale);
    const float u = cut / iw, v = cut / ih;

    // Its shadow on what it holds.
    for (int i = 0; i < 6; ++i) {
        const float d = px(1.5f) * (float)i;
        dl->AddRect(ImVec2(a.x + d, a.y + d), ImVec2(b.x - d, b.y - d), IM_COL32(0, 0, 0, 90 - i * 15), 0.0f, 0, px(1.6f));
    }
    const auto run = [&](float length, float piece, auto&& put) {
        int n = std::max(1, (int)std::lround(length / piece));
        n += n % 2 == 0;   // odd, so the last one meets its corner the right way round
        for (int i = 0; i < n; ++i) put(std::round(length * i / n), std::round(length * (i + 1) / n), i % 2 != 0);
    };
    run(B.x - A.x - c * 2.0f, (iw - cut * 2.0f) * scale, [&](float from, float to, bool turned) {
        const float u0 = turned ? 1.0f - u : u, u1 = turned ? u : 1.0f - u, x0 = A.x + c + from, x1 = A.x + c + to;
        dl->AddImage(t, ImVec2(x0, A.y), ImVec2(x1, A.y + c), ImVec2(u0, 0.0f), ImVec2(u1, v));
        dl->AddImage(t, ImVec2(x0, B.y - c), ImVec2(x1, B.y), ImVec2(u0, 1.0f - v), ImVec2(u1, 1.0f));
    });
    run(B.y - A.y - c * 2.0f, (ih - cut * 2.0f) * scale, [&](float from, float to, bool turned) {
        const float v0 = turned ? 1.0f - v : v, v1 = turned ? v : 1.0f - v, y0 = A.y + c + from, y1 = A.y + c + to;
        dl->AddImage(t, ImVec2(A.x, y0), ImVec2(A.x + c, y1), ImVec2(0.0f, v0), ImVec2(u, v1));
        dl->AddImage(t, ImVec2(B.x - c, y0), ImVec2(B.x, y1), ImVec2(1.0f - u, v0), ImVec2(1.0f, v1));
    });
    dl->AddImage(t, A, ImVec2(A.x + c, A.y + c), ImVec2(0.0f, 0.0f), ImVec2(u, v));
    dl->AddImage(t, ImVec2(B.x - c, A.y), ImVec2(B.x, A.y + c), ImVec2(1.0f - u, 0.0f), ImVec2(1.0f, v));
    dl->AddImage(t, ImVec2(A.x, B.y - c), ImVec2(A.x + c, B.y), ImVec2(0.0f, 1.0f - v), ImVec2(u, 1.0f));
    dl->AddImage(t, ImVec2(B.x - c, B.y - c), B, ImVec2(1.0f - u, 1.0f - v), ImVec2(1.0f, 1.0f));
}

// Where the picture of a movie, a view or a find goes in [a, b]: as a TV showed it.
std::pair<ImVec2, ImVec2> shell_find_screen(ImVec2 a, ImVec2 b) {
    const float tall = std::max(px(8.0f), std::min(b.y - a.y, (b.x - a.x) * 0.75f)), wide = tall * 4.0f / 3.0f;
    const ImVec2 at((a.x + b.x - wide) * 0.5f, (a.y + b.y - tall) * 0.5f);
    return {at, ImVec2(at.x + wide, at.y + tall)};
}

// Whether a picture is wide enough for the words and controls around it to keep
// to its edges; around a smaller one they take the whole stage.
bool shell_find_wide(ImVec2 a, ImVec2 b) { return b.x - a.x >= px(420.0f); }

// How far in a stage's name starts, to stand over the left edge of the picture
// below it. `under` is what is kept free below that picture.
float shell_find_indent(ImVec2 sa, ImVec2 sb, float pad, const char* name, const char* about, float under) {
    const float head = pad - px(6.0f) + shell_text_size(g_shell_display, name).y * 0.6f + px(2.0f) + ImGui::GetTextLineHeight() + px(12.0f);
    const auto [a, b] = shell_find_screen(ImVec2(sa.x + pad, sa.y + head), ImVec2(sb.x - pad, sb.y - pad - under));
    return shell_find_wide(a, b) && ImGui::CalcTextSize(about).x <= b.x - a.x ? a.x - sa.x - pad : 0.0f;
}

// A stage's frame, with its name and up to three lines along the top, `in` from
// the padding on both sides; returns where what it shows can start.
float shell_find_stage(const LauncherTheme& th, ImVec2 sa, ImVec2 sb, float pad, const char* name, const char* about, float in = 0.0f) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const bool framed = shell_find_framed();
    // Under a frame it is square, and runs in below the sides.
    const float tuck = framed ? g_shell_find_frame.side * 0.5f : 0.0f;
    dl->AddRectFilled(ImVec2(sa.x - tuck, sa.y - tuck), ImVec2(sb.x + tuck, sb.y + tuck), imcol(th.background, 0.78f), framed ? 0.0f : shell_corner(px(12.0f)));
    {   // light from above, as on a stage
        const float mid = (sa.x + sb.x) * 0.5f, reach = (sb.x - sa.x) * 0.5f;
        const ImU32 lit = imcol(th.accent2, 0.07f), dark = imcol(th.accent2, 0.0f);
        dl->AddRectFilledMultiColor(ImVec2(mid - reach, sa.y), ImVec2(mid, sb.y), dark, lit, dark, dark);
        dl->AddRectFilledMultiColor(ImVec2(mid, sa.y), ImVec2(mid + reach, sb.y), lit, dark, dark, dark);
    }
    if (framed) {
        shell_find_frame(dl, sa, sb);
    } else {
        dl->AddRect(sa, sb, imcol(th.border), shell_corner(px(12.0f)), 0, px(1.0f));
        shell_corners(dl, th, sa, sb);
    }
    const float x = sa.x + pad + in;
    float ty = sa.y + pad - px(6.0f);
    ty += shell_text(dl, g_shell_display, ImVec2(x, ty), imcol(th.text), name, nullptr, 0.6f).y + px(2.0f);
    for (const std::string& t : shell_wrap_text(about, sb.x - sa.x - (pad + in) * 2.0f, 3)) {
        dl->AddText(ImVec2(x, ty), imcol(th.text_muted), t.c_str());
        ty += ImGui::GetTextLineHeight();
    }
    return ty;
}

// Each list draws itself in the page's box and returns the height it took.
// Models, moves or places: three lists, one stage.
float shell_draw_find_models(const LauncherTheme& th, ImVec2 o, float w, float list_w, float gap, float pad, int list) {
    ShellFinds& f = g_shell_finds;
    const LauncherFinds* finds = launcher_theme_game_finds();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float line = ImGui::GetTextLineHeight();
    const char* about = list == LAUNCHER_FIND_MOVE ? finds->moves_about : list == LAUNCHER_FIND_PLACE ? finds->places_about : finds->about;
    const int open = f.open[list];
    // A short window gets shorter rows before the page has to scroll.
    const float words = about[0] ? line * 3.0f + px(8.0f) : 0.0f;
    const float room = ImGui::GetContentRegionAvail().y - px(8.0f);
    int cards = 0, tiles = 0;
    for (int i = 0; i < finds->count; ++i)
        if (f.model[i].actor && finds->model[i].list == list) ++(finds->model[i].small ? tiles : cards);
    const bool many = tiles > 10;   // everything a bit tighter, to stay on one page
    int across = many ? 7 : tiles > 8 ? 5 : 4;
    if (!cards)   // on their own, as large as they all fit
        for (across = 4; across < 8; ++across)
            if ((tiles + across - 1) / across * (list_w / across) <= room - words) break;
    const int tile_rows = (tiles + across - 1) / across;
    const float row_gap = px(many ? 8.0f : 12.0f), tile_gap = px(many ? 6.0f : 8.0f), tile_w = (list_w - tile_gap * (across - 1)) / across;
    const float row_min = std::max(px(many ? 44.0f : 52.0f), line * 2.0f + px(many ? 8.0f : 14.0f));
    const float tile_h = tiles ? std::clamp((room - words - cards * (row_min + row_gap)) / tile_rows - tile_gap, px(many ? 40.0f : 46.0f), std::min(tile_w, px(cards ? 76.0f : 110.0f))) : 0.0f;
    const float tiles_h = tile_rows * (tile_h + tile_gap);
    const float row = std::clamp((room - words - tiles_h) / std::max(cards, 1) - row_gap, row_min, px(96.0f));
    const float h = std::max({px(340.0f), cards * (row + row_gap) + tiles_h + words, room});

    // The list: a card each, then the small ones as tiles.
    float y = o.y;
    int tile = 0;
    for (int i = 0; i < finds->count; ++i) {
        const LauncherFind& e = finds->model[i];
        if (!f.model[i].actor || e.small || e.list != list) continue;
        const ShellFindSpot at = shell_find_button(th, i, open == i, ImVec2(o.x, y), ImVec2(o.x + list_w, y + row));
        if (open == i) shell_nav_note(g_nav_list);
        if (at.pressed) shell_find_show(i);
        const float side = row - px(12.0f);
        const ImVec2 ta(at.a.x + px(8.0f), at.a.y + px(6.0f));
        if (f.model[i].thumb.id) dl->AddImage(tid(f.model[i].thumb), ta, ImVec2(ta.x + side, ta.y + side));
        const float tx = ta.x + side + px(8.0f), lead = row < px(52.0f) ? 0.0f : px(6.0f), ty = at.a.y + (row - line * 2.0f - lead) * 0.5f;
        shell_text(dl, g_shell_bold, ImVec2(tx, ty), imcol(th.text), shell_fit_text(e.name, at.b.x - px(12.0f) - tx).c_str());
        char meta[64];
        snprintf(meta, sizeof meta, "%d %s", psx_model_triangles(f.model[i].actor), ui_text("triangles"));
        dl->AddText(ImVec2(tx, ty + line + lead), imcol(th.text_muted), shell_fit_text(meta, at.b.x - px(12.0f) - tx).c_str());
        y += row + row_gap;
    }
    for (int i = 0; i < finds->count; ++i) {
        const LauncherFind& e = finds->model[i];
        if (!f.model[i].actor || !e.small || e.list != list) continue;
        const ImVec2 a(o.x + (tile % across) * (tile_w + tile_gap), y + (tile / across) * (tile_h + tile_gap));
        const ShellFindSpot at = shell_find_button(th, i, open == i, a, ImVec2(a.x + tile_w, a.y + tile_h));
        if (open == i) shell_nav_note(g_nav_list);
        if (at.pressed) shell_find_show(i);
        if (at.hovered) ImGui::SetTooltip("%s", e.name);
        const float side = std::min(tile_w, tile_h) - px(6.0f);
        const ImVec2 ta((at.a.x + at.b.x - side) * 0.5f, (at.a.y + at.b.y - side) * 0.5f);
        if (f.model[i].thumb.id) dl->AddImage(tid(f.model[i].thumb), ta, ImVec2(ta.x + side, ta.y + side));
        ++tile;
    }
    y += tiles_h;
    if (about[0]) shell_finds_words(th, about, ImVec2(o.x + px(4.0f), y + px(6.0f)), list_w - px(8.0f), o.y + h);

    // The stage: what it is along the top, the switches along the bottom.
    const LauncherFind& e = finds->model[f.open[list]];
    const auto [sa, sb] = shell_find_box(o, w, h, list_w, gap);
    const float ty = shell_find_stage(th, sa, sb, pad, e.name, e.about);
    const float foot = sb.y - pad - px(22.0f);
    if (PsxModel* actor = f.model[f.open[list]].actor)
        shell_draw_find(th, e, actor, ImVec2(sa.x + px(2.0f), ty + px(8.0f)), ImVec2(sb.x - px(2.0f), foot - px(16.0f)));

    ImGui::SetCursorScreenPos(ImVec2(sa.x + pad, foot));
    bool redraw = shell_checkbox(th, ui_text("Turn slowly"), &f.spin);
    if (e.last > e.first || e.texture_last > e.texture_first) {
        ImGui::SameLine(0, px(26.0f));
        redraw |= shell_checkbox(th, ui_text("Animate"), &f.play);
    }
    ImGui::SameLine(0, px(26.0f));
    redraw |= shell_checkbox(th, ui_text("PlayStation look"), &f.console);
    if (redraw) f.drawn_at = -1.0;
    const float after = ImGui::GetItemRectMax().x;
    const char* hint = ui_text("Drag to turn, right-drag to move, scroll to zoom");
    const float hw = ImGui::CalcTextSize(hint).x;
    if (after + px(24.0f) + hw <= sb.x - pad)
        dl->AddText(ImVec2(sb.x - pad - hw, foot + (px(22.0f) - line) * 0.5f), imcol(th.text_muted, 0.8f), hint);
    return h;
}

// Play, or stop.
void shell_find_mark(ImDrawList* dl, ImVec2 c, float r, bool playing, ImU32 col) {
    if (playing) dl->AddRectFilled(ImVec2(c.x - r * 0.75f, c.y - r * 0.75f), ImVec2(c.x + r * 0.75f, c.y + r * 0.75f), col, px(2.0f));
    else dl->AddTriangleFilled(ImVec2(c.x - r * 0.6f, c.y - r), ImVec2(c.x + r, c.y), ImVec2(c.x - r * 0.6f, c.y + r), col);
}

// What was asked for on a sound's stage.
struct ShellFindSoundAsk {
    double from = -1.0;   // play it from here
    int pad = -1;         // play this one of a kit's
    bool stop = false;
};
// A sound's stage: its shape, filling as it plays, `at` seconds in. A press on
// it plays it from there. `about` is its words, `where` the small print.
ShellFindSoundAsk shell_find_sound_stage(const LauncherTheme& th, ImVec2 sa, ImVec2 sb, float pad, const char* name, const char* about,
                                         const char* where, const ShellFindClip& entry, bool playing, double at, bool silent) {
    ShellFindSoundAsk ask;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float line = ImGui::GetTextLineHeight();
    const ShellFindClip& c = entry.on_stage();
    const float top = shell_find_stage(th, sa, sb, pad, name, about[0] ? about : where) + px(16.0f);
    const float button = px(40.0f), foot = sb.y - pad - button;
    const float left = sa.x + pad * 1.5f, right = sb.x - pad * 1.5f;

    // A kit's pads, over the play button. Each press plays one.
    float low = foot;
    if (const int pads = (int)entry.pads.size()) {
        const float pad_gap = px(8.0f), wide = sb.x - sa.x - pad * 2.0f;
        const int in_row = std::clamp((int)((wide + pad_gap) / (px(64.0f) + pad_gap)), 1, 8), pad_rows = (pads + in_row - 1) / in_row;
        const float pad_w = (wide - pad_gap * (in_row - 1)) / in_row;
        const float pad_h = std::clamp((foot - top) * 0.55f / pad_rows - pad_gap, line + px(8.0f), px(58.0f));
        low = foot - px(8.0f) - pad_rows * (pad_h + pad_gap);
        for (int i = 0; i < pads; ++i) {
            const ImVec2 a(sa.x + pad + (i % in_row) * (pad_w + pad_gap), low + (i / in_row) * (pad_h + pad_gap));
            const ShellFindSpot s = shell_find_button(th, 2000 + i, entry.pad == i, a, ImVec2(a.x + pad_w, a.y + pad_h));
            if (!i) shell_nav_note(g_nav_stage);
            const std::string label = std::to_string(i + 1);
            const float lw = shell_text_size(g_shell_bold, label.c_str()).x;
            shell_text(dl, g_shell_bold, ImVec2(a.x + (pad_w - lw) * 0.5f, a.y + (pad_h - line) * 0.5f),
                       imcol(playing && entry.pad == i ? th.accent2 : th.text), label.c_str());
            if (s.pressed) ask.pad = i;
        }
    }

    const float mid = (top + low) * 0.5f;
    const float tall = std::max(px(20.0f), std::min((low - top) * 0.5f - px(12.0f), px(130.0f)));
    ImGui::SetCursorScreenPos(ImVec2(left, mid - tall));
    // For the mouse alone: it plays from where it is pressed. Play, below, is the pad's.
    if (ImGui::InvisibleButton("##shell_find_shape", ImVec2(right - left, tall * 2.0f)))
        ask.from = c.seconds * std::clamp((ImGui::GetIO().MousePos.x - left) / (right - left), 0.0f, 0.99f);
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    const float done = playing && at >= 0.0 ? (float)(at / c.seconds) : 0.0f;
    const float pitch = (right - left) / kShellFindBars;
    for (int b = 0; b < kShellFindBars; ++b) {
        const float x = left + pitch * b, half = std::max(px(1.5f), tall * c.shape[b]);
        const bool past = playing && (b + 0.5f) / kShellFindBars <= done;
        dl->AddRectFilled(ImVec2(x + pitch * 0.18f, mid - half), ImVec2(x + pitch * 0.82f, mid + half),
                          past ? imcol(th.accent2, 0.95f) : imcol(th.text_muted, 0.45f), pitch * 0.3f);
    }
    if (playing) shell_firefly(dl, ImVec2(left + (right - left) * done, mid), th, 1.0f);

    const ShellFindSpot p = shell_find_button(th, LAUNCHER_FINDS + LAUNCHER_FIND_SOUNDS, playing, ImVec2(sa.x + pad, foot), ImVec2(sa.x + pad + px(110.0f), foot + button));
    if (entry.pads.empty()) shell_nav_note(g_nav_stage);
    if (p.pressed) {
        if (playing) ask.stop = true;
        else ask.from = 0.0;
    }
    shell_find_mark(dl, ImVec2(p.a.x + px(26.0f), foot + button * 0.5f), px(7.0f), playing, imcol(th.accent));
    shell_text(dl, g_shell_bold, ImVec2(p.a.x + px(46.0f), foot + (button - line) * 0.5f), imcol(th.text), ui_text(playing ? "Stop" : "Play"));
    const std::string time = silent ? std::string(ui_text("No sound device was found"))
                                      : shell_find_time(playing ? (float)at : 0.0f) + " / " + shell_find_time(c.seconds);
    dl->AddText(ImVec2(p.b.x + px(18.0f), foot + (button - line) * 0.5f), imcol(th.text_muted), time.c_str());
    if (about[0]) {
        const float ww = ImGui::CalcTextSize(where).x;
        if (p.b.x + px(18.0f) + ImGui::CalcTextSize(time.c_str()).x + px(24.0f) + ww <= sb.x - pad)
            dl->AddText(ImVec2(sb.x - pad - ww, foot + (button - line) * 0.5f), imcol(th.text_muted, 0.8f), where);
    }
    return ask;
}

float shell_draw_find_sounds(const LauncherTheme& th, ImVec2 o, float w, float list_w, float gap, float pad) {
    ShellFinds& f = g_shell_finds;
    const LauncherFinds* finds = launcher_theme_game_finds();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float line = ImGui::GetTextLineHeight(), tile_gap = px(6.0f);
    const float words = finds->sounds_about[0] ? line * 3.0f + px(8.0f) : 0.0f;
    const float room = ImGui::GetContentRegionAvail().y - px(8.0f);
    const int across = f.clips > 12 ? 3 : 2, rows = (f.clips + across - 1) / across;
    const float row = std::clamp((room - words) / rows - tile_gap, line * 2.0f + px(3.0f), px(62.0f));
    const float h = std::max({px(340.0f), rows * (row + tile_gap) + words, room});
    double at = f.clip_playing >= 0 ? ui_sound::engine().clip_position() : -1.0;
    if (at < 0.0) f.clip_playing = -1;   // it ran out
    else ui_motion::mark_busy();

    const float tile_w = (list_w - tile_gap * (across - 1)) / across;
    const float mark_x = across > 2 ? px(16.0f) : px(24.0f), text_x = across > 2 ? px(29.0f) : px(44.0f);
    int n = 0;
    for (int i = 0; i < finds->sounds; ++i) {
        ShellFindClip& c = f.clip[i];
        if (!c.found()) continue;
        const ImVec2 a(o.x + (n % across) * (tile_w + tile_gap), o.y + (n / across) * (row + tile_gap));
        const ShellFindSpot s = shell_find_button(th, LAUNCHER_FINDS + i, f.clip_open == i, a, ImVec2(a.x + tile_w, a.y + row));
        if (f.clip_open == i) shell_nav_note(g_nav_list);
        const bool playing = f.clip_playing == i;
        if (s.pressed) {
            f.clip_open = i;
            if (playing) shell_finds_hush();
            else shell_finds_play(i);
        }
        if (s.hovered) ImGui::SetTooltip("%s", finds->sound[i].name);
        shell_find_mark(dl, ImVec2(a.x + mark_x, a.y + row * 0.5f), px(7.0f), playing, imcol(playing || s.hovered ? th.accent2 : th.text_muted));
        const float tx = a.x + text_x, ty = a.y + (row - line * 2.0f - px(2.0f)) * 0.5f;
        shell_text(dl, g_shell_bold, ImVec2(tx, ty), imcol(th.text), shell_fit_text(finds->sound[i].name, s.b.x - px(8.0f) - tx).c_str());
        const std::string meta = c.pads.empty() ? shell_find_time(c.seconds) : std::to_string(c.pads.size()) + " " + ui_text("sounds");
        dl->AddText(ImVec2(tx, ty + line + px(2.0f)), imcol(th.text_muted), shell_fit_text(meta.c_str(), s.b.x - px(6.0f) - tx).c_str());
        ++n;
    }
    if (finds->sounds_about[0])
        shell_finds_words(th, finds->sounds_about, ImVec2(o.x + px(4.0f), o.y + rows * (row + tile_gap) + px(6.0f)), list_w - px(8.0f), o.y + h);

    // The stage.
    const LauncherFindSound& e = finds->sound[f.clip_open];
    shell_finds_fetch(f.clip_open);
    ShellFindClip& entry = f.clip[f.clip_open];
    const auto [sa, sb] = shell_find_box(o, w, h, list_w, gap);
    char where[128];
    if (e.kind == LAUNCHER_FIND_CHANNEL && !e.sectors) snprintf(where, sizeof where, "%s, %s %d", e.file, ui_text("channel"), e.channel);
    else if (e.kind == LAUNCHER_FIND_TRACK) snprintf(where, sizeof where, "%s %d", ui_text("CD track"), e.channel);
    else snprintf(where, sizeof where, "%s", e.file);
    const ShellFindSoundAsk ask = shell_find_sound_stage(th, sa, sb, pad, e.name, e.about, where, entry, f.clip_playing == f.clip_open, at, f.silent);
    if (ask.pad >= 0) entry.pad = ask.pad;
    if (ask.stop) shell_finds_hush();
    else if (ask.pad >= 0) shell_finds_play(f.clip_open);
    else if (ask.from >= 0.0) shell_finds_play(f.clip_open, ask.from);
    return h;
}

float shell_draw_find_pictures(const LauncherTheme& th, ImVec2 o, float w, float list_w, float gap, float pad) {
    ShellFinds& f = g_shell_finds;
    const LauncherFinds* finds = launcher_theme_game_finds();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float line = ImGui::GetTextLineHeight(), tile_gap = px(8.0f);
    const float words = finds->pictures_about[0] ? line * 3.0f + px(8.0f) : 0.0f;
    const float room = ImGui::GetContentRegionAvail().y - px(8.0f);
    const int across = f.pictures > 8 ? 3 : 2, rows = (f.pictures + across - 1) / across;
    const float tile_w = (list_w - tile_gap * (across - 1)) / across;
    const float tile_h = std::clamp((room - words) / rows - tile_gap, px(56.0f), tile_w * 0.75f);
    const float h = std::max({px(340.0f), rows * (tile_h + tile_gap) + words, room});
    int n = 0;
    for (int i = 0; i < finds->pictures; ++i) {
        if (!f.picture[i].id) continue;
        const ImVec2 a(o.x + (n % across) * (tile_w + tile_gap), o.y + (n / across) * (tile_h + tile_gap));
        const ImVec2 b(a.x + tile_w, a.y + tile_h);
        const ShellFindSpot s = shell_find_button(th, 1000 + i, f.picture_open == i, a, b, true);
        if (f.picture_open == i) shell_nav_note(g_nav_list);
        if (s.pressed) f.picture_open = i;
        if (s.hovered) ImGui::SetTooltip("%s", finds->picture[i].name);
        // The middle of it, filling the tile.
        const float show = std::min(1.0f, tile_h / (tile_w * 0.75f));
        shell_find_photo(dl, th, f.picture[i], f.picture_open == i, s.hovered, a, b, ImVec2(0.0f, 0.5f - show * 0.5f),
                         ImVec2(1.0f, 0.5f + show * 0.5f), IM_COL32(255, 255, 255, f.picture_open == i || s.hovered ? 255 : 190));
        ++n;
    }
    if (finds->pictures_about[0])
        shell_finds_words(th, finds->pictures_about, ImVec2(o.x, o.y + rows * (tile_h + tile_gap) + px(6.0f)), list_w - px(8.0f), o.y + h);

    const LauncherFindPicture& e = finds->picture[f.picture_open];
    const auto [sa, sb] = shell_find_box(o, w, h, list_w, gap);
    const float top = shell_find_stage(th, sa, sb, pad, e.name, e.about, shell_find_indent(sa, sb, pad, e.name, e.about, 0.0f)) + px(12.0f);
    const auto [a, b] = shell_find_screen(ImVec2(sa.x + pad, top), ImVec2(sb.x - pad, sb.y - pad));
    dl->AddImageRounded(tid(f.picture[f.picture_open]), a, b, ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, shell_picture_corner(px(6.0f)));
    return h;
}

// A text file, whole, in [a, b]. It scrolls; the two buttons under it do the
// same for a pad.
void shell_draw_find_text(const LauncherTheme& th, const std::vector<std::string>& lines, int id, ImVec2 a, ImVec2 b, float size) {
    const float line = ImGui::GetTextLineHeight(), step = line * size * 1.3f, button = px(36.0f), foot = b.y - button;
    const float tall = foot - px(12.0f) - a.y;
    if (tall < step) return;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddLine(ImVec2(a.x, a.y - px(4.0f)), ImVec2(b.x, a.y - px(4.0f)), imcol(th.border), px(1.0f));
    static float turn = 0.0f;   // how far a button asked for
    float at = 0.0f, most = 0.0f;
    ImGui::SetCursorScreenPos(a);
    ImGui::PushID(id);
    ImGui::BeginChild("##shell_find_text", ImVec2(b.x - a.x, tall), 0, ImGuiWindowFlags_NoNav);
    if (turn != 0.0f) ImGui::SetScrollY(std::clamp(ImGui::GetScrollY() + turn, 0.0f, ImGui::GetScrollMaxY()));
    turn = 0.0f;
    const float wide = std::min(ImGui::GetContentRegionAvail().x - px(8.0f), px(820.0f));
    const ImVec2 from = ImGui::GetCursorScreenPos();
    float y = from.y;
    for (const std::string& l : lines) {
        if (l.empty()) { y += step * 0.6f; continue; }
        for (const std::string& t : shell_wrap_text(l.c_str(), wide / size, 16)) {
            if (ImGui::IsRectVisible(ImVec2(from.x, y), ImVec2(from.x + wide, y + step)))
                shell_text(ImGui::GetWindowDrawList(), nullptr, ImVec2(from.x, y), imcol(th.text), t.c_str(), nullptr, size);
            y += step;
        }
    }
    ImGui::Dummy(ImVec2(wide, y - from.y));
    at = ImGui::GetScrollY();
    most = ImGui::GetScrollMaxY();
    ImGui::EndChild();
    if (most > 0.0f) {
        const float page = std::max(step, tall - step * 2.0f), bw = px(110.0f);
        for (int i = 0; i < 2; ++i) {
            const ImVec2 p(a.x + i * (bw + px(8.0f)), foot);
            const bool more = i ? at < most - 1.0f : at > 1.0f;
            const ShellFindSpot s = shell_find_button(th, 3000 + i, false, p, ImVec2(p.x + bw, p.y + button));
            if (i) shell_nav_note(g_nav_stage);
            if (s.pressed && more) turn = i ? page : -page;
            const char* label = ui_text(i ? "Down" : "Up");
            shell_text(dl, g_shell_bold, ImVec2(p.x + (bw - shell_text_size(g_shell_bold, label).x) * 0.5f, foot + (button - line) * 0.5f),
                       imcol(more ? th.text : th.text_muted, more ? 1.0f : 0.5f), label);
        }
    }
    ImGui::PopID();
}

float shell_draw_find_notes(const LauncherTheme& th, ImVec2 o, float w, float list_w, float gap, float pad) {
    ShellFinds& f = g_shell_finds;
    const LauncherFinds* finds = launcher_theme_game_finds();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float line = ImGui::GetTextLineHeight(), row_gap = px(finds->notes > 8 ? 5.0f : 8.0f);
    const float words = finds->notes_about[0] ? line * 3.0f + px(8.0f) : 0.0f;
    const float room = ImGui::GetContentRegionAvail().y - px(8.0f);
    const float row = std::clamp((room - words) / finds->notes - row_gap, line + px(finds->notes > 8 ? 7.0f : 12.0f), px(58.0f));
    const LauncherFindNote& e = finds->note[f.note_open];
    // The note itself, a size up and no wider than is easy to read.
    const float size = 1.2f, stage_w = w - list_w - gap - px(6.0f);
    const float text_w = std::min(stage_w - pad * 2.0f, px(640.0f));
    const std::vector<std::string> text = shell_wrap_text(e.text, text_w / size, 24);
    const float need = px(f.page[f.note_open].empty() ? 110.0f : 340.0f) + text.size() * line * size * 1.35f;
    const float h = std::max({px(340.0f), finds->notes * (row + row_gap) + words, room, need});
    float y = o.y;
    for (int i = 0; i < finds->notes; ++i) {
        const ShellFindSpot s = shell_find_button(th, LAUNCHER_FINDS + LAUNCHER_FIND_SOUNDS + 1 + i, f.note_open == i, ImVec2(o.x, y), ImVec2(o.x + list_w, y + row));
        if (f.note_open == i) shell_nav_note(g_nav_list);
        if (s.pressed) f.note_open = i;
        shell_text(dl, g_shell_bold, ImVec2(s.a.x + px(18.0f), y + (row - line) * 0.5f), imcol(th.text), shell_fit_text(finds->note[i].title, list_w - px(36.0f)).c_str());
        y += row + row_gap;
    }
    if (finds->notes_about[0]) shell_finds_words(th, finds->notes_about, ImVec2(o.x + px(4.0f), y + px(6.0f)), list_w - px(8.0f), o.y + h);
    // A long list scrolls. The note stays in view beside it, so one picked near
    // the end isn't left above the top of the page.
    const float down = std::max(0.0f, dl->GetClipRectMin().y - o.y);
    const float seen = std::max(dl->GetClipRectMax().y - o.y - down, need);
    const auto [sa, sb] = shell_find_box(ImVec2(o.x, o.y + down), w, std::min(h - down, seen), list_w, gap);
    float ty = shell_find_stage(th, sa, sb, pad, e.title, "") - line + px(14.0f);
    for (const std::string& t : text) {
        shell_text(dl, nullptr, ImVec2(sa.x + pad, ty), imcol(th.text), t.c_str(), nullptr, size);
        ty += line * size * 1.35f;
    }
    if (!f.page[f.note_open].empty()) {
        ty += px(text.empty() ? 0.0f : 10.0f);
        shell_draw_find_text(th, f.page[f.note_open], f.note_open, ImVec2(sa.x + pad, ty), ImVec2(sb.x - pad, sb.y - pad), size);
    }
    return h;
}

// Instead of what is read from the disc: there is none, or `why` it can't be.
void shell_draw_no_disc(LauncherModel* m, const LauncherTheme& th, ImVec2 o, float w, bool none, const char* why) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float h = px(150.0f), pad = px(24.0f), line = ImGui::GetTextLineHeight();
    shell_card_rect(dl, th, o, ImVec2(o.x + w, o.y + h));
    shell_text(dl, g_shell_bold, ImVec2(o.x + pad, o.y + pad), imcol(th.text),
               ui_text(none ? "These live on your disc" : "Nothing could be read from this disc"));
    dl->AddText(ImVec2(o.x + pad, o.y + pad + line + px(8.0f)), imcol(th.text_muted),
                ui_text(none ? "Choose your disc on the Play page and they show up here." : why));
    ImGui::SetCursorScreenPos(ImVec2(o.x + pad, o.y + h - pad - px(36.0f)));
    if (ImGui::Button(ui_text("Go to Play"), ImVec2(px(130.0f), px(36.0f)))) shell_open_tab(m, SHELL_TAB_PLAY);
    ImGui::SetCursorScreenPos(o);
    ImGui::Dummy(ImVec2(w, h));
}

void shell_draw_finds_page(LauncherModel* m, const LauncherTheme& th) {
    shell_finds_poll(m);
    ShellFinds& f = g_shell_finds;
    f.seen = ImGui::GetFrameCount();
    const LauncherFinds* finds = launcher_theme_game_finds();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    shell_page_title(th, finds->kicker, shell_tab_label(SHELL_TAB_FINDS));
    const ImVec2 o = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x;
    const float line = ImGui::GetTextLineHeight();

    // The switch between the lists, over the stage's right end.
    int models[LAUNCHER_FIND_LISTS] = {};
    for (int i = 0; i < finds->count; ++i) ++models[finds->model[i].list];
    int sounds = 0;
    for (int i = 0; i < finds->sounds; ++i) sounds += !shell_find_goes_on(finds, i);
    const bool has[SHELL_FINDS_LISTS] = {models[0] > 0, models[1] > 0, models[2] > 0, finds->pictures > 0, finds->sounds > 0, finds->notes > 0};
    if (!has[f.list]) f.list = (int)(std::find(has, has + SHELL_FINDS_LISTS - 1, true) - has);
    if (std::count(has, has + SHELL_FINDS_LISTS, true) > 1) {
        static const char* const names[SHELL_FINDS_LISTS] = {"Models", "Moves", "Places", "Pictures", "Sounds", "Notes"};
        const int counts[SHELL_FINDS_LISTS] = {models[0], models[1], models[2], finds->pictures, sounds, finds->notes};
        const float tall = px(34.0f);
        float x = o.x + w - px(6.0f);
        int list = shell_nav_sub_step(f.list, SHELL_FINDS_LISTS, [&](int i) { return has[i]; });
        for (int i = SHELL_FINDS_LISTS - 1; i >= 0; --i) {
            if (!has[i]) continue;
            char label[48];
            snprintf(label, sizeof label, "%s  %d", ui_text(names[i]), counts[i]);
            const float lw = shell_text_size(g_shell_bold, label).x;
            x -= lw + px(32.0f);
            const ShellFindSpot s = shell_find_button(th, 900 + i, f.list == i, ImVec2(x, o.y - tall - px(12.0f)), ImVec2(x + lw + px(32.0f), o.y - px(12.0f)));
            shell_text(dl, g_shell_bold, ImVec2(s.a.x + px(16.0f), s.a.y + (tall - line) * 0.5f), imcol(f.list == i || s.hovered ? th.text : th.text_muted), label);
            if (s.pressed) list = i;
            shell_nav_note_sub(list == i);
            x -= px(8.0f);
        }
        if (shell_nav_hints() && x - px(26.0f) > o.x) shell_nav_key(dl, th.text_muted, ImVec2(x - px(16.0f), o.y - px(12.0f) - tall * 0.5f), "L2 R2");
        if (list != f.list) {
            shell_finds_hush();
            f.list = list;
            if (list <= SHELL_FINDS_PLACES) {
                const LauncherFind& e = finds->model[f.open[list]];
                shell_finds_face_front(f, shell_find_flat(f.model[f.open[list]].actor, e), psx_model_is_place(f.model[f.open[list]].actor));
            }
            f.pose = f.worn = 0.0f;
            f.drawn_at = -1.0;
        }
        ImGui::SetCursorScreenPos(o);
    }

    if ((f.list <= SHELL_FINDS_PLACES && !f.loaded[f.list]) || (f.list == SHELL_FINDS_PICTURES && !f.pictures) ||
        (f.list == SHELL_FINDS_SOUNDS && !f.clips)) {   // no disc, or one these can't be read from
        shell_draw_no_disc(m, th, o, w, f.disc.empty(),
                           f.list == SHELL_FINDS_SOUNDS ? "Sounds need a .cue with its .bin, or a .chd. An .iso leaves them out."
                                                        : "Try choosing it again on the Play page.");
        return;
    }

    const float gap = px(24.0f), list_w = std::min(px(360.0f), w * 0.34f);
    const float pad = px(22.0f);
    const float h = f.list <= SHELL_FINDS_PLACES      ? shell_draw_find_models(th, o, w, list_w, gap, pad, f.list)
                    : f.list == SHELL_FINDS_PICTURES ? shell_draw_find_pictures(th, o, w, list_w, gap, pad)
                    : f.list == SHELL_FINDS_SOUNDS ? shell_draw_find_sounds(th, o, w, list_w, gap, pad)
                                                   : shell_draw_find_notes(th, o, w, list_w, gap, pad);
    ImGui::SetCursorScreenPos(o);
    ImGui::Dummy(ImVec2(w, h));
}

#include "launcher_shell_disc.inc"

// Controls and Memory Cards: the dashboard's own panels under a page title.
void shell_draw_dash_tab(LauncherModel* m, const LauncherTheme& th, int tab) {
    const SystemProfile* prof = (const SystemProfile*)m->profile;
    if (!prof) return;
    const float gap = px(th.spacing_md);
    if (tab == SHELL_TAB_FINDS) {
        shell_draw_finds_page(m, th);
    } else if (tab == SHELL_TAB_DISC) {
        shell_draw_disc_page(m, th);
    } else if (tab == SHELL_TAB_CONTROLS) {
        shell_page_title(th, ui_text("Who's playing"), ui_text("Controls"));
        if (const LauncherPanel* p = find_composed(prof->panels_dashboard, "controller", m)) {
            if (launcher_model_dashboard_tabbed(m)) {   // the controller card, big
                draw_controllers_row(m, th, true);
                draw_peripherals(m, th);
                ImGui::Dummy(ImVec2(0, gap));
                if (prof->id && !std::strcmp(prof->id, "psx")) draw_psx_controls_panel(m, th);
                else draw_hotkeys_summary(m, th);   // the keys that work mid-game
            } else {
                p->draw(m, &th);
            }
        }
        if (const LauncherPanel* p = find_composed(prof->panels_dashboard, "tpak", m)) {
            ImGui::Dummy(ImVec2(0, gap));
            p->draw(m, &th);
        }
        if (const LauncherPanel* p = find_composed(prof->panels_dashboard, "identity", m)) {
            ImGui::Dummy(ImVec2(0, gap));
            p->draw(m, &th);
        }
    } else {
        if (prof->save.kind == SAVE_MEMCARD) {
            shell_draw_cards_page(m, th);
            return;
        }
        shell_page_title(th, ui_text("Where the game keeps your progress"), ui_text("Memory Cards"));
        if (const LauncherPanel* p = find_composed(prof->panels_dashboard, "save", m)) {
            g_save_fill_h = false;
            p->draw(m, &th);
        }
    }
}

// What the body shows for the open tab.
void shell_draw_body(LauncherModel* m, const LauncherTheme& th, int logical_w) {
    (void)logical_w;
    switch (m->view) {
        case LNG_VIEW_DASHBOARD:
            if (g_shell_dash_tab == SHELL_TAB_PLAY || !shell_tab_offered(m, g_shell_dash_tab)) shell_draw_play(m, th);
            else shell_draw_dash_tab(m, th, g_shell_dash_tab);
            return;
        case LNG_VIEW_MODS:
            // The PSX page draws its own title, as Settings does.
            if (!psx_mods_page(m)) shell_page_title(th, ui_text("Change how it plays"), ui_text("Mods"));
            draw_mods(m, th);
            return;
        default: break;   // the caller draws the rest as it always has
    }
}

// True when the body is the Play page, which carries its own PLAY: no footer.
bool shell_play_page(const LauncherModel* m) {
    return shell_on() && m->view == LNG_VIEW_DASHBOARD &&
           (g_shell_dash_tab == SHELL_TAB_PLAY || !shell_tab_offered(m, g_shell_dash_tab));
}
