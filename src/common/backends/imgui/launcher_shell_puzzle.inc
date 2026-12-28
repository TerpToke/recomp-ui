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
    // The pieces on the board first, then those won but still to be put there:
    // these lie loose over their place, a little askew.
    int order = 0;
    for (int loose = 0; loose < 2; ++loose)
        for (int i = 0; i < p->pieces; ++i) {
            const unsigned bit = 1u << i;
            if (!(st.earned & bit) || ((st.placed & bit) == 0) != (loose == 1)) continue;
            if (!(g_shell_puzzle_seen & bit)) { g_shell_puzzle_seen |= bit; g_shell_puzzle_at[i] = now + 0.045 * order; }
            ++order;
            const float t = still ? 1.0f : std::clamp((float)((now - g_shell_puzzle_at[i]) / 0.38), 0.0f, 1.0f);
            if (t < 1.0f) ui_motion::mark_busy();
            if (t <= 0.0f) continue;
            const float ease = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
            const ShellPuzzleArt::Shown& s = a.piece[i];
            const ImVec2 mid(o.x + s.x + s.tex.w * 0.5f, o.y + s.y + s.tex.h * 0.5f);
            const float lift = loose ? scale * 2.0f : scale * 6.0f * (1.0f - ease);
            const float turn = loose ? (i % 2 ? 0.10f : -0.10f) : 0.0f, grow = 1.0f + 0.12f * (1.0f - ease);
            if (lift > 0.5f)
                for (int k = 1; k <= 3; ++k) {   // its own shadow while it is off the board
                    const int from = dl->VtxBuffer.Size;
                    put(s, IM_COL32(0, 0, 0, (int)(52 * ease)), ImVec2(lift * 0.25f * k, lift * 0.45f * k));
                    shell_transform_since(dl, from, mid, turn, grow);
                }
            const int from = dl->VtxBuffer.Size;
            put(s, IM_COL32(255, 255, 255, (int)(255 * ease)), ImVec2(0, -lift));
            if (turn != 0.0f || grow != 1.0f) shell_transform_since(dl, from, mid, turn, grow);
        }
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
        const float row = std::min((b.y - px(12.0f) - y) / p->places, line + px(22.0f));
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
