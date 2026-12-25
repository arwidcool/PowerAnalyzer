/*
 * board/SlotLogic.h - the DAC write between two ADC frames (board/DacSlot): are the samples still in their places, and may
 * a write start. Pure, no hardware: test/slot_test.cpp.
 *
 * A write that goes wrong loses a word or adds one: from then on every sample has the wrong channel. TX and RX DMA
 * positions show it, but only at some counts of a period. Until they have been looked at after a write, the reader gets no
 * sample taken since: a voltage read as a current never reaches a protection.
 */
#pragma once

#include <stdint.h>

#include "board_config.h"

namespace SlotLogic {

enum class Look : uint8_t { Unsure, Landed, Right, Moved };

/* c, e: TIM9 counts before and after the two positions were read, in one period. behind: TX less RX position.
 * Between two frames both are equal, else the samples have moved. With a frame on its way one apart: what has landed is
 * right, but this frame may be the first one a write spoiled. */
inline Look look(uint32_t c, uint32_t e, bool onePeriod, uint32_t behind)
{
    if (!onePeriod) {
        return Look::Unsure;
    }
    if (c >= CFG_SLOT_CHECK_FROM && e <= CFG_SLOT_CHECK_TO) {
        return behind == 0u ? Look::Right : Look::Moved;
    }
    return c >= CFG_SLOT_FLY_FROM && e <= CFG_SLOT_FLY_TO && behind == 1u ? Look::Landed : Look::Unsure;
}

/* One frame behind between two frames is a lost word, or the last word is still on its way: the RX DMA waits while the core
 * copies out of the same RAM (seen up to 0.1 us late with a stream running [V] 12-24, called a slip until then). A late word is
 * in its place one period later, a lost one never is: behind in CFG_SLOT_LATE_N periods with no right look in between. Till then
 * nothing is sure and the reader waits. */
struct Late {
    uint32_t period;
    uint8_t  n;

    Look see(Look l, uint32_t behind, uint32_t now)
    {
        if (l == Look::Right || l == Look::Landed) {
            n = 0u;
        } else if (l == Look::Moved && behind == 1u) {
            if (n == 0u || now != period) {
                n++;
                period = now;
            }
            return n >= CFG_SLOT_LATE_N ? Look::Moved : Look::Unsure;
        }
        return l;
    }
};

struct Sure {
    uint32_t to;       /* frames before this one are in their places */
    uint32_t writes;   /* writes seen by the last look between two frames */

    void begin(uint32_t rx, uint32_t w)
    {
        to     = rx;
        writes = w;
    }
    /* rx: frames received. w: writes started so far, open: the last one is not over */
    void see(Look l, uint32_t rx, uint32_t w, bool open)
    {
        if (l == Look::Right && !open) {
            writes = w;
        }
        if (l == Look::Right || l == Look::Landed || (l == Look::Unsure && !open && writes == w)) {
            to = rx;
        }
    }
};

/* A slip restarts the samples. Several within a minute: the slot does not work here, back to writes that pause the ADC. */
struct Slips {
    uint32_t ms;
    uint8_t  n;

    bool tooMany(uint32_t now)
    {
        n  = n != 0u && now - ms < CFG_SLOT_SLIP_MS ? (uint8_t)(n + 1u) : (uint8_t)1u;
        ms = n == 1u ? now : ms;
        return n >= CFG_SLOT_SLIPS;
    }
};

/* The start is timed from one read of TIM9. phase: how far off it came out, counts. A bus held in between shows here. */
inline bool startRight(int32_t phase) { return phase >= CFG_SLOT_PHASE_MIN && phase <= CFG_SLOT_PHASE_MAX; }

/* A range change of our own and a write keep apart. The range trip never asks: a load over the limit goes up at once.
 * watch, blank: the range watch is on and waits for the first samples of a new range, 6 periods at most. */
inline bool writeMayStart(bool watch, bool blank) { return !(watch && blank); }
inline bool changeMayGo(bool inSlot) { return !inSlot; }

/* Start by hardware: TIM4 CC4 starts TIM8 at count CFG_SLOT_FIRE_CNT. now: TIM4's count read after CC4 was let go,
 * running: then TIM8. Still under the match, or TIM8 runs: the start is right. Else the match was missed: taken back, again in the
 * next period. */
inline bool fireSure(uint32_t before, uint32_t now, bool running) { return now >= before && (now < CFG_SLOT_FIRE_CNT || running); }
/* TIM8's count at the match, so that it reaches 0 at 'start' */
inline uint16_t fireFrom(uint32_t start) { return (uint16_t)(CFG_SLOT_FIRE_CNT - start); }

/* What there was to see when the samples were found moved. For the console line of the slip. */
struct Note {   /* tx, rx: as the look read them */
    uint32_t c, tx, rx, writes, sinceWriteUs, sinceRangeUs;
    int16_t  phase;
    uint16_t startAt, tim4Late;
    bool     inSlot;
    uint16_t ctlLeft;   /* mode writes the DMA still owes: one was lost */
};

}  // namespace SlotLogic
