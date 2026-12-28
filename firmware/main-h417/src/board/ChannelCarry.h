/*
 * board/ChannelCarry.h - five-slot sample order: the ADC input keeps a little of the channel before (26.575). Taken off
 * each sample by itself, from its own neighbours before it. No average, no hold: a sample stays a sample.
 */
#pragma once

#include <stdint.h>

#include "board/ChannelCarryTab.h"
#include "board_config.h"

namespace ChannelCarry {

struct State {
    int32_t i = -1;       /* the current sample before (-1: none) */
    int32_t v = 0;        /* the voltage sample before */
    uint8_t after = 0u;   /* current samples since that voltage: 1, 2, 0 = more */
};

inline int32_t part(int32_t diff, int32_t q) { return (diff * q + 32768) >> 16; }

/* What a voltage sample needs: by its own code and the current code before it. A step up settles further than a step
 * down, and both change at 13 V: one factor for all was 28 mV off at 15 V [V] 26.584. */
inline int32_t volt(int32_t v, int32_t i)
{
    const int32_t  j  = i > (int32_t)((kCols - 1u) << 12) - 1 ? (int32_t)((kCols - 1u) << 12) - 1 : i;
    const uint32_t k  = v < 49152 ? (uint32_t)v >> 13 : 6u + ((uint32_t)(v - 49152) >> 10);
    const int32_t  q  = v < 49152 ? v & 8191 : ((v - 49152) & 1023) << 3, r = j & 4095;
    const int16_t *a  = &kVolt[k][j >> 12], *b = a + kCols;
    const int32_t  ta = a[0] * 4096 + (a[1] - a[0]) * r, tb = b[0] * 4096 + (b[1] - b[0]) * r;   /* 1/32768 code */
    return (ta + (int32_t)((int64_t)(tb - ta) * q >> 13) + 16384) >> 15;
}

/* After a pause the input has settled: nothing carried over. */
inline void settled(State &s)
{
    s.i     = -1;
    s.after = 0u;
}

/* The code without the carry. Full scale is no measurement and stays as it is, and so does the lower end: a 0 there plus CARRY_2 came out
 * as 76 to 140, over the end the page looks for, and the capacitor's 6 mA stood in the picture [V] 26.1037. */
inline uint16_t next(State &s, uint16_t code, bool current)
{
    int32_t c = code;
    if (!current) {
        c      += volt(c, s.i >= 0 ? s.i : c);   /* after a pause: no step before it */
        c       = c < 0 ? 0 : c > 65535 ? 65535 : c;
        s.v     = c;
        s.i     = -1;
        s.after = 1u;
        return (uint16_t)c;
    }
    const uint8_t a = s.after;
    s.after         = a == 1u ? 2u : 0u;
    if (c < (int32_t)CFG_ACQ_SAT_CODE && c >= (int32_t)CFG_ACQ_LOW_CODE) {
        c += a == 1u ? -part(s.v - c, CFG_ACQ_CARRY_1) : a == 2u ? part(s.v - c, CFG_ACQ_CARRY_2) : 0;
        c = c < 0 ? 0 : c;
        c = c >= (int32_t)CFG_ACQ_SAT_CODE ? (int32_t)CFG_ACQ_SAT_CODE - 1 : c;
    }
    s.i = c;
    return (uint16_t)c;
}

}  // namespace ChannelCarry
