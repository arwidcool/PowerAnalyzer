/*
 * board/RangeCmp.h - test stage S8: the hardware auto-range comparators, watched by interrupt.
 *
 * HIGH_CMP (PF2, EXTI line 2): the LOW/MID decision, 200 R bypass. MID_CMP (PC6, EXTI line 6): the MID/HIGH
 * decision, 2 R bypass. Output LOW = bypass asserted (notes/smu-autorange-comparators.md).
 * Both edges of both lines are time-stamped in EXTI7_0_IRQHandler into a ring the console drains ('cmp').
 * Read only: the comparators act on the FETs in hardware while MCU_OVERWRITE_MOS is low. Never waits.
 * 'sweep <from V> <to V> [us per code]': VSET one DAC code at a time from..to..from, from task(); every edge
 * carries the VSET code sent at that moment. Stops if EN_COS drops or the setpoint is changed elsewhere.
 * Mid hold ('hold [on|off]', default on): CFG_HOLD_EDGES HIGH_CMP edges within CFG_HOLD_WINDOW_MS, range auto,
 * pump on, LDO on: ChargePump::holdMid(true). Released when the IN1 (INA_IN_MID) average leaves
 * CFG_HOLD_REL_LO_UV..CFG_HOLD_REL_HI_UV, after the retry time (doubled while chatter returns), on LDO off, pump off
 * or a range command. A MID_CMP fall releases it in the EXTI handler: the comparators can select HIGH at once.
 * High hold (same 'hold' switch): CFG_HOLD_EDGES MID_CMP edges within CFG_HOLD_WINDOW_MS, range auto, pump on,
 * LDO on: ChargePump::holdHigh(true), straight from a mid hold if one is on. Released when the IN2 (INA_IN_LOW,
 * 20 mR) average is below CFG_HOLD_HI_REL_MA, after its own retry time and backoff, on LDO off, pump off or a
 * range command. The EXTI handler never releases it: HIGH is safe for any load.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "system/Console.h"
#include "system/Ladder.h"

class RangeCmp {
public:
    enum class Range : uint8_t { Low, Mid, High };

    static Ladder::Status begin();
    static Ladder::Status verify(char *detail, size_t n);
    static void           task();   /* the chatter holds and the sweep */

    static bool  highCmp();   /* pin level, true = high */
    static bool  midCmp();
    static Range decided();   /* the range the two levels select */
    static const char *name(Range r);
    static void  timeNext(bool down, bool high);   /* 'range time': the next software change, sample by sample */
    static bool  limit(bool low, uint32_t v);   /* highest load current of LOW (uA) or MID (mA), saved */
    static void  moveStart(bool up, bool slow, bool more = false);   /* interrupts off: the setpoint is about to move. Takes the range that reads the whole move. more: a step of a sequence or battery */
    static bool  moveWaits();   /* the move is still in LOW: MID comes when LOW reads next to nothing (board/MoveWait.h) */
    static void  moveNow();     /* interrupts off: it has waited long enough */
    static void  dataOn();      /* the logic port sends now or is about to: MID before its current comes, LOW not before CFG_DATA_MID_MS without a call */
    static void  dataLook(bool off);   /* once a ms while the port is on, and as it goes off: ends that */
    static uint8_t over();       /* 1: a fixed LOW or MID carries more than it reads, or did within the last second */
    static uint8_t left();       /* 1 LOW, 2 MID: fixed range left for HIGH, too much for its parts. Until the user sets a range */
    static void    leftClear();
    static const char *parts(bool fast);   /* the gate resistors fitted: R108 4.7 k and R107 220 R, else 470 k and 220 k. Saved. Answer: why not */
    static void     partsReport();
    static void     partsUse(bool fast);   /* the saved setting, output off only */
    static uint8_t  partsState();          /* 1 set new, but the old ones are fitted; 2 set old, but the new ones: LOW is not used */
    static uint32_t limitNow(bool low);   /* LOW uA, MID mA */
    static uint32_t worstNs();   /* longest software switch up since power-up: first sample over the limit to the pin */
    static void  extendReport();
    static void  traceReport(bool clear);   /* 'range log' */

    static const Console::Cmd cmds[];
    static const uint8_t      kCmdCount;
};
