/*
 * Fault.h - the memory a technician needs. ADR-001 5.8.
 *
 * Codes 0..31 are ladder rungs and take their name from the ladder. Codes
 * 32..63 are runtime faults; WP2 adds include/board_faults.h and overrides
 * the weak faultRuntimeName() below to name them.
 *
 * Live bits are RAM. Counters and the log are RETAINED, and the caller owns
 * that memory - Fault never declares a .noinit block of its own, because
 * where the retained region lives is a board question.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "board_config.h"
#include "system/Console.h"

namespace Fault {

enum Sev : uint8_t { Info = 0, Warn = 1, Error = 2, Fatal = 3 };

/** 8 bytes. `t` is uptime in seconds. */
struct Entry {
    uint8_t  code;
    uint8_t  sev;
    uint16_t arg;
    uint32_t t;
};

/** The retained part. ~194 bytes; the board embeds one in its no-init block. */
struct Store {
    uint8_t count[64];                    /* saturating, per code */
    Entry   log[CFG_FAULT_LOG_ENTRIES];   /* ring, newest at head-1 */
    uint8_t head;
    uint8_t used;
};

/** Binds the retained store. `fresh` zeroes it - pass true when the block
 *  failed validation, so a corrupt log is not reported as history. */
void begin(Store *store, bool fresh);

void raise(uint8_t code, uint16_t arg = 0, Sev sev = Error);
void clear(uint8_t code);
bool isLive(uint8_t code);

uint64_t live();
uint8_t  count(uint8_t code);

/** Clears live bits and the log. Counters survive, by design: they are how
 *  "this has happened 40 times" outlives a technician's visit. */
void clearAll();

/** The log, newest first: false = no i-th entry. before: raised before the last restart, t counts from another start. */
bool logAt(uint8_t i, Entry &e, bool &before);

/** Live faults, then counters, then the log newest-first, with names. */
void report();

const char *name(uint8_t code);
const char *sevName(uint8_t sev);

/** `crash` - the WP2 bring-up tool: writes to an address with nothing behind
 *  it, which the bus fault escalates to a HardFault (BFHFNMIGN is off by
 *  default). Exists to prove the whole chain - Hal_arduino.cpp's
 *  HardFault_Handler, board/Retain's capture, the next boot's report - with
 *  a controlled, repeatable trigger instead of waiting for a real bug. */
extern const Console::Cmd cmds[];
extern const uint8_t      kCmdCount;

}  // namespace Fault

/** Names for codes 32..63. Weak: WP2 replaces it from board_faults.h. */
extern "C" const char *faultRuntimeName(uint8_t code);
