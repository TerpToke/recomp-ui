// launcher_disc_index.cpp -- see launcher_disc_index.h.

#include "launcher_disc_index.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>

namespace {

std::string trimmed(const std::string& s) {
    const char* blank = " \t\r";
    const size_t a = s.find_first_not_of(blank);
    return a == std::string::npos ? std::string() : s.substr(a, s.find_last_not_of(blank) - a + 1);
}

std::vector<std::string> split(const std::string& line) {
    std::vector<std::string> out;
    size_t from = 0;
    for (size_t bar; (bar = line.find('|', from)) != std::string::npos; from = bar + 1) out.push_back(trimmed(line.substr(from, bar - from)));
    out.push_back(trimmed(line.substr(from)));
    return out;
}

// A whole field that is one number, 0x or not.
bool number(const std::string& s, uint32_t& out) {
    if (s.empty() || s[0] < '0' || s[0] > '9') return false;
    char* end = nullptr;
    const unsigned long long v = std::strtoull(s.c_str(), &end, 0);
    if (*end || v > 0xFFFFFFFFull) return false;
    out = (uint32_t)v;
    return true;
}

// "0x100", "0x100 x12" or "0x100 4bit x y w h px py".
bool tim_place(const std::string& s, LauncherDiscItem& it) {
    std::istringstream in(s);
    std::string at, how, extra;
    in >> at >> how;
    if (!number(at, it.offset)) return false;
    if (how.empty()) return true;
    if (how[0] == 'x') {
        uint32_t n = 0;
        if (!number(how.substr(1), n) || n < 1 || n > 64 || in >> extra) return false;
        it.count = (int)n;
        return true;
    }
    it.part[0] = how == "4bit" ? 4 : how == "8bit" ? 8 : 0;
    for (int i = 1; i < 7; ++i)
        if (!(in >> it.part[i]) || it.part[i] < 0) return false;
    return it.part[0] && !(in >> extra);
}

bool item(const std::vector<std::string>& f, LauncherDiscItem& it) {
    static const struct { const char* word; LauncherDiscItem::Kind kind; size_t fields; } kinds[] = {
        {"movie", LauncherDiscItem::Movie, 4}, {"model", LauncherDiscItem::Model, 5}, {"view", LauncherDiscItem::View, 6},
        {"tim", LauncherDiscItem::Tim, 5},     {"voice", LauncherDiscItem::Voice, 4}, {"tune", LauncherDiscItem::Tune, 6},
        {"kit", LauncherDiscItem::Kit, 5},     {"file", LauncherDiscItem::File, 3},
    };
    for (const auto& k : kinds) {
        if (f[0] != k.word) continue;
        if (f.size() < k.fields || f.size() > k.fields + 1 || f[1].empty() || f[2].empty()) return false;
        it.kind = k.kind;
        it.name = f[1];
        it.file = f[2];
        if (f.size() > k.fields) it.about = f[k.fields];
        uint32_t n = 0;
        switch (k.kind) {
            case LauncherDiscItem::Movie: {
                char* end = nullptr;
                it.at = std::strtod(f[3].c_str(), &end);
                return end != f[3].c_str() && !*end && it.at >= 0.0;
            }
            case LauncherDiscItem::Voice:
                if (!number(f[3], n) || n > 31) return false;
                it.channel = (int)n;
                return true;
            case LauncherDiscItem::Tune: return number(f[3], it.seq) && number(f[4], it.vh) && number(f[5], it.vb);
            case LauncherDiscItem::Kit: return number(f[3], it.vh) && number(f[4], it.vb);
            case LauncherDiscItem::File: return true;
            default: break;
        }
        constexpr uint32_t kMost = 16u << 20;   // no picture or model is near this
        if (!(k.kind == LauncherDiscItem::Tim ? tim_place(f[3], it) : number(f[3], it.offset)) || !number(f[4], it.size) ||
            !it.size || it.size > kMost) return false;
        if (k.kind != LauncherDiscItem::View) return true;
        const size_t x = f[5].find('x');
        uint32_t w = 0, h = 0;
        if (x == std::string::npos || !number(f[5].substr(0, x), w) || !number(f[5].substr(x + 1), h)) return false;
        it.w = (int)w;
        it.h = (int)h;
        return w && h && w <= 1024 && h <= 1024 && w % 16 == 0 && h % 16 == 0;
    }
    return false;
}

}  // namespace

LauncherDiscIndex launcher_disc_index_parse(const std::string& text) {
    LauncherDiscIndex out;
    std::istringstream in(text);
    for (std::string raw; std::getline(in, raw);) {
        const std::string line = trimmed(raw);
        if (line.empty() || line[0] == ';') continue;
        if (line[0] == '@') {
            const std::vector<std::string> f = split(line.substr(1));
            if (f[0].empty()) { ++out.skipped; continue; }
            out.tabs.emplace_back();
            out.tabs.back().name = f[0];
            if (f.size() > 1) out.tabs.back().about = f[1];
            continue;
        }
        if (out.tabs.empty()) { ++out.skipped; continue; }
        LauncherDiscTab& tab = out.tabs.back();
        if (line[0] == '#') {
            tab.groups.push_back(trimmed(line.substr(1)));
            continue;
        }
        const std::vector<std::string> f = split(line);
        if (f[0] == "layer") {
            LauncherDiscLayer l;
            if (f.size() == 6 && !tab.items.empty() && tab.items.back().kind == LauncherDiscItem::View && number(f[1], l.offset) &&
                number(f[2], l.size) && number(f[3], l.tiles) && number(f[4], l.tiles_size) && number(f[5], l.palette) &&
                l.size && l.size <= 1u << 20 && l.tiles_size && l.tiles_size <= 1u << 20) tab.items.back().layers.push_back(l);
            else ++out.skipped;
            continue;
        }
        LauncherDiscItem it;
        if (!item(f, it)) { ++out.skipped; continue; }
        it.group = (int)tab.groups.size() - 1;
        tab.items.push_back(std::move(it));
    }
    return out;
}

LauncherDiscIndex launcher_disc_index_load(const std::string& path) {
    std::ifstream in(std::filesystem::u8path(path), std::ios::binary);
    if (!in) return {};
    return launcher_disc_index_parse(std::string(std::istreambuf_iterator<char>(in), {}));
}
