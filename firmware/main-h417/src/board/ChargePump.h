/*
 * board/ChargePump.h - the range-FET gate supply (CHRG_PWM, PE0) and the forced range selection.
 *
 * CHRG_PWM: TIM11 CH1 PWM, 400 kHz, 16 % high, locked to the ADC frames (notes/smu-autorange-comparators.md: high = delivery; the 15 % is
 * load-bearing, a steady high burns the 470 R). Off = PE0 back to a GPIO driven low.
 * Range: MCU_OVERWRITE_MOS (PA11) high hands both bypass FETs to MOS_CTR1 (PA12) and MOS_CTR2 (PA10).
 * LOW on a control = bypass FET on [I] (same sense as the comparator outputs). The FETs only switch with the pump on.
 *   auto  overwrite low: the comparators decide (no load: both bypasses off, OUT+ through 202 R)
 *   high  overwrite high, both controls low: both bypasses on, OUT+ through the 20 mR only
 *   mid   overwrite high, MOS_CTR1 high, MOS_CTR2 low: 200 R bypassed, 2 R + 20 mR in series
 *   low   overwrite high, both controls high: both bypasses off
 * 'pump 0' is refused while K1 is closed and the output current (TPC51701 IN2, 20 mR) is over
 * CFG_PUMP_OFF_MAX_MA or has no fresh reading: pump off forces the load through the 200 R 0805.
 * pump(false) itself stays unconditional for safe(), safeState() and OVP.
 * Mid hold (RangeCmp chatter fix): with range auto only, MOS_CTR1 high, MOS_CTR2 low, then MCU_OVERWRITE_MOS
 * high. The selected range stays auto. range(), safe() and pump off clear it. releaseHoldIsr() is one GPIO
 * write plus a flag, for the EXTI handler.
 * High hold (MID_CMP chatter): with range auto only, MOS_CTR1 low, MOS_CTR2 low, then MCU_OVERWRITE_MOS high.
 * From a mid hold it goes straight to high. The EXTI handler never releases it. Same clearing rules.
 * stepMid(): the high hold's release step, MOS_CTR1 high with MCU_OVERWRITE_MOS still high (forced MID), so the
 * 2 R amp and its HIGH_CMP filter see the load before the comparators take over.
 * Fine holds (software auto-range): LOW or MID held over the comparators while the load fits, range auto only. They replace
 * any chatter hold. TIM1 drives MCU_OVERWRITE_MOS (RangeTrip): one sample over the limit takes it low in hardware.
 * Boot: pump off, range auto. Never waits.
 * S12: every pin change calls Acq::rangeChanged() so the acquisition switches its current channel at once.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "system/Console.h"
#include "system/Ladder.h"

class ChargePump {
public:
    enum class Range : uint8_t { Auto, High, Mid, Low };
    enum class Hold : uint8_t { None, Mid, High, Step, Low, Fine, Top };   /* Step: a high hold leaving through forced MID. Low, Fine (MID), Top (HIGH): software auto-range */

    static Ladder::Status begin();
    static Ladder::Status verify(char *detail, size_t n);
    static void           safe();   /* pump off, range auto */

    static void  pump(bool on);        /* unconditional: safety paths */
    static const char *pumpOff();      /* console path: nullptr = off, else why refused */
    static bool  pumpOn();
    static bool  testMode();           /* 'pump test 1': pump by hand, the output sequence leaves it alone */
    static const char *notUp();        /* nullptr = up enough to turn the LDO on */
    static Ladder::Status upBegin();   /* boot: pump on, voltage checked, pump off */
    static Ladder::Status upVerify(char *detail, size_t n);
    static void  align(uint32_t cnt);  /* the pump timer jumps to this count: Acq locks it to the samples */
    static void  range(Range r);
    static Range rangeNow();
    static void  lend(Range r);        /* the zero sweep: another range for now, relay open. range() meanwhile is kept for later */
    static void  giveBack();
    static bool  going();              /* on the way out of a fixed range under load */
    static void  task();               /* that way, step by step */
    static Range asked();              /* the user's: Auto or fixed */

    static bool holdMid(bool on);     /* on: true = held (range auto only); off: releases a mid hold */
    static bool held();               /* mid hold */
    static bool holdHigh(bool on);    /* on: true = held (range auto only); off: releases a high hold or step */
    static bool holdFine(Hold h);     /* Low, Fine or Top; true = held (range auto only). ISR-safe */
    static void releaseFine();
    static void park();               /* interrupts off: with the new gate parts HIGH is held where the comparators had the range */
    static bool heldLow();
    static bool heldFine();           /* Low, Fine or Top: the software has the range */
    static bool stepMid();            /* high hold -> forced MID (Step); true = done */
    static bool heldHigh();           /* high hold or its step */
    static void releaseHoldIsr();     /* ISR-safe: MCU_OVERWRITE_MOS low, flag cleared */
    static Hold holdNow();            /* S12: which hold is on, for the range the stream follows */

    static const Console::Cmd cmds[];
    static const uint8_t      kCmdCount;

private:
    static void  go(Range r);
    static void  apply(Range r);
    static void  leave();
};
