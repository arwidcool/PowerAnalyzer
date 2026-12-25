/*
 * board/LogicTap.h - the logic lines in step with the samples: raw port words from the DMA to four bits a pair. PORTABLE.
 *
 * The DMA stores one 16-bit port word for every acquisition frame in a short ring. Each half that lands is packed: the word
 * of the even frame (the current sample) gives the four lines of its bus. Frame f is nibble (f / 2) of the packed ring,
 * which covers the same frames as the acquisition ring. Nothing is filtered or held: the odd frames' words are not used.
 * Frame numbers go round at 2^32: only differences are compared.
 */
#pragma once

#include <stdint.h>

#include "board_config.h"

namespace LogicTap {

enum class Bus : uint8_t { Off, Spi, I2c, Uart };

constexpr uint32_t kRaw    = CFG_LOGIC_RAW;      /* frames in the raw ring */
constexpr uint32_t kHalf   = kRaw / 2u;
constexpr uint32_t kFrames = CFG_ACQ_RING;       /* frames in the packed ring */
constexpr uint32_t kWords  = kFrames / 16u;
constexpr uint32_t kStep   = 16u;                /* frames in one packed word: a run of samples starts on such a frame */
static_assert((kRaw & (kRaw - 1u)) == 0u && kHalf % kStep == 0u && kFrames % kRaw == 0u, "logic rings");

constexpr uint8_t mask(Bus b) { return b == Bus::Spi ? 0x0Fu : b == Bus::I2c ? 0x30u : b == Bus::Uart ? 0xC0u : 0u; }

/* One nibble from the port words: D0 to D3, or D4 to D7. SPI: a = port E (D0 to D3 = PE11 to PE14). I2C: a = port C
 * (D4 = PC1), b = port B (D5 = PB10). UART: a = port A (D6, D7 = PA0, PA1). board/Logic.cpp checks the pins. */
inline uint32_t spi(uint32_t a) { return a >> 11 & 0x0Fu; }
inline uint32_t i2c(uint32_t a, uint32_t b) { return (a >> 1 & 1u) | (b >> 10 & 1u) << 1; }
inline uint32_t uart(uint32_t a) { return (a & 3u) << 2; }

struct Tap {
    const uint16_t   *a, *b;        /* raw rings, b for I2C only */
    uint32_t         *ring;         /* kWords */
    volatile uint32_t from, to;     /* packed: frames [from, to) */
    uint32_t          base, run;    /* frame of raw word 0, and its acquisition run */
    Bus               bus;
    volatile bool     on;
    bool              proven;       /* the count was compared with the acquisition's since the start */
};

inline void start(Tap &t, uint32_t frame, uint32_t run)
{
    t.from = t.to = t.base = frame;
    t.run    = run;
    t.proven = false;
    t.on     = true;
}

/* the interrupt below: 5 instructions a sample instead of 8 */
#if defined(__GNUC__)
#define PA_UNROLL8 _Pragma("GCC unroll 8")
#else
#define PA_UNROLL8
#endif

/* Raw words of frames [from, to) into the packed ring, whole 32-bit words. */
inline void pack(const Tap &t, uint32_t from, uint32_t to)
{
    const uint16_t *const a = t.a, *const b = t.b;
    uint32_t *const       ring = t.ring;
    for (uint32_t f = from; f != to; f += kStep) {
        const uint16_t *const p = a + ((f - t.base) & (kRaw - 1u));
        uint32_t              w = 0u;
        if (t.bus == Bus::Spi) {
PA_UNROLL8
            for (uint32_t k = 0u; k < 8u; k++) {
                w |= spi(p[2u * k]) << 4u * k;
            }
        } else if (t.bus == Bus::Uart) {
PA_UNROLL8
            for (uint32_t k = 0u; k < 8u; k++) {
                w |= uart(p[2u * k]) << 4u * k;
            }
        } else {
            const uint16_t *const q = b + (p - a);
PA_UNROLL8
            for (uint32_t k = 0u; k < 8u; k++) {
                w |= i2c(p[2u * k], q[2u * k]) << 4u * k;
            }
        }
        ring[(f / kStep) & (kWords - 1u)] = w;
    }
}

/* n packed words from block() to 8 n bytes, one a pair, D0 = bit 0. */
inline void bytes(const uint32_t *d, uint32_t n, uint8_t lines, uint32_t *out)
{
    const uint32_t up = (lines & 0x0Fu) != 0u ? 0u : 4u;
    for (; n != 0u; n--) {
        uint32_t w = *d++;
        for (uint32_t h = 0u; h < 2u; h++, w >>= 16) {
            uint32_t x = w & 0xFFFFu;
            x      = (x | x << 8) & 0x00FF00FFu;
            x      = (x | x << 4) & 0x0F0F0F0Fu;
            *out++ = x << up;
        }
    }
}

/* The DMA filled a half (ht: the lower, tc: the upper). false = one was missed: its words are gone. */
inline bool land(Tap &t, bool ht, bool tc)
{
    const uint32_t to    = t.to;
    const bool     upper = ((to - t.base) & kHalf) != 0u;
    if (ht == tc || tc != upper) {
        return false;
    }
    pack(t, to, to + kHalf);
    t.to = to + kHalf;
    if (t.to - t.from > kFrames) {
        t.from = t.to - kFrames;
    }
    return true;
}

/* Frames sampled so far, from the DMA counter. Right while the interrupt is less than a ring late. */
inline uint32_t sampled(const Tap &t, uint32_t cntr) { return t.to + ((kRaw - cntr - (t.to - t.base)) & (kRaw - 1u)); }

/* The packed words of frames [first, first + count), or null: not all there. to, end: t.to and sampled() read together. What is
 * sampled but not packed yet is packed here, the same words the interrupt writes later. first and count: multiples of kStep. */
inline const uint32_t *block(Tap &t, uint32_t first, uint32_t count, uint32_t to, uint32_t end)
{
    const uint32_t from = t.from, off = first - from, span = to - from;
    if (!t.on || !t.proven || off >= span || to - first > kFrames - 2u * kRaw) {
        return nullptr;   /* before the start, or about to be written over */
    }
    if (span - off < count) {
        const uint32_t tail = count - (span - off);
        if (tail > end - to || tail > kHalf) {
            return nullptr;   /* not sampled yet */
        }
        pack(t, to, to + tail);
        if (!t.on || t.to - to > kHalf) {
            return nullptr;   /* the DMA may have been over these words meanwhile */
        }
    }
    return t.ring + ((first / kStep) & (kWords - 1u));
}

}  // namespace LogicTap
