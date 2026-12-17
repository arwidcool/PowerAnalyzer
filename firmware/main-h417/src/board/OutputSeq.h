/*
 * board/OutputSeq.h - the output on and off as one step, for SCPI: the console's 'en lmr 1', 'iset', 'en cos 1', 'vout',
 * 'k1 1' in that order, each with its own interlocks. Off: K1, EN_COS, VSET 0, EN_LMR, at once. Never waits.
 * The setpoints here are the last ones set, over SCPI or by the console's 'vout' and 'iset ma'.
 */
#pragma once

#include <stdint.h>

namespace OutputSeq {

enum class St : uint8_t { Off, Buck, Test, Ramp, On };

void        task();
const char *on();                  /* nullptr = started */
void        off();
St          state();
const char *why();                 /* why it went off or did not come on, nullptr = told to */
const char *setMv(uint32_t mv);
const char *setUa(uint32_t ua);
uint32_t    mv();
uint32_t    ua();                  /* 0 = not set */
void        forget();              /* 0 V, no limit: for *RST, after off() */
bool        settled();

}  // namespace OutputSeq
