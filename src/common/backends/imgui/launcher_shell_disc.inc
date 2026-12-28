/* launcher_shell_disc.inc -- the shell page with everything on the game's disc
 * ([disc] in theme_game.ini), for launcher_shell.inc. The index the title ships
 * (launcher_disc_index.h) says what is where. All of it is read from the disc the
 * player chose, as it is looked at, and kept only in memory. */

constexpr int kShellDiscThumb = 192;       // a model's, square; the rest are this wide
constexpr double kShellDiscPatience = 0.3; // seconds before it says it is reading

struct ShellDiscPicture {
    std::vector<uint8_t> rgba;
    int w = 0, h = 0;
};

// Something read, on its way to the page.
struct ShellDiscRead {
    enum What { Thumb, Stage, Sound, Frame };
    What what = Thumb;
    int item = -1;
    unsigned look = 0;   // which choice of the page's it answers; not for a thumb
    bool ok = false;
    std::vector<ShellDiscPicture> pictures;   // a view's own, then its layers
    PsxModel* model = nullptr;
    PsxStr movie{};
    ShellFindClip clip;
};

// Reads the disc on a thread of its own, so a slow one never holds the page
// up. In order: the movie frame due now, what was just chosen, then pictures
// for the list, which it is given anew every frame.
class ShellDiscReader {
public:
    ~ShellDiscReader() { stop(); }
    void start(const std::string& disc, std::vector<const LauncherDiscItem*> items) {
        stop();
        items_ = std::move(items);
        quit_ = failed_ = false;
        chosen_ = thumbing_ = frame_ = -1;
        try {
            thread_ = std::thread([this, disc] { run(disc); });
        } catch (const std::system_error&) {
            failed_ = true;
        }
    }
    void stop() {
        {
            std::lock_guard<std::mutex> lk(mu_);
            quit_ = true;
        }
        wake_.notify_all();
        if (thread_.joinable()) thread_.join();
        for (ShellDiscRead& r : done_) psx_model_free(r.model);
        done_.clear();
        thumbs_.clear();
        movie_ = PsxStr();
    }
    bool failed() {
        std::lock_guard<std::mutex> lk(mu_);
        return failed_;
    }
    unsigned choose(int item) {
        std::lock_guard<std::mutex> lk(mu_);
        chosen_ = item;
        frame_ = -1;
        wake_.notify_all();
        return ++look_;
    }
    void frame(int n) {
        std::lock_guard<std::mutex> lk(mu_);
        frame_ = n;
        wake_.notify_all();
    }
    void thumbs(std::vector<int> items) {
        std::lock_guard<std::mutex> lk(mu_);
        items.erase(std::remove(items.begin(), items.end(), thumbing_), items.end());
        thumbs_ = std::move(items);
        if (!thumbs_.empty()) wake_.notify_all();
    }
    bool take(ShellDiscRead& out) {
        std::lock_guard<std::mutex> lk(mu_);
        if (done_.empty()) return false;
        out = std::move(done_.front());
        done_.pop_front();
        return true;
    }

private:
    void run(const std::string& path) {
        PsxDisc* d = psx_disc_open(path.c_str());
        std::unique_lock<std::mutex> lk(mu_);
        failed_ = !d;
        while (d && !quit_) {
            ShellDiscRead r;
            r.look = look_;
            if (frame_ >= 0 && chosen_ < 0) {
                const int n = frame_;
                frame_ = -1;
                lk.unlock();
                r.what = ShellDiscRead::Frame;
                r.pictures.push_back(movie_frame(d, n));
                r.ok = !r.pictures[0].rgba.empty();
                lk.lock();
                if (r.ok && r.look == look_) done_.push_back(std::move(r));
            } else if (chosen_ >= 0) {
                r.item = chosen_;
                chosen_ = -1;
                const LauncherDiscItem& it = *items_[r.item];
                lk.unlock();
                r.what = ShellDiscRead::Stage;
                const bool sound = stage(d, it, r);
                ShellDiscRead s;
                s.what = ShellDiscRead::Sound;
                s.item = r.item;
                s.look = r.look;
                lk.lock();
                done_.push_back(std::move(r));   // a movie's first picture doesn't wait for its sound
                if (!sound) continue;
                lk.unlock();
                PsxXaSound x{};
                s.ok = psx_xa_read(d, it.file.c_str(), movie_.channel, &x) != 0;
                if (s.ok) s.clip = shell_find_clip(x);
                lk.lock();
                done_.push_back(std::move(s));
            } else if (!thumbs_.empty()) {
                thumbing_ = r.item = thumbs_.front();
                thumbs_.erase(thumbs_.begin());
                lk.unlock();
                r.pictures.push_back(thumb(d, *items_[r.item]));
                r.ok = !r.pictures[0].rgba.empty();
                lk.lock();
                done_.push_back(std::move(r));
                thumbing_ = -1;
            } else {
                wake_.wait(lk);
            }
        }
        lk.unlock();
        psx_disc_close(d);
    }

    static std::vector<uint8_t> bytes(PsxDisc* d, const LauncherDiscItem& it, uint32_t offset, size_t size) {
        std::vector<uint8_t> b(size);
        if (psx_disc_read_file(d, it.file.c_str(), offset, b.data(), size) != size) b.clear();
        return b;
    }
    ShellDiscPicture movie_frame(PsxDisc* d, int n) const {
        ShellDiscPicture p;
        p.rgba.resize((size_t)movie_.w * movie_.h * 4u);
        p.w = movie_.w;
        p.h = movie_.h;
        if (p.rgba.empty() || !psx_str_frame(d, &movie_, n, p.rgba.data())) p.rgba.clear();
        return p;
    }
    static ShellDiscPicture view(PsxDisc* d, const LauncherDiscItem& it) {
        ShellDiscPicture p;
        const std::vector<uint8_t> b = bytes(d, it, it.offset, it.size);
        p.rgba.resize((size_t)it.w * it.h * 4u);
        p.w = it.w;
        p.h = it.h;
        if (b.empty() || !psx_bs_decode(b.data(), b.size(), it.w, it.h, p.rgba.data())) p.rgba.clear();
        return p;
    }
    // All of a TIM's pictures side by side, each pixel a square of them so it
    // stays sharp however large it is shown.
    static ShellDiscPicture tim(PsxDisc* d, const LauncherDiscItem& it) {
        std::vector<ShellDiscPicture> each;
        int w = 0, h = 0;
        const PsxTimPart part = {it.part[0], it.part[1], it.part[2], it.part[3], it.part[4], it.part[5], it.part[6]};
        const std::vector<uint8_t> b = bytes(d, it, it.offset, it.size);
        size_t at = 0;
        for (int i = 0; i < it.count; ++i, at += psx_tim_size(b.data() + at, b.size() - at)) {
            ShellDiscPicture p;
            uint8_t* px = b.empty() ? nullptr : psx_tim_decode(b.data() + at, b.size() - at, it.part[0] ? &part : nullptr, &p.w, &p.h);
            if (!px) return {};
            p.rgba.assign(px, px + (size_t)p.w * p.h * 4u);
            free(px);
            w += p.w + (i ? 4 : 0);
            h = std::max(h, p.h);
            each.push_back(std::move(p));
        }
        const int by = std::clamp(768 / std::max(w, h), 1, 16);
        ShellDiscPicture out;
        out.w = w * by;
        out.h = h * by;
        out.rgba.assign((size_t)out.w * out.h * 4u, 0);
        int x0 = 0;
        for (const ShellDiscPicture& p : each) {
            for (int y = 0; y < p.h * by; ++y)
                for (int x = 0; x < p.w * by; ++x)
                    memcpy(&out.rgba[((size_t)y * out.w + x0 + x) * 4u], &p.rgba[((size_t)(y / by) * p.w + x / by) * 4u], 4);
            x0 += (p.w + 4) * by;
        }
        return out;
    }
    // Returns whether it is a movie with sound still to come.
    bool stage(PsxDisc* d, const LauncherDiscItem& it, ShellDiscRead& r) {
        switch (it.kind) {
            case LauncherDiscItem::Movie:
                if (!psx_str_open(d, it.file.c_str(), &movie_)) return false;
                r.movie = movie_;
                r.pictures.push_back(movie_frame(d, 0));
                r.ok = !r.pictures[0].rgba.empty();
                return r.ok && movie_.channel >= 0;
            case LauncherDiscItem::Model: {
                const std::vector<uint8_t> b = bytes(d, it, it.offset, it.size);
                r.model = b.empty() ? nullptr : psx_model_parse(b.data(), b.size());
                r.ok = r.model != nullptr;
                break;
            }
            case LauncherDiscItem::View:
                r.pictures.push_back(view(d, it));
                r.ok = !r.pictures[0].rgba.empty();
                for (const LauncherDiscLayer& l : it.layers) {
                    ShellDiscPicture p;
                    p.w = it.w;
                    p.h = it.h;
                    p.rgba.assign((size_t)it.w * it.h * 4u, 0);
                    const std::vector<uint8_t> b = bytes(d, it, l.offset, l.size), tiles = bytes(d, it, l.tiles, l.tiles_size), colours = bytes(d, it, l.palette, 512);
                    if (!b.empty() && !tiles.empty() && !colours.empty() && psx_layer_draw(b.data(), b.size(), tiles.data(), tiles.size(), colours.data(), p.rgba.data(), it.w, it.h))
                        r.pictures.push_back(std::move(p));
                }
                break;
            case LauncherDiscItem::Tim:
                r.pictures.push_back(tim(d, it));
                r.ok = !r.pictures[0].rgba.empty();
                break;
            case LauncherDiscItem::Voice: {
                PsxXaSound s{};
                r.ok = psx_xa_read(d, it.file.c_str(), it.channel, &s) != 0;
                if (r.ok) r.clip = shell_find_clip(s);
                break;
            }
            case LauncherDiscItem::Tune:
            case LauncherDiscItem::Kit: {
                PsxVab* bank = psx_vab_open(d, it.file.c_str(), it.vh, it.vb);
                if (!bank) break;
                PsxXaSound s{};
                if (it.kind == LauncherDiscItem::Tune) {
                    if (psx_vab_tune(bank, d, it.file.c_str(), it.seq, 0, 0, &s)) r.clip = shell_find_clip(s);
                } else {
                    for (int k = 0; k < psx_vab_sounds(bank); ++k)
                        if (psx_vab_sound(bank, k, &s)) r.clip.pads.push_back(shell_find_clip(s));
                }
                psx_vab_free(bank);
                r.ok = r.clip.on_stage().samples != nullptr;
                break;
            }
            case LauncherDiscItem::File: r.ok = true; break;
        }
        return false;
    }
    // As small as the list shows it: a wide picture squeezed to a TV's shape.
    static ShellDiscPicture small(const ShellDiscPicture& p) {
        ShellDiscPicture out;
        if (p.rgba.empty()) return out;
        out.w = kShellDiscThumb;
        out.h = kShellDiscThumb * 3 / 4;
        out.rgba.resize((size_t)out.w * out.h * 4u);
        for (int y = 0; y < out.h; ++y)
            for (int x = 0; x < out.w; ++x) {
                const int x0 = x * p.w / out.w, x1 = std::max(x0 + 1, (x + 1) * p.w / out.w);
                const int y0 = y * p.h / out.h, y1 = std::max(y0 + 1, (y + 1) * p.h / out.h);
                int sum[3] = {0, 0, 0};
                for (int j = y0; j < y1; ++j)
                    for (int i = x0; i < x1; ++i)
                        for (int k = 0; k < 3; ++k) sum[k] += p.rgba[((size_t)j * p.w + i) * 4u + k];
                uint8_t* o = &out.rgba[((size_t)y * out.w + x) * 4u];
                for (int k = 0; k < 3; ++k) o[k] = (uint8_t)(sum[k] / ((x1 - x0) * (y1 - y0)));
                o[3] = 255;
            }
        return out;
    }
    static ShellDiscPicture thumb(PsxDisc* d, const LauncherDiscItem& it) {
        if (it.kind == LauncherDiscItem::View) return small(view(d, it));
        if (it.kind == LauncherDiscItem::Tim) return tim(d, it);
        ShellDiscPicture p;
        if (it.kind == LauncherDiscItem::Movie) {
            PsxStr s;
            if (!psx_str_open(d, it.file.c_str(), &s)) return p;
            p.w = s.w;
            p.h = s.h;
            p.rgba.resize((size_t)s.w * s.h * 4u);
            if (!psx_str_frame(d, &s, std::min((int)(it.at * s.fps), s.frames - 1), p.rgba.data())) p.rgba.clear();
            return small(p);
        }
        if (it.kind != LauncherDiscItem::Model) return p;
        const std::vector<uint8_t> b = bytes(d, it, it.offset, it.size);
        PsxModel* m = b.empty() ? nullptr : psx_model_parse(b.data(), b.size());
        if (!m) return p;
        PsxModelView v{};
        const PsxModelStep* steps = nullptr;
        if (psx_model_move(m, 0, &steps)) {
            v.first = v.last = v.from = v.to = steps[0].pose;
            v.skin = steps[0].skin;
        }
        const bool flat = psx_model_aspect(m, v.first, v.last, 0) > 8.0f;
        v.yaw = flat ? kShellFindYawFlat : -0.45f;
        v.pitch = flat ? kShellFindPitchFlat : kShellFindPitch;
        v.zoom = 1.0f;
        p.w = p.h = kShellDiscThumb;
        p.rgba.resize((size_t)p.w * p.h * 4u);
        if (!psx_model_render(m, &v, p.rgba.data(), p.w, p.h)) p.rgba.clear();
        psx_model_free(m);
        return p;
    }

    std::thread thread_;
    std::mutex mu_;   // over everything below but items_ and movie_
    std::condition_variable wake_;
    std::vector<const LauncherDiscItem*> items_;   // set before the thread starts
    PsxStr movie_{};                               // the thread's
    bool quit_ = true, failed_ = false;
    int chosen_ = -1, frame_ = -1, thumbing_ = -1;
    unsigned look_ = 0;
    std::vector<int> thumbs_;
    std::deque<ShellDiscRead> done_;
};

struct ShellDisc {
    bool loaded = false;         // the index
    LauncherDiscIndex index;
    std::vector<const LauncherDiscItem*> items;   // all tabs', one after the other
    std::vector<int> first, open;                 // each tab's first, and the one it has open
    std::vector<char> hidden;                     // whether it is one of the finds
    int tab = 0;
    std::string disc;            // what is being read; empty = none
    ShellDiscReader reader;
    struct Thumb { LauncherTexture t{}; bool asked = false; };
    std::vector<Thumb> thumbs;

    // The stage.
    int item = -1;
    unsigned look = 0;
    double since = 0.0;          // when it was chosen
    bool ready = false, ok = false;
    std::vector<LauncherTexture> pictures;   // a movie's frame, or a view and its layers
    std::vector<char> front;     // the layers switched on
    PsxModel* model = nullptr;
    int move = 0;                // past the last: every pose
    bool in_place = false;
    std::vector<PsxModelStep> every;
    PsxStr movie{};
    ShellFindClip clip;
    bool heard = false;          // the movie's sound is in, or it has none
    bool playing = false, start = false, silent = false;   // `start`: once it can
    double at = 0.0;             // seconds in
    int frame = -1;              // the last asked for
    int seen = 0;                // the last frame the page was drawn in
};
ShellDisc g_shell_disc;

void shell_disc_fill(LauncherDiscIndex index) {
    ShellDisc& s = g_shell_disc;
    s.loaded = true;
    s.index = std::move(index);
    s.index.tabs.erase(std::remove_if(s.index.tabs.begin(), s.index.tabs.end(), [](const LauncherDiscTab& t) { return t.items.empty(); }),
                       s.index.tabs.end());
    const LauncherFinds* finds = launcher_theme_game_finds();
    for (const LauncherDiscTab& t : s.index.tabs) {
        s.first.push_back((int)s.items.size());
        s.open.push_back((int)s.items.size());
        for (const LauncherDiscItem& it : t.items) {
            bool hidden = false;
            const auto same = [&](const char* file) { return it.file == file; };
            if (it.kind == LauncherDiscItem::Model)
                for (int i = 0; i < finds->count; ++i)
                    hidden |= finds->model[i].list != LAUNCHER_FIND_MOVE && finds->model[i].offset == it.offset && same(finds->model[i].file);
            if (it.kind == LauncherDiscItem::View)
                for (int i = 0; i < finds->pictures; ++i) hidden |= finds->picture[i].offset == it.offset && same(finds->picture[i].file);
            for (int i = 0; i < finds->sounds; ++i) {
                const LauncherFindSound& f = finds->sound[i];
                if (f.only || !same(f.file)) continue;
                hidden |= it.kind == LauncherDiscItem::Voice && f.kind == LAUNCHER_FIND_CHANNEL && f.channel == it.channel;
                hidden |= it.kind == LauncherDiscItem::Tune && f.kind == LAUNCHER_FIND_TUNE && f.seq == it.seq;
                hidden |= it.kind == LauncherDiscItem::Kit && f.kind == LAUNCHER_FIND_KIT && f.vh == it.vh;
            }
            s.items.push_back(&it);
            s.hidden.push_back(hidden);
        }
    }
    s.thumbs.resize(s.items.size());
}

bool shell_disc_offered() {
    const char* index = launcher_theme_game_disc()->index;
    if (!g_shell_disc.loaded) shell_disc_fill(index[0] ? launcher_disc_index_load(shell_asset(index)) : LauncherDiscIndex());
    return !g_shell_disc.items.empty();
}

void shell_disc_hush() {
    ShellDisc& s = g_shell_disc;
    if (s.playing) ui_sound::engine().stop_clip();
    s.playing = s.start = false;
}

void shell_disc_clear_stage() {
    ShellDisc& s = g_shell_disc;
    shell_disc_hush();
    for (LauncherTexture& t : s.pictures) launcher_texture_free(&t);
    s.pictures.clear();
    s.front.clear();
    psx_model_free(s.model);
    s.model = nullptr;
    s.clip = ShellFindClip();
    s.movie = PsxStr();
    s.ready = s.ok = s.heard = s.silent = false;
    s.at = 0.0;
    s.frame = -1;
    s.move = 0;
    s.item = -1;
}

// Every frame, whatever page is up: a movie or a sound stops with its page.
void shell_disc_tick() {
    if (g_shell_disc.playing && ImGui::GetFrameCount() > g_shell_disc.seen + 1) shell_disc_hush();
}

void shell_disc_forget_disc() {
    ShellDisc& s = g_shell_disc;
    shell_disc_clear_stage();
    s.reader.stop();
    for (ShellDisc::Thumb& t : s.thumbs) {
        launcher_texture_free(&t.t);
        t = ShellDisc::Thumb();
    }
    s.disc.clear();
}

void shell_disc_release() {
    ShellDisc& s = g_shell_disc;
    shell_disc_forget_disc();
    s.items.clear();
    s.first.clear();
    s.open.clear();
    s.hidden.clear();
    s.thumbs.clear();
    s.index = LauncherDiscIndex();
    s.tab = 0;
    s.loaded = false;
}

void shell_disc_play(double at = 0.0) {
    ShellDisc& s = g_shell_disc;
    const ShellFindClip& c = s.clip.on_stage();
    s.at = at;
    s.start = false;
    s.silent = c.samples && at < c.seconds && !ui_sound::engine().play_clip(c.samples, c.sides, c.rate, at);
    s.playing = s.movie.frames > 0 || (c.samples && !s.silent);   // a movie plays on without
}

// Puts one on the stage; `start` plays it as soon as it is read.
void shell_disc_show(int item, bool start) {
    ShellDisc& s = g_shell_disc;
    shell_disc_clear_stage();
    s.item = s.open[s.tab] = item;
    s.start = start;
    s.since = ImGui::GetTime();
    s.look = s.reader.choose(item);
    // The models' stage is the finds' own: how it is turned, and its switches.
    ShellFinds& f = g_shell_finds;
    f.pose = f.worn = 0.0f;
    f.drawn_at = -1.0;
    shell_finds_face_front(f);
}

void shell_disc_poll(LauncherModel* m) {
    ShellDisc& s = g_shell_disc;
    const std::string disc = shell_disc_needed(m) ? std::string() : std::string(m->rom_full);
    if (disc != s.disc) {
        shell_disc_forget_disc();
        s.disc = disc;
        if (!disc.empty()) s.reader.start(disc, s.items);
    }
    for (ShellDiscRead r; s.reader.take(r); r = ShellDiscRead()) {
        if (r.what == ShellDiscRead::Thumb) {
            ShellDisc::Thumb& t = s.thumbs[r.item];
            if (!t.asked && r.ok) t.t = launcher_texture_from_rgba(r.pictures[0].rgba.data(), r.pictures[0].w, r.pictures[0].h);
            t.asked = true;   // one that can't be read isn't tried again
            continue;
        }
        if (r.look != s.look || s.item < 0) {   // of something no longer on the stage
            psx_model_free(r.model);
            continue;
        }
        if (r.what == ShellDiscRead::Frame) {
            launcher_texture_update(&s.pictures[0], r.pictures[0].rgba.data(), r.pictures[0].w, r.pictures[0].h);
            continue;
        }
        if (r.what == ShellDiscRead::Sound) {
            s.clip = std::move(r.clip);
            s.heard = true;
        } else {
            s.ready = true;
            s.ok = r.ok;
            s.model = r.model;
            s.movie = r.movie;
            s.clip = std::move(r.clip);
            s.heard = s.movie.channel < 0;
            if (r.ok) for (const ShellDiscPicture& p : r.pictures) s.pictures.push_back(launcher_texture_from_rgba(p.rgba.data(), p.w, p.h));
            s.front.assign(s.pictures.empty() ? 0 : s.pictures.size() - 1, 0);
            if (s.model) {
                s.every.resize((size_t)psx_model_frames(s.model));
                for (size_t i = 0; i < s.every.size(); ++i) s.every[i] = {(int)i, 0};
                shell_finds_face_front(g_shell_finds, psx_model_aspect(s.model, 0, 0, 0) > 8.0f);
            }
        }
        if (s.start && s.ok && (s.movie.frames ? s.heard : s.clip.on_stage().samples != nullptr)) shell_disc_play();
    }
}

constexpr float kShellDiscButton = 40.0f, kShellDiscGap = 14.0f;    // under a movie: its Play, and the room over it
constexpr float kShellDiscPiece = 32.0f, kShellDiscPieceGap = 12.0f;   // and under a view: its pieces' switches

void shell_disc_movie(const LauncherTheme& th, ImVec2 a, ImVec2 b) {
    ShellDisc& s = g_shell_disc;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float line = ImGui::GetTextLineHeight(), button = px(kShellDiscButton), foot = b.y - button;
    const double seconds = s.movie.frames / s.movie.fps;
    if (s.playing) {
        // Its sound keeps the time; past its end, or without one, the clock does.
        const double heard = ui_sound::engine().clip_position();
        s.at = heard >= 0.0 && !s.silent ? heard : s.at + ImGui::GetIO().DeltaTime;
        if (s.at >= seconds) {
            shell_disc_hush();
            s.at = seconds;
        }
        ui_motion::mark_busy();
    }
    const int due = std::min((int)(s.at * s.movie.fps), s.movie.frames - 1);
    if (due != s.frame) s.reader.frame(s.frame = due);

    const auto toggle = [&] {
        if (s.playing) shell_disc_hush();
        else shell_disc_play(s.at >= seconds ? 0.0 : s.at);
    };
    const auto [pa, pb] = shell_find_screen(a, ImVec2(b.x, foot - px(kShellDiscGap)));
    dl->AddImageRounded(tid(s.pictures[0]), pa, pb, ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, shell_picture_corner(px(6.0f)));
    ImGui::SetCursorScreenPos(pa);
    if (ImGui::InvisibleButton("##shell_disc_screen", ImVec2(pb.x - pa.x, pb.y - pa.y))) toggle();   // the mouse's; Play is the pad's
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

    if (shell_find_wide(pa, pb)) {   // the controls keep to its edges
        a.x = pa.x;
        b.x = pb.x;
    }
    const ShellFindSpot p = shell_find_button(th, 2600, s.playing, ImVec2(a.x, foot), ImVec2(a.x + px(118.0f), foot + button));
    shell_nav_note(g_nav_stage);
    if (p.pressed) toggle();
    const ImVec2 c(p.a.x + px(26.0f), foot + button * 0.5f);
    if (s.playing) for (const float x : {-6.0f, 1.5f}) dl->AddRectFilled(ImVec2(c.x + px(x), c.y - px(7.0f)), ImVec2(c.x + px(x + 4.5f), c.y + px(7.0f)), imcol(th.accent), px(1.0f));
    else shell_find_mark(dl, c, px(7.0f), false, imcol(th.accent));
    shell_text(dl, g_shell_bold, ImVec2(p.a.x + px(46.0f), foot + (button - line) * 0.5f), imcol(th.text), ui_text(s.playing ? "Pause" : "Play"));

    // How far in, and a line to press to go anywhere in it.
    const std::string time = shell_find_time((float)s.at) + " / " + shell_find_time((float)seconds);
    const float tx = p.b.x + px(18.0f), from = tx + ImGui::CalcTextSize("0:00 / 0:00").x + px(20.0f), to = b.x, y = foot + button * 0.5f;
    dl->AddText(ImVec2(tx, foot + (button - line) * 0.5f), imcol(th.text_muted), time.c_str());
    if (to - from < px(40.0f)) return;
    ImGui::SetCursorScreenPos(ImVec2(from, foot));
    ImGui::InvisibleButton("##shell_disc_time", ImVec2(to - from, button));
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    if (ImGui::IsItemActive()) {   // the picture follows the mouse; the sound comes in when it lets go
        const bool was = s.playing || s.start;
        shell_disc_hush();
        s.at = std::clamp((ImGui::GetIO().MousePos.x - from) / (to - from), 0.0f, 1.0f) * seconds;
        s.start = was;
    } else if (ImGui::IsItemDeactivated() && s.start) {
        shell_disc_play(std::min(s.at, seconds - 0.1));
    }
    const float done = from + (to - from) * (float)(s.at / seconds);
    dl->AddRectFilled(ImVec2(from, y - px(2.0f)), ImVec2(to, y + px(2.0f)), imcol(th.text_muted, 0.45f), px(2.0f));
    dl->AddRectFilled(ImVec2(from, y - px(2.0f)), ImVec2(done, y + px(2.0f)), imcol(th.accent2, 0.95f), px(2.0f));
    shell_firefly(dl, ImVec2(done, y), th, 1.0f);
}

void shell_disc_view(const LauncherTheme& th, ImVec2 a, ImVec2 b) {
    ShellDisc& s = g_shell_disc;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float line = ImGui::GetTextLineHeight(), tall = px(kShellDiscPiece);
    if (s.items[s.item]->kind == LauncherDiscItem::Tim) {
        const float mx = (b.x - a.x) * 0.08f, my = (b.y - a.y) * 0.08f;
        shell_image_fit(dl, s.pictures[0], ImVec2(a.x + mx, a.y + my), ImVec2(b.x - mx, b.y - my));
        return;
    }
    if (!s.front.empty()) b.y -= tall + px(kShellDiscPieceGap);   // what stands in front of it, a switch each
    const auto [pa, pb] = shell_find_screen(a, b);
    // They sit where the backdrop has the same thing painted, so it steps back for them.
    const bool dim = std::find(s.front.begin(), s.front.end(), 1) != s.front.end();
    dl->AddImageRounded(tid(s.pictures[0]), pa, pb, ImVec2(0, 0), ImVec2(1, 1), dim ? IM_COL32(56, 56, 56, 255) : IM_COL32_WHITE, shell_picture_corner(px(6.0f)));
    for (size_t i = 0; i < s.front.size(); ++i)
        if (s.front[i]) dl->AddImageRounded(tid(s.pictures[i + 1]), pa, pb, ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, shell_picture_corner(px(6.0f)));
    if (s.front.empty()) return;
    const float y = b.y + px(kShellDiscPieceGap);
    float x = shell_find_wide(pa, pb) ? pa.x : a.x;
    const char* label = ui_text("Pieces in front");
    dl->AddText(ImVec2(x, y + (tall - line) * 0.5f), imcol(th.text_muted), label);
    x += ImGui::CalcTextSize(label).x + px(14.0f);
    for (size_t i = 0; i < s.front.size(); ++i) {
        const ShellFindSpot p = shell_find_button(th, 2620 + (int)i, s.front[i] != 0, ImVec2(x, y), ImVec2(x + px(40.0f), y + tall));
        if (!i) shell_nav_note(g_nav_stage);
        const std::string n = std::to_string(i + 1);
        shell_text(dl, g_shell_bold, ImVec2(x + (px(40.0f) - shell_text_size(g_shell_bold, n.c_str()).x) * 0.5f, y + (tall - line) * 0.5f),
                   imcol(s.front[i] || p.hovered ? th.text : th.text_muted), n.c_str());
        if (p.pressed) s.front[i] = !s.front[i];
        x += px(46.0f);
    }
}

void shell_disc_model(const LauncherTheme& th, ImVec2 a, ImVec2 b) {
    ShellDisc& s = g_shell_disc;
    ShellFinds& f = g_shell_finds;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float line = ImGui::GetTextLineHeight(), foot = b.y - px(22.0f);
    const int moves = psx_model_moves(s.model), poses = psx_model_frames(s.model);
    const int choices = poses > 1 ? moves + 1 : moves;   // every move, then every pose
    const PsxModelStep* steps = s.every.data();
    int count = (int)s.every.size();
    if (s.move < moves) count = psx_model_move(s.model, s.move, &steps);
    LauncherFind e{};
    e.texture_first = e.texture_last = -1;
    e.first = e.last = steps[0].pose;
    for (int i = 1; i < count; ++i) {
        e.first = std::min(e.first, steps[i].pose);
        e.last = std::max(e.last, steps[i].pose);
    }
    e.in_place = s.in_place;
    float low = foot - px(16.0f);
    if (choices > 1) {   // which move, over the switches
        const float tall = px(34.0f), y = low - tall, side = px(44.0f);
        char label[64];
        if (s.move < moves) snprintf(label, sizeof label, "%s %d / %d", ui_text("Move"), s.move + 1, moves);
        else snprintf(label, sizeof label, "%s, %d", ui_text("Every pose"), poses);
        const float room = std::max(px(190.0f), shell_text_size(g_shell_bold, label).x + px(24.0f)), x = (a.x + b.x - room) * 0.5f - side;
        const ShellFindSpot back = shell_find_button(th, 2700, false, ImVec2(x, y), ImVec2(x + side, y + tall));
        shell_nav_note(g_nav_stage);
        const ShellFindSpot on = shell_find_button(th, 2701, false, ImVec2(x + side + room, y), ImVec2(x + room + side * 2.0f, y + tall));
        for (const ShellFindSpot& p : {back, on}) {
            const float r = px(6.0f), dir = p.a.x < (a.x + b.x) * 0.5f ? -1.0f : 1.0f;
            const ImVec2 c((p.a.x + p.b.x) * 0.5f, (p.a.y + p.b.y) * 0.5f);
            const ImVec2 tip(c.x + r * dir, c.y), top(c.x - r * 0.6f * dir, c.y - r), under(c.x - r * 0.6f * dir, c.y + r);
            dl->AddTriangleFilled(tip, dir > 0 ? under : top, dir > 0 ? top : under, imcol(p.hovered ? th.accent2 : th.text));
        }
        shell_text(dl, g_shell_bold, ImVec2((a.x + b.x - shell_text_size(g_shell_bold, label).x) * 0.5f, y + (tall - line) * 0.5f), imcol(th.text), label);
        if (back.pressed || on.pressed) {
            s.move = (s.move + (on.pressed ? 1 : choices - 1)) % choices;
            f.pose = 0.0f;
            f.drawn_at = -1.0;
        }
        low = y - px(8.0f);
    }
    shell_draw_find(th, e, s.model, a, ImVec2(b.x, low), steps, count);
    ImGui::SetCursorScreenPos(ImVec2(a.x, foot));
    bool redraw = shell_checkbox(th, ui_text("Turn slowly"), &f.spin);
    if (choices < 2) shell_nav_note(g_nav_stage);
    if (poses > 1) {
        ImGui::SameLine(0, px(22.0f));
        redraw |= shell_checkbox(th, ui_text("Animate"), &f.play);
        ImGui::SameLine(0, px(22.0f));
        redraw |= shell_checkbox(th, ui_text("Stay put"), &s.in_place);
    }
    ImGui::SameLine(0, px(22.0f));
    redraw |= shell_checkbox(th, ui_text("PlayStation look"), &f.console);
    if (redraw) f.drawn_at = -1.0;
}

// What is chosen, in the page's right-hand side.
void shell_disc_stage(const LauncherTheme& th, ImVec2 sa, ImVec2 sb, float pad) {
    ShellDisc& s = g_shell_disc;
    const LauncherDiscItem& it = *s.items[s.item];
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float line = ImGui::GetTextLineHeight();
    if (it.kind == LauncherDiscItem::File) {   // words are all there is
        const float size = 1.2f;
        float y = shell_find_stage(th, sa, sb, pad, it.name.c_str(), it.file.c_str()) + px(14.0f);
        for (const std::string& t : shell_wrap_text(it.about.c_str(), std::min(sb.x - sa.x - pad * 2.0f, px(640.0f)) / size, 24)) {
            shell_text(dl, nullptr, ImVec2(sa.x + pad, y), imcol(th.text), t.c_str(), nullptr, size);
            y += line * size * 1.35f;
        }
        return;
    }
    char where[96];
    if (it.kind == LauncherDiscItem::Voice) snprintf(where, sizeof where, "%s, %s %d", it.file.c_str(), ui_text("channel"), it.channel);
    else snprintf(where, sizeof where, "%s", it.file.c_str());
    if (s.ready && s.ok && it.sound()) {
        double at = -1.0;
        if (s.playing) {
            at = ui_sound::engine().clip_position();
            if (at < 0.0) s.playing = false;   // it ran out
            else ui_motion::mark_busy();
        }
        const ShellFindSoundAsk ask = shell_find_sound_stage(th, sa, sb, pad, it.name.c_str(), it.about.c_str(), where, s.clip, s.playing, at, s.silent);
        if (ask.pad >= 0) s.clip.pad = ask.pad;
        if (ask.stop) shell_disc_hush();
        else if (ask.pad >= 0) shell_disc_play();
        else if (ask.from >= 0.0) shell_disc_play(ask.from);
        return;
    }
    const char* about = it.about.empty() ? where : it.about.c_str();
    float in = 0.0f;
    if (it.kind == LauncherDiscItem::Movie || it.kind == LauncherDiscItem::View) {
        const float under = it.kind == LauncherDiscItem::Movie ? px(kShellDiscButton + kShellDiscGap)
                            : s.front.empty()                  ? 0.0f
                                                               : px(kShellDiscPiece + kShellDiscPieceGap);
        in = shell_find_indent(sa, sb, pad, it.name.c_str(), about, under);
    }
    const float top = shell_find_stage(th, sa, sb, pad, it.name.c_str(), about, in) + px(12.0f);
    const ImVec2 a(sa.x + pad, top), b(sb.x - pad, sb.y - pad);
    if (!s.ready || !s.ok) {
        const char* words = s.ready ? it.sound() || it.kind == LauncherDiscItem::Movie
                                          ? "Movies and sounds need a .cue with its .bin, or a .chd. An .iso leaves part of them out."
                                          : "This couldn't be read from your disc."
                                    : ImGui::GetTime() - s.since > kShellDiscPatience ? "Reading your disc..." : "";
        shell_finds_words(th, ui_text(words), a, b.x - a.x, b.y);
        if (!s.ready) ui_motion::mark_busy();
        return;
    }
    if (it.kind == LauncherDiscItem::Movie) shell_disc_movie(th, a, b);
    else if (it.kind == LauncherDiscItem::Model) shell_disc_model(th, a, b);
    else shell_disc_view(th, a, b);
}

// The open tab's list, in the window it is called in: pictures as tiles, the
// rest as rows, under their headings.
void shell_disc_list(const LauncherTheme& th, float w) {
    ShellDisc& s = g_shell_disc;
    const LauncherDiscTab& tab = s.index.tabs[s.tab];
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 o = ImGui::GetCursorScreenPos();
    const float line = ImGui::GetTextLineHeight(), tile_gap = px(8.0f), row = line + px(16.0f);
    float y = o.y + px(2.0f);
    int group = -1, column = 0, line_of = 0;   // how many tiles the line has room for
    float below = 0.0f;   // of the tiles in this line, still to be added
    std::vector<int> wanted;
    int chosen = -1;
    for (size_t i = 0; i < tab.items.size(); ++i) {
        const LauncherDiscItem& it = tab.items[i];
        const int id = s.first[s.tab] + (int)i;
        const bool on = s.item == id;
        if (it.group != group) {
            y += below;
            below = 0.0f;
            column = 0;
            if (i) y += px(8.0f);
            group = it.group;
            const char* name = tab.groups[group].c_str();
            y += shell_text(dl, g_shell_kicker_sm, ImVec2(o.x, y), imcol(th.accent), name).y + px(2.0f);
        }
        const bool screen = it.kind == LauncherDiscItem::Movie || it.kind == LauncherDiscItem::View;
        ImVec2 a(o.x, y), b(o.x + w, y + row);
        bool edge = i + 1 == tab.items.size() || tab.items[i + 1].group != group;   // nothing right of it
        if (it.pictured()) {
            const int across = screen ? 2 : 3;
            if (across != line_of) {   // the two shapes don't share a line
                y += below;
                below = 0.0f;
                column = 0;
                line_of = across;
            }
            const float tile_w = (w - tile_gap * (across - 1)) / across, tile_h = (screen ? tile_w * 0.75f + line : tile_w * 0.8f + line * 2.0f) + px(5.0f);
            a = ImVec2(o.x + column * (tile_w + tile_gap), y);
            b = ImVec2(a.x + tile_w, a.y + tile_h);
            below = tile_h + tile_gap;
            if (++column == across) {
                edge = true;
                y += below;
                below = 0.0f;
                column = 0;
            }
        } else {
            y += below;
            below = 0.0f;
            column = 0;
            a.y = y;
            b.y = y + row;
            y += row + px(5.0f);
            edge = true;
        }
        const bool visible = ImGui::IsRectVisible(a, b);
        if (!visible) {   // still there for the pad to move to
            ImGui::SetCursorScreenPos(a);
            ImGui::PushID(3000 + (int)i);
            ImGui::InvisibleButton("##shell_find", ImVec2(b.x - a.x, b.y - a.y), ImGuiButtonFlags_EnableNav);
            ImGui::PopID();
            if (on) shell_nav_note(g_nav_list);
            if (edge) g_nav_edge.push_back(ImGui::GetItemID());
            continue;
        }
        const ShellFindSpot spot = shell_find_button(th, (int)i, on, a, b, screen);
        if (on) shell_nav_note(g_nav_list);
        if (edge) g_nav_edge.push_back(ImGui::GetItemID());
        if (spot.pressed) chosen = id;
        const ImU32 ink = imcol(on || spot.hovered ? th.text : th.text_muted);
        if (it.pictured()) {
            const ShellDisc::Thumb& t = s.thumbs[id];
            if (!t.asked) wanted.push_back(id);
            const float in = px(4.0f), foot = b.y - line * (screen ? 1.0f : 2.0f) - px(5.0f);
            if (screen) shell_find_photo(dl, th, t.t, on, spot.hovered, a, ImVec2(b.x, foot));
            else if (t.t.id)
                shell_image_fit(dl, t.t, ImVec2(a.x + in, a.y + in), ImVec2(b.x - in, foot));
            const std::vector<std::string> name = shell_wrap_text(it.name.c_str(), b.x - a.x - px(10.0f), screen ? 1 : 2);
            float ny = foot + px(screen ? 3.0f : 1.0f);
            for (const std::string& t : name) {
                dl->AddText(ImVec2(screen ? a.x : std::floor((a.x + b.x - ImGui::CalcTextSize(t.c_str()).x) * 0.5f), ny), ink, t.c_str());
                ny += line;
            }
        } else {
            const bool sound = it.sound(), playing = on && s.playing;
            float x = a.x + px(14.0f), end = b.x - px(12.0f);
            if (sound) {
                shell_find_mark(dl, ImVec2(a.x + px(20.0f), (a.y + b.y) * 0.5f), px(6.0f), playing, imcol(playing || spot.hovered ? th.accent2 : th.text_muted));
                x = a.x + px(38.0f);
            } else {
                const float sw = ImGui::CalcTextSize(it.file.c_str()).x;
                dl->AddText(ImVec2(end - sw, a.y + (row - line) * 0.5f), imcol(th.text_muted, 0.8f), it.file.c_str());
                end -= sw + px(10.0f);
            }
            shell_text(dl, g_shell_bold, ImVec2(x, a.y + (row - line) * 0.5f), imcol(th.text), shell_fit_text(it.name.c_str(), end - x).c_str());
        }
        if (s.hidden[id]) dl->AddCircleFilled(ImVec2(b.x - px(9.0f), a.y + px(9.0f)), px(3.5f), imcol(th.accent2), 16);
        if (spot.hovered) ImGui::SetTooltip("%s%s%s", it.name.c_str(), s.hidden[id] ? "\n" : "", s.hidden[id] ? ui_text("One of the Hidden Finds") : "");
    }
    y += below;
    ImGui::SetCursorScreenPos(o);
    ImGui::Dummy(ImVec2(w, y - o.y));
    if (!wanted.empty()) ui_motion::mark_busy();
    s.reader.thumbs(std::move(wanted));
    if (chosen < 0) return;
    if (chosen == s.item && s.items[chosen]->sound() && s.playing) shell_disc_hush();
    else if (chosen == s.item && s.ready && s.ok && (s.movie.frames || s.items[chosen]->sound())) shell_disc_play();
    else if (chosen != s.item) shell_disc_show(chosen, true);
}

void shell_draw_disc_page(LauncherModel* m, const LauncherTheme& th) {
    shell_disc_poll(m);
    ShellDisc& s = g_shell_disc;
    s.seen = ImGui::GetFrameCount();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const char* title = shell_tab_label(SHELL_TAB_DISC);
    const float top = ImGui::GetCursorScreenPos().y;
    shell_page_title(th, launcher_theme_game_disc()->kicker, title);
    ImVec2 o = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x, line = ImGui::GetTextLineHeight();

    // The kinds, over the stage's right end; without their counts, then under
    // the title, when there is no room.
    const int tabs = (int)s.index.tabs.size();
    const float tall = px(34.0f);
    const auto label = [&](int i, bool counted) {
        return std::string(ui_text(s.index.tabs[i].name.c_str())) + (counted ? "  " + std::to_string(s.index.tabs[i].items.size()) : "");
    };
    const auto width = [&](bool counted, float inner) {
        float all = -px(8.0f);
        for (int i = 0; i < tabs; ++i) all += shell_text_size(g_shell_bold, label(i, counted).c_str()).x + inner * 2.0f + px(8.0f);
        return all;
    };
    const float room = w - px(6.0f) - shell_text_size(g_shell_display, title).x - px(60.0f);
    bool counted = true;
    float inner = px(14.0f), y = o.y - tall - px(12.0f);
    if (width(counted, inner) > room) inner = px(10.0f);
    if (width(counted, inner) > room) counted = false;
    if (y < top) {   // a title smaller than they are
        o.y += top - y;
        y = top;
    }
    if (width(counted, inner) > room) {
        counted = width(true, inner) <= w;
        y = o.y;
        o.y += tall + px(12.0f);
    }
    float x = o.x + w - px(6.0f) - width(counted, inner);
    x = std::max(x, o.x);
    if (shell_nav_hints() && x - px(26.0f) > o.x) shell_nav_key(dl, th.text_muted, ImVec2(x - px(22.0f), y + tall * 0.5f), "L2 R2");
    int tab = shell_nav_sub_step(s.tab, tabs, [](int) { return true; });
    for (int i = 0; i < tabs; ++i) {
        const std::string t = label(i, counted);
        const float tw = shell_text_size(g_shell_bold, t.c_str()).x + inner * 2.0f;
        const ShellFindSpot p = shell_find_button(th, 900 + i, s.tab == i, ImVec2(x, y), ImVec2(x + tw, y + tall));
        shell_text(dl, g_shell_bold, ImVec2(x + inner, y + (tall - line) * 0.5f), imcol(s.tab == i || p.hovered ? th.text : th.text_muted), t.c_str());
        if (p.pressed) tab = i;
        shell_nav_note_sub(tab == i);
        x += tw + px(8.0f);
    }
    if (tab != s.tab) {
        s.tab = tab;
        shell_disc_clear_stage();
    }
    if (s.disc.empty() || s.reader.failed()) {
        shell_draw_no_disc(m, th, o, w, s.disc.empty(), "Try choosing it again on the Play page.");
        return;
    }
    if (s.item < 0) shell_disc_show(s.open[s.tab], false);

    const float gap = px(24.0f), list_w = std::min(px(360.0f), w * 0.34f), pad = px(22.0f);
    ImGui::SetCursorScreenPos(o);
    const float h = std::max(px(340.0f), ImGui::GetContentRegionAvail().y - px(8.0f));
    const LauncherDiscTab& t = s.index.tabs[s.tab];
    const float words = t.about.empty() ? 0.0f : shell_wrap_text(t.about.c_str(), list_w - px(8.0f), 3).size() * line + px(10.0f);
    ImGui::PushID(s.tab);   // each keeps its own place
    ImGui::PushStyleColor(ImGuiCol_ChildBg, 0);   // the pictures stand on the page itself
    ImGui::BeginChild("##shell_disc_list", ImVec2(list_w, h - words), 0, 0);
    shell_disc_list(th, ImGui::GetContentRegionAvail().x - px(6.0f));
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::PopID();
    if (words > 0.0f) shell_finds_words(th, t.about.c_str(), ImVec2(o.x, o.y + h - words + px(8.0f)), list_w - px(8.0f), o.y + h);
    const auto [sa, sb] = shell_find_box(o, w, h, list_w, gap);
    if (s.item >= 0) shell_disc_stage(th, sa, sb, pad);
    ImGui::SetCursorScreenPos(o);
    ImGui::Dummy(ImVec2(w, h));
}
