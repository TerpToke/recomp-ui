// The pictures on the PSX Settings card: what the setting you point at does,
// before and after, on a corner of the player's own game.
//
// The scene is a still and a model the theme already names from the disc
// ([finds], the first of each), put together and drawn here at the console's
// own size, then finished the way the setting would. It is a drawing of the
// effect, not the game running; a setting this file has no honest picture for
// gets words only. Nothing is read before the disc is verified, and nothing is
// kept outside memory.

bool shell_disc_needed(const LauncherModel* m);
void shell_find_share(void (*band)(void* job, int i), void* job, int bands);

namespace psx_preview {

// The corner shown: this much of a 320x240 picture, square pixels.
constexpr int kWide = 112, kTall = 62;

struct Scene {
    std::string disc;
    PsxModel* model = nullptr;
    int first = 0, last = 0, in_place = 0;
    std::vector<uint8_t> still;   // kWide x kTall
    bool ready() const { return model && !still.empty(); }
};
static Scene g_scene;

static void poll(LauncherModel* m) {
    const std::string disc = shell_disc_needed(m) ? std::string() : std::string(m->rom_full);
    Scene& s = g_scene;
    if (disc == s.disc) return;
    psx_model_free(s.model);
    s = Scene();
    s.disc = disc;
    const LauncherFinds* finds = launcher_theme_game_finds();
    if (disc.empty() || !finds->count || !finds->pictures) return;
    PsxDisc* d = psx_disc_open(disc.c_str());
    if (!d) return;
    const LauncherFind& who = finds->model[0];
    std::vector<uint8_t> file(who.size);
    if (psx_disc_read_file(d, who.file, who.offset, file.data(), file.size()) == file.size())
        s.model = psx_model_parse(file.data(), file.size());
    s.first = who.first; s.last = who.last; s.in_place = who.in_place;
    const LauncherFindPicture& where = finds->picture[0];
    file.assign(where.size, 0);
    std::vector<uint8_t> all((size_t)where.w * where.h * 4u);
    if (psx_disc_read_file(d, where.file, where.offset, file.data(), file.size()) == file.size() &&
        psx_bs_decode(file.data(), file.size(), where.w, where.h, all.data())) {
        s.still.resize((size_t)kWide * kTall * 4u);
        for (int y = 0; y < kTall; ++y) for (int x = 0; x < kWide; ++x) {
            const int sx = (x + 0.5f + (320 - kWide) * 0.55f) * where.w / 320.0f;
            const int sy = (y + 0.5f + (240 - kTall) * 0.2f) * where.h / 240.0f;
            std::memcpy(&s.still[((size_t)y * kWide + x) * 4u], &all[((size_t)std::min(sy, where.h - 1) * where.w + std::min(sx, where.w - 1)) * 4u], 4);
        }
    }
    psx_disc_close(d);
}

struct Look {
    float lines = 1.0f;          // internal resolution, times the console's
    bool snap = true, affine = true, soft_textures = false, smooth_edges = false;
    int dither = 1;              // 0 none, 1 the console's, 2 fine
    bool blend_up = false;       // the picture blended to the window's size
    int screen = 0;              // 0 plain, 1 CRT, 2 composite, 3 Trinitron
    float gaps = 0.0f;           // scanlines, 0 to 1
    int movie = -1;              // a movie instead: 0 nearest, 1 bilinear, 2 sharp, 3 bicubic
    bool operator==(const Look& o) const {
        return lines == o.lines && snap == o.snap && affine == o.affine && soft_textures == o.soft_textures &&
               smooth_edges == o.smooth_edges && dither == o.dither && blend_up == o.blend_up &&
               screen == o.screen && gaps == o.gaps && movie == o.movie;
    }
};

// How `value` of a setting looks, or false when it can't be shown truthfully.
static bool look_for(const std::string& id, const std::string& value, Look* out) {
    Look l;
    const bool on = value == "true";
    if (id == "video.internal_resolution") {
        const float n = (float)std::atof(value.c_str());
        if (value == "native") l.lines = 1.0f;
        else if (value == "display") l.lines = 6.0f;
        else if (n > 0.0f && value.back() == 'x') l.lines = n;
        else if (n > 0.0f && value.back() == 'k') l.lines = n * 540.0f / 240.0f;
        else if (n > 0.0f && value.back() == 'p') l.lines = n / 240.0f;
        else return false;
        l.snap = l.affine = false;
    } else if (id == "video.antialiasing_mode") {
        l.lines = 2.0f; l.snap = l.affine = false;
        l.smooth_edges = value != "off";
    } else if (id == "video.geometry_correction") {   // value: "models,textures"
        l.lines = 3.0f;
        l.snap = value.compare(0, 4, "true") != 0;
        l.affine = value.find(",true") == std::string::npos;
    } else if (id == "video.texture_filtering") {
        if (value != "nearest" && value != "bilinear") return false;
        l.lines = 4.0f; l.snap = l.affine = false; l.dither = 0;
        l.soft_textures = value == "bilinear";
    } else if (id == "video.antialiasing") {
        l.blend_up = on;
    } else if (id == "video.dithering") {
        l.lines = value == "fine" ? 3.0f : 1.0f; l.snap = l.affine = false;
        l.dither = value == "off" ? 0 : value == "fine" ? 2 : 1;
    } else if (id == "video.fmv_filter") {
        l.movie = value == "nearest" ? 0 : value == "bilinear" ? 1 : value == "sharp" ? 2 : value == "bicubic" ? 3 : -1;
        if (l.movie < 0) return false;
    } else if (id == "video.crt_filter") {
        l.screen = value == "raw" ? 0 : value == "crt" ? 1 : value == "composite" ? 2 : value == "trinitron" ? 3 : -1;
        if (l.screen < 0) return false;
        l.blend_up = true; l.snap = l.affine = false;
    } else if (id == "video.scanlines" || id == "video.scanline_strength") {
        l.gaps = id == "video.scanlines" ? (on ? 0.5f : 0.0f) : (float)std::atof(value.c_str());
        l.blend_up = true; l.snap = l.affine = false;
    } else return false;
    *out = l;
    return true;
}

static float cubic(float a, float b, float c, float d, float t) {
    return b + 0.5f * t * (c - a + t * (2.0f * a - 5.0f * b + 4.0f * c - d + t * (3.0f * (b - c) + d - a)));
}

// The scene in `look`, w x h, with the model turned to `yaw` at `pose`.
static bool draw(const Look& look, float yaw, float pose, int w, int h, std::vector<uint8_t>* out) {
    Scene& s = g_scene;
    if (!s.ready() || w < 8 || h < 8) return false;
    // Drawn at the setting's resolution, never past what the card can show.
    const float times = std::min(look.lines, std::max(1.0f, (float)h / kTall));
    const int dw = look.movie >= 0 ? kWide / 2 : (int)(kWide * times + 0.5f), dh = look.movie >= 0 ? kTall / 2 : (int)(kTall * times + 0.5f);
    std::vector<uint8_t> pic((size_t)dw * dh * 4u, 255), man;
    // The backdrop is a painting on the disc: no setting makes it finer.
    for (int y = 0; y < dh; ++y) for (int x = 0; x < dw; ++x)
        std::memcpy(&pic[((size_t)y * dw + x) * 4u], &s.still[((size_t)(y * kTall / dh) * kWide + x * kWide / dw) * 4u], 3);
    PsxModelView v{};
    v.first = s.first; v.last = s.last;
    const int poses = std::max(1, s.last - s.first + 1), at = (int)pose % poses;
    v.from = s.first + at; v.to = s.first + (at + 1) % poses; v.blend = pose - std::floor(pose);
    v.yaw = yaw; v.pitch = 0.08f; v.zoom = 2.9f; v.rise = 0.78f;
    v.in_place = s.in_place;
    v.raw = PSX_MODEL_RAW | (look.snap ? PSX_MODEL_SNAP : 0) | (look.affine ? PSX_MODEL_AFFINE : 0) | (look.soft_textures ? PSX_MODEL_SMOOTH : 0);
    v.lines = kTall;
    man.resize(pic.size());
    if (!psx_model_render_shared(s.model, &v, man.data(), dw, dh, shell_find_share)) return false;
    static const int kPattern[16] = {-4, 0, -3, 1, 2, -2, 3, -1, -3, 1, -4, 0, 3, -1, 2, -2};   // the console's, in 1/256ths
    const float cell = look.dither == 1 ? (float)dh / kTall : 1.0f;
    for (int y = 0; y < dh; ++y) for (int x = 0; x < dw; ++x) {
        const uint8_t* m = &man[((size_t)y * dw + x) * 4u];
        uint8_t* p = &pic[((size_t)y * dw + x) * 4u];
        const int a = m[3];
        if (!a) continue;
        const int bias = look.dither ? kPattern[((int)(y / cell) & 3) * 4 + ((int)(x / cell) & 3)] : 0;
        for (int c = 0; c < 3; ++c) {
            int t = m[c];
            if (look.dither && look.movie < 0) { t = std::clamp(t + bias, 0, 255) >> 3; t = t << 3 | t >> 2; }   // 15-bit colour
            p[c] = (uint8_t)((p[c] * (255 - a) + t * a) / 255);
        }
    }
    if (look.smooth_edges) {   // across a sharp step, the two sides meet
        const std::vector<uint8_t> was = pic;
        const auto light = [&](int x, int y) {
            const uint8_t* p = &was[((size_t)std::clamp(y, 0, dh - 1) * dw + std::clamp(x, 0, dw - 1)) * 4u];
            return p[0] * 2 + p[1] * 5 + p[2];
        };
        for (int y = 1; y < dh - 1; ++y) for (int x = 1; x < dw - 1; ++x) {
            const int across = std::abs(light(x - 1, y) - light(x + 1, y)), down = std::abs(light(x, y - 1) - light(x, y + 1));
            const int step = std::max(std::max(std::abs(light(x, y) - light(x - 1, y)), std::abs(light(x, y) - light(x + 1, y))),
                                      std::max(std::abs(light(x, y) - light(x, y - 1)), std::abs(light(x, y) - light(x, y + 1))));
            if (step < 160) continue;
            const size_t i = ((size_t)y * dw + x) * 4u, side = across >= down ? 4u : (size_t)dw * 4u;
            for (int c = 0; c < 3; ++c) pic[i + c] = (uint8_t)((was[i + c] * 2 + was[i + c - side] + was[i + c + side]) / 4);
        }
    }
    // Up to the card's size, as the window would show it.
    out->assign((size_t)w * h * 4u, 255);
    const int mode = look.movie >= 0 ? look.movie : look.blend_up ? 1 : 0;
    const bool colour_bleeds = look.screen == 2;
    for (int y = 0; y < h; ++y) {
        const float fy = (y + 0.5f) * dh / h - 0.5f;
        // Where this row falls inside its console line, for what a TV adds.
        const float line = (y + 0.5f) * kTall / h, into = line - std::floor(line);
        float dark = 1.0f - look.gaps * (into > 0.5f ? 1.0f : 0.0f);
        if (look.screen == 1 || look.screen == 3) dark *= 0.72f + 0.38f * std::sin(into * 3.14159f);
        for (int x = 0; x < w; ++x) {
            const float fx = (x + 0.5f) * dw / w - 0.5f;
            uint8_t* p = &(*out)[((size_t)y * w + x) * 4u];
            const auto px_at = [&](int ix, int iy, int c) {
                return (float)pic[((size_t)std::clamp(iy, 0, dh - 1) * dw + std::clamp(ix, 0, dw - 1)) * 4u + c];
            };
            float rgb[3];
            if (mode == 0) {
                for (int c = 0; c < 3; ++c) rgb[c] = px_at((int)std::floor(fx + 0.5f), (int)std::floor(fy + 0.5f), c);
            } else {
                const int ix = (int)std::floor(fx), iy = (int)std::floor(fy);
                float tx = fx - ix, ty = fy - iy;
                if (mode == 2) {   // sharp: the blend squeezed to the pixel's edge
                    const float k = 3.0f;
                    tx = std::clamp((tx - 0.5f) * k + 0.5f, 0.0f, 1.0f);
                    ty = std::clamp((ty - 0.5f) * k + 0.5f, 0.0f, 1.0f);
                }
                for (int c = 0; c < 3; ++c) {
                    if (mode == 3) {
                        float r[4];
                        for (int j = 0; j < 4; ++j) r[j] = cubic(px_at(ix - 1, iy + j - 1, c), px_at(ix, iy + j - 1, c), px_at(ix + 1, iy + j - 1, c), px_at(ix + 2, iy + j - 1, c), tx);
                        rgb[c] = cubic(r[0], r[1], r[2], r[3], ty);
                    } else {
                        // A composite cable: red and blue run a little apart.
                        const int off = colour_bleeds ? (c == 0 ? -1 : c == 2 ? 1 : 0) : 0;
                        const float top = px_at(ix + off, iy, c) * (1 - tx) + px_at(ix + 1 + off, iy, c) * tx;
                        const float low = px_at(ix + off, iy + 1, c) * (1 - tx) + px_at(ix + 1 + off, iy + 1, c) * tx;
                        rgb[c] = top * (1 - ty) + low * ty;
                    }
                }
            }
            for (int c = 0; c < 3; ++c) {
                float g = dark;
                if (look.screen == 1) g *= (x + y / 3) % 3 == c ? 1.12f : 0.94f;    // a slot mask
                if (look.screen == 3) g *= x % 3 == c ? 1.18f : 0.90f;              // a Trinitron's stripes
                p[c] = (uint8_t)std::clamp(rgb[c] * g, 0.0f, 255.0f);
            }
        }
    }
    return true;
}

struct Side {
    LauncherTexture tex{};
    std::string key;
    Look look;
    double drawn_at = -1.0;
};
static Side g_side[2];
static float g_split = 0.5f;

// One half. A still look is drawn once; one that shows in motion is redrawn at
// most `fps` times a second.
static void refresh(Side& side, const Look& look, bool moves, float fps, int w, int h) {
    const double now = ImGui::GetTime();
    const std::string key = std::to_string(w) + "x" + std::to_string(h) + (moves ? "m" : "s") + g_scene.disc;
    const bool same = side.tex.id && side.key == key && side.look == look;
    const double beat = std::floor(now * fps) / fps;   // both halves keep the same time
    if (same && (!moves || beat <= side.drawn_at)) return;
    static std::vector<uint8_t> pixels;
    const float t = moves ? (float)std::fmod(beat, 600.0) : 0.0f;
    if (!draw(look, -0.45f + (moves ? 0.55f * std::sin(t * 1.1f) : 0.0f), t * 12.0f, w, h, &pixels)) return;
    launcher_texture_update(&side.tex, pixels.data(), w, h);
    side.key = key; side.look = look; side.drawn_at = beat;
}

struct Label { std::string text; bool yours = false; };

/* The two looks in one picture `w` wide, split by a line that follows the
 * pointer, with what each side is under it. False when there is none. */
static bool show(const Look& left, const Look& right, const Label& a, const Label& b, bool moves, bool frame_rate, float w) {
    if (!g_scene.ready()) return false;
    const LauncherTheme& th = *g_th;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float h = std::floor(w * kTall / kWide);
    const ImVec2 at = ImGui::GetCursorScreenPos(), end(at.x + w, at.y + h);
    const float density = std::clamp(ImGui::GetIO().DisplayFramebufferScale.y, 1.0f, 2.0f);
    const int tw = (int)(w * density), tall = (int)(h * density);
    const bool still = ui_motion::reduced();
    refresh(g_side[0], left, moves && !still, 30.0f, tw, tall);
    refresh(g_side[1], right, moves && !still, frame_rate ? 60.0f : 30.0f, tw, tall);
    if (moves && !still) ui_motion::mark_busy();
    if (!g_side[0].tex.id || !g_side[1].tex.id) return false;
    ImGui::InvisibleButton("##psx_before_after", ImVec2(w, h));
    const bool hov = ImGui::IsItemHovered();
    if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    g_split = ui_motion::approach(g_split, hov ? std::clamp((ImGui::GetMousePos().x - at.x) / w, 0.02f, 0.98f) : 0.5f, ui_motion::kFast);
    const float cut = std::floor(at.x + w * g_split);
    dl->AddImage(tid(g_side[0].tex), at, ImVec2(cut, end.y), ImVec2(0, 0), ImVec2((cut - at.x) / w, 1));
    dl->AddImage(tid(g_side[1].tex), ImVec2(cut, at.y), end, ImVec2((cut - at.x) / w, 0), ImVec2(1, 1));
    dl->AddRect(at, end, imcol(th.border), 0.0f, 0, px(1.0f));
    dl->AddRectFilled(ImVec2(cut - px(1.0f), at.y), ImVec2(cut + px(1.0f), end.y), imcol(th.accent2));
    const ImVec2 grip(cut, end.y - px(16.0f));   // clear of the face
    const float r = px(9.0f), k = px(3.5f);
    dl->AddCircleFilled(grip, r, imcol(th.accent2), 24);
    dl->AddTriangleFilled(ImVec2(grip.x - k * 1.8f, grip.y), ImVec2(grip.x - k * 0.5f, grip.y + k), ImVec2(grip.x - k * 0.5f, grip.y - k), imcol(th.background));
    dl->AddTriangleFilled(ImVec2(grip.x + k * 1.8f, grip.y), ImVec2(grip.x + k * 0.5f, grip.y - k), ImVec2(grip.x + k * 0.5f, grip.y + k), imcol(th.background));
    const float ly = ImGui::GetCursorScreenPos().y;
    const auto name = [&](const Label& l, bool to_right) {
        ImFont* font = l.yours && g_shell_bold ? g_shell_bold : ImGui::GetFont();
        ImGui::PushFont(font);
        const std::string text = shell_fit_text(l.text.c_str(), w * 0.48f);
        const float tw2 = ImGui::CalcTextSize(text.c_str()).x;
        dl->AddText(ImVec2(to_right ? end.x - tw2 : at.x, ly), imcol(l.yours ? th.accent : th.text_muted), text.c_str());
        ImGui::PopFont();
    };
    name(a, false);
    name(b, true);
    ImGui::Dummy(ImVec2(w, ImGui::GetTextLineHeight()));
    return true;
}

}  // namespace psx_preview
