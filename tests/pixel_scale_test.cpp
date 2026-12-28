// pixel_scale.h on small pictures made up here.
#include "pixel_scale.h"

#include <cstdio>

static int failed;
static void expect(bool ok, const char* what) {
    if (!ok) { std::fprintf(stderr, "FAIL pixel_scale: %s\n", what); failed = 1; }
}

int main() {
    using namespace pixel_scale;
    // A flat red square stays one flat red, edge to edge.
    std::vector<uint8_t> red(6 * 5 * 4);
    for (size_t i = 0; i < red.size(); i += 4) { red[i] = 200; red[i + 3] = 255; }
    const Picture big = enlarged(red.data(), 6, 5);
    expect(big.w == 48 && big.h == 40, "eight times the size");
    int l, t, w, h;
    std::vector<uint8_t> out = fitted(big, 2.5, 2, -2, &l, &t, &w, &h);
    expect(l == 5 && t == -5 && w == 15 && h == 13, "on the screen's grid");
    bool flat = true;
    for (int y = 0; y < h - 1; ++y) for (int x = 0; x < w; ++x) {
        const uint8_t* p = &out[((size_t)y * w + x) * 4];
        flat = flat && p[0] == 200 && p[1] == 0 && p[3] == 255;
    }
    expect(flat, "a flat colour is kept");
    const uint8_t* edge = &out[((size_t)(h - 1) * w) * 4];
    expect(edge[3] == 128 && edge[0] == 200, "half a pixel is half there, in its own colour");

    // A slanted edge between black and white gains greys, and stays black and white away from it.
    std::vector<uint8_t> slant(8 * 8 * 4, 255);
    for (int y = 0; y < 8; ++y) for (int x = 0; x < y; ++x) for (int c = 0; c < 3; ++c) slant[((size_t)y * 8 + x) * 4 + c] = 0;
    out = fitted(enlarged(slant.data(), 8, 8), 4.0, 0, 0, &l, &t, &w, &h);
    int greys = 0;
    for (size_t i = 0; i < out.size(); i += 4) { greys += out[i] > 0 && out[i] < 255; expect(out[i + 3] == 255, "still solid"); if (failed) break; }
    expect(greys > 8, "a slanted edge is smoothed");
    expect(out[((size_t)31 * 32 + 0) * 4] == 0 && out[31 * 4] == 255, "the corners are not");

    // Two halves of a picture fitted apart meet without a gap.
    int l2, w2;
    fitted(big, 3.3, 0, 0, &l, &t, &w, &h);
    fitted(big, 3.3, 6, 0, &l2, &t, &w2, &h);
    expect(l2 <= l + w && l2 >= l + w - 1, "neighbours meet");
    return failed;
}
