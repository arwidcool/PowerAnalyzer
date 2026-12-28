/*
 * board/OutputSeq.h - the output on and off as one step, for SCPI: the console's 'en lmr 1', 'iset', 'en cos 1', 'vout',
 * 'k1 1' in that order, each with its own interlocks. Off: K1, EN_COS, VSET 0, EN_LMR, at once. Never waits.
 * The setpoints here are the last ones set, over SCPI or by the console's 'vout' and 'iset ma'.
 */
#pragma once

#include <stdint.h>

namespace OutputSeq {

enum class St : uint8_t { Off, Down, Buck, Test, Ramp, On };

void        task();
const char *on();                  /* nullptr = started */
void        off();
void        offSeen();             /* off by the user: the relay opens once OUT+ is down */
St          state();
/* A start: our own capacitor charges, behind the relay or with what is on the posts. back: the range is down where the load alone puts it */
bool        lifting(bool back);
bool        behindRelay();         /* a start: the output is up, its relay has no contact yet. Only our own capacitor hangs on it */
const char *why();                 /* why it went off or did not come on, nullptr = told to */
const char *setMv(uint32_t mv);
const char *setUa(uint32_t ua);
uint32_t    mv();
void        keepMv(uint32_t mv);   /* board/SourceMode: stored for OUTP ON, not sent */
uint32_t    ua();                  /* 0 = not set */
void        forget();              /* 0 V, no limit: for *RST, after off() */
bool        settled();

/* Ceilings: no set voltage or limit over them, from SCPI, the console, a battery or a sequence. Kept over *RST */
uint32_t    maxMv();
uint32_t    maxUa();
const char *setMaxMv(uint32_t mv);
const char *setMaxUa(uint32_t ua);

enum class Rel : uint8_t { Auto, Open, Closed };   /* the output relay K1 */
const char *setRelay(Rel r);       /* Open: the output goes off and stays off until Auto. Closed: only while it is on */
Rel         relay();

void        setChargeFirst(bool on);   /* board/Settings: OUT+'s own 47 uF up before K1 closes */
bool        chargeFirst();
bool        charging();                /* it charges, K1 open: the posts have 0 V, 0 A */

}  // namespace OutputSeq
