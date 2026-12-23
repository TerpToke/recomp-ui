// launcher_menu_size.h -- the player's Menu size: one setting that enlarges
// both the launcher and the in-game menu, for 4K screens and playing from the
// couch. It comes on top of what each already does by itself (the launcher
// follows the display's scale, the menu follows the window's height).
//
// Kept by recomp-ui as "menu_size" (a percent) in menu.ini beside the program,
// since the launcher and the menu are the same program at different moments
// and no host setting is read by both. Every call is safe from any thread.
#ifndef LAUNCHER_MENU_SIZE_H
#define LAUNCHER_MENU_SIZE_H

#include "recomp_runtime_ui.h"

#ifdef __cplusplus
extern "C" {
#endif

#define RECOMP_RUNTIME_UI_KEY_MENU_SIZE "display.menu_size"

int   launcher_menu_size(void);             // 100 (default), 125 or 150
void  launcher_menu_size_set(int percent);  // the nearest of those; saved at once
float launcher_menu_size_scale(void);       // 1.0, 1.25 or 1.5

// The setting as a row: a choice whose values are the percents above.
const RecompRuntimeUiItem* launcher_menu_size_item(void);

// Tests: keep it in this file instead (NULL: menu.ini again), and read it afresh.
void launcher_menu_size_use_file(const char* path);

#ifdef __cplusplus
}
#endif

#endif
