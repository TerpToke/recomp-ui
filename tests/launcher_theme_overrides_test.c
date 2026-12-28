#include "launcher_theme_overrides.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static int expect(int condition, const char* message) {
    if (condition) return 1;
    fprintf(stderr, "FAIL: %s\n", message);
    return 0;
}

static int near(float a, float b) { return fabsf(a - b) < 1e-4f; }

static LauncherTheme themed(const char* ini) {
    LauncherThemeOverrides o;
    LauncherTheme t = launcher_theme_psx();
    launcher_theme_overrides_parse(ini, &o);
    launcher_theme_overrides_apply(&o, &t);
    return t;
}

static int parsed_count(const char* ini) {
    LauncherThemeOverrides o;
    return launcher_theme_overrides_parse(ini, &o);
}

static int test_accent_hex_applies(void) {
    const LauncherTheme t = themed("[colors]\naccent = #ECC57D\n");
    return expect(near(t.accent.r, 0xEC / 255.0f) && near(t.accent.g, 0xC5 / 255.0f) &&
                  near(t.accent.b, 0x7D / 255.0f) && near(t.accent.a, 1.0f),
                  "accent #ECC57D applies");
}

static int test_alpha_suffix_applies(void) {
    const LauncherTheme t = themed("[colors]\npanel = #0F2547F0\n");
    return expect(near(t.panel.a, 0xF0 / 255.0f), "alpha suffix applies");
}

static int test_unset_token_keeps_scheme(void) {
    const LauncherTheme t = themed("[colors]\naccent = #ECC57D\n");
    return expect(near(t.text.r, launcher_theme_psx().text.r), "unset token keeps scheme");
}

static int test_crlf_lines_apply(void) {
    return expect(parsed_count("[colors]\r\naccent = #ecc57d\r\n") == 1, "CRLF lines apply");
}

static int test_keys_outside_colors_section_ignored(void) {
    return expect(parsed_count("[other]\naccent = #ECC57D\n") == 0,
                  "keys outside [colors] ignored");
}

static int test_invalid_value_skipped_others_apply(void) {
    return expect(parsed_count("[colors]\naccent = #FFF\ntext = #GGGGGG\n"
                               "border = 25497D\npanel = #0F2547\n") == 1,
                  "invalid values skipped, valid one applies");
}

static int test_comment_line_ignored(void) {
    return expect(parsed_count("; note\n[colors]\naccent = #ECC57D\n") == 1,
                  "comment line ignored");
}

static int test_inline_comments_stripped(void) {
    const LauncherTheme t = themed("[colors]\naccent = #ECC57D ; gold\n"
                                   "text = #112233 # hash comment\n"
                                   "panel = #0F2547F0; tight\n"
                                   "border = #445566\t; tab\n");
    return expect(near(t.accent.r, 0xEC / 255.0f) && near(t.text.g, 0x22 / 255.0f) &&
                  near(t.panel.a, 0xF0 / 255.0f) && near(t.border.b, 0x66 / 255.0f) &&
                  parsed_count("[colors]\naccent = #ECC57D ; gold\ntext = #112233 # c\n"
                               "panel = #0F2547F0; x\n") == 3,
                  "inline ; and # comments are stripped");
}

static int test_inline_comment_does_not_hide_bad_value(void) {
    return expect(parsed_count("[colors]\naccent = #ECC5 ; short\ntext = ; nothing\n"
                               "border = #ECC57DAB12 ; long\n") == 0,
                  "comment stripping does not make bad values valid");
}

static int test_missing_file_leaves_theme_unchanged(void) {
    LauncherTheme t = launcher_theme_psx();
    launcher_theme_load_game_overrides("/nonexistent/theme_game.ini");
    launcher_theme_overrides_apply(launcher_theme_game_overrides(), &t);
    return expect(near(t.accent.r, launcher_theme_psx().accent.r),
                  "missing file leaves theme unchanged");
}

static int test_load_file_applies(void) {
    char path[] = "/tmp/rui-theme-XXXXXX";
    const int fd = mkstemp(path);
    FILE* f = fd >= 0 ? fdopen(fd, "w") : NULL;
    if (!f) return expect(0, "temp file");
    fputs("[colors]\naccent = #ECC57D\n", f);
    fclose(f);
    LauncherTheme t = launcher_theme_psx();
    launcher_theme_load_game_overrides(path);
    launcher_theme_overrides_apply(launcher_theme_game_overrides(), &t);
    remove(path);
    return expect(near(t.accent.r, 0xEC / 255.0f), "loaded file applies");
}

static int test_update_section(void) {
    LauncherUpdateSource u;
    const int n = launcher_update_source_parse(
        "[shell]\nrepo = nope/nope\n[update]\nrepo = TerpToke/SmashingRecomp ; where releases live\n"
        "asset = -windows-x64.zip\n", &u);
    int ok = expect(n == 2, "[update] reads two keys");
    ok &= expect(strcmp(u.repo, "TerpToke/SmashingRecomp") == 0, "[update] repo");
    ok &= expect(strcmp(u.asset, "-windows-x64.zip") == 0, "[update] asset");
    launcher_update_source_parse("[update]\nrepo = a/b/../c\nasset = x.zip\n", &u);
    ok &= expect(u.repo[0] == '\0', "[update] repo must be owner/name");
    launcher_update_source_parse("[update]\nrepo = evil repo/x\n", &u);
    ok &= expect(u.repo[0] == '\0', "[update] repo without spaces");
    return ok;
}

static int test_shell_frame(void) {
    LauncherShell s;
    launcher_shell_parse("[shell]\nstyle = expedition\nframe = borderless\n", &s);
    return expect(strcmp(s.frame, "borderless") == 0, "[shell] frame");
}

static int test_shell_fonts(void) {
    LauncherShell s;
    launcher_shell_parse("[shell]\nstyle = expedition\ntext_font = fonts/A.ttf ; body\n"
                         "bold_font = fonts/B.ttf\nheading_font = fonts/C.ttf\n", &s);
    int ok = expect(strcmp(s.text_font, "fonts/A.ttf") == 0 && strcmp(s.bold_font, "fonts/B.ttf") == 0 &&
                    strcmp(s.heading_font, "fonts/C.ttf") == 0, "[shell] text_font, bold_font, heading_font");
    launcher_shell_parse("[shell]\nstyle = expedition\ntext_font = ../A.ttf\n", &s);
    ok &= expect(!s.text_font[0] && !s.bold_font[0] && !s.heading_font[0], "[shell] fonts stay inside assets");
    return ok;
}

static int test_shell_window(void) {
    LauncherShell s;
    launcher_shell_parse("[shell]\nstyle = expedition\nwindow = 1440x900\n"
                         "window_min = 1100x700 ; floor\nwindow_fill = 75\n", &s);
    return expect(strcmp(s.window, "1440x900") == 0 && strcmp(s.window_min, "1100x700") == 0 &&
                  strcmp(s.window_fill, "75") == 0, "[shell] window, window_min, window_fill");
}

static int test_shell_display_mods(void) {
    const char* path = "launcher_theme_display_mods_test.ini";
    int ok = expect(!launcher_theme_game_display_mod("a.title.fps"), "[shell] display_mods unset");
    FILE* f = fopen(path, "wb");
    if (!expect(f != NULL, "display_mods test file")) return 0;
    fputs("[shell]\nstyle = expedition\ndisplay_mods = a.title.fps , b.title.crop ; two\ngeneral_mods = c.title.home\nbest_mods = a.title.fps\nhide_settings = controller.mouse, video.bloom\n", f);
    fclose(f);
    launcher_theme_load_game_overrides(path);
    remove(path);
    ok &= expect(launcher_theme_game_display_mod("a.title.fps"), "[shell] display_mods first");
    ok &= expect(launcher_theme_game_display_mod("b.title.crop"), "[shell] display_mods second");
    ok &= expect(!launcher_theme_game_display_mod("a.title"), "[shell] display_mods whole names only");
    ok &= expect(launcher_theme_game_general_mod("c.title.home"), "[shell] general_mods listed");
    ok &= expect(!launcher_theme_game_general_mod("a.title.fps"), "[shell] general_mods is its own list");
    ok &= expect(!launcher_theme_game_display_mod("c.title.home"), "[shell] general_mods stays off Display");
    ok &= expect(launcher_theme_game_best_mod("a.title.fps"), "[shell] best_mods listed");
    ok &= expect(!launcher_theme_game_best_mod("b.title.crop"), "[shell] best_mods is its own list");
    ok &= expect(launcher_theme_game_hides_setting("video.bloom"), "[shell] hide_settings listed");
    ok &= expect(!launcher_theme_game_hides_setting("video.bloom_x"), "[shell] hide_settings whole names only");
    ok &= expect(!launcher_theme_game_display_mod(""), "[shell] display_mods empty name");
    launcher_theme_load_game_overrides(NULL);
    return ok;
}

static int corners_of(const char* text, LauncherTheme* t) {
    const char* path = "launcher_theme_corners_test.ini";
    FILE* f = fopen(path, "wb");
    if (!f) return 0;
    fputs(text, f);
    fclose(f);
    launcher_theme_load_game_overrides(path);
    remove(path);
    *t = launcher_theme_for_game(NULL);
    return 1;
}

static int test_shell_corners(void) {
    LauncherTheme t;
    launcher_theme_load_game_overrides(NULL);
    const LauncherTheme stock = launcher_theme_for_game(NULL);
    int ok = expect(launcher_theme_game_corners() < 0.0f, "[shell] corners unset");
    ok &= expect(corners_of("[shell]\nstyle = expedition\ncorners = 6 ; all\n", &t) && launcher_theme_game_corners() == 6.0f &&
                 t.radius_sm == 6.0f && t.radius_lg == 6.0f, "[shell] corners");
    ok &= expect(corners_of("[shell]\nstyle = expedition\ncorners = 0\n", &t) && t.radius_sm == 0.0f && t.radius_lg == 0.0f, "[shell] corners square");
    static const char* const bad[] = {"[shell]\nstyle = expedition\ncorners = 6px\n", "[shell]\nstyle = expedition\ncorners = -1\n",
                                      "[shell]\nstyle = expedition\ncorners = 40\n", "[shell]\nstyle = expedition\ncorners = nan\n",
                                      "[shell]\ncorners = 6\n"};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i)
        ok &= expect(corners_of(bad[i], &t) && launcher_theme_game_corners() < 0.0f && t.radius_sm == stock.radius_sm &&
                     t.radius_lg == stock.radius_lg, bad[i]);
    launcher_theme_load_game_overrides(NULL);
    return ok;
}

static int test_shell_text_scale(void) {
    LauncherTheme t;
    launcher_theme_load_game_overrides(NULL);
    int ok = expect(launcher_theme_game_text_scale() == 1.0f, "[shell] text_scale unset");
    ok &= expect(corners_of("[shell]\nstyle = expedition\ntext_scale = 1.1 ; larger\n", &t) &&
                 launcher_theme_game_text_scale() == 1.1f, "[shell] text_scale");
    static const char* const bad[] = {"[shell]\nstyle = expedition\ntext_scale = 3\n", "[shell]\nstyle = expedition\ntext_scale = 1.1x\n",
                                      "[shell]\nstyle = expedition\ntext_scale = nan\n", "[shell]\ntext_scale = 1.1\n"};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i)
        ok &= expect(corners_of(bad[i], &t) && launcher_theme_game_text_scale() == 1.0f, bad[i]);
    launcher_theme_load_game_overrides(NULL);
    return ok;
}

static int test_shell_scene_shade(void) {
    LauncherTheme t;
    launcher_theme_load_game_overrides(NULL);
    int ok = expect(launcher_theme_game_scene_shade() == 1.0f, "[shell] scene_shade unset");
    ok &= expect(corners_of("[shell]\nstyle = expedition\nscene_shade = 0.5 ; lighter\n", &t) &&
                 launcher_theme_game_scene_shade() == 0.5f, "[shell] scene_shade");
    static const char* const bad[] = {"[shell]\nstyle = expedition\nscene_shade = 0\n", "[shell]\nstyle = expedition\nscene_shade = 2\n",
                                      "[shell]\nstyle = expedition\nscene_shade = 0.5x\n", "[shell]\nscene_shade = 0.5\n"};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i)
        ok &= expect(corners_of(bad[i], &t) && launcher_theme_game_scene_shade() == 1.0f, bad[i]);
    launcher_theme_load_game_overrides(NULL);
    return ok;
}

static int test_shell_logo_title(void) {
    LauncherTheme t;
    launcher_theme_load_game_overrides(NULL);
    int ok = expect(!launcher_theme_game_logo_title(), "[shell] logo_title unset");
    ok &= expect(corners_of("[shell]\nstyle = expedition\nlogo = img/logo.png\nlogo_title = on ; big\n", &t) &&
                 launcher_theme_game_logo_title(), "[shell] logo_title");
    static const char* const off[] = {"[shell]\nstyle = expedition\nlogo = img/logo.png\n", "[shell]\nstyle = expedition\nlogo_title = on\n",
                                      "[shell]\nstyle = expedition\nlogo = img/logo.png\nlogo_title = off\n"};
    for (size_t i = 0; i < sizeof off / sizeof off[0]; ++i)
        ok &= expect(corners_of(off[i], &t) && !launcher_theme_game_logo_title(), off[i]);
    launcher_theme_load_game_overrides(NULL);
    return ok;
}

static int test_play_sound(void) {
    LauncherSound s;
    int ok = 1;
    ok &= expect(launcher_sound_parse("[sound]\npalette = glass\nplay = FMV/A.STR, 1, 51.18, 52.15   ; a word\n", &s) == 2 &&
                 strcmp(s.play_file, "FMV/A.STR") == 0 && s.play_channel == 1 && s.play_from == 51.18 && s.play_to == 52.15,
                 "[sound] play");
    ok &= expect(launcher_sound_parse("[sound]\npalette = glass\n", &s) == 1 && !s.play_file[0], "[sound] no play sound by default");
    ok &= expect(launcher_sound_parse("[sound]\nplay = A.STR, 1, 5, 4\nplay = A.STR, 1, 5\nplay = A.STR, 40, 1, 2\nplay = A.STR, 1, 2, 3, 4\n", &s) == 0 &&
                 !s.play_file[0], "[sound] play needs a file, a channel, and a from before its to");
    return ok;
}

static int test_finds_section(void) {
    LauncherFinds f;
    launcher_finds_parse("[finds]\ntitle = Hidden Finds\nkicker = Still on the disc\n"
                         "model = Nigel, GAME.BAF, 0x507800, 0xF258, 2-21, Tall, and never seen. ; a note\n"
                         "model = Throne, A/B.BIN, 16, 32, 0\n"
                         "more = Runner, GAME.BAF, 0x20, 16, 4-21 in place, Off it goes.\n"
                         "sound = Clip 1, XA/XA1.XA, 12\nsound = Clip 2, B.XA, 0, Two words, maybe three.\n"
                         "sound = No channel, B.XA\nnote = A reset, Hold Select, then Start.\nnote = Only a title\n"
                         "sounds_about = Unheard.\n"
                         "model = No size, GAME.BAF, 0x10, 0, 0\n"
                         "model = Backwards, GAME.BAF, 0x10, 16, 9-2\n"
                         "model = Too few, GAME.BAF, 0x10\n[map]\nmodel = Elsewhere, A, 1, 1, 0\n", &f);
    int ok = expect(strcmp(f.title, "Hidden Finds") == 0 && strcmp(f.kicker, "Still on the disc") == 0, "[finds] words");
    ok &= expect(f.count == 3, "[finds] only whole model lines count");
    ok &= expect(strcmp(f.model[0].name, "Nigel") == 0 && strcmp(f.model[0].file, "GAME.BAF") == 0 &&
                 f.model[0].offset == 0x507800 && f.model[0].size == 0xF258, "[finds] where a model is");
    ok &= expect(f.model[0].first == 2 && f.model[0].last == 21, "[finds] poses");
    ok &= expect(strcmp(f.model[0].about, "Tall, and never seen.") == 0, "[finds] about keeps its commas");
    ok &= expect(f.model[1].first == 0 && f.model[1].last == 0 && !f.model[1].about[0], "[finds] one pose, nothing said");
    ok &= expect(f.model[2].small && f.model[2].in_place && f.model[2].first == 4 && f.model[2].last == 21 &&
                 !f.model[0].small && !f.model[0].in_place, "[finds] a small one, kept in place");
    ok &= expect(f.sounds == 2 && strcmp(f.sound[0].file, "XA/XA1.XA") == 0 && f.sound[0].channel == 12 && !f.sound[0].about[0] &&
                 strcmp(f.sound[1].about, "Two words, maybe three.") == 0 && strcmp(f.sounds_about, "Unheard.") == 0, "[finds] sounds");
    ok &= expect(f.notes == 1 && strcmp(f.note[0].title, "A reset") == 0 && strcmp(f.note[0].text, "Hold Select, then Start.") == 0, "[finds] notes");
    launcher_finds_parse("[finds]\ntune = Tune, A.BIN, 0x10, 0x20, 48, Loud, and short.\nkit = Kit, A.BIN, 32, 64\n"
                         "tune = No body, A.BIN, 1, 2\npicture = Map, A.BIN, 0x100, 99, 512x240, A map.\n"
                         "picture = Odd, A.BIN, 1, 9, 500x240\n", &f);
    ok &= expect(f.sounds == 2 && f.sound[0].kind == LAUNCHER_FIND_TUNE && f.sound[0].seq == 16 && f.sound[0].vh == 32 && f.sound[0].vb == 48 &&
                 strcmp(f.sound[0].about, "Loud, and short.") == 0, "[finds] a tune");
    ok &= expect(f.sound[1].kind == LAUNCHER_FIND_KIT && f.sound[1].vh == 32 && f.sound[1].vb == 64, "[finds] a kit");
    ok &= expect(f.pictures == 1 && f.picture[0].offset == 256 && f.picture[0].size == 99 && f.picture[0].w == 512 && f.picture[0].h == 240, "[finds] a picture");
    launcher_finds_parse("[finds]\nmoves_about = Unseen.\nmove = Howl, A.BIN, 1, 16, 87-100, Up it goes.\n"
                         "more = Sign, A.BIN, 2, 16, 0 textures 0-6, Seven names.\nmore = Odd, A.BIN, 2, 16, 0 textures 6-2\n"
                         "kit = Some, A.BIN, 32, 0x40 only 1 3 64, Three.\nkit = Odd, A.BIN, 32, 64 only 65\n", &f);
    ok &= expect(f.count == 2 && f.model[0].list == LAUNCHER_FIND_MOVE && f.model[0].first == 87 && f.model[0].texture_first == -1 && f.model[0].texture_last == -1 &&
                 strcmp(f.moves_about, "Unseen.") == 0, "[finds] a move");
    ok &= expect(f.model[1].list == LAUNCHER_FIND_MODEL && f.model[1].first == 0 && f.model[1].last == 0 && f.model[1].texture_first == 0 && f.model[1].texture_last == 6, "[finds] a sign's textures");
    ok &= expect(f.sounds == 1 && f.sound[0].vb == 0x40 && f.sound[0].only == (5ull | 1ull << 63), "[finds] part of a kit");
    launcher_finds_parse("[finds]\nplaces_about = Look around.\nplace = Lost, L.BIN+L.RAW#1, 0, 0, 0, A level.\n"
                         "tune = Song, A.SEP+B.VH+B.VB, 0, 0, 0, A tune.\npage = Cards, A.TXT+B.TXT, Two.\n", &f);
    ok &= expect(f.count == 1 && f.model[0].list == LAUNCHER_FIND_PLACE && !f.model[0].small && f.model[0].item == 1 &&
                 strcmp(f.places_about, "Look around.") == 0, "[finds] a place");
    ok &= expect(f.sounds == 1 && strcmp(f.sound[0].file, "A.SEP+B.VH+B.VB") == 0 && f.notes == 1 && strcmp(f.note[0].file, "A.TXT+B.TXT") == 0, "[finds] joined files");
    launcher_finds_parse("[finds]\nmodel = Word, A.BZZ#20, 0, 0, 0 parts 9-13 in a row, In 3D.\nmodel = Walk, A.BZZ#8@9, 0, 0, 2-7 in place parts 4 textures 1-2\n"
                         "model = Bad, A.BZZ#20, 0, 0, 0 parts 0-3\nmodel = Bad, A.BZZ#20, 0, 0, 0 parts in a row\nmodel = Bad, A.BZZ#20, 0, 0, 0 in a row\n", &f);
    ok &= expect(f.count == 2 && f.model[0].part_first == 9 && f.model[0].part_last == 13 && f.model[0].in_row && !f.model[0].in_place &&
                 strcmp(f.model[0].about, "In 3D.") == 0, "[finds] parts of a model");
    ok &= expect(f.model[1].part_first == 4 && f.model[1].part_last == 4 && !f.model[1].in_row && f.model[1].in_place && f.model[1].last == 7 &&
                 f.model[1].texture_first == 1, "[finds] one part, moving");
    launcher_finds_parse("[finds]\nmodel = One, A.BZZ#8, 0, 0, 0-131, Of many.\nmodel = Bad, A.BZZ#x, 0, 0, 0\nmodel = Bad, A.BIN, 0, 0, 0\n"
                         "move = Two, A.BZZ+B.BZZ#8@77, 0, 0, 0-9\nmove = Bad, A.BZZ#8@, 0, 0, 0\nmove = Bad, A.BZZ#8@0, 0, 0, 0\n"
                         "track = Song, 4, Long, and loud.\ntrack = Bad, 0\nsample = Growl, A.BZZ, 40\n"
                         "screen = Menu, A.BZZ, 45@0:0 10@144:32, 512x240, Old, unused.\nscreen = Bad, A.BZZ, , 512x240\n", &f);
    ok &= expect(f.count == 2 && f.model[0].item == 8 && f.model[0].size == 0 && strcmp(f.model[0].file, "A.BZZ") == 0, "[finds] a model out of many");
    ok &= expect(f.model[1].item == (8 | 77 << 16) && strcmp(f.model[1].file, "A.BZZ+B.BZZ") == 0, "[finds] one animation of a model");
    ok &= expect(f.sounds == 2 && f.sound[0].kind == LAUNCHER_FIND_TRACK && f.sound[0].channel == 4 &&
                 strcmp(f.sound[0].about, "Long, and loud.") == 0, "[finds] a CD track");
    ok &= expect(f.sound[1].kind == LAUNCHER_FIND_SAMPLE && f.sound[1].channel == 40 && strcmp(f.sound[1].file, "A.BZZ") == 0, "[finds] a sample");
    ok &= expect(f.pictures == 1 && strcmp(f.picture[0].parts, "45@0:0 10@144:32") == 0 && f.picture[0].w == 512 && f.picture[0].h == 240 &&
                 strcmp(f.picture[0].about, "Old, unused.") == 0, "[finds] a screen of pictures");
    launcher_finds_parse("[finds]\ntune = Calm, A.BIN, 0x10 only 16, 32, 48\ntune = Fast, A.BIN, 16 only 1 15 at 137, 32, 48, Off.\n"
                         "tune = Speed, A.BIN, 16 at 90, 32, 48\ntune = Odd, A.BIN, 16 only 17, 32, 48\ntune = Odd, A.BIN, 16 at 0, 32, 48\n", &f);
    ok &= expect(f.sounds == 3 && f.sound[0].seq == 16 && f.sound[0].only == 0x8000 && !f.sound[0].tempo && f.sound[1].seq == 16 &&
                 f.sound[1].only == 0x4001 && f.sound[1].tempo == 137 && !f.sound[2].only && f.sound[2].tempo == 90, "[finds] part of a tune, and its speed");
    launcher_finds_parse("[finds]\nframe = img/frame.png, 160, 64, 20\nframe = img/odd.png, 40, 64, 20\n", &f);
    ok &= expect(strcmp(f.frame, "img/frame.png") == 0 && f.frame_corner == 160 && f.frame_side == 64 && f.frame_shown == 20, "[finds] a frame");
    launcher_finds_parse("[finds]\nsound = Lines, A.ISF, 3 at 0x20 for 96, Old.\nsound = Bad, A.ISF, 3 at 5\nsound = All, A.XA, 4\n", &f);
    ok &= expect(f.sounds == 2 && f.sound[0].channel == 3 && f.sound[0].from == 32 && f.sound[0].sectors == 96 &&
                 strcmp(f.sound[0].about, "Old.") == 0 && !f.sound[1].sectors, "[finds] a line out of a long file");
    launcher_finds_parse("[finds]\npage = Readme, A/README.TXT, Old, and odd.\npage = Bad\npage = Bare, B.TXT\nnote = N, Words.\n", &f);
    ok &= expect(f.notes == 3 && strcmp(f.note[0].file, "A/README.TXT") == 0 && strcmp(f.note[0].text, "Old, and odd.") == 0 &&
                 !f.note[1].text[0] && !f.note[2].file[0], "[finds] a page of text");
    launcher_finds_parse(NULL, &f);
    ok &= expect(f.count == 0, "[finds] absent");
    return ok;
}

// What's new, and pictures beside mods: bad lines are left out, not half read.
static int test_news_and_mod_pictures(void) {
    int ok = 1;
    LauncherNews n;
    launcher_news_parse("[news]\nversion = 1.2\nline = Sound: louder.\nline = Calmer.\nmore = https://example.org/c\n", &n);
    ok &= expect(n.count == 2 && strcmp(n.version, "1.2") == 0 && strcmp(n.line[0], "Sound: louder.") == 0 &&
                 strcmp(n.more, "https://example.org/c") == 0, "[news]");
    launcher_news_parse("[news]\nline = A.\nmore = file:///etc/passwd\n", &n);
    ok &= expect(n.count == 1 && !n.more[0], "[news] links are https only");
    launcher_news_parse(NULL, &n);
    ok &= expect(!n.count, "[news] absent");
    LauncherDisc d;
    launcher_disc_parse("[disc]\ntitle = Field Guide\nindex = disc_index.txt\nother = x\n[news]\nkicker = No\n", &d);
    ok &= expect(strcmp(d.title, "Field Guide") == 0 && strcmp(d.index, "disc_index.txt") == 0 && !d.kicker[0], "[disc]");
    LauncherModPictures p;
    launcher_mod_pictures_parse("[mods]\npicture = a.b, GAME.BAF, 0x3000, 27680, 512x240\npicture = a.b, img/map.jpg\n"
                                "picture = a.b, GAME.BAF, 0x3000\n", &p);
    ok &= expect(p.count == 2 && p.picture[0].disc && p.picture[0].offset == 0x3000 && p.picture[0].w == 512 &&
                 !p.picture[1].disc && strcmp(p.picture[1].file, "img/map.jpg") == 0, "[mods] pictures");
    return ok;
}

static int test_support_section(void) {
    int ok = 1;
    LauncherSupport s;
    launcher_support_parse("[support]\nlink = https://example.org/me\nlabel = Buy me a tea\ncolor = #FF0000\nart = diaper\n", &s);
    ok &= expect(strcmp(s.link, "https://example.org/me") == 0 && strcmp(s.label, "Buy me a tea") == 0 && s.has_color &&
                 s.color.r == 1.0f && s.diaper, "[support]");
    launcher_support_parse("[news]\nmore = https://example.org\n", &s);
    ok &= expect(!s.link[0], "[support] off unless asked for");
    static const char* const bad[] = {"link = http://example.org", "link = file:///C:/x.exe", "link = https://", "link = https://a b",
        "link = https://a\"b", "color = blue", "art = hat"};
    char text[96];
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i) {
        snprintf(text, sizeof text, "[support]\n%s\n", bad[i]);
        ok &= expect(launcher_support_parse(text, &s) == 0 && !s.link[0], bad[i]);
    }
    return ok;
}

/* A made-up game with four pieces and three games in its save file. */
static int test_puzzle_section(void) {
    static LauncherPuzzle p;
    static unsigned char save[8192];
    LauncherPuzzleState st;
    const int took = launcher_puzzle_parse(
        "[map]\nsave = X\n[puzzle]\nsheet = A/B.RAW, 64x32 ; art\nboard = 1, 2, 8x16, 0, 31\n"
        "piece = 9, 0, 4x8, 0, 30, -3, 4\npiece = 9, 8, 4x8, 0, 30, 5, 4\npiece = 9, 16, 4x8, 0, 30, -3, 9\npiece = 9, 24, 4x8, 0, 30, 5, 9\n"
        "slots = 0x10C, 1-3, 0x100, 0x80, 0x104\nname = -8, 8\nearned = 0x20\nplaced = 0x22\ntip = Put it on the board, please.\n"
        "counter = Coins, 0x30, 0x38, 2, 5\nplace = Barn, 40.1\nplace = Well, 41.0\n", &p);
    int ok = expect(took == 14 && strcmp(p.tip, "Put it on the board, please.") == 0 && p.has_board && p.pieces == 4 && p.places == 2 && p.sheet_w == 64 && strcmp(p.sheet, "A/B.RAW") == 0 &&
                    p.piece[0].at_x == -3 && p.board.clut_y == 31 && p.price == 5 && p.name_at == -8, "[puzzle] read");
    launcher_puzzle_read(&p, NULL, 0, &st);
    ok &= expect(!st.found, "[puzzle] no save");
    launcher_puzzle_read(&p, save, sizeof save, &st);
    ok &= expect(!st.found, "[puzzle] a save file with no game in it");
    unsigned char* g = save + 0x100 + 2 * 0x80;
    save[0x10C] = 2; save[0x104] = 1 << 2;
    memcpy(g - 8, "CAM 2\0\x7Fz", 8);
    g[0x20] = 0xF7; g[0x22] = 0x05;   /* bits past the last piece, and one placed but never won */
    g[0x30] = 0x7F; g[0x34] = 0x01; g[0x38] = 0x1F; g[41] = 1;
    launcher_puzzle_read(&p, save, sizeof save, &st);
    ok &= expect(st.found && st.slot == 2 && strcmp(st.name, "CAM 2") == 0 && st.won == 3 && st.earned == 7 && st.on_board == 2 &&
                 st.placed == 5 && st.counter == 3 && st.counter_all == 8 && st.places == 2, "[puzzle] the last game saved");
    save[0x10C] = 3;   /* the last one was erased */
    launcher_puzzle_read(&p, save, sizeof save, &st);
    ok &= expect(st.found && st.slot == 2, "[puzzle] falls back to a game that is there");
    save[0x10C] = 200;
    launcher_puzzle_read(&p, save, 0x210, &st);
    ok &= expect(st.found && st.won == 0 && st.counter == 0, "[puzzle] a save cut short");
    static const char* const bad[] = {"sheet = A", "sheet = , 4x4", "sheet = A, 0x4", "board = 1, 2, 8x16, 0", "board = -1, 2, 8x16, 0, 1",
        "piece = 1, 2, 8x16, 0, 1", "piece = 1, 2, 80x16, 0, 1, 2, 3", "slots = 1, 3-1, 1, 1, 1", "slots = 1, 1-3, 1, 0, 1", "name = 4",
        "name = 4, 99", "earned = -2", "counter = Coins, 1, 2, 0, 5", "counter = Coins, 1, 2, 3", "place = Barn", "place = Barn, 1.8"};
    char text[128];
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i) {
        snprintf(text, sizeof text, "[puzzle]\n%s\n", bad[i]);
        ok &= expect(launcher_puzzle_parse(text, &p) == 0, bad[i]);
    }
    return ok;
}

int main(void) {
    int ok = 1;
    ok &= test_puzzle_section();
    ok &= test_news_and_mod_pictures();
    ok &= test_support_section();
    ok &= test_finds_section();
    ok &= test_play_sound();
    ok &= test_shell_display_mods();
    ok &= test_shell_corners();
    ok &= test_shell_text_scale();
    ok &= test_shell_scene_shade();
    ok &= test_shell_logo_title();
    ok &= test_update_section();
    ok &= test_shell_frame();
    ok &= test_shell_window();
    ok &= test_shell_fonts();
    ok &= test_accent_hex_applies();
    ok &= test_alpha_suffix_applies();
    ok &= test_unset_token_keeps_scheme();
    ok &= test_crlf_lines_apply();
    ok &= test_keys_outside_colors_section_ignored();
    ok &= test_invalid_value_skipped_others_apply();
    ok &= test_comment_line_ignored();
    ok &= test_inline_comments_stripped();
    ok &= test_inline_comment_does_not_hide_bad_value();
    ok &= test_missing_file_leaves_theme_unchanged();
    ok &= test_load_file_applies();
    return ok ? 0 : 1;
}
