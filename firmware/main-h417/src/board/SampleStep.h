/*
 * board/SampleStep.h - F20: which ring entry the range trip's DMA copies first, and when. Pure arithmetic, no
 * hardware: Acq feeds it, test/trip_test.cpp tests it.
 *
 * One frame per TIM9 period. In a running stream the DMA starts frame rx inside a period and its data is in the ring
 * at 'land' counts. The current channel sits in the even frames. The copy runs at the start of the period after the
 * one an even frame landed in, then every 2 periods.
 */
#pragma once

#include <stdint.h>

namespace SampleStep {

struct Plan {
    uint32_t frame;   /* ring index of the first frame to copy: even, not wrapped */
    uint32_t wait;    /* counts from 'cnt' to that copy */
};

/* cnt: TIM9 counter. rx: next ring index the RX DMA writes. inFlight: the TX DMA already sent that frame's word.
 * start: count at which the TX DMA has certainly started this period's frame. minWait: the time the caller needs. */
inline Plan plan(uint32_t cnt, uint32_t rx, bool inFlight, uint32_t period, uint32_t start, uint32_t minWait)
{
    const bool now = inFlight || cnt < start;   /* frame rx lands in this period; else in the next */
    Plan p;
    if ((rx & 1u) == 0u) {
        p = {rx, (now ? period : 2u * period) - cnt};
    } else if (now) {
        p = {rx + 1u, 2u * period - cnt};
    } else {
        p = {rx - 1u, period - cnt};   /* landed in this period */
    }
    if (p.wait < minWait) {
        p.frame += 2u;
        p.wait += 2u * period;
    }
    return p;
}

}  // namespace SampleStep
