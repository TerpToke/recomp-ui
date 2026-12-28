/* pixel_scale.h -- enlarges small pixel art for a big screen.
 *
 * Three doublings that follow the drawing's edges (the rule known as xBR), then
 * an even average down to the exact size it is shown at, so its lines come out
 * smooth instead of as steps or blur. Nothing is redrawn: every colour is the
 * art's own or a mix of two neighbours. Pixels are RGBA; Picture8 holds them
 * with the colour already multiplied by the alpha. */
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace pixel_scale {

constexpr int kUp = 8;   // what enlarge() makes of each pixel, across and down
struct Picture {
    int w = 0, h = 0;
    std::vector<uint8_t> px;   // premultiplied RGBA
};

inline Picture premultiplied(const uint8_t* rgba, int w, int h) {
    Picture p{w, h, std::vector<uint8_t>(rgba, rgba + (size_t)w * h * 4u)};
    for (size_t i = 0; i < p.px.size(); i += 4)
        for (int c = 0; c < 3; ++c) p.px[i + c] = (uint8_t)((p.px[i + c] * p.px[i + 3] + 127) / 255);
    return p;
}

// How far apart two pixels look: mostly brightness, a little colour.
inline int apart(const uint8_t* a, const uint8_t* b) {
    const int r = a[0] - b[0], g = a[1] - b[1], bl = a[2] - b[2];
    const int y = 299 * r + 587 * g + 114 * bl, u = -169 * r - 331 * g + 500 * bl, v = 500 * r - 419 * g - 81 * bl;
    return std::abs(y) + std::abs(u) / 7 + std::abs(v) / 8 + 1000 * std::abs(a[3] - b[3]);
}

inline Picture doubled(const Picture& in) {
    Picture out{in.w * 2, in.h * 2, std::vector<uint8_t>((size_t)in.w * in.h * 16u)};
    const auto at = [&](int x, int y) {
        return &in.px[((size_t)std::clamp(y, 0, in.h - 1) * in.w + std::clamp(x, 0, in.w - 1)) * 4u];
    };
    for (int y = 0; y < in.h; ++y) for (int x = 0; x < in.w; ++x) {
        const uint8_t* e = at(x, y);
        for (int k = 0; k < 4; ++k) {   // each quarter of the pixel, the picture turned to suit
            // (rx, ry) is one step right as this quarter sees it, (dx, dy) one step down.
            static const int kRight[4][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
            const int rx = kRight[k][0], ry = kRight[k][1], dx = -ry, dy = rx;
            uint8_t* o = &out.px[((size_t)(y * 2 + (ry + dy > 0)) * out.w + x * 2 + (rx + dx > 0)) * 4u];
            std::copy(e, e + 4, o);
            const auto n = [&](int r, int d) { return at(x + rx * r + dx * d, y + ry * r + dy * d); };
            const uint8_t *f = n(1, 0), *h = n(0, 1);
            const int ef = apart(e, f), eh = apart(e, h);
            if (!ef || !eh) continue;   // inside a flat area
            const uint8_t *b = n(0, -1), *c = n(1, -1), *d = n(-1, 0), *g = n(-1, 1), *i = n(1, 1);
            const int across = apart(e, c) + apart(e, g) + apart(i, n(0, 2)) + apart(i, n(2, 0)) + 4 * apart(h, f);
            const int along = apart(h, d) + apart(h, n(1, 2)) + apart(f, n(2, 1)) + apart(f, b) + 4 * apart(e, i);
            if (across >= along) continue;
            const uint8_t* mix = ef <= eh ? f : h;
            for (int j = 0; j < 4; ++j) o[j] = (uint8_t)((e[j] + mix[j] + 1) / 2);
        }
    }
    return out;
}

inline Picture enlarged(const uint8_t* rgba, int w, int h) {
    return doubled(doubled(doubled(premultiplied(rgba, w, h))));
}

// `big` (from enlarged) at `scale` screen pixels to each of the art's own, as
// it falls on the screen's grid when it starts `x`, `y` art pixels from a grid
// line. Straight RGBA out; `left`, `top`: where its corner is on the grid.
inline std::vector<uint8_t> fitted(const Picture& big, double scale, double x, double y, int* left, int* top, int* w, int* h) {
    struct Reach { int from; std::vector<float> share; };
    const auto line = [&](double at, int size, int* first) {
        const double art = (double)size / kUp;
        *first = (int)std::floor(at * scale + 1e-6);
        const int end = std::max(*first + 1, (int)std::ceil((at + art) * scale - 1e-6));
        std::vector<Reach> all((size_t)(end - *first));
        for (size_t i = 0; i < all.size(); ++i) {
            const double a = ((double)(*first + (int)i) / scale - at) * kUp, b = a + kUp / scale;
            Reach& r = all[i];
            r.from = std::clamp((int)std::floor(a), 0, size - 1);
            for (int s = r.from; s < size && (double)s < b; ++s) {
                const double part = std::min(b, s + 1.0) - std::max(a, (double)s);
                r.share.push_back((float)(std::max(0.0, part) / (b - a)));
            }
        }
        return all;
    };
    const std::vector<Reach> across = line(x, big.w, left), down = line(y, big.h, top);
    *w = (int)across.size();
    *h = (int)down.size();
    std::vector<float> rows((size_t)*w * big.h * 4u);
    for (int j = 0; j < big.h; ++j) for (int i = 0; i < *w; ++i) {
        float* o = &rows[((size_t)j * *w + i) * 4u];
        const uint8_t* s = &big.px[((size_t)j * big.w + across[i].from) * 4u];
        for (const float k : across[i].share) { for (int c = 0; c < 4; ++c) o[c] += k * s[c]; s += 4; }
    }
    std::vector<uint8_t> out((size_t)*w * *h * 4u);
    for (int j = 0; j < *h; ++j) for (int i = 0; i < *w; ++i) {
        float sum[4] = {0, 0, 0, 0};
        const float* s = &rows[((size_t)down[j].from * *w + i) * 4u];
        for (const float k : down[j].share) { for (int c = 0; c < 4; ++c) sum[c] += k * s[c]; s += (size_t)*w * 4u; }
        uint8_t* o = &out[((size_t)j * *w + i) * 4u];
        for (int c = 0; c < 3; ++c) o[c] = sum[3] > 0.0f ? (uint8_t)std::min(255.0f, sum[c] * 255.0f / sum[3] + 0.5f) : 0;
        o[3] = (uint8_t)std::min(255.0f, sum[3] + 0.5f);
    }
    return out;
}

}  // namespace pixel_scale
