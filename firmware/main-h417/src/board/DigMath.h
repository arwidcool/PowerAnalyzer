/*
 * board/DigMath.h - what board/DigIo.cpp works out without the pins: clocks, the receive queue, the steps of an I2C transfer.
 * No register addresses here: test/digio_test.cpp runs it against a model.
 */
#pragma once

#include <stdint.h>

#include "board_config.h"
#include "pa_cold.h"

namespace DigMath {

/* ---------------------------------------------------------------- clocks */

/** Divider for a baud rate, and the rate it gives. The register has 16 bits: at 200 MHz nothing under 3052 baud. */
inline uint32_t uartDiv(uint32_t baud) { return (CFG_HCLK_HZ + baud / 2u) / baud; }
inline uint32_t uartReal(uint32_t div) { return (CFG_HCLK_HZ + div / 2u) / div; }

/** BR field 0 to 7: HCLK / 2^(n+1), the fastest that is not over hz. */
inline uint8_t spiBr(uint32_t hz)
{
    uint8_t n = 0u;
    while (n < 7u && (CFG_HCLK_HZ >> (n + 1u)) > hz) {
        n++;
    }
    return n;
}
inline uint32_t spiReal(uint8_t br) { return CFG_HCLK_HZ >> (br + 1u); }

/** The same up to HCLK / 16. Over it the block's fast read mode: it samples later, and br n is HCLK / (n + 2) (RM 23.4.10). */
struct SpiClock {
    uint8_t  br;
    bool     fast;
    uint32_t real;
};
PA_COLD_INL inline SpiClock spiClock(uint32_t hz)
{
    uint32_t d = (CFG_HCLK_HZ + hz - 1u) / hz;
    if (d <= 8u) {
        d = d < 2u ? 2u : d;
        return {(uint8_t)(d - 2u), true, (CFG_HCLK_HZ + d - 1u) / d};   /* rounded up: asked again it is the same divider */
    }
    const uint8_t n = spiBr(hz);
    return {n, false, spiReal(n)};
}

struct I2cClock {
    uint16_t ckcfgr, rtr;
    uint32_t real;
};
/** Up to 100 kHz standard mode, over it fast mode with low to high 2 to 1. Under 25 kHz the 12-bit divider needs fast mode's 16 to 9. */
PA_COLD_INL inline I2cClock i2cClock(uint32_t hz, uint16_t fs, uint16_t duty, uint32_t freqMhz)
{
    const uint32_t per  = hz > 100000u ? 3u : hz * 2u * 4095u >= CFG_HCLK_HZ ? 2u : 25u;
    const uint32_t ccr  = (CFG_HCLK_HZ + per * hz - 1u) / (per * hz);   /* never faster than asked */
    const uint32_t rise = hz > 400000u ? freqMhz * 120u / 1000u + 1u : hz > 100000u ? freqMhz * 300u / 1000u + 1u : freqMhz + 1u;
    return {(uint16_t)(ccr | (per == 2u ? 0u : fs) | (per == 25u ? duty : 0u)), (uint16_t)(rise > 63u ? 63u : rise), (CFG_HCLK_HZ + per * ccr - 1u) / (per * ccr)};   /* rounded up, as above */
}

/* ---------------------------------------------------------------- received bytes */

/** Bytes from the DMA ring (kRing) into a queue of whole words (kQueue bytes): its memory takes 32-bit writes only. */
struct Queue {
    static constexpr uint32_t kRing = CFG_LOGIC_RAW * 4u, kQueue = CFG_DIG_UART_QUEUE;
    static_assert((kRing & (kRing - 1u)) == 0u && (kQueue & (kQueue - 1u)) == 0u, "power of 2");
    uint32_t *words;
    uint32_t  in, out, rd, lost;

    void clear() { in = out = rd = lost = 0u; }
    uint32_t held() const { return in - out; }

    /** wr: where the DMA writes next. half, end: it passed the middle, the end of the ring since the last look.
     *  late: there was time for one and a half rings, so both passed can mean a whole turn more: it counts as lost. */
    void drain(const uint8_t *ring, uint32_t wr, bool half, bool end, uint8_t mask, bool late = false)
    {
        uint32_t n = (wr - rd) & (kRing - 1u);
        if (half && end && (n < kRing / 2u || late)) {   /* both passed with less than half a ring new: once round, all before is gone */
            lost += kRing;
        }
        for (; n != 0u; n--) {
            if (in - out >= kQueue) {          /* full: the oldest go */
                out++;
                lost++;
            }
            const uint32_t sh = (in & 3u) * 8u;
            uint32_t      &w  = words[(in & (kQueue - 1u)) >> 2];
            w = (w & ~(255u << sh)) | (uint32_t)(ring[rd] & mask) << sh;
            in++;
            rd = (rd + 1u) & (kRing - 1u);
        }
    }
    uint16_t take(uint8_t *d, uint16_t max)
    {
        uint16_t n = 0u;
        for (; n < max && out != in; n++, out++) {
            d[n] = (uint8_t)(words[(out & (kQueue - 1u)) >> 2] >> ((out & 3u) * 8u));
        }
        return n;
    }
};

/* ---------------------------------------------------------------- one I2C transfer */

/* STAR1 and CTLR bits, the same in every chip of the family (RM 21.12) */
constexpr uint16_t kSb = 0x0001u, kAddr = 0x0002u, kBtf = 0x0004u, kBerr = 0x0100u, kArlo = 0x0200u, kAf = 0x0400u, kOvr = 0x0800u;
constexpr uint16_t kErrs = kBerr | kArlo | kAf | kOvr;
constexpr uint16_t kStart = 0x0100u, kStop = 0x0200u, kAck = 0x0400u;   /* CTLR1 */
constexpr uint16_t kLast = 0x1000u;                                     /* CTLR2 */

enum class I2cEnd : uint8_t { Runs, Ok, NoAnswer /* the address */, Refused /* a byte written */, Bus };

/**
 * Write nw bytes, then read nr (either may be 0; both 0: only the address). step() looks at the flags once and goes on by at
 * most one event: the block holds SCL low meanwhile (RM 21.6 EVT5, EVT6, EVT8_2), so it does not matter how late it comes.
 * Dma: tx(n), rx(n) start the bytes, left() is what is to go, stop().
 */
template <class Regs, class Dma> struct I2cJob {
    enum class St : uint8_t { Start, Addr, Write, Read };
    St      st;
    bool    rd;
    uint8_t addr;
    uint16_t nw, nr;

    void begin(Regs &r, uint8_t a, uint16_t w, uint16_t n)
    {
        addr = a;
        nw   = w;
        nr   = n;
        rd   = w == 0u && n != 0u;
        st   = St::Start;
        r.STAR1 = (uint16_t)~kErrs;   /* write 0 clears */
        r.CTLR2 = (uint16_t)(r.CTLR2 & ~kLast);
        r.CTLR1 = (uint16_t)(r.CTLR1 | kAck | kStart);
    }

    I2cEnd step(Regs &r, Dma &d)
    {
        const uint16_t s = r.STAR1;
        if ((s & kErrs) != 0u) {
            r.STAR1 = (uint16_t)~(s & kErrs);
            if ((s & kArlo) == 0u) {
                r.CTLR1 = (uint16_t)(r.CTLR1 | kStop);
            }
            d.stop();
            return (s & kAf) == 0u ? I2cEnd::Bus : st == St::Addr ? I2cEnd::NoAnswer : I2cEnd::Refused;
        }
        switch (st) {
        case St::Start:
            if ((s & kSb) != 0u) {
                r.DATAR = (uint16_t)(addr << 1 | (rd ? 1u : 0u));
                st      = St::Addr;
            }
            break;
        case St::Addr:
            if ((s & kAddr) == 0u) {
                break;
            }
            if (rd) {
                if (nr == 1u) {   /* a single byte: no ACK, and STOP right after the address (RM EVT6_1) */
                    r.CTLR1 = (uint16_t)(r.CTLR1 & ~kAck);
                } else {
                    r.CTLR1 = (uint16_t)(r.CTLR1 | kAck);
                    r.CTLR2 = (uint16_t)(r.CTLR2 | kLast);   /* no ACK for the last one by itself */
                }
                d.rx(nr);
                (void)(uint16_t)r.STAR2;
                if (nr == 1u) {
                    r.CTLR1 = (uint16_t)(r.CTLR1 | kStop);
                }
                st = St::Read;
            } else if (nw != 0u) {
                d.tx(nw);
                (void)(uint16_t)r.STAR2;
                st = St::Write;
            } else {
                (void)(uint16_t)r.STAR2;
                r.CTLR1 = (uint16_t)(r.CTLR1 | kStop);
                return I2cEnd::Ok;
            }
            break;
        case St::Write:
            if ((s & kBtf) != 0u && d.left() == 0u) {
                d.stop();
                if (nr == 0u) {
                    r.CTLR1 = (uint16_t)(r.CTLR1 | kStop);
                    return I2cEnd::Ok;
                }
                rd      = true;
                st      = St::Start;
                r.CTLR1 = (uint16_t)(r.CTLR1 | kStart);   /* repeated start */
            }
            break;
        case St::Read:
            if (d.left() == 0u) {
                d.stop();
                if (nr != 1u) {
                    r.CTLR1 = (uint16_t)(r.CTLR1 | kStop);
                }
                return I2cEnd::Ok;
            }
            break;
        }
        return I2cEnd::Runs;
    }
};

}  // namespace DigMath
