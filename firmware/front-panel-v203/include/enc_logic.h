/*
 * enc_logic.h - counts of the encoder timer into detents. No hardware here: board/Encoder feeds it, test/enc_test.cpp runs it.
 *
 * ALPS EC11, 15 pulses and 30 detents a turn: a pulse is 4 counts, so a detent is 2 (datasheet, output wave: the knob
 * rests where A and B are both off and where both are on). One detent is one step at any speed: how much a fast turn
 * counts is decided by the H417, which knows what is being turned.
 */
#pragma once

#include <stdint.h>

#include "board_config.h"

struct EncLogic {
    uint16_t last;      /* the count at the last detent */
    uint32_t slips;     /* the count was out of step with the detents and set right */

    static constexpr int32_t kPer = (int32_t)CFG_ENC_COUNTS_PER_DETENT;

    void begin(uint16_t cnt) { last = cnt; }

    /* After every edge: whole detents since the last one, signed. A contact that bounces counts up and down again: 0. */
    int32_t edge(uint16_t cnt)
    {
        const int32_t det = (int16_t)(cnt - last) / kPer;
        last              = (uint16_t)(last + det * kPer);
        return det;
    }

    /* The knob is still, both contacts the same: it lies in a detent. A start between two detents or a lost edge would
     * leave every later step half a detent off. */
    void still(uint16_t cnt, bool a, bool b)
    {
        if (a == b && ((cnt - last) & 1u) != 0u) {
            last = cnt;
            slips++;
        }
    }
};
