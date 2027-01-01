/*
 * net/Scpi.h - SCPI 1999 and IEEE 488.2 common commands. PORTABLE: the instrument is behind ScpiDev below.
 *
 * One Session per connection (raw socket or HiSLIP): its own input line, answer, status registers and error queue.
 * Nothing waits: a command that takes time (OUTP ON, MEAS, *OPC?, *WAI) holds its session, and task() goes on with it.
 * Integers only: uV, uA and us in, uV and nA out.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "board_config.h"

namespace ScpiDev {   /* src/board/ScpiBoard.cpp; the network test has its own */

enum class Out : uint8_t { Off, Starting, On };
struct Meas {
    int32_t uv;
    int64_t na;
    bool    over;   /* the current range was full */
    bool    none;   /* a setpoint move took the whole reading: 9.91E+37, not a number */
};

void        idn(char *d, size_t n);
/* Setters: nullptr = done, else why not (a string that stays) */
const char *setVolt(uint32_t uv);
const char *setCurr(uint32_t ua);
const char *setOvp(uint32_t uv);
const char *setSense(bool on);
const char *setRange(uint8_t r);       /* 0 auto, 1 low, 2 mid, 3 high */
const char *setHide(uint32_t us);      /* no current reading this long after a voltage change; 0 = off */
const char *discharge(bool on);
const char *acq(bool on);
const char *output(bool on);           /* on: started, see out() */
void        reset();                   /* *RST */
uint32_t    volt();
uint32_t    curr();                    /* 0 = not set */
uint32_t    ovp();
bool        sense();
bool        discharging();
uint8_t     rangeSet();
uint8_t     rangeNow();                /* 1..3 */
const char *curCal();
void        curCalStop();
struct CurCalNow {
    uint8_t  st, pct, part;
    uint16_t leftS;
    int32_t  na[4];
    uint32_t upS;
};
void        curCalNow(CurCalNow &c);
uint8_t     rangeState();              /* 0 fits, 1 over a fixed range, 2 LOW and 3 MID left for HIGH */
uint32_t    hideUs();
bool        acqOn();
Out         out();
const char *outWhy();                  /* why the last output(true) did not come on, nullptr = it did */
bool        settled();                 /* output and setpoint are where they were told to go */
bool        measStart(uint32_t us);    /* false = one is running, or it cannot now */
bool        measDone(bool &ok, Meas &m);
uint8_t     fault(uint8_t i, const char *&name);   /* i-th live fault: its code, 0 = no more */
void        clearFaults();
const char *zero(bool full);                    /* SENS:CURR:ZERO: output off = auto-zero of all ranges, on = shown current becomes 0 */
void        zeroOff();   /* SENS:CURR:ZERO:CLE: that reference is gone, the true current is back */
uint8_t     zeroSweep(); /* the unit zeroes LOW over the voltage by itself: 1 to 100 %, 0 = not */
bool        zeroed();    /* there is one */
bool        zeroing(const char *&why);   /* the auto-zero runs; when not: why the last one stopped, nullptr = done */
uint32_t    hardware(uint32_t &vinMv, uint32_t &pumpMv);   /* SYST:HARD?: switches and checks, bits in ScpiBoard.cpp; 0 mV = no reading */
void        panel(int32_t v[7]);       /* SYST:PAN?: link (0 down, 2 up, 3 updating), in mV, out mV, fan rpm, fan %,
                                          NTC 0.1 C (32767 none), flags (1 input good, 2 fan stalled, 4 NTC open, 128 fresh) */
void        record(bool on);           /* SYST:REC: the PC writes a recording */
bool        recording();
uint32_t    settingsCount();           /* SYST:SETT:COUN? */
void        sequence(uint32_t (&v)[4]);   /* the panel's sweep: state, step, repeat, ms */

/* The plain settings, one value each. In uV, uA, us, uW, uOhm, uAh, % x 1e6; the choices count from 0. */
enum class Par : uint8_t {
    BattCap, BattSoc, BattRes, BattCut, BattSpeed, BattEmpty /* off, hold */, BattState /* off, on, paused */,
    SeqRepeat, SeqState, Relay /* auto, open, closed */, DisAuto, DisTime, ChargeFirst,
    OverCurr, OverDelay, ShortGuard, Power, MaxVolt, MaxCurr,
    RangeMode /* soft, the only one */, RangeLow, RangeMid,
    Backlight, StartScreen /* home, graph */, Dhcp, Mask, Addr,
    TrigPort /* off, in, out */, TrigEdge /* rise, fall */, TrigAct /* a pulse in: none, on, off, sequence */,
    TrigWhen /* a pulse out: *TRG only, output on, output off, limit, sequence step, fault */, Logic, StartZero,
    AtLimit /* hold, fold, turn off */, LimitDelay,
    RangeParts /* old, new: the gate resistors fitted */,
    Hide,                                      /* SENS:CURR:HIDE, us: its own command, no line in kPars */
};
extern const char kBusy[];                     /* set() answers this: the memory is still being written, ask again */
const char *set(Par p, uint32_t v);
uint32_t    get(Par p);

const char *mode();                            /* "CV", "CC", "OFF" */
const char *limitState();                      /* "NONE", "LIM", "FOLD", "TRIP" */
const char *battCurve(const uint32_t (&uv)[21]);
void        battCurveNow(uint32_t (&uv)[21]);
void        batt(uint32_t v[6]);               /* SOUR:BATT?: state, then x 1e6; the largest drop starts again */
struct Step {
    uint8_t  shape;                            /* step, ramp, hold, sine, square */
    uint32_t uv, ua, ramp, hold, stopUa;       /* ramp, hold in CFG_SEQ_TICK_US */
};
const char *seqClear();
const char *seqAdd(const Step &s);
bool        seqStep(uint32_t n, Step &s);      /* from 0 */
void        seq(uint32_t v[5]);                /* state, step, repeat, seconds, CFG_SEQ_TICK_US of the next one */
uint32_t    rangeTimeNs();                     /* longest switch up since power-up, 0 = none yet */
struct CalNow {
    uint8_t     state, point;
    const char *item;
    int32_t     micro;
    bool        unsaved;
    uint32_t    date;
    uint16_t    zeros;
};
void        cal(CalNow &c);
const char *calPoint(uint8_t item, uint8_t n);
const char *calValue(uint8_t item, uint8_t n, uint32_t v);   /* the meter: uV, or nA for a current */
const char *calSave();
const char *calAbort();
const char *calGuideSave();
bool        clock(uint32_t &epoch);            /* false = never set */
const char *setClock(uint32_t epoch);
const char *setPulse(uint32_t delayUs, uint32_t widthUs);
const char *trigger();                         /* *TRG: one pulse with TRIG:PORT OUT, else nothing */
void        pulse(uint32_t &delayUs, uint32_t &widthUs);
/* Pulses in since the start of the unit: run, how many, and the newest ones first as sample numbers of that run. Returns how many are in at[] */
uint8_t     pulsesIn(uint32_t &run, uint32_t &n, uint32_t (&at)[CFG_TRIG_KEEP]);
void        link(bool &up, bool &fast, bool &full);
const char *logicPins(uint8_t &pins);

struct LogLine {
    uint8_t     code;
    const char *name;
    uint32_t    ago;                           /* s */
    bool        before;                        /* the last restart: ago is not known */
    uint16_t    value;
};
bool        faultLog(uint8_t i, LogLine &l);   /* newest first; false = no more */
void        supply(bool &usb, uint32_t &mv);   /* the input in use, 0 mV = no reading */
void        limits(uint32_t &n, uint64_t &us); /* the current limit had the output: times and how long, since power-up */
const char *restart();                         /* output off, then the unit starts again */
const char *factory();                         /* every setting but the calibration to its default, saved, then restart() */
bool        factoryDone(const char *&why);     /* false = still saving */
uint8_t     digLevels();                       /* the logic port D0 to D7, bit 0 to 7 */
uint8_t     digListen();                       /* its lines in the stream: 0 off, 1 SPI (D0 to D3), 2 I2C (D4, D5), 3 UART (D6, D7) */
void        setDigListen(uint8_t bus);
uint8_t     checksFailed();                    /* *TST?: start checks that failed. Only reads, starts nothing */
uint16_t    questionable();            /* STAT:QUES:COND: 1 voltage, 2 current, 512 any other fault */

}  // namespace ScpiDev

namespace Scpi {

enum class Wait : uint8_t { None, Opc, Wai, OutOn, MeasStart, Meas, Par /* set again until the memory is free */, Card /* net/CardOps */, Fact, Dig /* net/ScpiDig */ };

struct Err {
    int16_t     code;
    const char *why;
};

struct Session {
    char        in[CFG_SCPI_LINE];
    char        out[CFG_SCPI_OUT];
    char        path[48];       /* header path the next unit starts from */
    char       *next;           /* rest of the line being run, nullptr = idle */
    uint16_t    inN, outN;
    bool        over, ready;    /* line too long; answer complete */
    bool        opc;            /* *OPC waits for the device */
    Wait        wait;
    uint8_t     what;           /* MEAS: 1 volts, 2 amps, 4 watts. Wait::Par: which */
    uint32_t    parV;
    uint8_t     esr, ese, sre, errN;
    uint16_t    operEn, quesEn, operEv, quesEv, operWas, quesWas;
    uint32_t    aperUs;
    uint32_t    limN;           /* OUTP:MODE:EVEN?: the counts at this connection's last query */
    uint64_t    limUs;
    Err         err[CFG_SCPI_ERRORS];
};

void     reset(Session &s);      /* a new connection */
void     clear(Session &s);      /* device clear: input, answer and waiting dropped, status kept */
/** Takes bytes up to the end of one line ('\n', or the end of d when end is set). Returns how many it took; 0 while busy. */
uint32_t feed(Session &s, const uint8_t *d, uint32_t n, bool end);
bool     busy(const Session &s);  /* a line runs, or its answer is not taken */
void     task(Session &s);
void     taken(Session &s);       /* the answer out[0..outN) went out */
uint8_t  stb(Session &s, bool mav);
void     error(Session &s, int16_t code, const char *why = nullptr);
void     answer(Session &s, const char *t);   /* one more value of the line's answer */
void     dateOf(uint32_t days, uint32_t &y, uint32_t &m, uint32_t &d);   /* days since 1970 */

}  // namespace Scpi
