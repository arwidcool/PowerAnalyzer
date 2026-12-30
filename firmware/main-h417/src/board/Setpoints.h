/*
 * board/Setpoints.h - test stage S1: the 2.5 V reference, the VSET DAC (DAC8551 on SPI2 + DMA) and the ISET
 * DAC (MCU DAC1 on PA4, VREF+ = +2.5_VREF).
 *
 * Boot state: reference on, VSET code 0, ISET code 0. Nothing here can raise the output: EN_COS stays low.
 * Never waits: a VSET write goes out over SPI2 DMA; if the bus is busy it goes out on the next task() pass.
 * The ramp runs in the TIM2 interrupt, so a slow main loop pass cannot delay it. TIM2 stops once VSET is settled.
 * VSET changes ramp at most CFG_VSET_RAMP_UV_PER_MS at OUT+, one step per CFG_VSET_RAMP_TICK_US (CURRENT-SPEC req #22).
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
    static void     vsetJump(uint32_t mv);               /* there at once, no ramp and no shaping: OUT+ is held up at mv already */
    static void     vsetGentle(uint32_t mv);  /* the zero sweep: about 5 V/s, the 47 uF draws under 0.3 mA */
    static bool     vsetMoving();
    static bool     vsetGentleOn();
    static void     vsetNow0();               /* jump to 0: safe state only, EN_COS off first */
    static void     sag(uint32_t mv);         /* the DAC lower by this at once, the setpoint stays: ChargePump, for some ms. 0 = over */
    static bool     lift(uint32_t ua);        /* interrupts off or an interrupt: the wave for the change to LOW (board/LowLift.h), ua through the 200 R. false = none now */
    static void     liftStop();               /* ... over: the DAC back on the setpoint at once */
    static void     vsetTrim(int32_t codes);  /* S13: remote-sense trim added to the console code, 0 when it is 0 */
    static uint16_t vsetUserCode();           /* S13: the console code without the trim */
    static bool     vsetAtZero();             /* target 0 and 0 clocked into the DAC */
    static bool     isetArmed();              /* ISET set from the console since power-up */
    static void     isetRaw(uint16_t code);
    static bool     parseMilli(const char *s, uint32_t &out);   /* "12.345" -> 12345, no float */
    static int32_t  outUv(uint32_t code);                      /* OUT+ a VSET code gives, calibrated; 0 under the offset */
    static uint16_t codeUpUv(uint32_t uv);                     /* lowest code not under uv: every user setpoint, a battery */
    static uint16_t codeUpMv(uint32_t mv) { return codeUpUv(mv * 1000u); }
    static uint16_t codeForMv(uint32_t mv, bool cal = true);   /* VSET code for an OUT+ in mV: the vout law, through Cal unless cal is false */
    static void     isetSetUa(uint32_t ua, bool cal = true, bool now = false);   /* S14: ISET for a limit in uA, through Cal unless cal is false; arms ISET */
    static uint16_t vsetCode();   /* last setpoint code that went out, without the shaping */
    static bool     inCc(uint32_t outMv);   /* OUT+ is under the set voltage, the current limit has it. Not at a raw code */
    static bool     justCharged();   /* the ramp had something to charge, CFG_SOFT_TAIL_MS ago at most */
    static bool     rising();     /* the ramp is going up: wants fast current reads */
    static bool     slowFall();   /* a small fall, at the rate MID can read */
    static bool moving();   /* the setpoint is on its way to its target */
    static bool     rampCurrent(uint32_t nowUs, uint32_t ma, uint32_t limitMa);   /* every reading with the LDO on. True: charging a capacitor */
    static uint16_t vsetTargetCode();   /* where the ramp is going */
    static uint16_t isetCode();
    static uint32_t limitMa();    /* the current limit in force in real mA: what was asked for, or the law for a raw code, or the cap */
    static uint32_t setLimitMa(); /* the same without the cap */
    static void     rangeTaken();   /* interrupt: a rise that waited in LOW has MID now */
    static uint16_t startIn(uint32_t first);   /* StreamCorr::Starts: the set voltage starts to move in the stream frame from first on */
    static bool     ccHolds();   /* the current limit has the output: OUT+ moves with the load, not with the setpoint */
    static void     ccSample(uint32_t ua);  /* every current reading: corrects the limit in CC mode */
    /* Battery and sequence (board/SourceMode): a set voltage that keeps moving. Everything else that sets VSET ends it at
     * once: vsetRaw, vsetMv, and vsetNow0 of every protection, which nothing here can raise again. */
    typedef void (*TickFn)();
    static void     modeBegin(TickFn tick, bool linear);   /* tick: called in the ramp interrupt every CFG_VSET_RAMP_TICK_US, or nullptr. linear: no shaping */
    static void     modeStop();   /* the setpoint stays where it is */
    static bool     modeOn();
    static bool     modeSet(uint16_t code, bool rise);   /* false = ended. rise: a new, higher setpoint: the short guard waits while the DUT capacitor charges, as after 'vout' */
    static void     modeLimit(uint16_t isetCode, uint32_t ua);   /* a step's current limit, isetCodeUa(ua) */
    static uint16_t codeForUv(uint32_t uv);                 /* codeForMv in uV */
    static uint16_t isetCodeUa(uint32_t ua);                /* what isetSetUa sends */
    static void     isetStart(bool hold);   /* true: the limit at 0 while K1 closes at 0 V. false: up to the set limit in 1 ms */
    static void     isetCap(uint32_t ma, bool soft = false);   /* soft: down over 1 ms, no protection. F22: no more than this, the set limit is kept. 0xFFFFFFFF: no cap */

    static const Console::Cmd cmds[];
    static const uint8_t      kCmdCount;

private:
    static uint16_t lawCode(uint32_t uv, bool cal);
};
