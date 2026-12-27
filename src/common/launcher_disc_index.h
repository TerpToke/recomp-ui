// launcher_disc_index.h -- what is where on the game's disc, for the shell tab
// that shows all of it ([disc] in theme_game.ini, launcher_theme_overrides.h).
//
// The index is a text file the title ships: names and places only, never a
// byte of the game. Everything it lists is read from the player's own disc
// when it is looked at. One line each, fields between bars:
//
//   @ Movies | Two lines beside the list.        a tab on the page
//   # Kenya                                      a heading in its list
//   movie | Name | FMV/A.STR | 12 | About it.
//         | the seconds in that its picture comes from
//   model | Name | GAME.BAF | 0x507800 | 62040 | About it.
//   view  | Name | GAME.BAF | 33630928 | 18496 | 512x240 | About it.
//         | an MDEC still, shown 4:3
//   layer | 0x1000 | 1076 | 0x9000 | 8000 | 0x2000   on the view above it, in
//         | the same file: where and how long it is, then its tiles, and its
//         | palette (consoles/psx/psx_tim.h)
//   tim   | Name | GAME.BAF | 0x100 | 8448 | About it.
//         | "0x100 x12" is twelve one after the other, shown side by side;
//         | "0x100 4bit 0 16 8 32 0 63" a part of one, as PsxTimPart has it
//   voice | Name | XA/A.XA | 12 | About it.      a channel of a CD-XA file
//   tune  | Name | GAME.BAF | 0x100 | 0x2000 | 0x1000 | About it.
//         | a .SEQ, then its bank's header and sounds
//   kit   | Name | GAME.BAF | 0x2000 | 0x1000 | About it.   a bank on its own
//   file  | Name | How big, or what it is | About it.   nothing to show, but there
//
// `About it` can be left out. A line that doesn't fit is skipped and counted.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct LauncherDiscLayer {
    uint32_t offset = 0, size = 0, tiles = 0, tiles_size = 0, palette = 0;
};

struct LauncherDiscItem {
    enum Kind { Movie, Model, View, Tim, Voice, Tune, Kit, File };
    Kind kind = File;
    std::string name, file, about;   // `file` of a File is the words after its name
    uint32_t offset = 0, size = 0;
    int w = 0, h = 0;                // a view's
    double at = 0.0;                 // a movie's
    int channel = 0;                 // a voice's
    uint32_t seq = 0, vh = 0, vb = 0;
    int count = 1;                   // a TIM's
    int part[7] = {};                // bits, x, y, w, h, palette x, y; bits 0 = all of it
    std::vector<LauncherDiscLayer> layers;
    int group = -1;                  // its heading, in the tab's

    bool sound() const { return kind == Voice || kind == Tune || kind == Kit; }
    bool pictured() const { return kind <= Tim; }   // has a picture for the list
};

struct LauncherDiscTab {
    std::string name, about;
    std::vector<std::string> groups;
    std::vector<LauncherDiscItem> items;
};

struct LauncherDiscIndex {
    std::vector<LauncherDiscTab> tabs;
    int skipped = 0;
};

LauncherDiscIndex launcher_disc_index_parse(const std::string& text);
// Empty when the file isn't there.
LauncherDiscIndex launcher_disc_index_load(const std::string& path);
