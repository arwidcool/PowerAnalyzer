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

/** 8 bytes. `t` comes from timeHook() - uptime seconds until WP5 points it
 *  at the RTC, which is why it is a hook and not a call to Hal::millis(). */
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

void setTimeHook(uint32_t (*fn)());

/*
 * ---- the persistent-log mirror (WP11) ----------------------------------
 *
 * The retained Store dies with the battery, which is exactly when a crash
 * history is wanted. drivers/FaultLog keeps a timestamped ring in the config
 * EEPROM instead - and it cannot be called from here directly: system/ is the
 * framework-neutral layer (ADR-001 5.2) and may not know about
 * drivers/Eeprom, the same rule that keeps comms/WmWire from knowing which
 * UART it rides on. So the mirror is a hook.
 *
 * Called for EVERY raise(), after the retained store has been updated, from
 * whatever context raised - a fault in an ISR would run here too. An
 * implementation must therefore be fast, bounded, and must NEVER call
 * Fault::raise() back (that recurses).
 *
 * [!] FAULTS RAISED BEFORE THE HOOK IS BOUND ARE QUEUED, NOT LOST. The three
 * records most worth persisting - HARDFAULT, WDT_RESET, BROWNOUT - are raised
 * by board/Retain::ensure() during Ladder::run()'s own header, before ANY
 * rung has run, and the EEPROM (where the hook can first be bound) is a
 * Sens-phase rung. Binding the hook in App::begin() instead would miss
 * exactly those three and look like it worked. setMirrorHook() drains the
 * queue, so when the hook is bound does not matter - which is the point.
 * The queue is CFG_FAULT_MIRROR_QUEUE entries; a raise() with a full queue
 * and no hook is dropped, the one lossy path, bounded and silent by design.
 */
typedef void (*MirrorFn)(uint8_t code, uint8_t sev, uint16_t arg, uint32_t t);

/** Binds the mirror and drains everything raised before it. Passing nullptr
 *  unbinds (the queue starts filling again). */
void setMirrorHook(MirrorFn fn);

/** How many raises arrived with no hook bound - for the boot report and for
 *  "did binding late actually lose anything". */
uint8_t mirrorDropped();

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
