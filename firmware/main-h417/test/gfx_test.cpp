// gfx_test - display/Gfx blend without a divide: Gfx::mix() equals the old /15 formula for every alpha and every
// pair of 5- and 6-bit channel values, and the band canvas stores exactly what a frame buffer stores.
#include <cstdio>
#include <cstring>
#include <vector>

#include "display/Gfx.h"

namespace {
unsigned ref(unsigned f, unsigned b, unsigned a) { return (f * a + b * (15u - a) + 7u) / 15u; }
}  // namespace

int main()
{
    unsigned bad = 0, n = 0;
    for (unsigned a = 1; a <= 14; a++) {
        for (unsigned f = 0; f < 64; f++) {
            for (unsigned b = 0; b < 64; b++) {
                // green carries 6 bits; red and blue 5
                const uint16_t fg = (uint16_t)(((f & 31u) << 11) | (f << 5) | (f & 31u));
                const uint16_t bg = (uint16_t)(((b & 31u) << 11) | (b << 5) | (b & 31u));
                const uint16_t want =
                    (uint16_t)((ref(f & 31u, b & 31u, a) << 11) | (ref(f, b, a) << 5) | ref(f & 31u, b & 31u, a));
                n++;
                if (Gfx::mix(fg, bg, a) != want) {
                    if (bad++ < 5) printf("mix a=%u f=%u b=%u: %04x want %04x\n", a, f, b, Gfx::mix(fg, bg, a), want);
                }
            }
        }
    }
    // A canvas in panel scan order (swap, column strides) against a plain frame buffer, same drawing.
    const int W = 48, H = 32;
    std::vector<uint16_t> fb((size_t)W * H), col((size_t)W * H);
    Gfx a, c;
    a.begin(fb.data(), W, H);
    c.target(col.data(), W, H, 0, H, 1, 0, 0, W - 1, H - 1, true);   // (x, y) at x * H + y, big-endian
    for (Gfx *g : {&a, &c}) {
        g->clear(0x1234);
        g->fill(3, 5, 20, 9, 0xF800);
        g->line(0, 0, W - 1, H - 1, 0x07E0);
        g->pixelA(10, 10, 0x001F, 7);
        g->rect(1, 1, 30, 20, 0xFFFF);
    }
    unsigned cbad = 0;
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            const uint16_t v = col[(size_t)x * H + y];
            cbad += fb[(size_t)y * W + x] != (uint16_t)((v >> 8) | (v << 8));
        }
    }
    printf("gfx_test: mix %u of %u wrong, canvas %u pixels wrong\n", bad, n, cbad);
    if (bad || cbad) return 1;
    printf("gfx_test: PASS\n");
    return 0;
}
