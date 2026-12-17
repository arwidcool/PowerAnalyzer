/*
 * board/Setpoints.h - test stage S1: the 2.5 V reference, the VSET DAC (DAC8551 on SPI2 + DMA) and the ISET
 * DAC (MCU DAC1 on PA4, VREF+ = +2.5_VREF).
 *
 * Boot state: reference on, VSET code 0, ISET code 0. Nothing here can raise the output: EN_COS stays low.
 * Never waits: a VSET write goes out over SPI2 DMA; if the bus is busy it goes out on the next task() pass.
 * The ramp runs in the TIM2 interrupt, so a slow main loop pass cannot delay it. TIM2 stops once VSET is settled.
 * VSET changes ramp at most 1 V/ms at OUT+, one step per CFG_VSET_RAMP_TICK_US (CURRENT-SPEC req #22).
 * Rising: slower when the DUT capacitor draws more than the limit (ProtectLogic::RampRate), and shaped in MID and
 * HIGH so OUT+ follows at once (ProtectLogic::VsetShape). vsetCode() is the setpoint sent, without the shaping.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "system/Console.h"
#include "system/Ladder.h"

class Setpoints {
public:
    static Ladder::Status begin();                       /* WAIT until VSET 0 is out */
    static Ladder::Status verify(char *detail, size_t n);
    static void           task();                        /* sends a VSET code the bus refused */
    static void           safe();                        /* VSET 0, ISET 0 */

    static void     vsetRaw(uint16_t code);   /* ramps at CFG_VSET_RAMP_* (firmware req #22) */
    static void     vsetMv(uint32_t mv);      /* a voltage asked for by the user: board/Sense holds OUT+ on it */
    static uint32_t goalMv();                 /* that voltage, 0 after vsetRaw (tests, calibration): no correction */
    static int32_t  vsetTrimNow();
    static void     vsetNow0();               /* jump to 0: safe state only, EN_COS off first */
    static void     vsetTrim(int32_t codes);  /* S13: remote-sense trim added to the console code, 0 when it is 0 */
    static uint16_t vsetUserCode();           /* S13: the console code without the trim */
    static bool     vsetAtZero();             /* target 0 and 0 clocked into the DAC */
    static bool     isetArmed();              /* ISET set from the console since power-up */
    static void     isetRaw(uint16_t code);
    static bool     parseMilli(const char *s, uint32_t &out);   /* "12.345" -> 12345, no float */
    static int32_t  outUv(uint32_t code);                      /* OUT+ a VSET code gives, calibrated; 0 under the offset */
    static uint16_t codeUpMv(uint32_t mv);                     /* lowest code not under mv: every user setpoint */
    static uint16_t codeForMv(uint32_t mv, bool cal = true);   /* VSET code for an OUT+ in mV: the vout law, through Cal unless cal is false */
    static void     isetSetUa(uint32_t ua, bool cal = true);   /* S14: ISET for a limit in uA, through Cal unless cal is false; arms ISET */
    static uint16_t vsetCode();   /* last setpoint code that went out, without the shaping */
    static bool     rising();     /* the ramp is going up: wants fast current reads */
    static bool moving();   /* the setpoint is on its way to its target */
    static bool     rampCurrent(uint32_t nowUs, uint32_t ma, uint32_t limitMa);   /* every reading with the LDO on. True: charging a capacitor */
    static uint16_t vsetTargetCode();   /* where the ramp is going */
    static uint16_t isetCode();
    static uint32_t limitMa();    /* the current limit in force in real mA: what was asked for, or the law for a raw code, or the cap */
    static uint32_t setLimitMa(); /* the same without the cap */
    static void     isetCap(uint32_t ma);   /* F22: no more than this, the set limit is kept. 0xFFFFFFFF: no cap */

    static const Console::Cmd cmds[];
    static const uint8_t      kCmdCount;
};
