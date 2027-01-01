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

#include "board_config.h"

#include "board/CalMath.h"
#include "board/ZeroLine.h"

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
int32_t  streamBaseNa(uint32_t outUv);                       /* stream header: LOW's offset less its zero (StreamCorr.h) */
int32_t  streamTurn(uint8_t turn, uint32_t outUv);           /* ... and what else takes turns there, but Volts */
void     autoZero(bool quick = false, bool user = false);   /* starts it: measure the zero of every range, output off. quick: one pass, LOW not waited for */
bool zeroAsked();   /* one asked for by the user runs or waits: nothing else takes the source up */
bool zeroing();   /* it runs: the sample stream must stay on */
bool zeroFirst();   /* all three ranges have had their first auto-zero of this start */
/* The Zero button with the output on: a reference, taken off what is SHOWN (display, MEAS?, stream) in every range. The
 * limits, the protection and the range choice go by the current that really flows. Gone with another set voltage. */
int32_t     refNa();              /* 0 without one, and with K1 open */
bool        refOn();
void        ownSet(uint8_t r, int32_t na);   /* a small zero taken in MID or HIGH: added to what that range alone has off */
int32_t     ownNa(uint8_t r);
void        zeroFine(const int32_t (&mid)[CFG_ZFINE_N], const int32_t (&high)[CFG_ZFINE_N], int32_t offUv);   /* ZeroSweep: what they still miss, nA */
int32_t     levelNa(uint8_t r);                   /* the sweep's part of a range's zero */
void        zeroTable(uint8_t r, uint16_t k, int32_t na);   /* this much more is taken off at a point of the table */
uint16_t    zeroPoints(const uint16_t *&mv);
bool        saveBusy();
void        zeroWide(uint8_t r, int32_t na);   /* ZeroSweep: MID or HIGH miss this much */
void        refSet(int32_t na);
void        refClear();
const char *zeroWhy();   /* the last full auto-zero: nullptr = done, else why it stopped */
void zlJumpSee(int32_t na, uint32_t uv, bool low);   /* each CapModel step: reads the INA's state near 3.29 V from LOW */
int32_t zeroLineNa(uint32_t mv);             /* LOW: level and slope of the last ZeroSweep, with the live zero */
void zeroLineSet(const ZeroLine::Line &l, uint8_t n);   /* n over 1: the mean of n lines. Takes the live zero of LOW in: starts at 0 again */
void zeroLearn(uint8_t r, int32_t errNa, uint32_t mv);   /* each quiet CapModel step with K1 open, one range only: the error, true current 0 */
void zeroAdd(uint8_t r, int32_t na);   /* manual zero: this much more is taken off in range r from now on */
/* each CapModel step: the mean of all its samples; low: only LOW ones; uv: OUT+; calm: the capacitor gives nothing back */
void zeroStep(int32_t na, bool low, uint32_t uv, bool calm);
bool     zeroKnown(Rng r);                                   /* the zero-load table of this range was measured */

/* The guided points of 'cal step' and 'cal dmm', for SCPI. nullptr = done, else why not */
struct Guide {
    uint8_t     state;     /* 0 idle, 1 reads, 2 waits for the meter, 3 first point in, waits for the other one */
    const char *item;      /* "none", or a guideItem() */
    uint8_t     point;     /* from 1 */
    int32_t     micro;     /* what the unit reads there now, V or A x 1e6 */
    bool        unsaved;
    uint32_t    date;      /* yyyymmdd of the stored calibration, 0 = none */
    uint16_t    zeros;     /* points of the zero table */
};
const char *guideItem(uint8_t i);                    /* 0 vset, 1 ldo, 2 ads0, 3 ads1, 4 low, 5 mid, 6 high, 7 iset; nullptr past the end */
const char *guidePoint(uint8_t item, uint8_t n);     /* takes the unit's reading, or sets the output for it */
const char *guideValue(uint32_t v);                  /* the meter: uV, or for a current nA */
const char *guideSave(uint32_t date);
const char *guideAbort();                            /* back to what is stored */
void        guideOff();                              /* the output went off: OUTP ON comes with the user's voltage, not with a point's */
bool        guiding();                               /* a point has set the voltage or the limit: not the user's */
void        guide(Guide &g);
bool        unsaved();
bool        saveFailed();                            /* the last save or load */

/* board/CalGuide: what it found, put in force at once, not saved */
enum Volts : uint8_t { kSlow, kFast, kDac };
void        bend(Volts w, const CalMath::Corr &c, int32_t x0 = 0, int32_t e0 = 0);   /* a reading or the set voltage, c to be added. The table under it stays.
                                                      * x0, e0: what c leaves at a reading under the first point of the table over 0: into the one at 0 */
void        fine(int32_t fastUv, int32_t dacUv);     /* the unit against its own slow reading, one point after the other, upwards */
void        senseTie(const int32_t (&x)[2], const int32_t (&uv)[2]);   /* SENSE+ tied to OUT+: its slow readings there, and the true volts */
void        gain(uint8_t r, int32_t dg);             /* a range reads 1 + dg / 2^24 times as much, its zeros with it */
void        limits(const int32_t (&ua)[5], uint8_t got, bool rest);   /* what flowed with the limit at 1 mA to 3 A; got: a bit each. rest: the others by the nearest */
/* The whole calibration as one row of bytes. The first kImageTag tell the layout of the tables: the same in the same firmware only */
constexpr uint32_t kImageTag = 4u;
uint8_t    *image(uint32_t at);                      /* nullptr past the end */
uint32_t    imageCrc();
void        imageIn();                               /* all bytes are there: in force */

extern const Console::Cmd cmds[];
extern const uint8_t      kCmdCount;

}  // namespace Cal
