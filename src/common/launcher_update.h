// launcher_update.h - opt-in self-update from a title's GitHub releases.
//
// A title turns this on with an [update] section in theme_game.ini (see
// launcher_theme_overrides.h). The player then gets a "Check for updates"
// switch in the launcher; it is off until they turn it on, because it talks to
// the internet. When on, the launcher asks GitHub for the latest release once
// per start. A newer version can be downloaded, checked against the release's
// .sha256 file, unpacked beside the program and swapped in on restart. Saves
// and the player's own settings files are never replaced.
//
// Every network and file step runs on a worker thread; the UI polls
// launcher_update_get_status() each frame.
//
// Windows only for now. Elsewhere launcher_update_supported() is 0 and the
// launcher shows nothing.

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    LAUNCHER_UPDATE_IDLE = 0,     // nothing asked yet
    LAUNCHER_UPDATE_CHECKING,     // asking GitHub for the latest release
    LAUNCHER_UPDATE_CURRENT,      // this is the newest release
    LAUNCHER_UPDATE_AVAILABLE,    // `latest` is newer; nothing downloaded yet
    LAUNCHER_UPDATE_DOWNLOADING,  // fetching, checking and unpacking it
    LAUNCHER_UPDATE_READY,        // unpacked and checked; restart to apply
    LAUNCHER_UPDATE_FAILED        // see `error`; a new check or download may retry
} LauncherUpdateState;

typedef struct {
    LauncherUpdateState state;
    char latest[32];              // newest release's version, without the leading "v"
    char notes_url[256];          // the release's page on GitHub
    char error[192];              // one plain sentence for the player
    float progress;               // 0..1 while downloading; -1 when the size is unknown
} LauncherUpdateStatus;

// 1 where this build can update itself (Windows).
int launcher_update_supported(void);

// Where updates come from: `repo` is "owner/name" on GitHub; the release asset
// is the one whose name ends with `asset_suffix` (e.g. "-windows-x64.zip"),
// and its checksum is that name plus ".sha256". `current_version` is this
// build's version ("0.3.0" or "v0.3.0"). Call once at start-up, before any
// other call. Also finishes a previous update: files it set aside are deleted.
void launcher_update_configure(const char* repo, const char* asset_suffix,
                               const char* current_version);

// 1 when launcher_update_configure got a repo, an asset suffix and a version,
// and the program is an installed release (RELEASE_MANIFEST.json beside it).
// A development build folder never offers updates, so a release can't be
// swapped over it.
int launcher_update_configured(void);

// The player's switch, kept in update.ini beside the program. Off by default.
int launcher_update_enabled(void);
void launcher_update_set_enabled(int on);

// Start a check (no-op while one is running or after a download began).
void launcher_update_check(void);
// Start downloading the release the last check found (state AVAILABLE or FAILED
// after a failed download).
void launcher_update_download(void);
// Swap the unpacked release in and start the new program. Returns 1 when the
// new program was started: the caller must then quit at once. Returns 0 and
// leaves the old files in place on failure (the status says why).
int launcher_update_apply_and_restart(void);

void launcher_update_get_status(LauncherUpdateStatus* out);

// 1 when version a is newer than version b ("0.10.0" > "0.9.2"; a leading "v"
// is ignored; missing parts count as 0). Exposed for tests.
int launcher_update_version_newer(const char* a, const char* b);

// Pull "tag_name" and the two asset URLs out of a GitHub release JSON. Each
// output is "" when absent. Returns 1 when tag and zip URL were found. Exposed
// for tests.
int launcher_update_parse_release(const char* json, const char* asset_suffix,
                                  char* tag, unsigned tag_cap,
                                  char* zip_url, unsigned zip_cap,
                                  char* sha_url, unsigned sha_cap);

#ifdef __cplusplus
}
#endif
