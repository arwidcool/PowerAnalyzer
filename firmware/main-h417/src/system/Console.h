/*
 * Console.h - the technician's whole UI. ADR-001 5.8.
 *
 * Tokenised line editor, echo on, backspace, CFG_CONSOLE_LINE_MAX characters,
 * up to CFG_CONSOLE_ARGS_MAX arguments. The command table is the built-ins
 * plus each module's cmds[], registered from the ladder - so a module that is
 * not on the ladder has no commands either, which is the property that keeps
 * the help text honest.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "board_config.h"

namespace Console {

struct Cmd {
    const char *name;
    const char *help;                          /* one line, shown by '?' */
    void (*fn)(uint8_t argc, char **argv);     /* argv[0] is the name    */
};

void begin();

/** Registers a module's table. The table must outlive the call - it is a
 *  `static const Cmd cmds[]` in the module's own .cpp, by contract. */
void add(const Cmd *table, uint8_t count);

/** Non-blocking: consumes whatever has arrived and returns. */
void task();

/** Routes every complete line to `fn` instead of dispatching commands, until
 *  `fn` clears the sink (or Console::begin() runs again). While a sink is
 *  active the prompt is suppressed, so a host script sees exactly one reply
 *  line per input line with no noise between them.
 *
 *  WHY THIS EXISTS rather than a second parser: `ee load` receives a part's
 *  worth of Intel HEX - far more than CFG_CONSOLE_LINE_MAX can carry as
 *  arguments - and a command vocabulary invented just to carry a transfer is
 *  a parser nobody else can reuse. This is the smallest change to the one
 *  line editor that already exists; the alternative was `ee load <16
 *  hex>` repeated by hand, which the line length rules out.
 *
 *  The sink runs on the console's own task() path, so it must not block for
 *  longer than CFG_WDG_PERIOD_MS without kicking the watchdog. */
void setLineSink(void (*fn)(const char *line));
bool lineSinkActive();

/** A long list, a few lines per task() pass: fn runs once per pass until it returns false, then the prompt follows.
 *  Printed in one pass, the zero table held the main loop longer than the network stream's send ring lasts. */
void more(bool (*fn)());

/** True once any byte has been seen this power cycle - the service-mode idle
 *  timer in App keys off this. */
bool sawInput();

void help();

/** S16: runs one line from another channel (USB) as if typed. line is tokenised in place. */
void exec(char *line);

}  // namespace Console

/* Board hooks. Weak defaults say "not built yet" so the built-in list is the
 * same on every board and does not drift with what is implemented. */
extern "C" void conbatRetainReport(void);   /* `retain` */
extern "C" void conbatSleepCommand(uint8_t argc, char **argv);  /* `sleep` - WP1 */
extern "C" void conbatStayCommand(void);    /* `stay`   - WP2 */
