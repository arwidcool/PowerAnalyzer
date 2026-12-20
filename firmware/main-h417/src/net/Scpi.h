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
};

void        idn(char *d, size_t n);
/* Setters: nullptr = done, else why not (a string that stays) */
const char *setVolt(uint32_t uv);
const char *setCurr(uint32_t ua);
const char *setOvp(uint32_t uv);
const char *setSense(bool on);
const char *setRange(uint8_t r);       /* 0 auto, 1 low, 2 mid, 3 high */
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
bool        acqOn();
Out         out();
const char *outWhy();                  /* why the last output(true) did not come on, nullptr = it did */
bool        settled();                 /* output and setpoint are where they were told to go */
bool        measStart(uint32_t us);    /* false = one is running, or it cannot now */
bool        measDone(bool &ok, Meas &m);
uint8_t     fault(uint8_t i, const char *&name);   /* i-th live fault: its code, 0 = no more */
void        clearFaults();
uint32_t    hardware(uint32_t &vinMv, uint32_t &pumpMv);   /* SYST:HARD?: switches and checks, bits in ScpiBoard.cpp; 0 mV = no reading */
void        panel(int32_t v[7]);       /* SYST:PAN?: link (0 down, 2 up, 3 updating), in mV, out mV, fan rpm, fan %,
                                          NTC 0.1 C (32767 none), flags (1 input good, 2 fan stalled, 4 NTC open, 128 fresh) */
uint16_t    questionable();            /* STAT:QUES:COND: 1 voltage, 2 current, 512 any other fault */

}  // namespace ScpiDev

namespace Scpi {

enum class Wait : uint8_t { None, Opc, Wai, OutOn, MeasStart, Meas };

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
    uint8_t     what;           /* MEAS: 1 volts, 2 amps, 4 watts */
    uint8_t     esr, ese, sre, errN;
    uint16_t    operEn, quesEn, operEv, quesEv, operWas, quesWas;
    uint32_t    aperUs;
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

}  // namespace Scpi
