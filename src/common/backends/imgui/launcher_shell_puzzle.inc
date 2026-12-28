/* launcher_shell_puzzle.inc -- the [puzzle] jigsaw on the shell's Play page.
 * Included by launcher_shell.inc.
 *
 * The board and its pieces come from the player's own disc and live only as
 * textures. The save says which pieces are won and which are on the board. A
 * hole shows the page's scene through it, a shade darker, inside the board's
 * own drawn lines. */

struct ShellPuzzleArt {
    std::string disc;   // what it was read from; empty = none
    pixel_scale::Picture board, pieces[LAUNCHER_PUZZLE_PIECES];   // enlarged
    int board_w = 0, board_h = 0;                                 // the art's own pixels
    // As shown, made again when the size changes.
    float scale = 0.0f;
    struct Shown { LauncherTexture tex{}; int x = 0, y = 0; } lines, holes, piece[LAUNCHER_PUZZLE_PIECES], glow[LAUNCHER_PUZZLE_PIECES];   // a glow only once needed
};
ShellPuzzleArt g_shell_puzzle;

void shell_puzzle_free_shown() {
    ShellPuzzleArt& a = g_shell_puzzle;
    launcher_texture_free(&a.lines.tex);
    launcher_texture_free(&a.holes.tex);
    for (auto& p : a.piece) launcher_texture_free(&p.tex);
    for (auto& p : a.glow) launcher_texture_free(&p.tex);
    a.scale = 0.0f;
}

// One cut-out of the sheet as RGBA, or empty.
std::vector<uint8_t> shell_puzzle_cut(const std::vector<uint8_t>& tim, const LauncherPuzzleCut& c, int* w, int* h) {
    const PsxTimPart part = {4, c.x, c.y, c.w, c.h, c.clut_x, c.clut_y};
    uint8_t* px = psx_tim_decode(tim.data(), tim.size(), &part, w, h);
    std::vector<uint8_t> out;
    if (px) out.assign(px, px + (size_t)*w * *h * 4u);
    std::free(px);
    return out;
}

void shell_puzzle_poll(LauncherModel* m) {
    const LauncherPuzzle* p = launcher_theme_game_puzzle();
    if (!p->sheet[0] || !p->has_board || !p->pieces) return;
    ShellPuzzleArt& a = g_shell_puzzle;
    const std::string disc = shell_disc_needed(m) ? std::string() : std::string(m->rom_full);
    if (disc == a.disc) return;
    shell_puzzle_free_shown();
    a = ShellPuzzleArt();
    a.disc = disc;
    if (disc.empty()) return;
    PsxDisc* d = psx_disc_open(disc.c_str());
    if (!d) return;
    // The bare pixels behind a .TIM's header, which the .TIM reader then cuts up.
    const size_t bytes = (size_t)p->sheet_w * p->sheet_h * 2u;
    std::vector<uint8_t> tim(20 + bytes);
    const auto put = [&](size_t at, uint32_t v) { for (int i = 0; i < 4; ++i) tim[at + i] = (uint8_t)(v >> (8 * i)); };
    put(0, 0x10); put(4, 2); put(8, (uint32_t)(12 + bytes)); put(16, (uint32_t)p->sheet_w | (uint32_t)p->sheet_h << 16);
    const size_t got = psx_disc_read_file(d, p->sheet, 0, tim.data() + 20, bytes);
    psx_disc_close(d);
    if (got != bytes) return;
    int w = 0, h = 0;
    const std::vector<uint8_t> board = shell_puzzle_cut(tim, p->board, &w, &h);
    if (board.empty()) return;
    for (int i = 0; i < p->pieces; ++i) {
        int pw = 0, ph = 0;
        const std::vector<uint8_t> px = shell_puzzle_cut(tim, p->piece[i], &pw, &ph);
        if (px.empty()) return;   // all of them or none
        a.pieces[i] = pixel_scale::enlarged(px.data(), pw, ph);
    }
    a.board = pixel_scale::enlarged(board.data(), w, h);
    a.board_w = w;
    a.board_h = h;
}
bool shell_has_puzzle() { return g_shell_puzzle.board_w > 0; }

// The textures for `scale` screen pixels to each of the art's own.
void shell_puzzle_fit(float scale) {
    ShellPuzzleArt& a = g_shell_puzzle;
    if (a.scale == scale) return;
    shell_puzzle_free_shown();
    a.scale = scale;
    const LauncherPuzzle* p = launcher_theme_game_puzzle();
    int w = 0, h = 0;
    std::vector<uint8_t> px = pixel_scale::fitted(a.board, scale, 0, 0, &a.lines.x, &a.lines.y, &w, &h);
    // The board is flat card with darker lines on it: the lines are kept as a
    // mask, by how much darker than the card each pixel is, and so is its shape.
    int card = 0;
    for (size_t i = 0; i < px.size(); i += 4) if (px[i + 3] == 255) card = std::max(card, (int)px[i + 1]);
    int dark = card;
    for (size_t i = 0; i < px.size(); i += 4) if (px[i + 3] == 255) dark = std::min(dark, (int)px[i + 1]);
    std::vector<uint8_t> shape(px.size(), 255);
    for (size_t i = 0; i < px.size(); i += 4) {
        shape[i + 3] = px[i + 3];
        const float line = std::clamp((card - 32 - px[i + 1]) / (float)std::max(1, card - 32 - dark), 0.0f, 1.0f);
        px[i + 3] = (uint8_t)(px[i + 3] * line + 0.5f);
        px[i] = px[i + 1] = px[i + 2] = 255;
    }
    a.lines.tex = launcher_texture_from_rgba(px.data(), w, h);
    a.holes.tex = launcher_texture_from_rgba(shape.data(), w, h);
    for (int i = 0; i < p->pieces; ++i) {
        px = pixel_scale::fitted(a.pieces[i], scale, p->piece[i].at_x, p->piece[i].at_y, &a.piece[i].x, &a.piece[i].y, &w, &h);
        a.piece[i].tex = launcher_texture_from_rgba(px.data(), w, h);
    }
}

// The soft light round a piece: its shape spread outwards, as white to be tinted.
const ShellPuzzleArt::Shown& shell_puzzle_glow(int i) {
    ShellPuzzleArt& a = g_shell_puzzle;
    ShellPuzzleArt::Shown& g = a.glow[i];
    if (g.tex.id) return g;
    const LauncherPuzzleCut& cut = launcher_theme_game_puzzle()->piece[i];
    int x = 0, y = 0, w = 0, h = 0;
    const std::vector<uint8_t> px = pixel_scale::fitted(a.pieces[i], a.scale, cut.at_x, cut.at_y, &x, &y, &w, &h);
    const int r = std::max(2, (int)std::lround(a.scale * 2.3f)), pad = r * 3, W = w + pad * 2, H = h + pad * 2;
    std::vector<float> shape((size_t)W * H), next(shape.size());
    for (int j = 0; j < h; ++j) for (int k = 0; k < w; ++k) shape[(size_t)(j + pad) * W + k + pad] = px[((size_t)j * w + k) * 4 + 3] / 255.0f;
    for (int pass = 0; pass < 6; ++pass) {   // three even averages each way come out as a smooth falloff
        const bool down = pass & 1;
        const int lines = down ? W : H, size = down ? H : W, step = down ? W : 1, line = down ? 1 : W;
        for (int l = 0; l < lines; ++l) {
            const float* in = &shape[(size_t)l * line];
            float* out = &next[(size_t)l * line], sum = 0.0f;
            for (int k = -r; k < size; ++k) {
                if (k + r < size) sum += in[(size_t)(k + r) * step];
                if (k - r - 1 >= 0) sum -= in[(size_t)(k - r - 1) * step];
                if (k >= 0) out[(size_t)k * step] = sum / (float)(r * 2 + 1);
            }
        }
        shape.swap(next);
    }
    std::vector<uint8_t> light(shape.size() * 4, 255);
    for (size_t k = 0; k < shape.size(); ++k) light[k * 4 + 3] = (uint8_t)(255.0f * std::clamp(shape[k] * 1.9f, 0.0f, 1.0f));
    g.tex = launcher_texture_from_rgba(light.data(), W, H);
    g.x = x - pad;
    g.y = y - pad;
    return g;
}

// The puzzle filling in: the list is gone through from the top, and as each
// place that gave a piece is ticked off, a piece flies from it to its hole.
// Pieces past those were bought, and come from the counter. Which piece came
// from which place is chance, and the save does not say, so they go in order.
// Played when the page first shows a save, for what is new when the save
// changes, and again from the button. Only for show; the save is never touched.
struct ShellFill {
    static constexpr float kLead = 0.55f, kEach = 0.17f, kFly = 0.60f, kClear = 0.25f, kPop = 0.32f;   // seconds
    bool on = false, again = false;            // again: what lies there goes first
    double at = 0.0;
    unsigned pieces = 0, places = 0, landed = 0;   // those it plays, and those already home
    unsigned seen = 0, seen_places = 0;            // what has been shown of `whose`
    std::string whose;
    ImVec2 from[LAUNCHER_PUZZLE_PLACES], bought;   // on the card, noted as it is drawn
    // How many of `set` come before the i-th.
    static int turn(unsigned set, int i) { int n = 0; for (int k = 0; k < i; ++k) n += set >> k & 1; return n; }
    static int count(unsigned set) { return turn(set, 32); }
    float since(int nth) const { return (float)(ImGui::GetTime() - at) - kLead - kEach * nth; }   // its turn came this long ago
    // How far a piece has got, 0 to 1.
    float flown(int i) const { return !on || !(pieces >> i & 1) ? 1.0f : std::clamp(since(turn(pieces, i)) / kFly, 0.0f, 1.0f); }
    // How long a place has been ticked; under 0, it is still to be.
    float ticked(int i) const { return !on || !(places >> i & 1) ? kPop : since(turn(places, i)); }
    void start(unsigned which, unsigned where, bool from_full) {
        on = true;
        again = from_full;
        at = ImGui::GetTime();
        pieces = which;
        places = where;
        landed = 0;
    }
};
ShellFill g_shell_fill;

// Once a frame, before the board is drawn.
void shell_puzzle_fill(const LauncherPuzzleState& st) {
    ShellFill& f = g_shell_fill;
    const std::string whose = std::to_string(st.slot) + st.name;
    if (whose != f.whose) { f.whose = whose; f.seen = f.seen_places = 0; f.on = false; }
    const unsigned pieces = st.earned & ~f.seen, places = st.places & ~f.seen_places;
    if (pieces || places) f.start(f.on ? pieces | (f.pieces & st.earned) : pieces, f.on ? places | (f.places & st.places) : places, false);
    f.seen = st.earned;
    f.seen_places = st.places;
    if (!f.on) return;
    f.pieces &= st.earned;
    f.places &= st.places;
    const int n = ShellFill::count(f.pieces), last = std::max(n, ShellFill::count(f.places)) - 1;
    for (int i = 0; i < LAUNCHER_PUZZLE_PIECES; ++i)
        if ((f.pieces & ~f.landed) >> i & 1 && f.flown(i) >= 1.0f) {
            f.landed |= 1u << i;
            if (!ui_motion::reduced()) ui_sound::emit(ui_sound::Cue::Hover, n > 1 ? ShellFill::turn(f.pieces, i) / (float)(n - 1) : 0.5f);
        }
    if (ui_motion::reduced() || f.since(last) > ShellFill::kFly + ShellFill::kPop) f.on = false;
    else ui_motion::mark_busy();
}

LauncherPuzzleState shell_puzzle_state() {
    const ShellSave& s = g_shell_cards.save;
    LauncherPuzzleState st;
    launcher_puzzle_read(launcher_theme_game_puzzle(), s.found ? s.block.data() : nullptr, s.found ? s.block.size() : 0, &st);
    return st;
}

// The board at `o`, `scale` to each of the art's pixels.
void shell_draw_puzzle_board(const LauncherTheme& th, ImVec2 o, float scale) {
    shell_puzzle_fit(scale);
    const ShellPuzzleArt& a = g_shell_puzzle;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    o = ImVec2(std::floor(o.x), std::floor(o.y));   // on the screen's grid, where the textures were fitted
    const ImVec2 e(o.x + a.board_w * scale, o.y + a.board_h * scale);
    const auto put = [&](const ShellPuzzleArt::Shown& s, ImU32 tint, ImVec2 by = ImVec2(0, 0)) {
        const ImVec2 at(o.x + s.x + by.x, o.y + s.y + by.y);
        dl->AddImage(tid(s.tex), at, ImVec2(at.x + s.tex.w, at.y + s.tex.h), ImVec2(0, 0), ImVec2(1, 1), tint);
    };
    for (int i = 6; i >= 1; --i) {   // the board's shadow on the scene
        const float g = px(3.0f) * i;
        dl->AddRectFilled(ImVec2(o.x - g, o.y - g + px(8)), ImVec2(e.x + g, e.y + g + px(8)), IM_COL32(0, 0, 0, 14), px(12.0f) + g);
    }
    put(a.holes, imcol(th.background, 0.62f));
    put(a.lines, imcol(th.text_muted, 0.6f));

    shell_corners(dl, th, o, e);
}

// The pieces lying on the board at `o`, or those on their way to it, which go
// over the card they come from.
int g_shell_puzzle_hot = -1;   // the piece still to be placed that is pointed at
void shell_draw_puzzle_pieces(const LauncherTheme& th, const LauncherPuzzleState& st, ImVec2 o, float scale, bool flying) {
    const ShellPuzzleArt& a = g_shell_puzzle;
    const ShellFill& f = g_shell_fill;
    const LauncherPuzzle* p = launcher_theme_game_puzzle();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    o = ImVec2(std::floor(o.x), std::floor(o.y));
    // One that comes in at the top reaches a little over the page's edge.
    const ImVec2 cmin = dl->GetClipRectMin(), cmax = dl->GetClipRectMax();
    dl->PushClipRect(ImVec2(cmin.x, cmin.y - px(24.0f)), cmax);
    for (int loose = 0; loose < 2; ++loose)
        for (int i = 0; i < p->pieces; ++i) {
            if (!(st.earned >> i & 1) || (st.placed >> i & 1) == (unsigned)loose) continue;
            const float t = f.flown(i);
            // Played again, what lies there fades out first.
            const float clear = f.on && f.again && !flying ? 1.0f - (float)(ImGui::GetTime() - f.at) / ShellFill::kClear : 0.0f;
            const bool leaving = t <= 0.0f && clear > 0.0f && (f.pieces >> i & 1);
            if (!leaving && (t <= 0.0f || (t < 1.0f) != flying)) continue;
            const ShellPuzzleArt::Shown& s = a.piece[i];
            ImVec2 mid(o.x + s.x + s.tex.w * 0.5f, o.y + s.y + s.tex.h * 0.5f);
            float turn = 0.0f, lift = 0.0f, grow = 1.0f, seen = leaving ? clear : 1.0f, light = 0.0f;
            if (loose && !flying) {
                // Won but still to be put there: it glows, and every so often
                // gives two small hops, to be noticed. Pointed at, it stands up.
                const ImVec2 back = ImGui::GetCursorScreenPos();
                ImGui::SetCursorScreenPos(ImVec2(mid.x - s.tex.w * 0.33f, mid.y - s.tex.h * 0.33f));
                ImGui::PushID(3000 + i);
                ImGui::InvisibleButton("##shell_piece", ImVec2(s.tex.w * 0.66f, s.tex.h * 0.66f), ImGuiButtonFlags_EnableNav);
                ImGui::PopID();
                shell_nav_note(g_nav_chips);
                const bool hot = ImGui::IsItemHovered() || (ImGui::IsItemFocused() && ImGui::GetIO().NavVisible);
                ImGui::SetCursorScreenPos(back);
                if (hot) g_shell_puzzle_hot = i;
                light = hot ? 1.0f : 0.75f;
                if (!ui_motion::reduced()) {
                    const float at = (float)std::fmod(ImGui::GetTime(), 2.6);
                    const float hop = at < 0.42f ? std::sin(3.14159f * at / 0.42f) : at < 0.70f ? 0.4f * std::sin(3.14159f * (at - 0.42f) / 0.28f) : 0.0f;
                    lift = scale * (hot ? 2.5f : 3.5f * hop);
                    if (!hot) light = 0.55f + 0.35f * (0.5f + 0.5f * (float)std::cos(6.28318 * (at - 0.3) / 2.6));
                }
                light *= seen;
            }
            if (flying) {
                const int nth = ShellFill::turn(f.pieces, i);
                ImVec2 from = f.bought;
                for (int k = 0; k < p->places; ++k)
                    if (f.places >> k & 1 && ShellFill::turn(f.places, k) == nth) from = f.from[k];
                const float back = 1.0f - t * t * (3.0f - 2.0f * t), hop = std::sin(3.14159f * t);   // quick across, soft at both ends
                mid.x += (from.x - mid.x) * back;
                mid.y += (from.y - mid.y) * back;
                turn += (i % 2 ? 0.9f : -0.9f) * back;
                grow = 1.0f - 0.85f * back * back + 0.10f * hop;
                lift += scale * 8.0f * hop;
                seen = std::min(1.0f, t * 6.0f);
            }
            const float co = std::cos(turn) * grow, si = std::sin(turn) * grow, w = s.tex.w * 0.5f, h = s.tex.h * 0.5f;
            const auto put = [&](float bx, float by, ImU32 tint) {
                const auto at = [&](float x, float y) { return ImVec2(mid.x + bx + x * co - y * si, mid.y + by + x * si + y * co); };
                dl->AddImageQuad(tid(s.tex), at(-w, -h), at(w, -h), at(w, h), at(-w, h), ImVec2(0, 0), ImVec2(1, 0), ImVec2(1, 1), ImVec2(0, 1), tint);
            };
            if (light > 0.0f) {
                const ShellPuzzleArt::Shown& g = shell_puzzle_glow(i);
                const ImVec2 at(o.x + g.x, o.y + g.y - lift);
                dl->AddImage(tid(g.tex), at, ImVec2(at.x + g.tex.w, at.y + g.tex.h), ImVec2(0, 0), ImVec2(1, 1), imcol(th.accent2, light));
            }
            if (lift > 0.5f)   // its own shadow while it is off the board
                for (int k = 1; k <= 3; ++k) put(lift * 0.25f * k, lift * 0.45f * k, IM_COL32(0, 0, 0, (int)(52 * seen)));
            put(0.0f, -lift, IM_COL32(255, 255, 255, (int)(255 * seen)));
        }
    dl->PopClipRect();
}

// What to do about the piece pointed at, by it on the board from `o` to `e`.
void shell_draw_puzzle_tip(const LauncherTheme& th, ImVec2 o, ImVec2 e) {
    const LauncherPuzzle* p = launcher_theme_game_puzzle();
    static int shown = -1;
    static float fade = 0.0f;
    if (g_shell_puzzle_hot >= 0) shown = g_shell_puzzle_hot;
    fade = ui_motion::approach(fade, g_shell_puzzle_hot >= 0 ? 1.0f : 0.0f, ui_motion::kFast);
    g_shell_puzzle_hot = -1;
    if (fade <= 0.0f || shown < 0 || shown >= p->pieces) return;
    const ShellPuzzleArt::Shown& s = g_shell_puzzle.piece[shown];
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float pad = px(14.0f), w = std::min(px(270.0f), e.x - o.x - px(16.0f)), line = ImGui::GetTextLineHeight();
    const char* title = ui_text("You won this piece!");
    const std::vector<std::string> text = shell_wrap_text(ui_text(p->tip[0] ? p->tip : "It is not on the board in the game yet."), w - pad * 2.0f, 4);
    const float head = shell_text_size(g_shell_bold, title).y, h = pad * 1.6f + head + px(4.0f) + line * text.size();
    const float cx = o.x + s.x + s.tex.w * 0.5f, top = o.y + s.y + s.tex.h * 0.12f, foot = o.y + s.y + s.tex.h * 0.92f;
    const bool under = foot + px(12.0f) + h <= e.y;
    const float x = std::clamp(cx - w * 0.5f, o.x + px(8.0f), e.x - px(8.0f) - w);
    const float y = (under ? foot + px(12.0f) : top - px(12.0f) - h) + (under ? 1.0f : -1.0f) * px(6.0f) * (1.0f - fade);
    const ImVec2 a(x, y), b(x + w, y + h);
    const float nx = std::clamp(cx, a.x + px(20.0f), b.x - px(20.0f)), ny = under ? a.y : b.y, tip = under ? -px(9.0f) : px(9.0f);
    dl->AddRectFilled(ImVec2(a.x, a.y + px(4.0f)), ImVec2(b.x, b.y + px(4.0f)), IM_COL32(0, 0, 0, (int)(90 * fade)), shell_corner(px(10.0f)));
    dl->AddRectFilled(a, b, imcol(th.panel, fade), shell_corner(px(10.0f)));
    dl->AddRect(a, b, imcol(th.accent2, fade), shell_corner(px(10.0f)), 0, px(1.5f));
    dl->AddTriangleFilled(ImVec2(nx - px(9.0f), ny), ImVec2(nx + px(9.0f), ny), ImVec2(nx, ny + tip), imcol(th.accent2, fade));
    shell_text(dl, g_shell_bold, ImVec2(a.x + pad, a.y + pad * 0.8f), imcol(th.accent2, fade), title);
    for (size_t k = 0; k < text.size(); ++k)
        shell_text(dl, nullptr, ImVec2(a.x + pad, a.y + pad * 0.8f + head + px(4.0f) + line * k), imcol(th.text, fade), text[k].c_str());
}

// Beside the board: how far the save is, and where pieces are still to be won.
void shell_draw_puzzle_card(const LauncherTheme& th, const LauncherPuzzleState& st, ImVec2 a, ImVec2 b) {
    const LauncherPuzzle* p = launcher_theme_game_puzzle();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    shell_card_rect(dl, th, a, b);
    dl->PushClipRect(a, b, true);
    const float pad = std::min(px(24.0f), (b.x - a.x) * 0.08f), x0 = a.x + pad, x1 = b.x - pad, w = x1 - x0;
    const float line = ImGui::GetTextLineHeight();
    ShellFill& f = g_shell_fill;
    const int home = st.won - (f.on ? ShellFill::count(f.pieces & ~f.landed) : 0);   // counts up as they land
    const bool all = st.found && st.won >= p->pieces, finished = all && home >= p->pieces && st.on_board >= p->pieces;
    char buf[96];
    float y = a.y + px(18.0f);
    // Nothing to play again without a piece, nor to watch without motion.
    const bool replay = st.earned && !ui_motion::reduced();
    const float foot = replay ? px(42.0f) : 0.0f;
    // A line that shrinks to fit its width; returns its height.
    const auto put = [&](ImFont* f, float k, ImU32 c, const char* text) {
        const ImVec2 full = shell_text_size(f, text, nullptr, k);
        const float fit = full.x > w ? w / full.x : 1.0f;
        shell_text(dl, f, ImVec2(x0, y + full.y * (1.0f - fit) * 0.5f), c, text, nullptr, k * fit);
        return full.y;
    };
    if (finished) snprintf(buf, sizeof buf, "%s", ui_text("Puzzle complete"));
    else snprintf(buf, sizeof buf, "%d %s %d %s", home, ui_text("of"), p->pieces, ui_text("pieces"));
    f.bought = ImVec2(x0 + px(20.0f), y + line);
    y += put(g_shell_display, 0.62f, imcol(th.accent), buf) + px(1.0f);
    const int waiting = st.won - st.on_board;
    if (!st.found) snprintf(buf, sizeof buf, "%s", ui_text("Save in the game to start it"));
    else {
        int n = 0;
        if (st.name[0]) n = snprintf(buf, sizeof buf, "%s", st.name);
        if (p->has_slots) n += snprintf(buf + n, sizeof buf - n, "%s%s %d", n ? "  \xC2\xB7  " : "", ui_text("Slot"), st.slot);
        if (waiting > 0) snprintf(buf + n, sizeof buf - n, "%s%d %s", n ? "  \xC2\xB7  " : "", waiting, ui_text("still to place"));
    }
    y += put(nullptr, 1.0f, imcol(th.text_muted), buf) + px(14.0f);

    if (p->counter[0]) {
        const std::string label = ui_text(p->counter);
        if (all) snprintf(buf, sizeof buf, "%d %s", st.counter_all, ui_text("found"));   // nothing left to buy
        else snprintf(buf, sizeof buf, "%d %s %d", st.counter, ui_text("of"), p->price);
        const ImVec2 rs = shell_text_size(g_shell_strong, buf);
        shell_text(dl, g_shell_strong, ImVec2(x0, y), imcol(th.text), label.c_str());
        shell_text(dl, g_shell_strong, ImVec2(x1 - rs.x, y), imcol(th.accent2), buf);
        y += rs.y + px(6.0f);
        f.bought = ImVec2(x0 + px(20.0f), y);
        const float h = px(6.0f), part = all ? 1.0f : std::clamp(st.counter / (float)p->price, 0.0f, 1.0f);
        dl->AddRectFilled(ImVec2(x0, y), ImVec2(x1, y + h), imcol(th.background, 0.8f), h * 0.5f);
        if (part > 0.0f) dl->AddRectFilled(ImVec2(x0, y), ImVec2(x0 + std::max(h, w * part), y + h), imcol(th.accent2), h * 0.5f);
        y += h + px(5.0f);
        if (!all) {
            snprintf(buf, sizeof buf, "%d %s", p->price, ui_text("trade for a piece"));
            shell_text(dl, nullptr, ImVec2(x0, y), imcol(th.text_muted), buf, nullptr, 0.86f);
            y += line * 0.86f;
        }
        y += px(12.0f);
    }
    if (p->places) {
        dl->AddLine(ImVec2(x0, y), ImVec2(x1, y), imcol(th.border), px(1.0f));
        y += px(9.0f);
        // Every place is listed: the rows close up, then shrink, in a low window.
        const float row = std::min((b.y - px(12.0f) - foot - y) / p->places, line + px(22.0f));
        const float k = std::min(1.0f, row / (line * 1.04f)), r = std::min(px(6.0f), row * 0.26f);
        for (int i = 0; i < p->places; ++i, y += row) {
            const float since = f.ticked(i);
            const bool done = (st.places >> i & 1) && since >= 0.0f;
            const ImVec2 c(x0 + r + px(1.0f), y + row * 0.5f);
            f.from[i] = c;
            if (done) {
                const float pop = std::clamp(since / ShellFill::kPop, 0.0f, 1.0f);   // a ring runs out from a fresh tick
                if (pop < 1.0f) dl->AddCircle(c, r * (1.0f + 1.6f * pop), imcol(th.accent, 0.9f * (1.0f - pop)), 24, px(2.0f));
                dl->AddCircleFilled(c, (r + px(1.0f)) * (1.0f + 0.35f * std::sin(3.14159f * pop)), imcol(th.accent), 24);
                const ImVec2 tick[3] = {ImVec2(c.x - r * 0.50f, c.y + r * 0.02f), ImVec2(c.x - r * 0.12f, c.y + r * 0.42f), ImVec2(c.x + r * 0.55f, c.y - r * 0.40f)};
                dl->AddPolyline(tick, 3, imcol(th.accent_text), 0, std::max(1.0f, r * 0.34f));
            } else dl->AddCircle(c, r, imcol(th.text_muted, 0.8f), 24, px(1.3f));
            ImFont* face = done ? g_shell_strong : nullptr;
            const char* name = ui_text(p->place[i].name);
            const float tx = c.x + r + px(11.0f);
            float fit = k;
            const float full = shell_text_size(face, name, nullptr, k).x;
            if (full > x1 - tx) fit = k * (x1 - tx) / full;
            const float th_ = shell_text_size(face, name, nullptr, fit).y;
            shell_text(dl, face, ImVec2(tx, y + (row - th_) * 0.5f), imcol(done ? th.text : th.text_muted), name, nullptr, fit);
        }
    }
    dl->PopClipRect();
    if (!replay) return;
    const ImVec2 ba(x0, b.y - px(12.0f) - px(32.0f)), bb(x1, b.y - px(12.0f));
    const ImVec2 back = ImGui::GetCursorScreenPos();
    ImGui::SetCursorScreenPos(ba);
    if (ImGui::InvisibleButton("##shell_puzzle_replay", ImVec2(bb.x - ba.x, bb.y - ba.y), ImGuiButtonFlags_EnableNav) && !f.on) f.start(st.earned, st.places, true);
    shell_nav_note(g_nav_chips);
    const bool lit = !f.on && (ImGui::IsItemHovered() || ImGui::IsItemFocused());
    ImGui::SetCursorScreenPos(back);
    dl->AddRectFilled(ba, bb, imcol(lit ? th.control_hovered : th.control), shell_corner(px(8.0f)));
    dl->AddRect(ba, bb, lit ? imcol(th.accent) : imcol(th.border), shell_corner(px(8.0f)), 0, px(lit ? 1.5f : 1.0f));
    const char* label = ui_text("Replay");
    const ImVec2 ls = shell_text_size(g_shell_strong, label);
    shell_text(dl, g_shell_strong, ImVec2((ba.x + bb.x - ls.x) * 0.5f, (ba.y + bb.y - ls.y) * 0.5f), imcol(f.on ? th.text_muted : th.text), label);
}

// Both, in [a, b], level with `middle`.
void shell_draw_puzzle(const LauncherTheme& th, ImVec2 a, ImVec2 b, float middle) {
    const ShellPuzzleArt& art = g_shell_puzzle;
    const LauncherPuzzleState st = shell_puzzle_state();
    const float gap = px(28.0f), least = px(230.0f);
    const float scale = std::min(std::min(b.y - a.y, px(690.0f)) / art.board_h, (b.x - a.x - gap - least) / art.board_w);
    if (scale <= 0.0f) return;
    const float w = art.board_w * scale, h = art.board_h * scale;
    const float card = std::min(b.x - a.x - gap - w, px(400.0f));
    const float x = a.x + (b.x - a.x - w - gap - card) * 0.5f, y = std::clamp(middle - h * 0.5f, a.y, std::max(a.y, b.y - h));
    shell_puzzle_fill(st);
    shell_draw_puzzle_board(th, ImVec2(x, y), scale);
    shell_draw_puzzle_pieces(th, st, ImVec2(x, y), scale, false);
    shell_draw_puzzle_card(th, st, ImVec2(x + w + gap, y), ImVec2(x + w + gap + card, y + h));
    if (g_shell_fill.on) shell_draw_puzzle_pieces(th, st, ImVec2(x, y), scale, true);
    shell_draw_puzzle_tip(th, ImVec2(x, y), ImVec2(x + w, y + h));
}
