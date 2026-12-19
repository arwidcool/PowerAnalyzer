/*
 * board/Cal.h - F16: the calibration record (EEPROM, two copies, CRC32) and the one small API that applies it.
 *
 * Every map is a line  y = x * g + o  (g in Q24, 1.0 = 1 << 24). The defaults are the identity and a zero table,
 * so with no cal saved every reading and setpoint is what the constants alone give.
 *   vset      OUT+ wanted (uV) -> OUT+ to ask the VSET law for (uV). Fitted from measured -> asked.
 *   vt        OUT+ of every 256th DAC code minus the vset line (uV), from the Keithley sweep. Off when the vset line changed.
 *   at        OUT_DIV while the slow ADC streams: own line, and what it misses per 2^18 uV at OUT+ (uV): the readback board/Sense corrects OUT+ with.
 *   ldo       LDO_VOLT pin (uV) -> true pin uV.            ads[4]  ADS1115 pin (uV) -> true pin uV.
 *   cur[3]    current of range low / mid / high -> true. Units: nA for low and mid, uA for high.
 *   iset[5]   measured uA when ISET was asked for 1 mA, 10 mA, 100 mA, 1 A, 3 A: piecewise line.
 *   cap       the output capacitor's soaking, nF per time constant, and its size (board/CapLogic.h), off MEAS and the display.
 *   zl        zero-load current per range at OUT+ points (S14.7), subtracted after the line.
 * Commands: 'cal show|save|load|default|set <field> <value>|step ...|dmm <value>|zl ...' and 'eeprom'.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "system/Console.h"
#include "system/Ladder.h"

namespace Cal {

enum Rng : uint8_t { Low, Mid, High };

Ladder::Status begin();   /* WAIT: loads the calibration, then the settings */
Ladder::Status verify(char *detail, size_t n);
void           task();    /* EEPROM, store and guided-cal capture */

int32_t  vsetReqUv(int32_t wantUv);                          /* setpoint: what to ask the VSET law for */
int32_t  vsetTrueUv(int32_t askedUv);                        /* inverse: OUT+ a VSET law value gives */
int32_t  outUvOf(uint32_t code, int32_t lawUv);               /* OUT+ a VSET code really gives: the table, else the line */
bool     tapKnown();                                          /* the streaming readback was calibrated */
int32_t  tapUv(uint8_t ch, int32_t outUv);                   /* SENSE+ (0) or OUT+ (1) from the slow ADC mean, 8 x pin uV */
int32_t  ldoUv(int32_t pinUv);
int32_t  fastFixUv(uint32_t outUv);                           /* to add to OUT+ worked out from ldoUv */
int32_t  adsUv(uint8_t ch, int32_t pinUv);
const int16_t *capNf();                                       /* CapLogic::kN branches in nF, then the capacitor in 10 nF; null = off */
uint32_t isetReqUa(uint32_t wantUa);                         /* what to ask the ISET law for */
int32_t  current(Rng r, int32_t raw, uint32_t outMv);        /* line, then minus the zero-load current at OUT+ */
int32_t  currentUv(Rng r, int32_t raw, uint32_t outUv);      /* the same, OUT+ in uV: LOW's zero moves up to 10 nA per mV */
void     autoZero();                                         /* starts it: measure the zero of every range, output off */
bool zeroing();   /* it runs: the sample stream must stay on */
void zlJumpSee(int32_t na, uint32_t uv, bool low);   /* each CapModel step: reads the INA's state near 3.29 V from LOW */
void zeroLearn(uint8_t r, int32_t errNa, uint32_t mv);   /* each quiet CapModel step with K1 open, one range only: the error, true current 0 */
void zeroAdd(uint8_t r, int32_t na);   /* manual zero: this much more is taken off in range r from now on */
/* each CapModel step: the mean of all its samples; low: only LOW ones; uv: OUT+; calm: the capacitor gives nothing back */
void zeroStep(int32_t na, bool low, uint32_t uv, bool calm);
bool     zeroKnown(Rng r);                                   /* the zero-load table of this range was measured */

extern const Console::Cmd cmds[];
extern const uint8_t      kCmdCount;

}  // namespace Cal
