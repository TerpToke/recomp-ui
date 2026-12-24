/* psx_menu_cursor.h -- when the in-game menu shows and hides the system pointer.
 *
 * The game hides the pointer while it is fullscreen. The menu shows it for as
 * long as it is open and puts it back on the way out. Changing the window mode
 * from inside the menu makes the game hide or show the pointer again, so what
 * the menu did earlier says nothing about the pointer now: look every time. */
#pragma once

namespace rui_psx {

enum class CursorStep { None, Show, Hide };

struct MenuCursor {
    bool shown_by_menu = false;

    CursorStep step(bool open, bool visible, bool fullscreen) {
        if (open) {
            if (visible) return CursorStep::None;
            shown_by_menu = true;
            return CursorStep::Show;
        }
        const bool hide = shown_by_menu && fullscreen && visible;
        shown_by_menu = false;
        return hide ? CursorStep::Hide : CursorStep::None;
    }
};

}  // namespace rui_psx
