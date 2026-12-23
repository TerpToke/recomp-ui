// launcher_menu_size.cpp -- see launcher_menu_size.h.
#include "launcher_menu_size.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <mutex>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

namespace {

const char* const kChoices[] = {"Normal", "Large", "Extra large"};
const int kPercents[] = {100, 125, 150};

std::atomic<int> g_percent{0};   // 0: not read yet
std::mutex g_lock;               // the file and its path
std::filesystem::path g_path;

std::filesystem::path program_folder() {
#if defined(_WIN32)
    wchar_t buf[MAX_PATH * 4];
    const DWORD n = GetModuleFileNameW(nullptr, buf, (DWORD)(sizeof buf / sizeof buf[0]));
    if (n && n < sizeof buf / sizeof buf[0]) return std::filesystem::path(buf, buf + n).parent_path();
#elif defined(__APPLE__)
    char buf[4096];
    uint32_t n = sizeof buf;
    if (_NSGetExecutablePath(buf, &n) == 0) return std::filesystem::path(buf).parent_path();
#else
    std::error_code ec;
    const std::filesystem::path exe = std::filesystem::read_symlink("/proc/self/exe", ec);
    if (!ec) return exe.parent_path();
#endif
    return {};
}

FILE* open_file(bool write) {
    if (g_path.empty()) g_path = program_folder() / "menu.ini";
#if defined(_WIN32)
    return _wfopen(g_path.c_str(), write ? L"wb" : L"rb");
#else
    return std::fopen(g_path.c_str(), write ? "wb" : "rb");
#endif
}

int nearest(int percent) {
    int best = kPercents[0];
    for (const int p : kPercents)
        if (std::abs(p - percent) < std::abs(best - percent)) best = p;
    return best;
}

}  // namespace

extern "C" int launcher_menu_size(void) {
    int percent = g_percent.load(std::memory_order_relaxed);
    if (percent) return percent;
    std::lock_guard<std::mutex> lk(g_lock);
    percent = g_percent.load(std::memory_order_relaxed);
    if (percent) return percent;
    percent = 100;
    if (FILE* f = open_file(false)) {
        char line[128];
        int v = 0;
        while (std::fgets(line, sizeof line, f))
            if (std::sscanf(line, " menu_size = %d", &v) == 1) percent = nearest(v);
        std::fclose(f);
    }
    g_percent.store(percent, std::memory_order_relaxed);
    return percent;
}

extern "C" void launcher_menu_size_set(int percent) {
    percent = nearest(percent);
    if (percent == launcher_menu_size()) return;
    std::lock_guard<std::mutex> lk(g_lock);
    g_percent.store(percent, std::memory_order_relaxed);
    if (FILE* f = open_file(true)) {
        std::fprintf(f, "; Size of the launcher and the in-game menu, in percent: 100, 125 or 150.\n"
                        "menu_size = %d\n", percent);
        std::fclose(f);
    }
}

extern "C" float launcher_menu_size_scale(void) { return (float)launcher_menu_size() / 100.0f; }

extern "C" const RecompRuntimeUiItem* launcher_menu_size_item(void) {
    static const RecompRuntimeUiItem item = {
        RECOMP_RUNTIME_UI_KEY_MENU_SIZE, "Display", "Menu size",
        "Makes the launcher and this menu bigger, for a 4K screen or the couch.",
        RECOMP_RUNTIME_UI_CHOICE, kPercents[0], kPercents[2], 1, kChoices, 3, kPercents};
    return &item;
}

extern "C" void launcher_menu_size_use_file(const char* path) {
    std::lock_guard<std::mutex> lk(g_lock);
    g_path = path ? std::filesystem::u8path(path) : std::filesystem::path();
    g_percent.store(0, std::memory_order_relaxed);
}
