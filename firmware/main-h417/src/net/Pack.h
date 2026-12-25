/* net/Pack.h - one PAS1 frame made smaller, exact to the bit (/ws/stream6, link/unpack.ts in the web app reads it).
 *
 * Header: as PAS1, magic "PAZ1", frameBytes and flagsOff of the packed frame. Behind it, all little endian:
 *   codes   16 at a time: a byte with the two widths (low half first), then 8 values of the first, 8 of the second width.
 *           A value is the difference to the code before it of the same channel (0 at the start of the frame), 16 bits,
 *           as 2d or -2d-1. Width 15 stands for 16. 8 values of w bits are w bytes, lowest bit first.
 *   marks   32 words at a time: a word with a bit for each word that differs from the one 25 words (100 samples, two
 *           turns of the converter's sequence) before it, 0 before the first, then those words.
 *   lines   the same with the word before, only while the header names lines.
 */
#pragma once
#include <stdint.h>

namespace Pack {

constexpr uint32_t kMagic = 0x315A4150u;   /* "PAZ1" */
constexpr uint32_t kLagMarks = 25u;
constexpr uint32_t worst(uint32_t n, uint32_t lines) { return n * 2u + n / 16u + n + n / 32u + lines + lines / 32u; }

/** Out: void put(const uint8_t *, uint32_t). */
template <class Out> void codes(const uint16_t *c, const uint8_t *f, uint32_t n, Out &out)
{
    uint16_t was[8] = {};
    uint8_t  b[33u * 8u];
    uint32_t at = 0u;
    for (uint32_t k = 0u; k < n; k += 16u) {
        const uint32_t head = at++;
        uint32_t       ws   = 0u;
        for (uint32_t h = 0u; h < 2u; h++, c += 8, f += 8) {
            uint32_t z[8], any = 0u;
            for (uint32_t j = 0u; j < 8u; j++) {
                uint16_t     &p = was[f[j] & 7u];
                const int32_t d = (int16_t)(uint16_t)(c[j] - p);
                p    = c[j];
                z[j] = ((uint32_t)d << 1 ^ (uint32_t)(d >> 31)) & 0xFFFFu;
                any |= z[j];
            }
            uint32_t w = 0u;
            while (any >> w != 0u) {
                w++;
            }
            const uint32_t s = w < 15u ? w : 15u;
            w   = w < 15u ? w : 16u;
            ws |= s << (4u * h);
            uint32_t acc = 0u, bits = 0u;
            for (uint32_t j = 0u; w != 0u && j < 8u; j++) {
                acc |= z[j] << bits;
                bits += w;
                while (bits >= 8u) {
                    b[at++] = (uint8_t)acc;
                    acc >>= 8;
                    bits -= 8u;
                }
            }
        }
        b[head] = (uint8_t)ws;
        if (at > sizeof(b) - 33u) {
            out.put(b, at);
            at = 0u;
        }
    }
    out.put(b, at);
}

/** 32 words against `lag` words before each. before: how many words lie before w[0] in the frame. */
template <class Out> void words(const uint32_t *w, uint32_t before, uint32_t lag, uint32_t last, Out &out)
{
    uint32_t o[33], m = 0u, n = 1u;
    for (uint32_t k = 0u; k < 32u; k++) {
        const uint32_t p = lag == 1u ? last : before + k >= lag ? *(w + k - lag) : 0u;
        last = w[k];
        if (last != p) {
            m |= 1u << k;
            o[n++] = last;
        }
    }
    o[0] = m;
    out.put((const uint8_t *)o, n * 4u);
}

}  // namespace Pack
