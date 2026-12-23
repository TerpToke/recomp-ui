// recomp_ui_psx_launcher_rows.h -- a title's own rows on the launcher's PSX
// Settings pages.
//
// The in-game menu takes a title's rows through recomp_ui_psx_menu.h. This is
// the same for the launcher, so a setting the title owns can have one name,
// one help line and one saved value in both places: hand both the same items
// and the same callbacks.
//
// A row lands on the page its item's `section` names ("Display", "Graphics",
// "Audio", "System", "Advanced"), under `group`; a group the page already has
// takes the row at its end. BOOL, CHOICE and INT items are drawn, others left out.
// The search and "Reset to defaults" cover them like any other row.
#ifndef RECOMP_UI_PSX_LAUNCHER_ROWS_H
#define RECOMP_UI_PSX_LAUNCHER_ROWS_H

#include <stddef.h>
#include "recomp_runtime_ui.h"

#ifdef __cplusplus
extern "C" {
#endif

#define RECOMP_UI_HAS_PSX_LAUNCHER_ROWS 1

typedef struct RecompUiPsxLauncherRow {
    RecompRuntimeUiItem item;
    const char *group;      /* the heading it sits under */
    int default_value;      /* what "Reset to defaults" sets */
} RecompUiPsxLauncherRow;

typedef struct RecompUiPsxLauncherRows {
    const RecompUiPsxLauncherRow *rows;
    size_t count;
    void *context;
    /* As in RecompUiPsxTitleRows, called on the launcher's thread before the
     * game starts. set_value saves. is_enabled may be NULL (always on). */
    int (*get_value)(void *context, const RecompRuntimeUiItem *item, int *value_out);
    int (*set_value)(void *context, const RecompRuntimeUiItem *item, int value);
    int (*is_enabled)(void *context, const RecompRuntimeUiItem *item);
} RecompUiPsxLauncherRows;

/* The table and every string in it are borrowed and must outlive the launcher;
 * NULL clears. A static initializer in the title's code is a good place. */
void recomp_ui_psx_launcher_set_rows(const RecompUiPsxLauncherRows *rows);

#ifdef __cplusplus
}
#endif
#endif
