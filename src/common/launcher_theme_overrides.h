// Per-game color overrides on top of a console theme. A game ships an INI
// file (recomp_ui_add ... THEME <ini>, staged as assets/theme_game.ini):
//
//   [colors]
//   accent = #ECC57D        ; #RRGGBB or #RRGGBBAA, keys = LauncherTheme fields
//
// Unset tokens keep the console theme; bad lines are skipped with a warning.
#ifndef LAUNCHER_THEME_OVERRIDES_H
#define LAUNCHER_THEME_OVERRIDES_H

#include <stdint.h>

#include "launcher_theme.h"

#ifdef __cplusplus
extern "C" {
#endif

#define LAUNCHER_THEME_OVERRIDE_TOKENS 16

typedef struct {
    uint32_t set_mask;  // bit i set = color[i] overrides token i
    LngColor color[LAUNCHER_THEME_OVERRIDE_TOKENS];
} LauncherThemeOverrides;

// Returns the number of valid entries parsed into out.
int launcher_theme_overrides_parse(const char* text, LauncherThemeOverrides* out);
void launcher_theme_overrides_apply(const LauncherThemeOverrides* o, LauncherTheme* t);

// Process-wide game overrides. A missing file leaves them empty (returns 0).
int launcher_theme_load_game_overrides(const char* path);
const LauncherThemeOverrides* launcher_theme_game_overrides(void);
int launcher_theme_game_overrides_loaded(void);

// [ambient]: the living background behind the launcher and the in-game menu
// (ui_ambient.h). Every key is optional:
//
//   [ambient]
//   style   = canopy     ; canopy, motes, embers, snow or none (default motes)
//   density = 1.0        ; 0 to 2: how many motes, fireflies and sparks
//   mote    = #F2EAD3    ; the drifting motes   (default: the theme's text)
//   glow    = #D8E060    ; fireflies and sparks (default: the theme's accent2)
//   beam    = #F6E7B0    ; light shafts         (default: the theme's text)
//   time    = clock      ; canopy light: clock, dawn, day, dusk or night
//   motion  = full       ; full, or reduced (also when the OS turns animations off)
//
// A title without the section gets the quiet "motes" style.
#define LAUNCHER_AMBIENT_MOTE 1u
#define LAUNCHER_AMBIENT_GLOW 2u
#define LAUNCHER_AMBIENT_BEAM 4u
typedef struct {
    char style[16];
    float density;
    uint32_t set_mask;   // LAUNCHER_AMBIENT_* colors given
    LngColor mote, glow, beam;
    float hour;          // -1: follow the local clock; else the hour to hold
    int reduced_motion;  // 1: motion = reduced
} LauncherAmbient;

// Whether the OS asks for less motion (Windows: "Animation effects" off).
// Cheap after the first call; it re-reads the setting every few calls.
int launcher_os_reduced_motion(void);
// Reduced motion from either the title's [ambient] motion or the OS.
int launcher_reduced_motion(void);

// [sound]: the launcher's and menu's synthesized cues (ui_sound.h).
//
//   [sound]
//   palette = marimba    ; marimba, glass, soft or none (default soft)
//   volume  = 0.6        ; 0 to 1 (default 0.5)
//   play    = FMV/A.STR, 1, 51.2, 52.1   ; PLAY also plays this part of a sound
//                        ; on the player's disc: file, channel, from and to in
//                        ; seconds (PS1 titles; none by default)
typedef struct {
    char palette[16];
    float volume;
    char play_file[64];      // "" for none
    int play_channel;
    double play_from, play_to;
} LauncherSound;

int launcher_sound_parse(const char* text, LauncherSound* out);
const LauncherSound* launcher_theme_game_sound(void);

// [shell]: an opt-in launcher layout drawn around the title's own art (see
// launcher_shell.inc). Off unless `style` names one; paths are relative to the
// executable's assets/ folder and may not leave it.
//
//   [shell]
//   style        = expedition                ; the only layout so far
//   scene        = img/scene.jpg             ; full-window background art
//   scene_shade  = 0.5                       ; how much of the usual darkening the
//                                            ; scene gets, 0.2 to 1 (default 1).
//                                            ; Pages of small print keep more
//   logo         = img/logo.png              ; the Play page's logo
//   logo_title   = on                        ; the logo is the Play page's title,
//                                            ; in the headline's place above PLAY
//   icon         = img/icon.png              ; square mark beside the brand
//   display_font = fonts/LilitaOne-Regular.ttf
//   kicker_font  = fonts/Caveat-VariableFont_wght.ttf
//   text_font    = fonts/Nunito-Medium.ttf   ; body text, here and in the in-game
//                                            ; menu (default: LatoLatin-Regular)
//   bold_font    = fonts/Nunito-Bold.ttf     ; its bold: setting names and lead
//                                            ; words (default: LatoLatin-Bold)
//   text_scale   = 1.1                       ; text_font and bold_font drawn this
//                                            ; much larger in the same lines, for
//                                            ; a face that runs small (0.8 to 1.25)
//   heading_font = fonts/Grandstander-Bold.ttf ; tabs, card headings and buttons
//                                            ; (default: tabs and headings take
//                                            ; bold_font, buttons the body text)
//   brand        = Smashing!                 ; name in the header (default: game name)
//   kicker       = Animal Adventures · Recompiled   ; line under the brand
//   headline     = The Wild Thornberrys | Animal Adventures   ; | breaks a line
//   menu_title   = Game menu                 ; the in-game menu's title, drawn like
//   menu_kicker  = Catch your breath         ; the pages' here, and the handwritten
//                                            ; line over it. The menu also takes the
//                                            ; logo, scene and fonts named above
//   best_resolution = display, 4k            ; PSX: the internal resolution the Best
//                                            ; picture preset sets (default 4x); any
//                                            ; others listed also count as Best
//   frame        = borderless                ; no system title bar: the header drags
//                                            ; the window and carries its buttons
//   window       = 1440x900                  ; logical size the launcher first opens
//                                            ; at (default 1100x880); a size the
//                                            ; player left it at wins from then on
//   window_min   = 1180x720                  ; smallest it can be resized to, for a
//                                            ; layout that needs the room
//   window_fill  = 72                        ; first open on a roomy display: grow,
//                                            ; keeping the shape, to this percent of
//                                            ; the work area (default: don't grow)
//   display_mods = pkg.id, other.id          ; PSX: mod packages whose switches sit
//                                            ; in Settings > Display
//                                            ; instead of on the Mods page
//   general_mods = pkg.id                    ; PSX: mod packages whose options
//                                            ; sit in Settings > System; the mod
//                                            ; keeps its switch on the Mods page
//   best_mods    = pkg.id                    ; PSX: mod packages the Best picture
//                                            ; preset turns on and Faithful off
//   corners      = 6                         ; one corner, in logical units, for
//                                            ; every button, card and panel here
//                                            ; and in the in-game menu, 0 to 32;
//                                            ; pictures are square then. Left out,
//                                            ; each kind keeps its own
//   hide_settings = section.key, ...         ; PSX: host settings this game has no
//                                            ; use for, left out of Settings
typedef struct {
    char style[16];
    char scene[96], logo[96], icon[96], display_font[96], kicker_font[96];
    char text_font[96], bold_font[96], heading_font[96];
    char brand[48], kicker[96], headline[128];
    char menu_title[32], menu_kicker[64];
    char best_resolution[64];
    char frame[16];
    char window[24], window_min[24], window_fill[8];
    char display_mods[192];
    char general_mods[192];
    char best_mods[192];
    char hide_settings[256];
    char corners[8];
    char text_scale[8];
    char scene_shade[8];
    char logo_title[8];
} LauncherShell;

int launcher_shell_parse(const char* text, LauncherShell* out);
const LauncherShell* launcher_theme_game_shell(void);
/* Whether the title's [shell] display_mods lists this mod package. */
int launcher_theme_game_display_mod(const char* package);
/* Whether the title's [shell] general_mods lists this mod package. */
int launcher_theme_game_general_mod(const char* package);
/* Whether the title's [shell] best_mods lists this mod package. */
int launcher_theme_game_best_mod(const char* package);
/* Whether the title's [shell] hide_settings lists this host setting. */
int launcher_theme_game_hides_setting(const char* id);
/* [shell] style set and frame = borderless: the launcher draws its own title
 * strip, so its window is created without the system frame. */
int launcher_theme_game_wants_frameless(void);
/* [shell] corners, in logical units, or -1 when unset, malformed or out of
 * range. launcher_theme_apply_game_overrides also puts it in the theme's radii. */
float launcher_theme_game_corners(void);
/* [shell] text_scale, or 1 when unset, malformed or out of range. */
float launcher_theme_game_text_scale(void);
/* [shell] scene_shade, or 1 when unset, malformed or out of range. */
float launcher_theme_game_scene_shade(void);
/* [shell] style and logo set, and logo_title = on. */
int launcher_theme_game_logo_title(void);
/* [shell] window, window_min and window_fill, each left unchanged when absent
 * or malformed (sizes are WxH in logical units, fill a percent). Returns
 * nonzero when the title set any of them. */
int launcher_theme_game_window_policy(int* w, int* h, int* min_w, int* min_h, int* fill_percent);

// [update]: where the launcher's opt-in "Check for updates" looks (see
// launcher_update.h). Off unless both keys are set; the player still turns the
// check on themselves.
//
//   [update]
//   repo  = TerpToke/SmashingRecomp     ; GitHub owner/name with the releases
//   asset = -windows-x64.zip            ; the release file's name ends with this;
//                                       ; its checksum is that name + ".sha256"
typedef struct {
    char repo[128];
    char asset[64];
} LauncherUpdateSource;

int launcher_update_source_parse(const char* text, LauncherUpdateSource* out);
const LauncherUpdateSource* launcher_theme_game_update(void);

// [map]: a progress map on the shell's Play page, read from the game's own
// save. Each stop is a place on the map image with the save bits that mark
// its parts done. Positions are 0 to 1 across and down the image; a flag is
// "byte.bit" of the save's data (from `offset` in the save's first block),
// optionally "=Name" for the part it stands for.
//
//   [map]
//   image  = img/map.jpg
//   save   = BASLUS-01128WILDTHRN   ; the save file's name on the card. For a
//                                   ; game that numbers its saves: "BASCUS-94907 JD-*".
//                                   ; With no image or stops this alone puts
//                                   ; the save on the Play page
//   offset = 0x200
//   unit   = chapters                ; what the parts are called
//   stop   = Egypt, 0.552, 0.439, 0.2=After the Nile Crocodile, 1.2=Sphinx Jinx
//
// Pictures can also come from the player's own disc (PS1: an MDEC still, see
// consoles/psx/psx_disc_art.h), read when the disc is verified and never
// stored. Each is "file, offset, WxH" plus an optional crop "x0, y0, x1, y1"
// in the frame's pixels; frames are shown at 4:3.
//
//   card       = 0.2, GAME.BAF, 0x1356190, 512x240, 14, 24, 487, 224
//                ; the picture a part earns once its flag is set
//   disc_image = GAME.BAF, 0x133C020, 512x240   ; the map itself, if found
//   disc_pos   = Egypt, 0.61, 0.40               ; a stop on the disc's map
#define LAUNCHER_MAP_STOPS 16
#define LAUNCHER_MAP_FLAGS 4
typedef struct {
    char name[24];
    float x, y;
    int flag_count;
    unsigned char byte[LAUNCHER_MAP_FLAGS], bit[LAUNCHER_MAP_FLAGS];
    char part[LAUNCHER_MAP_FLAGS][40];
} LauncherMapStop;
typedef struct {
    char file[64];
    unsigned offset;
    int w, h;
    int crop[4];   // x0, y0, x1, y1; all 0 = the whole frame
} LauncherDiscPicture;
#define LAUNCHER_MAP_CARDS 32
typedef struct {
    unsigned char byte, bit;   // the save flag that earns it
    LauncherDiscPicture pic;
} LauncherMapCard;
typedef struct {
    char image[96], save[24], unit[24];
    int offset;
    int stop_count;
    LauncherMapStop stops[LAUNCHER_MAP_STOPS];
    int card_count;
    LauncherMapCard cards[LAUNCHER_MAP_CARDS];
    int has_disc_image;
    LauncherDiscPicture disc_image;
    // Where each stop sits on the disc's map (same order as `stops`).
    unsigned char has_disc_pos[LAUNCHER_MAP_STOPS];
    float disc_x[LAUNCHER_MAP_STOPS], disc_y[LAUNCHER_MAP_STOPS];
    // disc_pos lines as read, matched to stops by name once the section is read.
    int pos_count;
    char pos_name[LAUNCHER_MAP_STOPS][24];
    float pos_x[LAUNCHER_MAP_STOPS], pos_y[LAUNCHER_MAP_STOPS];
} LauncherMap;

int launcher_map_parse(const char* text, LauncherMap* out);
const LauncherMap* launcher_theme_game_map(void);

// [puzzle]: a jigsaw on the shell's Play page, in the cover's place, that fills
// in from the game's own save. Its board and pieces are read from the player's
// own disc when it is verified, and never stored. [map] save names the save.
// Without a sheet, a board and a piece there is no puzzle, and the cover stays.
// When the page first shows a save, the list of places is ticked off from the
// top while the pieces fly from it to the board; a Replay button plays it again.
// Reduced motion leaves out both.
//
//   [puzzle]
//   sheet   = DATA/ART.RAW, 384x256      ; a file of bare 16-bit pixels, as the console
//            ; keeps them in video memory, and their size
//   board   = 96, 0, 31x164, 112, 233    ; the empty board: where its 4-bit pixels are on
//            ; the sheet and their size, counted in 16-bit pixels across, then its palette
//   piece   = 320, 0, 16x64, 112, 245, -11, -9   ; one line a piece, in the order of the
//            ; save's bits: the same, then where it goes on the board, in the board's pixels
//   slots   = 0x20C, 1-15, 0x220, 344, 0x204     ; a save file that holds many games: where
//            ; the number of the last one saved is, the numbers it can be, where number 0
//            ; would start, how long each is, and a bit for each in use. All below count
//            ; from the start of that game's part
//   name    = -12, 12                    ; the name the player gave it: where, how long
//   earned  = 0x44                       ; a bit for each piece won
//   placed  = 0x46                       ; a bit for each piece put on the board, if the
//            ; game has the player do that
//   tip     = Put it on the board in the game.   ; for a piece won but not placed: it glows,
//            ; and pointing at it says this
//   counter = Reptar Bars, 0x48, 0xC8, 32, 15   ; something collected that buys a piece:
//            ; the bits found, the bits spent, how many 32-bit words of each, the price
//   place   = Toy Palace, 64.6           ; one line a place that gives a piece, and the
//            ; "byte.bit" set once it has
#define LAUNCHER_PUZZLE_PIECES 16
#define LAUNCHER_PUZZLE_PLACES 16
typedef struct {
    int x, y, w, h;      // on the sheet; x and w in 16-bit pixels
    int clut_x, clut_y;
    int at_x, at_y;      // on the board, in the picture's own pixels
} LauncherPuzzleCut;
typedef struct {
    char sheet[64];
    int sheet_w, sheet_h;
    int has_board;
    LauncherPuzzleCut board;
    int pieces;
    LauncherPuzzleCut piece[LAUNCHER_PUZZLE_PIECES];
    int has_slots, slot_last, slot_min, slot_max, slot_at, slot_size, slot_used;
    int name_at, name_len;     // 0 long: none
    int earned, placed;        // -1: none
    char tip[160];
    char counter[24];
    int found, spent, words, price;
    int places;
    struct { char name[32]; unsigned char byte, bit; } place[LAUNCHER_PUZZLE_PLACES];
} LauncherPuzzle;
int launcher_puzzle_parse(const char* text, LauncherPuzzle* out);
const LauncherPuzzle* launcher_theme_game_puzzle(void);

// What a save says about the puzzle.
typedef struct {
    int found;         // a game is saved there
    int slot;          // its number
    char name[24];     // what the player called it, or empty
    unsigned earned, placed;   // a bit a piece; placed is earned when the game has no such step
    int won, on_board;         // how many of each
    int counter;       // collected and not spent
    int counter_all;   // collected in all
    unsigned places;   // a bit a place that has given its piece
} LauncherPuzzleState;
// Reads `len` bytes of the save file's data. Reads nothing outside them.
void launcher_puzzle_read(const LauncherPuzzle* p, const unsigned char* save, size_t len, LauncherPuzzleState* out);

// [finds]: an extra shell tab showing what sits unused on the game's
// disc (PS1: consoles/psx/psx_model.h), read from the player's own disc when
// the tab is opened and never stored. No model lines, no tab.
//
//   [finds]
//   title  = Hidden Finds                    ; the tab and its page
//   kicker = Still on the disc               ; the handwritten line over it
//   about  = Made for the game, then left out.   ; a line or two beside the list
//   model  = Nigel, GAME.BAF, 0x507800, 0xF258, 2-21, What it is, in a line.
//            ; name, file, offset, size, the poses to play (first-last, from 0;
//            ; one number holds still), then anything to say about it.
//            ; "4-21 in place" keeps a run that covers ground on the spot.
//            ; "0 textures 0-6" shows its textures 0 to 6 in turn, for a
//            ; sign the game would have changed the words on
//            ; "0-30 parts 5" draws only its part 5 (or "parts 9-13"), counted
//            ; from 1, even where the game keeps it hidden. "parts 9-13 in a
//            ; row" stands them side by side, for ones the game never placed
//   model  = Knarf, LEVEL0/KNARF04.BZZ#8, 0, 0, 0-131, What it is.
//            ; a file that holds many models: # and which one, and size 0 for
//            ; the whole file (PS1: consoles/psx/psx_model_bzz.c).
//            ; "A.BZZ#8@77" plays only animation 77 on it, and "A.BZZ+B.BZZ#8"
//            ; is for a model that needs something from a second file
//            ; "A.HIE+A.MOD+A.RAW#1" is figure 1 of three files, and #1005 its
//            ; model 5 alone (PS1: consoles/psx/psx_model_pairs.c)
//            ; "A.MOD+A.RAW#782" is model 782 of a file and its picture, and
//            ; "LEVEL.BIN+A.RAW#1" a whole level, looked into from above
//            ; (PS1: consoles/psx/psx_model_db.c)
//   more   = Throne, ...                     ; the same, as a small tile under
//            ; the models: they get the big cards and come first
//   move   = Howl, ...                       ; the same, in a list of its own:
//            ; a move nobody sees, on a model that is in the game
//   place  = Lost Level, ...                 ; the same, in a list of its own:
//            ; a whole level, to look around in
//   sound  = Clip 1, XA/XA1.XA, 12, What it is, in a line.
//            ; name, file, channel, then anything to say about it (PS1:
//            ; consoles/psx/psx_xa.h). "12 at 800 for 96" reads only 96
//            ; sectors from sector 800, for a file with many lines of speech
//            ; in it. Those with the name of the one before them add to that
//            ; one, as a kit does: one entry, a pad each
//   track  = Track 4, 4, What it is.
//            ; a CD audio track by its number, for a disc with its music on
//            ; tracks of its own. Listed with the sounds.
//   sample = Growl, LEVEL3E/3E.BZZ, 40, What it is.
//            ; one recording out of an archive's sound bank, counted from 0
//            ; (PS1: consoles/psx/psx_bzz.h). Listed with the sounds.
//   tune   = Title Tune, GAME.BAF, 0x100, 0x2000, 0x1000, What it is.
//            ; a .SEQ and the bank it is played on: name, file, where the
//            ; tune, the bank's header and its sounds start (consoles/psx/
//            ; psx_vab.h). Listed with the sounds. "0x100 only 16 at 137"
//            ; plays just the tune's channel 16 (they count from 1), at 137
//            ; beats a minute: for a part the game would have brought in.
//            ; "A.SEP+B.VH+B.VB" is for a tune, header and sounds in files
//            ; of their own; of a .SEP's songs it plays the one at the start
//   kit    = Bongo Sounds, GAME.BAF, 0x2000, 0x1000, What it is.
//            ; a bank on its own: header, sounds. One entry, a pad each.
//            ; "0x1000 only 4 5 13" leaves out the rest of the bank, counted
//            ; from 1 in its own order, then the sounds nothing in the bank
//            ; plays. A kit with the name of the one before it adds to
//            ; that one
//   picture = Old Map, GAME.BAF, 0x3000, 27680, 512x240, What it is.
//            ; name, file, offset, size, pixels (an MDEC still), shown 4:3
//   screen = Old Menu, LEVEL0/TITLE.BZZ, 45@0:0 10@144:32, 512x240, What it is.
//            ; a screen put back together from the pictures in an archive:
//            ; which picture @ x : y, in the order they are drawn (PS1:
//            ; consoles/psx/psx_bzz.h). Listed with the pictures.
//   note   = A secret reset, Hold Select, then Start.
//            ; a find there is nothing to show of: title, then the words
//   page   = Old readme, LEVEL0/README.TXT, What it is.
//            ; a text file on the disc, shown whole, or a few joined with +
//            ; one after the other: title, file, then
//            ; anything to say over it. Listed with the notes
//   frame  = img/frame.png, 160, 64, 20
//            ; a picture frame around what is on show, instead of the plain
//            ; border: a square-on frame with a clear middle and outside, how
//            ; far its corners reach, how wide its sides are (both in the
//            ; picture's pixels), and how wide to show the sides
//            ; (slimmer around a small stage). Corners keep
//            ; their shape; the sides repeat to fit. tools/launcher_frame.py
//            ; makes the picture and this line from frame art.
//   moves_about, places_about, pictures_about, sounds_about, notes_about = ...
//            ; `about` for those lists
//
// The models, moves, places, pictures, sounds and notes are six lists, with a switch
// between them once there is more than one.
#define LAUNCHER_FINDS 96   // models, moves and places together
enum { LAUNCHER_FIND_MODEL, LAUNCHER_FIND_MOVE, LAUNCHER_FIND_PLACE, LAUNCHER_FIND_LISTS };
typedef struct {
    char name[32], file[96], about[200];
    unsigned offset, size;   // size 0: the whole file
    int item;                // which model in it, 0 for a file of one; upper 16 bits: one animation, 0 for all
    int first, last, in_place;
    int texture_first, texture_last;   // -1: each its own
    int part_first, part_last, in_row; // 0: all its parts, as the file shows them
    int small;   // a `more` line
    int list;    // 0, or LAUNCHER_FIND_MOVE or _PLACE for a `move` or `place` line
} LauncherFind;
#define LAUNCHER_FIND_SOUNDS 128
enum { LAUNCHER_FIND_CHANNEL, LAUNCHER_FIND_TUNE, LAUNCHER_FIND_KIT, LAUNCHER_FIND_TRACK, LAUNCHER_FIND_SAMPLE };
typedef struct {
    char name[32], file[128], about[200];
    int kind, channel;        // `channel` for a `sound` line, or a `track`'s or `sample`'s number
    unsigned seq, vh, vb;     // where a `tune` or a `kit` is
    uint64_t only;            // a kit's sounds or a tune's channels, a bit each; 0 = all
    int tempo;                // a tune's beats a minute; 0 = its own
    unsigned from, sectors;   // for a `sound` line that is part of its file; 0 sectors = all of it
} LauncherFindSound;
#define LAUNCHER_FIND_PICTURES 16
typedef struct {
    char name[32], file[64], about[200];
    char parts[160];          // a `screen` line's pictures; empty for a still
    unsigned offset, size;
    int w, h;
} LauncherFindPicture;
#define LAUNCHER_FIND_NOTES 32
typedef struct {
    char title[48], text[480];
    char file[192];  // a `page` line's; empty for a note
} LauncherFindNote;
typedef struct {
    char title[24], kicker[64], about[240], moves_about[240], places_about[240], pictures_about[240], sounds_about[240], notes_about[240];
    char frame[96];   // empty: no frame
    int frame_corner, frame_side, frame_shown;
    int count, pictures, sounds, notes;
    LauncherFind model[LAUNCHER_FINDS];
    LauncherFindPicture picture[LAUNCHER_FIND_PICTURES];
    LauncherFindSound sound[LAUNCHER_FIND_SOUNDS];
    LauncherFindNote note[LAUNCHER_FIND_NOTES];
} LauncherFinds;

// [disc]: a shell tab beside the finds with everything on the game's disc, by
// kind: movies, models, places, music, sounds, voices, pictures. Read from the
// player's own disc as each is looked at, and never stored. No index, no tab.
//
//   [disc]
//   title  = Field Guide              ; the tab and its page
//   kicker = Everything on your disc  ; the handwritten line over it
//   index  = disc_index.txt           ; what is where, beside this file
//                                     ; (launcher_disc_index.h has the format)
//
// What is on show sits in the [finds] frame, if there is one.
typedef struct {
    char title[24], kicker[64], index[96];
} LauncherDisc;
int launcher_disc_parse(const char* text, LauncherDisc* out);
const LauncherDisc* launcher_theme_game_disc(void);

// [news]: a few short lines on the Play page about this version, and a link to
// the rest. Shipped with the title, so nothing is fetched to show them.
//
//   [news]
//   version = 0.7.0                 ; "New in 0.7.0"; without it, "New in this version"
//   line    = Forest crossroads: play through the room the developers left behind.
//            ; up to four; what comes before a colon is shown bold
//   more    = https://github.com/owner/name/releases   ; "All changes" (https only)
#define LAUNCHER_NEWS_LINES 4
typedef struct {
    char version[24], more[192];
    int count;
    char line[LAUNCHER_NEWS_LINES][160];
} LauncherNews;
int launcher_news_parse(const char* text, LauncherNews* out);
const LauncherNews* launcher_theme_game_news(void);

// [support]: a small button in the shell's title strip that opens the project's
// donation page in the player's browser. No link, no button. Nothing is loaded
// from the page: the launcher only hands the address over when it is pressed.
//
//   [support]
//   link  = https://ko-fi.com/yourname   ; https only
//   label = Support me on Ko-fi          ; without it, "Support this project"
//   color = #72a4f2                      ; without it, accent2
//   art   = mug                          ; what steams beside the words: mug, or diaper
typedef struct {
    char link[192], label[48];
    LngColor color;
    int has_color, diaper;
} LauncherSupport;
int launcher_support_parse(const char* text, LauncherSupport* out);
const LauncherSupport* launcher_theme_game_support(void);

// [mods]: pictures beside a mod on the Mods page. More than one for the same
// package take turns.
//
//   [mods]
//   picture = pkg.id, GAME.BAF, 0x3000, 27680, 512x240   ; from the player's
//            ; disc: file, offset, size, pixels (an MDEC still), shown 4:3
//   picture = pkg.id, img/map.jpg                        ; or shipped art
#define LAUNCHER_MOD_PICTURES 16
typedef struct {
    char package[96], file[96];
    int disc;                 // `file` is on the disc; else inside assets/
    unsigned offset, size;
    int w, h;
} LauncherModPicture;
typedef struct {
    int count;
    LauncherModPicture picture[LAUNCHER_MOD_PICTURES];
} LauncherModPictures;
int launcher_mod_pictures_parse(const char* text, LauncherModPictures* out);
const LauncherModPictures* launcher_theme_game_mod_pictures(void);

int launcher_finds_parse(const char* text, LauncherFinds* out);
const LauncherFinds* launcher_theme_game_finds(void);

// Parses the [ambient] section (defaults first); returns the keys read.
int launcher_ambient_parse(const char* text, LauncherAmbient* out);
// The loaded game's ambient settings (defaults until loaded).
const LauncherAmbient* launcher_theme_game_ambient(void);

// Applies the loaded game overrides (none until a host or the launcher loads).
void launcher_theme_apply_game_overrides(LauncherTheme* t);

// Console theme by name with the game overrides on top.
LauncherTheme launcher_theme_for_game(const char* theme_name);

#ifdef __cplusplus
}
#endif

#endif
