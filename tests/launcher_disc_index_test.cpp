// launcher_disc_index.cpp: the index of everything on a disc.
#include "launcher_disc_index.h"

#include <cstdio>

static int failed;
static void expect(bool ok, const char* what) {
    if (!ok) { std::fprintf(stderr, "FAIL disc index: %s\n", what); failed = 1; }
}

int main() {
    const LauncherDiscIndex x = launcher_disc_index_parse(
        "; words\r\n"
        "movie | Too early | A.STR | 1\n"
        "@ Movies | All of them.\r\n"
        "movie | The start | FMV/A.STR | 12.5 | How it begins, more or less.\r\n"
        "# Kenya\n"
        "movie | Arriving | FMV/B.STR | 3\n"
        "movie | No time | FMV/B.STR |\n"
        "@Places\n"
        "view | A map | GAME.BAF | 0x100 | 900 | 512x240 | Where to?\n"
        "layer | 0x500 | 2000 | 0x900 | 80 | 64\n"
        "layer | 0x900 | 2000\n"
        "view | Odd | GAME.BAF | 0x100 | 900 | 500x240\n"
        "tim | Birds | GAME.BAF | 0x40 x12 | 704\n"
        "layer | 0x500 | 2000 | 0x900 | 80 | 64\n"
        "tim | Corner | GAME.BAF | 0x40 4bit 1 2 3 4 5 6 | 704 | One piece.\n"
        "tim | Bad | GAME.BAF | 0x40 4bit 1 2 3 | 704\n"
        "@ Sounds\n"
        "voice | Hello | XA/A.XA | 31\n"
        "voice | Hello | XA/A.XA | 32\n"
        "tune | T | G | 1 | 2 | 3 | About\n"
        "kit | K | G | 2 | 3\n"
        "file | A.EXE | 2 MB | The game.\n"
        "model | M | G | 0 | 0\n"
        "model | M | G | 0x10 | 20\n"
        "thing | M\n");
    expect(x.tabs.size() == 3 && x.skipped == 9, "tabs, and what doesn't fit");
    if (x.tabs.size() != 3) return 1;
    const auto& movies = x.tabs[0].items;
    expect(x.tabs[0].name == "Movies" && x.tabs[0].about == "All of them." && movies.size() == 2, "movies");
    expect(movies[0].at == 12.5 && movies[0].about == "How it begins, more or less." && movies[0].group == -1, "the first");
    expect(movies[1].group == 0 && x.tabs[0].groups[0] == "Kenya" && movies[1].about.empty(), "under a heading");
    const auto& places = x.tabs[1].items;
    expect(places.size() == 3 && places[0].offset == 256 && places[0].size == 900 && places[0].w == 512 && places[0].h == 240, "a view");
    expect(places[0].layers.size() == 1 && places[0].layers[0].palette == 64 && places[0].layers[0].tiles == 0x900 && places[1].layers.empty(), "its layer");
    expect(places[1].count == 12 && places[2].count == 1 && places[2].part[0] == 4 && places[2].part[6] == 6, "pictures");
    const auto& sounds = x.tabs[2].items;
    expect(sounds.size() == 5 && sounds[0].channel == 31 && sounds[1].seq == 1 && sounds[1].vb == 3 && sounds[2].vh == 2, "sounds");
    expect(sounds[0].sound() && !sounds[0].pictured() && sounds[3].file == "2 MB" && sounds[4].pictured(), "kinds");
    expect(launcher_disc_index_load("no such file").tabs.empty(), "no file, no tabs");
    return failed;
}
