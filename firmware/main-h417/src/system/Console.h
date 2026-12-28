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
