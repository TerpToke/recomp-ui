// The in-game menu's pointer (psx_menu_cursor.h) against a stand-in game that
// hides and shows it the way psxrecomp's window_fullscreen.h does.
#include "psx_menu_cursor.h"

#include <cstdio>

namespace {
int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); g_fail = 1; } } while (0)

struct Game {
    rui_psx::MenuCursor menu;
    bool open = false, visible = true;
    int mode = 0;   // 0 window, 1 borderless, 2 exclusive
    void event() {
        switch (menu.step(open, visible, mode != 0)) {
        case rui_psx::CursorStep::Show: visible = true; break;
        case rui_psx::CursorStep::Hide: visible = false; break;
        case rui_psx::CursorStep::None: break;
        }
    }
    void set_mode(int m) { mode = m; visible = m == 0; event(); }
    void set_open(bool o) { open = o; event(); }
};
}  // namespace

int main() {
    for (int from = 0; from <= 2; ++from)
        for (int to = 0; to <= 2; ++to) {
            Game g;
            g.set_mode(from);
            CHECK(g.visible == (from == 0));
            g.set_open(true);
            CHECK(g.visible);
            g.set_mode(to);          // from inside the menu
            CHECK(g.visible);
            g.set_open(false);
            CHECK(g.visible == (to == 0));
            g.set_open(true);        // and the next time it opens
            CHECK(g.visible);
            g.set_open(false);
            CHECK(g.visible == (to == 0));
        }
    std::printf("psx_menu_cursor_test: %s\n", g_fail ? "FAIL" : "ok");
    return g_fail;
}
