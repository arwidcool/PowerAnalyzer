/*
 * board/FrameTurn.h - DAC writes (board/DacSlot) and Ethernet frames being sent take turns: no frame starts or ends in a write.
 *
 * At a frame's end the Ethernet DMA holds DMA1 up, a write's third byte comes late and an ADC word is cut in two [V] 12-24.
 * DMASR's transmit state is 3 for nearly all of a frame, 2 only just before the end: 27 of 42 slips began in state 2, 4 of 196 other
 * writes did [V]. So 2 means "about to end", not "on the wire".
 * One frame at a time is given to the DMA, the next one after the end of it and after a write that waits. Two rules for a write:
 *   Rest   only with no frame out: waits for one frame at most, about 125 us
 *   Clock  also in state 3, up to CFG_SLOT_CLEAR_US before the frame can end. It never ends before its kick and its bytes on the
 *          wire: 540,531 ends, none earlier [V] 12-24
 * Times are micros(), whole ones, they wrap. Pure, no hardware: test/frameturn_test.cpp.
 */
#pragma once

#include <stdint.h>

#include "board_config.h"

struct FrameTurn {
    enum class Rule : uint8_t { Rest, Clock };
    static constexpr uint32_t kBins = 7u;

    uint32_t out;       /* frames the DMA has, end not seen */
    uint32_t startUs;   /* the kick */
    uint32_t endUs;     /* the frame does not end before this */
    bool     alone;     /* it was given with none out, and none after it: its end can be compared */
    bool     fresh;     /* an end was just seen, at seenUs */
    uint32_t seenUs;
    uint32_t ends;
    uint32_t bin[kBins];   /* end seen less end reckoned: under 0, 0 to 1, 2 to 3, 4 to 7, 8 to 15, 16 to 63 us, more */
    int32_t  lo, hi;

    void clear()
    {
        *this = FrameTurn{};
        clearCounts();
    }
    void clearCounts()
    {
        ends = 0u;
        for (uint32_t &b : bin) {
            b = 0u;
        }
        lo = INT32_MAX;
        hi = INT32_MIN;
    }

    static bool rests(uint32_t tps) { return tps == 0u || tps == 6u; }

    /* Preamble 8, the frame, padded to 60, checksum 4: 80 ns a byte, at 10 Mbit/s 800. Rounded down */
    static uint32_t wireUs(uint32_t bytes, bool fast)
    {
        const uint32_t n = (bytes < 60u ? 60u : bytes) + 12u;
        return fast ? n * 5242u >> 16 : n * 52428u >> 16;
    }

    /* write: one waits or runs. It goes first */
    bool mayGive(uint32_t tps, bool write) const { return out == 0u && rests(tps) && !write; }

    void given(uint32_t now, uint32_t wire)   /* before the DMA is told */
    {
        alone = out == 0u;
        if (out++ == 0u) {
            startUs = now;
            endUs   = now + wire;
        }
    }
    void ended(uint32_t now, uint32_t n)
    {
        if (n == 0u) {
            return;
        }
        ends += n;
        out -= n;
        fresh  = true;
        seenUs = now;
        if (alone && out == 0u) {
            const int32_t e = (int32_t)(now - endUs);
            lo = e < lo ? e : lo;
            hi = e > hi ? e : hi;
            bin[e < 0 ? 0u : e < 2 ? 1u : e < 4 ? 2u : e < 8 ? 3u : e < 16 ? 4u : e < 64 ? 5u : 6u]++;
        }
    }

    /* The clock is read only when it decides: the start of a write has 0.6 us. */
    template <class Clock> bool writeMayStart(Rule r, Clock clock, uint32_t tps)
    {
        if (rests(tps)) {
            if (out != 0u) {
                return false;   /* the kick has not shown yet */
            }
            if (fresh && clock() - seenUs < CFG_ETH_AFTER_US) {   /* not signed: 36 minutes after the last frame that looked like before it */
                return false;
            }
            fresh = false;
            return true;
        }
        if (r == Rule::Rest || tps != 3u || out != 1u) {
            return false;
        }
        const uint32_t now = clock();
        return (int32_t)(now - startUs) >= (int32_t)CFG_ETH_LOAD_US && (int32_t)(endUs - now) >= (int32_t)CFG_SLOT_CLEAR_US;
    }
};
