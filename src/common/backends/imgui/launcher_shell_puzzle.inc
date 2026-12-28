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
    struct Shown { LauncherTexture tex{}; int x = 0, y = 0; } lines, holes, piece[LAUNCHER_PUZZLE_PIECES];
};
ShellPuzzleArt g_shell_puzzle;
double g_shell_puzzle_at[LAUNCHER_PUZZLE_PIECES];   // when each piece was first drawn, for its landing
unsigned g_shell_puzzle_seen = 0;

void shell_puzzle_free_shown() {
    ShellPuzzleArt& a = g_shell_puzzle;
    launcher_texture_free(&a.lines.tex);
    launcher_texture_free(&a.holes.tex);
    for (auto& p : a.piece) launcher_texture_free(&p.tex);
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

// The button under the list: every piece comes off the board into a loose pile,
// then goes back one at a time. Only for show; the save is never touched.
struct ShellReseat {
    static constexpr float kLift = 0.45f, kPile = 0.75f, kEach = 0.12f, kFly = 0.45f;   // seconds
    bool on = false;
    double at = 0.0;
    unsigned landed = 0;
    int order[LAUNCHER_PUZZLE_PIECES], pile[LAUNCHER_PUZZLE_PIECES];   // when it goes home, whose hole it lies over
    ImVec2 slide[LAUNCHER_PUZZLE_PIECES];
    float turn[LAUNCHER_PUZZLE_PIECES];
};
ShellReseat g_shell_reseat;
void shell_reseat_start() {
    static std::minstd_rand dice((unsigned)std::time(nullptr));
    ShellReseat& r = g_shell_reseat;
    const int n = launcher_theme_game_puzzle()->pieces;
    const auto roll = [&](float reach) { return std::uniform_real_distribution<float>(-reach, reach)(dice); };
    for (int i = 0; i < n; ++i) {
        r.order[i] = r.pile[i] = i;
        r.slide[i] = ImVec2(roll(0.06f), roll(0.05f));
        r.turn[i] = roll(0.7f);
    }
    std::shuffle(r.order, r.order + n, dice);
    std::shuffle(r.pile, r.pile + n, dice);
    for (int i = 0; i < n; ++i) if (r.pile[i] == i) std::swap(r.pile[i], r.pile[(i + 1) % n]);   // none stays put
    r.landed = 0;
    r.at = ImGui::GetTime();
    r.on = true;
}

LauncherPuzzleState shell_puzzle_state() {
    const ShellSave& s = g_shell_cards.save;
    LauncherPuzzleState st;
    launcher_puzzle_read(launcher_theme_game_puzzle(), s.found ? s.block.data() : nullptr, s.found ? s.block.size() : 0, &st);
    return st;
}

// The board at `o`, `scale` to each of the art's pixels.
void shell_draw_puzzle_board(const LauncherTheme& th, const LauncherPuzzleState& st, ImVec2 o, float scale) {
    shell_puzzle_fit(scale);
    const ShellPuzzleArt& a = g_shell_puzzle;
    const LauncherPuzzle* p = launcher_theme_game_puzzle();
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

    const bool still = ui_motion::reduced();
    const double now = ImGui::GetTime();
    ShellReseat& re = g_shell_reseat;
    int count = 0, last = 0;
    for (int i = 0; i < p->pieces; ++i) count += st.earned >> i & 1;
    if (re.on && (still || now - re.at > ShellReseat::kPile + ShellReseat::kEach * count + ShellReseat::kFly)) re.on = false;
    if (re.on) ui_motion::mark_busy();

    // Where each piece is this frame. At rest it lies in its hole, or if it is
    // won but still to be put there, loose over it and a little askew.
    struct Pose { ImVec2 mid; float turn = 0, grow = 1, lift = 0, seen = 1; int layer = 0; } pose[LAUNCHER_PUZZLE_PIECES];
    const auto middle = [&](int i) {
        const ShellPuzzleArt::Shown& s = a.piece[i];
        return ImVec2(o.x + s.x + s.tex.w * 0.5f, o.y + s.y + s.tex.h * 0.5f);
    };
    for (int i = 0; i < p->pieces; ++i) {
        const unsigned bit = 1u << i;
        if (!(st.earned & bit)) continue;
        const bool loose = !(st.placed & bit);
        if (!(g_shell_puzzle_seen & bit)) { g_shell_puzzle_seen |= bit; g_shell_puzzle_at[i] = now + 0.045 * last; }
        ++last;
        Pose& q = pose[i];
        q.mid = middle(i);
        q.turn = loose ? (i % 2 ? 0.10f : -0.10f) : 0.0f;
        q.lift = loose ? scale * 2.0f : 0.0f;
        q.layer = loose;
        const float t = still ? 1.0f : std::clamp((float)((now - g_shell_puzzle_at[i]) / 0.38), 0.0f, 1.0f);
        if (t < 1.0f) {   // dropping in when the page first shows it
            ui_motion::mark_busy();
            q.seen = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
            q.grow = 1.0f + 0.12f * (1.0f - q.seen);
            q.lift = std::max(q.lift, scale * 6.0f * (1.0f - q.seen));
        }
        if (!re.on) continue;
        int turn_at = 0;   // its turn to go home, among the pieces there are
        for (int k = 0; k < p->pieces; ++k) turn_at += (st.earned >> k & 1) && re.order[k] < re.order[i];
        const float out = std::clamp((float)((now - re.at) / ShellReseat::kLift), 0.0f, 1.0f);
        const float home = std::clamp((float)((now - re.at - ShellReseat::kPile - ShellReseat::kEach * turn_at) / ShellReseat::kFly), 0.0f, 1.0f);
        if (home >= 1.0f) {
            if (!(re.landed & bit)) { re.landed |= bit; ui_sound::emit(ui_sound::Cue::Hover, count > 1 ? turn_at / (float)(count - 1) : 0.5f); }
            continue;
        }
        // Off the board into a loose pile, then back one at a time: up, across, down.
        // The pile keeps to the board, whichever way its pieces are turned.
        ImVec2 pile = middle(re.pile[i]);
        const LauncherTexture& tex = a.piece[i].tex;
        const float co = std::fabs(std::cos(re.turn[i])), si = std::fabs(std::sin(re.turn[i]));
        const float rx = std::min((tex.w * co + tex.h * si) * 0.46f, (e.x - o.x) * 0.5f), ry = std::min((tex.w * si + tex.h * co) * 0.46f, (e.y - o.y) * 0.5f);
        pile.x = std::clamp(pile.x + re.slide[i].x * a.board_w * scale, o.x + rx, e.x - rx);
        pile.y = std::clamp(pile.y + re.slide[i].y * a.board_h * scale, o.y + ry, e.y - ry);
        const float away = (1.0f - (1.0f - out) * (1.0f - out) * (1.0f - out)) * (1.0f - home * home * (3.0f - 2.0f * home));
        const float hop = std::max(std::sin(3.14159f * out), std::sin(3.14159f * home));
        q.mid.x += (pile.x - q.mid.x) * away;
        q.mid.y += (pile.y - q.mid.y) * away;
        q.turn += (re.turn[i] - q.turn) * away;
        q.grow = 1.0f + 0.10f * hop;
        q.lift += (scale * 2.0f - q.lift) * away + scale * 5.0f * hop;
        q.layer = home > 0.0f ? 3 : 2;
    }
    const auto quad = [&](const LauncherTexture& t, const Pose& q, ImVec2 by, ImU32 tint) {
        const float co = std::cos(q.turn) * q.grow, si = std::sin(q.turn) * q.grow, w = t.w * 0.5f, h = t.h * 0.5f;
        const auto at = [&](float x, float y) { return ImVec2(q.mid.x + by.x + x * co - y * si, q.mid.y + by.y + x * si + y * co); };
        dl->AddImageQuad(tid(t), at(-w, -h), at(w, -h), at(w, h), at(-w, h), ImVec2(0, 0), ImVec2(1, 0), ImVec2(1, 1), ImVec2(0, 1), tint);
    };
    // A piece lifted from the top row reaches a little over the page's edge.
    const ImVec2 cmin = dl->GetClipRectMin(), cmax = dl->GetClipRectMax();
    dl->PushClipRect(ImVec2(cmin.x, cmin.y - px(24.0f)), cmax);
    for (int layer = 0; layer < 4; ++layer)
        for (int i = 0; i < p->pieces; ++i) {
            const Pose& q = pose[i];
            if (!(st.earned >> i & 1) || q.layer != layer || q.seen <= 0.0f) continue;
            if (q.lift > 0.5f)   // its own shadow while it is off the board
                for (int k = 1; k <= 3; ++k)
                    quad(a.piece[i].tex, q, ImVec2(q.lift * 0.25f * k, q.lift * 0.45f * k), IM_COL32(0, 0, 0, (int)(52 * q.seen)));
            quad(a.piece[i].tex, q, ImVec2(0, -q.lift), IM_COL32(255, 255, 255, (int)(255 * q.seen)));
        }
    dl->PopClipRect();
    g_shell_puzzle_seen &= st.earned;   // a piece that comes back (another save) lands again
    shell_corners(dl, th, o, e);
}

// Beside the board: how far the save is, and where pieces are still to be won.
void shell_draw_puzzle_card(const LauncherTheme& th, const LauncherPuzzleState& st, ImVec2 a, ImVec2 b) {
    const LauncherPuzzle* p = launcher_theme_game_puzzle();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    shell_card_rect(dl, th, a, b);
    dl->PushClipRect(a, b, true);
    const float pad = std::min(px(24.0f), (b.x - a.x) * 0.08f), x0 = a.x + pad, x1 = b.x - pad, w = x1 - x0;
    const float line = ImGui::GetTextLineHeight();
    const bool all = st.found && st.won >= p->pieces, finished = all && st.on_board >= p->pieces;
    char buf[96];
    float y = a.y + px(18.0f);
    // Nothing to put back without a piece, nor to watch without motion.
    const bool reseat = st.earned && !ui_motion::reduced();
    const float foot = reseat ? px(42.0f) : 0.0f;
    // A line that shrinks to fit its width; returns its height.
    const auto put = [&](ImFont* f, float k, ImU32 c, const char* text) {
        const ImVec2 full = shell_text_size(f, text, nullptr, k);
        const float fit = full.x > w ? w / full.x : 1.0f;
        shell_text(dl, f, ImVec2(x0, y + full.y * (1.0f - fit) * 0.5f), c, text, nullptr, k * fit);
        return full.y;
    };
    if (finished) snprintf(buf, sizeof buf, "%s", ui_text("Puzzle complete"));
    else snprintf(buf, sizeof buf, "%d %s %d %s", st.won, ui_text("of"), p->pieces, ui_text("pieces"));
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
            const bool done = st.places >> i & 1;
            const ImVec2 c(x0 + r + px(1.0f), y + row * 0.5f);
            if (done) {
                dl->AddCircleFilled(c, r + px(1.0f), imcol(th.accent), 24);
                const ImVec2 tick[3] = {ImVec2(c.x - r * 0.50f, c.y + r * 0.02f), ImVec2(c.x - r * 0.12f, c.y + r * 0.42f), ImVec2(c.x + r * 0.55f, c.y - r * 0.40f)};
                dl->AddPolyline(tick, 3, imcol(th.accent_text), 0, std::max(1.0f, r * 0.34f));
            } else dl->AddCircle(c, r, imcol(th.text_muted, 0.8f), 24, px(1.3f));
            ImFont* f = done ? g_shell_strong : nullptr;
            const char* name = ui_text(p->place[i].name);
            const float tx = c.x + r + px(11.0f);
            float fit = k;
            const float full = shell_text_size(f, name, nullptr, k).x;
            if (full > x1 - tx) fit = k * (x1 - tx) / full;
            const float th_ = shell_text_size(f, name, nullptr, fit).y;
            shell_text(dl, f, ImVec2(tx, y + (row - th_) * 0.5f), imcol(done ? th.text : th.text_muted), name, nullptr, fit);
        }
    }
    dl->PopClipRect();
    if (!reseat) return;
    const ImVec2 ba(x0, b.y - px(12.0f) - px(32.0f)), bb(x1, b.y - px(12.0f));
    const ImVec2 back = ImGui::GetCursorScreenPos();
    ImGui::SetCursorScreenPos(ba);
    if (ImGui::InvisibleButton("##shell_reseat", ImVec2(bb.x - ba.x, bb.y - ba.y), ImGuiButtonFlags_EnableNav) && !g_shell_reseat.on) shell_reseat_start();
    shell_nav_note(g_nav_chips);
    const bool lit = !g_shell_reseat.on && (ImGui::IsItemHovered() || ImGui::IsItemFocused());
    ImGui::SetCursorScreenPos(back);
    dl->AddRectFilled(ba, bb, imcol(lit ? th.control_hovered : th.control), shell_corner(px(8.0f)));
    dl->AddRect(ba, bb, lit ? imcol(th.accent) : imcol(th.border), shell_corner(px(8.0f)), 0, px(lit ? 1.5f : 1.0f));
    const char* label = ui_text("Reseat pieces");
    const ImVec2 ls = shell_text_size(g_shell_strong, label);
    shell_text(dl, g_shell_strong, ImVec2((ba.x + bb.x - ls.x) * 0.5f, (ba.y + bb.y - ls.y) * 0.5f), imcol(g_shell_reseat.on ? th.text_muted : th.text), label);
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
    shell_draw_puzzle_board(th, st, ImVec2(x, y), scale);
    shell_draw_puzzle_card(th, st, ImVec2(x + w + gap, y), ImVec2(x + w + gap + card, y + h));
}
