/*
 * Debug.h - THE printf funnel. ADR-001 5.8.
 *
 * Everything that reaches the console goes through here. No Serial.print
 * chains, no F(), no String, no Print::print(float) - and no float printf at
 * all: the fixed-point helpers format from integers, which is what removes
 * -DPIO_FRAMEWORK_ARDUINO_NANOLIB_FLOAT_PRINTF in WP1.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "board_config.h"

namespace Debug {

/** Opens the port and waits out the debugger's reset burst
 *  (CFG_CONSOLE_SETTLE_MS, FIELD_UNIT_FIRMWARE.md 10.6). */
void begin();
void end();
void resume();

void write(const char *s, size_t n);
void print(const char *s);
void writeLine(const char *s);
void nl();

void printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

/** "[TAG  ] ..." - the tag is five characters in this project (AGENTS.md 3). */
void line(const char *tag, const char *fmt, ...) __attribute__((format(printf, 2, 3)));

/** A rung that never ran: renders "--" where the time would be. */
constexpr uint16_t kNoTime = 0xFFFFu;

/*
 * One boot-report row, in the CIE V2.1 column layout so that two boards, or
 * two firmware versions of one board, diff cleanly against each other:
 *
 *   [PHASE] name.............STAT   1234.5 ms  detail
 *   |<-7->||<-----17----->||<-4>||<--7-->|
 *
 * The tag is five characters here where the CIE uses six (AGENTS.md 3), so
 * the bracketed column is 7 wide rather than 8. Everything right of it is
 * the CIE's layout unchanged.
 */
void row(const char *phase, const char *name, const char *status,
         uint16_t time01ms, const char *detail);

/** A full-width rule of one character - 73 columns, as on the CIE. */
void rule(char c = '=');

/*
 * Fixed-point formatting, because there is no float printf.
 *
 * fixed() is the primitive and writes into the caller's buffer. mv/pct/degC10
 * are the readable one-argument forms, and they hand back one of a few small
 * rotating buffers so several can appear in the same printf. That costs
 * CFG_FIXED_SLOTS * CFG_FIXED_WIDTH bytes of RAM (48 here) and is the one
 * scratch buffer in system/ - the CIE formatter pools ADR-001 1.2 rejects
 * were a different order of size.
 */
char       *fixed(char *buf, size_t n, int32_t value, uint8_t decimals);
const char *mv(int32_t millivolts);   /* 3940  -> "3.940"  */
const char *pct(int32_t tenths);      /* 713   -> "71.3"   */
const char *degC10(int32_t tenths);   /* 215   -> "21.5"   */

}  // namespace Debug
