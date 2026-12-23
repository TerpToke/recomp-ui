// launcher_update.c - see launcher_update.h.
#include "launcher_update.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

// ---- portable parts (also built into the tests) ---------------------------

static const char* skip_v(const char* s) {
    if (s && (*s == 'v' || *s == 'V')) ++s;
    return s ? s : "";
}

int launcher_update_version_newer(const char* a, const char* b) {
    a = skip_v(a);
    b = skip_v(b);
    for (int part = 0; part < 4; ++part) {
        long x = 0, y = 0;
        while (isdigit((unsigned char)*a)) x = x * 10 + (*a++ - '0');
        while (isdigit((unsigned char)*b)) y = y * 10 + (*b++ - '0');
        if (x != y) return x > y;
        if (*a == '.') ++a; else while (*a && *a != '.') ++a;   // "1-beta" counts as 1
        if (*b == '.') ++b; else while (*b && *b != '.') ++b;
        if (!*a && !*b) break;
    }
    return 0;
}

/* The string value after "key": at `from`, unescaped into dst. Returns a
 * pointer past the value, or NULL. */
static const char* json_string_after(const char* from, const char* key,
                                     char* dst, unsigned cap) {
    char pat[48];
    snprintf(pat, sizeof pat, "\"%s\"", key);
    const char* k = strstr(from, pat);
    if (!k) return NULL;
    const char* p = k + strlen(pat);
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') ++p;
    if (*p != ':') return NULL;
    ++p;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') ++p;
    if (*p != '"') return NULL;
    ++p;
    unsigned n = 0;
    while (*p && *p != '"') {
        char c = *p++;
        if (c == '\\' && *p) {
            c = *p++;
            if (c == 'n') c = '\n';
            else if (c == 't') c = '\t';
            else if (c == 'u') {          // \uXXXX: keep ASCII, drop the rest
                unsigned v = 0;
                for (int i = 0; i < 4 && isxdigit((unsigned char)*p); ++i, ++p)
                    v = v * 16 + (unsigned)(isdigit((unsigned char)*p) ? *p - '0' : (tolower((unsigned char)*p) - 'a' + 10));
                if (v >= 0x80) continue;
                c = (char)v;
            }
        }
        if (n + 1 < cap) dst[n++] = c;
    }
    if (cap) dst[n] = '\0';
    return *p == '"' ? p + 1 : NULL;
}

static int ends_with(const char* s, const char* suffix) {
    size_t n = strlen(s), m = strlen(suffix);
    return m <= n && strcmp(s + n - m, suffix) == 0;
}

int launcher_update_parse_release(const char* json, const char* asset_suffix,
                                  char* tag, unsigned tag_cap,
                                  char* zip_url, unsigned zip_cap,
                                  char* sha_url, unsigned sha_cap) {
    if (tag_cap) tag[0] = '\0';
    if (zip_cap) zip_url[0] = '\0';
    if (sha_cap) sha_url[0] = '\0';
    if (!json || !asset_suffix || !asset_suffix[0]) return 0;
    json_string_after(json, "tag_name", tag, tag_cap);
    char sha_suffix[96];
    snprintf(sha_suffix, sizeof sha_suffix, "%s.sha256", asset_suffix);
    char url[512];
    for (const char* p = json; (p = json_string_after(p, "browser_download_url", url, sizeof url));) {
        if (ends_with(url, asset_suffix) && !zip_url[0]) snprintf(zip_url, zip_cap, "%s", url);
        else if (ends_with(url, sha_suffix) && !sha_url[0]) snprintf(sha_url, sha_cap, "%s", url);
    }
    return tag[0] && zip_url[0];
}

#if !defined(_WIN32)

int launcher_update_supported(void) { return 0; }
void launcher_update_configure(const char* repo, const char* asset_suffix,
                               const char* current_version) {
    (void)repo; (void)asset_suffix; (void)current_version;
}
int launcher_update_configured(void) { return 0; }
int launcher_update_enabled(void) { return 0; }
void launcher_update_set_enabled(int on) { (void)on; }
void launcher_update_check(void) {}
void launcher_update_download(void) {}
int launcher_update_apply_and_restart(void) { return 0; }
void launcher_update_get_status(LauncherUpdateStatus* out) {
    if (out) memset(out, 0, sizeof *out);
}

#else  // _WIN32 ---------------------------------------------------------------

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>

#define UPD_STAGING   L"update-staging"
#define UPD_MANIFEST  L"update-staging\\set-aside.txt"
#define UPD_SETTINGS  L"update.ini"

static CRITICAL_SECTION g_lock;
static int g_lock_ready;
static LauncherUpdateStatus g_status;
static char g_repo[128], g_suffix[64], g_current[32];
static char g_zip_url[512], g_sha_url[512];
static wchar_t g_exe_path[MAX_PATH], g_exe_dir[MAX_PATH], g_exe_name[MAX_PATH];
static wchar_t g_payload[MAX_PATH];   // unpacked release root, once READY
static int g_release_install;         // RELEASE_MANIFEST.json sits beside the program
static volatile LONG g_busy;

int launcher_update_supported(void) { return 1; }

static void set_state(LauncherUpdateState st, const char* error) {
    EnterCriticalSection(&g_lock);
    g_status.state = st;
    if (error) snprintf(g_status.error, sizeof g_status.error, "%s", error);
    else g_status.error[0] = '\0';
    LeaveCriticalSection(&g_lock);
}

static void set_progress(float f) {
    EnterCriticalSection(&g_lock);
    g_status.progress = f;
    LeaveCriticalSection(&g_lock);
}

void launcher_update_get_status(LauncherUpdateStatus* out) {
    if (!out) return;
    if (!g_lock_ready) { memset(out, 0, sizeof *out); return; }
    EnterCriticalSection(&g_lock);
    *out = g_status;
    LeaveCriticalSection(&g_lock);
}

static void path_join(wchar_t* dst, size_t cap, const wchar_t* a, const wchar_t* b) {
    _snwprintf(dst, cap, L"%ls\\%ls", a, b);
    dst[cap - 1] = 0;
}

// ---- settings: update.ini, "check = 1"

static void settings_path(wchar_t* out, size_t cap) { path_join(out, cap, g_exe_dir, UPD_SETTINGS); }

int launcher_update_enabled(void) {
    if (!g_exe_dir[0]) return 0;
    wchar_t p[MAX_PATH];
    settings_path(p, MAX_PATH);
    FILE* f = _wfopen(p, L"rb");
    if (!f) return 0;
    char line[128];
    int on = 0;
    while (fgets(line, sizeof line, f)) {
        const char* s = line;
        while (*s == ' ' || *s == '\t') ++s;
        if (strncmp(s, "check", 5) != 0) continue;
        s += 5;
        while (*s == ' ' || *s == '\t' || *s == '=') ++s;
        on = *s == '1';
    }
    fclose(f);
    return on;
}

void launcher_update_set_enabled(int on) {
    if (!g_exe_dir[0]) return;
    wchar_t p[MAX_PATH];
    settings_path(p, MAX_PATH);
    FILE* f = _wfopen(p, L"wb");
    if (!f) return;
    fprintf(f, "; Smashing launcher: look for a newer release on start (1 = yes)\r\ncheck = %d\r\n", on ? 1 : 0);
    fclose(f);
}

// ---- finishing a previous update: delete what it set aside

static void delete_tree(const wchar_t* dir) {
    wchar_t pat[MAX_PATH];
    path_join(pat, MAX_PATH, dir, L"*");
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
            wchar_t sub[MAX_PATH];
            path_join(sub, MAX_PATH, dir, fd.cFileName);
            // A link (junction or symlink) is removed itself, never followed:
            // its target is outside the staging folder.
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) {
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) RemoveDirectoryW(sub);
                else DeleteFileW(sub);
                continue;
            }
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) delete_tree(sub);
            else { SetFileAttributesW(sub, FILE_ATTRIBUTE_NORMAL); DeleteFileW(sub); }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    RemoveDirectoryW(dir);
}

static void finish_previous_update(void) {
    wchar_t manifest[MAX_PATH], staging[MAX_PATH];
    path_join(manifest, MAX_PATH, g_exe_dir, UPD_MANIFEST);
    path_join(staging, MAX_PATH, g_exe_dir, UPD_STAGING);
    FILE* f = _wfopen(manifest, L"rb");
    int left = 0;
    if (f) {
        wchar_t line[MAX_PATH + 2];
        while (fgetws(line, MAX_PATH + 2, f)) {
            size_t n = wcslen(line);
            while (n && (line[n - 1] == L'\n' || line[n - 1] == L'\r')) line[--n] = 0;
            if (!n) continue;
            // Only ever a ".old" file this updater made inside the program folder.
            if (n < 4 || wcscmp(line + n - 4, L".old") != 0 || wcsstr(line, L"..")) continue;
            wchar_t full[MAX_PATH];
            path_join(full, MAX_PATH, g_exe_dir, line);
            SetFileAttributesW(full, FILE_ATTRIBUTE_NORMAL);
            if (!DeleteFileW(full) && GetLastError() != ERROR_FILE_NOT_FOUND) left = 1;
        }
        fclose(f);
    }
    // The old program may still be closing: keep the list for next start.
    if (!left) delete_tree(staging);
}

void launcher_update_configure(const char* repo, const char* asset_suffix,
                               const char* current_version) {
    if (!g_lock_ready) { InitializeCriticalSection(&g_lock); g_lock_ready = 1; }
    snprintf(g_repo, sizeof g_repo, "%s", repo ? repo : "");
    snprintf(g_suffix, sizeof g_suffix, "%s", asset_suffix ? asset_suffix : "");
    snprintf(g_current, sizeof g_current, "%s", skip_v(current_version));
    DWORD n = GetModuleFileNameW(NULL, g_exe_path, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) { g_exe_path[0] = 0; return; }
    wcscpy(g_exe_dir, g_exe_path);
    wchar_t* slash = wcsrchr(g_exe_dir, L'\\');
    if (!slash) { g_exe_dir[0] = 0; return; }
    wcscpy(g_exe_name, slash + 1);
    *slash = 0;
    finish_previous_update();
    // Only an installed release updates itself. Every release zip carries
    // RELEASE_MANIFEST.json beside the program; a developer's build folder does
    // not, and swapping a release over it would replace their own build.
    wchar_t manifest[MAX_PATH];
    path_join(manifest, MAX_PATH, g_exe_dir, L"RELEASE_MANIFEST.json");
    const DWORD attrs = GetFileAttributesW(manifest);
    g_release_install = attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_DIRECTORY);
}

int launcher_update_configured(void) {
    return g_repo[0] && g_suffix[0] && g_current[0] && g_exe_dir[0] && g_release_install;
}

// ---- HTTPS via WinHTTP

typedef struct {
    char* data;       // in-memory body (when `file` is NULL)
    size_t len, cap;
    FILE* file;       // or stream to this file
    int report;       // report download progress
} Sink;

static int sink_put(Sink* s, const char* buf, DWORD n) {
    if (s->file) return fwrite(buf, 1, n, s->file) == n;
    if (s->len + n + 1 > s->cap) {
        size_t cap = s->cap ? s->cap * 2 : 65536;
        while (cap < s->len + n + 1) cap *= 2;
        if (cap > (16u << 20)) return 0;     // a release JSON is never this big
        char* d = (char*)realloc(s->data, cap);
        if (!d) return 0;
        s->data = d;
        s->cap = cap;
    }
    memcpy(s->data + s->len, buf, n);
    s->len += n;
    s->data[s->len] = 0;
    return 1;
}

/* GET url (https only), following redirects. 1 on HTTP 200. */
static int http_get(const char* url, Sink* sink, char* err, size_t err_cap) {
    wchar_t wurl[1024];
    if (!MultiByteToWideChar(CP_UTF8, 0, url, -1, wurl, 1024)) {
        snprintf(err, err_cap, "The download address is too long.");
        return 0;
    }
    URL_COMPONENTS uc;
    memset(&uc, 0, sizeof uc);
    uc.dwStructSize = sizeof uc;
    wchar_t host[256], path[1024];
    uc.lpszHostName = host; uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path; uc.dwUrlPathLength = 1024;
    wchar_t extra[512];
    uc.lpszExtraInfo = extra; uc.dwExtraInfoLength = 512;
    if (!WinHttpCrackUrl(wurl, 0, 0, &uc) || uc.nScheme != INTERNET_SCHEME_HTTPS) {
        snprintf(err, err_cap, "The download address isn't a secure https link.");
        return 0;
    }
    wchar_t object[1536];
    _snwprintf(object, 1536, L"%ls%ls", path, extra);
    object[1535] = 0;

    int ok = 0;
    HINTERNET ses = WinHttpOpen(L"recomp-ui-launcher-updater/1",
                                WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses) ses = WinHttpOpen(L"recomp-ui-launcher-updater/1", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    HINTERNET con = ses ? WinHttpConnect(ses, host, uc.nPort, 0) : NULL;
    HINTERNET req = con ? WinHttpOpenRequest(con, L"GET", object, NULL, WINHTTP_NO_REFERER,
                                             WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : NULL;
    if (!req) {
        snprintf(err, err_cap, "Couldn't reach GitHub (is the internet connected?).");
        goto done;
    }
    WinHttpSetTimeouts(req, 15000, 15000, 30000, 60000);
    {
        const wchar_t* hdr = L"Accept: application/vnd.github+json, application/octet-stream\r\n";
        if (!WinHttpSendRequest(req, hdr, (DWORD)-1L, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
            !WinHttpReceiveResponse(req, NULL)) {
            snprintf(err, err_cap, "Couldn't reach GitHub (is the internet connected?).");
            goto done;
        }
    }
    {
        DWORD code = 0, sz = sizeof code;
        WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &code, &sz, WINHTTP_NO_HEADER_INDEX);
        if (code != 200) {
            if (code == 404) snprintf(err, err_cap, "GitHub has no release to update to yet.");
            else if (code == 403 || code == 429) snprintf(err, err_cap, "GitHub asked us to slow down. Try again in an hour.");
            else snprintf(err, err_cap, "GitHub answered with error %lu.", (unsigned long)code);
            goto done;
        }
    }
    {
        DWORD total = 0, sz = sizeof total;
        if (!WinHttpQueryHeaders(req, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER,
                                 WINHTTP_HEADER_NAME_BY_INDEX, &total, &sz, WINHTTP_NO_HEADER_INDEX))
            total = 0;
        if (sink->report) set_progress(total ? 0.0f : -1.0f);
        unsigned long long got = 0;
        char buf[65536];
        for (;;) {
            DWORD n = 0;
            if (!WinHttpReadData(req, buf, sizeof buf, &n)) {
                snprintf(err, err_cap, "The download was interrupted.");
                goto done;
            }
            if (n == 0) break;
            if (!sink_put(sink, buf, n)) {
                snprintf(err, err_cap, "Couldn't save the download (is the disk full?).");
                goto done;
            }
            got += n;
            if (sink->report && total) set_progress((float)((double)got / (double)total));
        }
    }
    ok = 1;
done:
    if (req) WinHttpCloseHandle(req);
    if (con) WinHttpCloseHandle(con);
    if (ses) WinHttpCloseHandle(ses);
    return ok;
}

// ---- check

static DWORD WINAPI check_thread(LPVOID arg) {
    (void)arg;
    char url[256], err[192] = "";
    snprintf(url, sizeof url, "https://api.github.com/repos/%s/releases/latest", g_repo);
    Sink s;
    memset(&s, 0, sizeof s);
    if (!http_get(url, &s, err, sizeof err)) {
        free(s.data);
        set_state(LAUNCHER_UPDATE_FAILED, err);
        InterlockedExchange(&g_busy, 0);
        return 0;
    }
    char tag[64];
    int found = launcher_update_parse_release(s.data, g_suffix, tag, sizeof tag,
                                              g_zip_url, sizeof g_zip_url,
                                              g_sha_url, sizeof g_sha_url);
    free(s.data);
    if (!tag[0]) {
        set_state(LAUNCHER_UPDATE_FAILED, "GitHub's answer didn't name a release.");
    } else if (!launcher_update_version_newer(tag, g_current)) {
        set_state(LAUNCHER_UPDATE_CURRENT, NULL);
    } else {
        EnterCriticalSection(&g_lock);
        snprintf(g_status.latest, sizeof g_status.latest, "%s", skip_v(tag));
        snprintf(g_status.notes_url, sizeof g_status.notes_url,
                 "https://github.com/%s/releases/tag/%s", g_repo, tag);
        LeaveCriticalSection(&g_lock);
        if (!found) set_state(LAUNCHER_UPDATE_FAILED, "The new release has no Windows download yet.");
        else if (!g_sha_url[0]) set_state(LAUNCHER_UPDATE_FAILED, "The new release has no checksum file, so it can't be checked safely.");
        else set_state(LAUNCHER_UPDATE_AVAILABLE, NULL);
    }
    InterlockedExchange(&g_busy, 0);
    return 0;
}

void launcher_update_check(void) {
    if (!launcher_update_configured()) return;
    LauncherUpdateStatus st;
    launcher_update_get_status(&st);
    if (st.state == LAUNCHER_UPDATE_DOWNLOADING || st.state == LAUNCHER_UPDATE_READY) return;
    if (InterlockedCompareExchange(&g_busy, 1, 0) != 0) return;
    set_state(LAUNCHER_UPDATE_CHECKING, NULL);
    HANDLE t = CreateThread(NULL, 0, check_thread, NULL, 0, NULL);
    if (t) CloseHandle(t);
    else { set_state(LAUNCHER_UPDATE_FAILED, "Couldn't start the update check."); InterlockedExchange(&g_busy, 0); }
}

// ---- download, verify, unpack

static int sha256_file(const wchar_t* path, char hex[65]) {
    BCRYPT_ALG_HANDLE alg = NULL;
    BCRYPT_HASH_HANDLE h = NULL;
    int ok = 0;
    FILE* f = _wfopen(path, L"rb");
    if (!f) return 0;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, NULL, 0) != 0) goto done;
    if (BCryptCreateHash(alg, &h, NULL, 0, NULL, 0, 0) != 0) goto done;
    {
        unsigned char buf[65536];
        size_t n;
        while ((n = fread(buf, 1, sizeof buf, f)) > 0)
            if (BCryptHashData(h, buf, (ULONG)n, 0) != 0) goto done;
        unsigned char d[32];
        if (BCryptFinishHash(h, d, sizeof d, 0) != 0) goto done;
        for (int i = 0; i < 32; ++i) snprintf(hex + i * 2, 3, "%02x", d[i]);
        ok = 1;
    }
done:
    if (h) BCryptDestroyHash(h);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    fclose(f);
    return ok;
}

/* The first 64 hex digits in a .sha256 file ("<hash>  <name>" or just the hash). */
static int expected_hash(const char* text, char out[65]) {
    int n = 0;
    for (const char* p = text; p && *p && n < 64; ++p) {
        if (isxdigit((unsigned char)*p)) out[n++] = (char)tolower((unsigned char)*p);
        else if (n) n = 0;      // a shorter hex run (e.g. in a name) doesn't count
    }
    out[n] = 0;
    return n == 64;
}

static int file_exists(const wchar_t* p) {
    DWORD a = GetFileAttributesW(p);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

/* Unpack with Windows' own tar.exe (Windows 10 1803 and later read zip). */
static int unzip(const wchar_t* zip, const wchar_t* dest, char* err, size_t err_cap) {
    wchar_t tar[MAX_PATH];
    UINT n = GetSystemDirectoryW(tar, MAX_PATH);
    if (!n || n >= MAX_PATH - 10) { snprintf(err, err_cap, "Couldn't find Windows' unzip tool."); return 0; }
    wcscat(tar, L"\\tar.exe");
    if (!file_exists(tar)) {
        snprintf(err, err_cap, "This version of Windows can't unpack the update. Download it from GitHub instead.");
        return 0;
    }
    wchar_t cmd[3 * MAX_PATH];
    _snwprintf(cmd, 3 * MAX_PATH, L"\"%ls\" -xf \"%ls\" -C \"%ls\"", tar, zip, dest);
    cmd[3 * MAX_PATH - 1] = 0;
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    if (!CreateProcessW(tar, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        snprintf(err, err_cap, "Couldn't unpack the update.");
        return 0;
    }
    WaitForSingleObject(pi.hProcess, 5 * 60 * 1000);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    if (code != 0) { snprintf(err, err_cap, "The update didn't unpack cleanly."); return 0; }
    return 1;
}

/* The unpacked release's root: `dir` itself, or its only subfolder, whichever
 * holds this program's .exe. */
static int find_payload(const wchar_t* dir, wchar_t* out) {
    wchar_t p[MAX_PATH];
    path_join(p, MAX_PATH, dir, g_exe_name);
    if (file_exists(p)) { wcscpy(out, dir); return 1; }
    wchar_t pat[MAX_PATH];
    path_join(pat, MAX_PATH, dir, L"*");
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    int found = 0;
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
        wchar_t sub[MAX_PATH];
        path_join(sub, MAX_PATH, dir, fd.cFileName);
        path_join(p, MAX_PATH, sub, g_exe_name);
        if (file_exists(p)) { wcscpy(out, sub); found = 1; break; }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return found;
}

static DWORD WINAPI download_thread(LPVOID arg) {
    (void)arg;
    char err[192] = "";
    wchar_t staging[MAX_PATH], zip[MAX_PATH], unpacked[MAX_PATH];
    path_join(staging, MAX_PATH, g_exe_dir, UPD_STAGING);
    delete_tree(staging);
    if (!CreateDirectoryW(staging, NULL)) {
        set_state(LAUNCHER_UPDATE_FAILED, "Couldn't make a folder for the update beside the program.");
        goto out;
    }
    path_join(zip, MAX_PATH, staging, L"release.zip");
    path_join(unpacked, MAX_PATH, staging, L"files");

    {   // the checksum first: it is tiny, and without it nothing is trusted
        Sink s;
        memset(&s, 0, sizeof s);
        char want[65];
        if (!http_get(g_sha_url, &s, err, sizeof err)) { free(s.data); set_state(LAUNCHER_UPDATE_FAILED, err); goto out; }
        int good = expected_hash(s.data, want);
        free(s.data);
        if (!good) { set_state(LAUNCHER_UPDATE_FAILED, "The release's checksum file is unreadable."); goto out; }

        Sink z;
        memset(&z, 0, sizeof z);
        z.report = 1;
        z.file = _wfopen(zip, L"wb");
        if (!z.file) { set_state(LAUNCHER_UPDATE_FAILED, "Couldn't save the download beside the program."); goto out; }
        int got = http_get(g_zip_url, &z, err, sizeof err);
        fclose(z.file);
        if (!got) { set_state(LAUNCHER_UPDATE_FAILED, err); goto out; }

        char have[65];
        if (!sha256_file(zip, have) || strcmp(have, want) != 0) {
            set_state(LAUNCHER_UPDATE_FAILED, "The download didn't match its checksum, so it wasn't used. Try again.");
            goto out;
        }
    }
    if (!CreateDirectoryW(unpacked, NULL) || !unzip(zip, unpacked, err, sizeof err)) {
        set_state(LAUNCHER_UPDATE_FAILED, err[0] ? err : "Couldn't unpack the update.");
        goto out;
    }
    DeleteFileW(zip);
    if (!find_payload(unpacked, g_payload)) {
        set_state(LAUNCHER_UPDATE_FAILED, "The download doesn't contain this program, so it wasn't used.");
        goto out;
    }
    set_state(LAUNCHER_UPDATE_READY, NULL);
out:
    InterlockedExchange(&g_busy, 0);
    return 0;
}

void launcher_update_download(void) {
    if (!launcher_update_configured() || !g_zip_url[0] || !g_sha_url[0]) return;
    if (InterlockedCompareExchange(&g_busy, 1, 0) != 0) return;
    set_progress(0.0f);
    set_state(LAUNCHER_UPDATE_DOWNLOADING, NULL);
    HANDLE t = CreateThread(NULL, 0, download_thread, NULL, 0, NULL);
    if (t) CloseHandle(t);
    else { set_state(LAUNCHER_UPDATE_FAILED, "Couldn't start the download."); InterlockedExchange(&g_busy, 0); }
}

// ---- apply

/* Files a player owns: a release may ship a default, but it never replaces one
 * already there. Compared against the path relative to the program folder. */
static int player_owned(const wchar_t* rel) {
    static const wchar_t* const names[] = {
        L"settings.toml", L"keybinds.ini", L"input.ini", L"config.ini",
        L"smashing.ini", L"update.ini", L"menu.ini", L"disc.cfg", L"moderation.ini",
        L"overlay_captures.json",
    };
    if (!_wcsnicmp(rel, L"saves\\", 6)) return 1;
    for (size_t i = 0; i < sizeof names / sizeof names[0]; ++i)
        if (!_wcsicmp(rel, names[i])) return 1;
    size_t n = wcslen(rel);
    return n > 4 && !_wcsicmp(rel + n - 4, L".mcd");
}

typedef struct {
    FILE* manifest;
    wchar_t done[512][MAX_PATH];   // relative paths swapped so far, to undo
    int done_count;
    int failed;
} Apply;

static void undo(Apply* a) {
    for (int i = a->done_count - 1; i >= 0; --i) {
        wchar_t dst[MAX_PATH], old[MAX_PATH];
        path_join(dst, MAX_PATH, g_exe_dir, a->done[i]);
        _snwprintf(old, MAX_PATH, L"%ls.old", dst);
        old[MAX_PATH - 1] = 0;
        if (file_exists(old)) MoveFileExW(old, dst, MOVEFILE_REPLACE_EXISTING);
        else DeleteFileW(dst);   // it was new in this release
    }
}

static void apply_dir(Apply* a, const wchar_t* src_root, const wchar_t* rel) {
    wchar_t src_dir[MAX_PATH], pat[MAX_PATH];
    if (rel[0]) path_join(src_dir, MAX_PATH, src_root, rel); else wcscpy(src_dir, src_root);
    path_join(pat, MAX_PATH, src_dir, L"*");
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (a->failed) break;
        if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;   // a release never ships links
        wchar_t r[MAX_PATH];
        if (rel[0]) path_join(r, MAX_PATH, rel, fd.cFileName); else wcscpy(r, fd.cFileName);
        wchar_t src[MAX_PATH], dst[MAX_PATH];
        path_join(src, MAX_PATH, src_root, r);
        path_join(dst, MAX_PATH, g_exe_dir, r);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            CreateDirectoryW(dst, NULL);
            apply_dir(a, src_root, r);
            continue;
        }
        if (player_owned(r) && file_exists(dst)) continue;
        if (a->done_count >= 512) { a->failed = 1; break; }
        if (file_exists(dst)) {
            wchar_t old[MAX_PATH];
            _snwprintf(old, MAX_PATH, L"%ls.old", dst);
            old[MAX_PATH - 1] = 0;
            // A running .exe or loaded .dll can be renamed, though not replaced.
            if (!MoveFileExW(dst, old, MOVEFILE_REPLACE_EXISTING)) { a->failed = 1; break; }
            fwprintf(a->manifest, L"%ls.old\n", r);
        }
        wcscpy(a->done[a->done_count++], r);
        if (!MoveFileExW(src, dst, MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED)) { a->failed = 1; break; }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

int launcher_update_apply_and_restart(void) {
    LauncherUpdateStatus st;
    launcher_update_get_status(&st);
    if (st.state != LAUNCHER_UPDATE_READY || !g_payload[0]) return 0;
    wchar_t manifest[MAX_PATH];
    path_join(manifest, MAX_PATH, g_exe_dir, UPD_MANIFEST);
    static Apply a;   // big; one update per run
    memset(&a, 0, sizeof a);
    a.manifest = _wfopen(manifest, L"wb");
    if (!a.manifest) { set_state(LAUNCHER_UPDATE_FAILED, "Couldn't write the update's notes beside the program."); return 0; }
    apply_dir(&a, g_payload, L"");
    fflush(a.manifest);
    if (a.failed) {
        undo(&a);
        fclose(a.manifest);
        DeleteFileW(manifest);
        set_state(LAUNCHER_UPDATE_FAILED,
                  "A file was in use, so nothing was changed. Close other copies of the game and try again.");
        return 0;
    }
    fclose(a.manifest);

    // Start the new program with the same arguments; it deletes the .old files.
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    wchar_t* cmd = _wcsdup(GetCommandLineW());
    BOOL started = cmd && CreateProcessW(g_exe_path, cmd, NULL, NULL, FALSE, 0, NULL, g_exe_dir, &si, &pi);
    free(cmd);
    if (!started) {
        set_state(LAUNCHER_UPDATE_FAILED, "The update is installed, but the game didn't restart. Start it again yourself.");
        return 0;
    }
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return 1;
}

#endif  // _WIN32
