#include "system/Console.h"

#include <stdlib.h>
#include <string.h>

#include "system/Debug.h"
#include "system/Fault.h"
#include "system/Hal.h"
#include "system/Ladder.h"
#include "pa_cold.h"

extern "C" __attribute__((weak)) void conbatRetainReport(void)
{
    Debug::print("  no retained block on this board\r\n");
}
extern "C" __attribute__((weak)) void conbatSleepCommand(uint8_t, char **)
{
    Debug::print("  sleep: not built yet - WP1 (board/Power)\r\n");
}
extern "C" __attribute__((weak)) void conbatStayCommand(void)
{
    Debug::print("  stay: not built yet - WP2 (service idle timer)\r\n");
}

extern "C" uint32_t _data_lma, _data_vma, _edata;     /* the linker script: where the image ends */

namespace Console {

namespace {

char    s_line[CFG_CONSOLE_LINE_MAX];
uint8_t s_len;
bool    s_saw;
bool    s_last_cr;   /* so a CRLF is one Enter, not two - see task() */

/* Non-null while a module owns the line editor - see Console.h's
 * setLineSink(). One sink at a time, by construction: the alternative (a
 * stack of them) is a nesting nobody has wanted yet. */
void (*s_sink)(const char *line);

const Cmd *s_table[CFG_CONSOLE_TABLES_MAX];
uint8_t    s_count[CFG_CONSOLE_TABLES_MAX];
uint8_t    s_tables;

void cmdHelp(uint8_t, char **) { help(); }

void cmdBoot(uint8_t, char **) { Ladder::reprint(); }

PA_COLD void cmdCheck(uint8_t argc, char **argv)
{
    /* `check` alone walks the table; `check <rung>` re-reads one. The rung is
     * given by number because that is also its fault code. */
    int16_t which = -1;
    if (argc > 1u) {
        which = (int16_t)strtol(argv[1], nullptr, 10);
    }
    Ladder::recheck(which);
}

void cmdFaults(uint8_t, char **) { Fault::report(); }

PA_COLD void cmdClear(uint8_t, char **)
{
    Fault::clearAll();
    Debug::print("  live faults and log cleared; counters kept\r\n");
}

void cmdRetain(uint8_t, char **) { conbatRetainReport(); }
void cmdSleep(uint8_t argc, char **argv) { conbatSleepCommand(argc, argv); }
void cmdStay(uint8_t, char **)   { conbatStayCommand(); }

/* `reboot` is carried out by task() once the reply has left the TX ring, or after CFG_REBOOT_DRAIN_MS. */
bool     s_rebootPending;
bool     s_toLoader;        /* `update`: the reset goes to the USB update loader */
uint32_t s_rebootAt;

PA_COLD void cmdReboot(uint8_t, char **)
{
    Debug::print("  rebooting\r\n");
    s_rebootPending = true;
    s_rebootAt      = Hal::millis() + CFG_REBOOT_DRAIN_MS;
}

PA_COLD void cmdUpdate(uint8_t, char **)
{
    s_toLoader = true;
    Debug::print("  update loader: run tools/usb_update.py\r\n");
    s_rebootPending = true;
    s_rebootAt      = Hal::millis() + CFG_REBOOT_DRAIN_MS;
}

/* The image as its .bin file holds it: the size and CRC-32 (zlib's) the Flash Tool compares with a file, without
 * reading the chip back. From the vector table to the end of .data's flash copy (linked at 0, read at its real address). Worked out at the first `ver`, ~20 ms, then kept. */
void imageInfo(uint32_t &len, uint32_t &crc)
{
    static uint32_t s_len, s_crc;
    if (s_len == 0) {
        const uint8_t *p = reinterpret_cast<const uint8_t *>(0x08000000u);
        const uint32_t n = (uint32_t)&_data_lma + ((uint32_t)&_edata - (uint32_t)&_data_vma);
        uint32_t c = 0xFFFFFFFFu;
        for (uint32_t i = 0; i < n; i++) {
            c ^= p[i];
            for (uint8_t b = 0; b < 8; b++)
                c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
        }
        s_len = n;
        s_crc = ~c;
    }
    len = s_len;
    crc = s_crc;
}

#if defined(Core_V5F)
extern "C" uint32_t pa_runctl_readback;
#endif

PA_COLD void cmdVer(uint8_t, char **)
{
    uint32_t id[3], img_len, img_crc;
    Hal::uid(id);
    imageInfo(img_len, img_crc);
    Debug::printf(" %-36s HW  %s %s\r\n", Board::kProduct,
                  Board::kHwName, Board::kHwRev);
    Debug::printf(" FW %s   built %s\r\n", Board::kFwVersion, Board::kBuilt);
    Debug::printf(" MCU %s  UID %08lX-%08lX-%08lX\r\n", Board::kMcu,
                  (unsigned long)id[0], (unsigned long)id[1],
                  (unsigned long)id[2]);
    Debug::printf(" IMG %lu B  CRC %08lX\r\n", (unsigned long)img_len, (unsigned long)img_crc);
#if defined(Core_V5F)
    Debug::printf(" RUNCTL %08lX\r\n", (unsigned long)pa_runctl_readback);   /* CSR 0xBC0 as read back: v5f/runctl_v5f.S */
#endif
}

const Cmd kBuiltins[] = {
    { "?",      "this list",                              cmdHelp   },
    { "boot",   "reprint the retained boot table",        cmdBoot   },
    { "check",  "re-run verify() on all rungs, or one",   cmdCheck  },
    { "faults", "live faults, counters, log",             cmdFaults },
    { "clear",  "clear live faults and log (not counts)", cmdClear  },
    { "retain", "retained block: boot count, last run",   cmdRetain },
    { "sleep",  "sleep now; 'sleep off' = no wake source", cmdSleep  },
    { "stay",   "cancel the service idle timer",          cmdStay   },
    { "reboot", "reset the MCU",                          cmdReboot },
    { "update", "reset into the USB update loader",       cmdUpdate },
    { "ver",    "build id and uid",                       cmdVer    },
};

void dispatch(char *line)
{
    /* Tokenise in place. */
    char   *argv[CFG_CONSOLE_ARGS_MAX + 1u];
    uint8_t argc = 0;

    char *p = line;
    while (*p && argc <= CFG_CONSOLE_ARGS_MAX) {
        while (*p == ' ') {
            *p++ = '\0';
        }
        if (!*p) {
            break;
        }
        argv[argc++] = p;
        while (*p && *p != ' ') {
            p++;
        }
    }

    if (argc == 0u) {
        return;   /* bare Enter - the terminal's, not the user's */
    }

    for (uint8_t t = 0; t < s_tables; t++) {
        for (uint8_t i = 0; i < s_count[t]; i++) {
            if (strcmp(argv[0], s_table[t][i].name) == 0) {
                s_table[t][i].fn(argc, argv);
                return;
            }
        }
    }

    /* The likeliest reason to type at this thing is not knowing what it
     * takes, so an unknown word prints the list rather than a complaint. */
    Debug::printf("  ? %s\r\n", argv[0]);
    help();
}

void prompt() { Debug::print("> "); }

}  // namespace

PA_COLD void begin()
{
    s_tables  = 0;
    s_len     = 0;
    s_saw     = false;
    s_last_cr = false;
    s_sink    = nullptr;
    add(kBuiltins, (uint8_t)(sizeof(kBuiltins) / sizeof(kBuiltins[0])));
    prompt();
}

void setLineSink(void (*fn)(const char *line)) { s_sink = fn; }
bool lineSinkActive() { return s_sink != nullptr; }

PA_COLD void add(const Cmd *table, uint8_t count)
{
    /* [!] SAY SO RATHER THAN DROPPING IT. This used to return quietly when the
     * table was full, and the ninth module's commands simply did not exist -
     * `sim` answered "? sim" and listed everything except itself, which reads
     * like a typo rather than a full table. A console that silently forgets a
     * command is worse than one that admits it. */
    if (s_tables >= CFG_CONSOLE_TABLES_MAX) {
        Debug::line("SVC  ", "console table full (%u) - '%s' and %u more DROPPED",
                    (unsigned)CFG_CONSOLE_TABLES_MAX,
                    (count > 0u) ? table[0].name : "?", (unsigned)count);
        return;
    }
    s_table[s_tables] = table;
    s_count[s_tables] = count;
    s_tables++;
}

bool sawInput() { return s_saw; }

/* S16: a line from another channel (USB). Same dispatch, same line sink; the typed line is untouched. */
void exec(char *line)
{
    s_saw = true;
    if (s_sink) {
        s_sink(line);
    } else {
        dispatch(line);
    }
    if (!s_sink) {
        prompt();
    }
}

PA_COLD void help()
{
    for (uint8_t t = 0; t < s_tables; t++) {
        for (uint8_t i = 0; i < s_count[t]; i++) {
            Debug::printf("  %-8s %s\r\n", s_table[t][i].name,
                          s_table[t][i].help);
        }
    }
}

void task()
{
    Hal::dbgPoll();
    if (s_rebootPending && (Hal::dbgTxIdle() || (int32_t)(Hal::millis() - s_rebootAt) >= 0)) {
        if (s_toLoader) {
            Hal::rebootToLoader();
        }
        Hal::reboot();
    }
    while (Hal::dbgAvailable() > 0) {
        const int c = Hal::dbgRead();
        if (c < 0) {
            return;
        }
        s_saw = true;

        if (c == '\r' || c == '\n') {
            /* A terminal that sends CRLF must be one Enter. Without this the
             * LF dispatches an empty line straight after the command and
             * every result is followed by a stray prompt. */
            if (c == '\n' && s_last_cr) {
                s_last_cr = false;
                continue;
            }
            s_last_cr = (c == '\r');

            Debug::nl();
            s_line[s_len] = '\0';
            if (s_sink) {
                /* [!] THE SINK MAY CLEAR ITSELF from inside this call (that
                 * is how `ee load` ends), so the prompt decision is made
                 * AFTER it returns, not before - otherwise a finished
                 * transfer would leave the console with no prompt until the
                 * next keystroke. */
                s_sink(s_line);
            } else {
                dispatch(s_line);
            }
            s_len = 0;
            if (!s_sink) {
                prompt();
            }
        } else if (c == 0x08 || c == 0x7F) {
            s_last_cr = false;
            if (s_len > 0u) {
                s_len--;
                Debug::print("\b \b");
            }
        } else if (c >= 0x20 && c < 0x7F) {
            s_last_cr = false;
            if (s_len + 1u < sizeof(s_line)) {
                s_line[s_len++] = (char)c;
                const char e[2] = { (char)c, '\0' };
                Debug::print(e);
            }
        }
        /* Everything else - the 0xEA reset burst included - is dropped. */
    }
}

}  // namespace Console
