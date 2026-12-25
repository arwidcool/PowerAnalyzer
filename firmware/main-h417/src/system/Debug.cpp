#include "system/Debug.h"

#include <stdarg.h>
#include <string.h>

#include "system/Fmt.h"
#include "system/Hal.h"
#include "pa_cold.h"

namespace Debug {

/* Print code: runs on a command or an event, never on every pass, so all but the port calls is cold (flash). */

/* 73 columns, the CIE V2.1 width. Rows may run wider than the rule - the
 * detail column is free-form and that is true on the CIE too. */
static const uint8_t kRuleLen = 73;

PA_COLD void begin()
{
    /* The debugger's reset burst is waited out by the driver: TX is held for CFG_CONSOLE_SETTLE_MS
     * (measured, FIELD_UNIT_FIRMWARE.md 10.6), never by a delay here. Blank lines first so anything
     * already in the host's buffer lands on its own line. */
    Hal::dbgBegin(Board::kDebugBaud, CFG_CONSOLE_SETTLE_MS);
    print("\r\n\r\n\r\n");
}

void end()    { Hal::dbgEnd(); }
void resume() { Hal::dbgBegin(Board::kDebugBaud, 0u); }

void write(const char *s, size_t n) { Hal::dbgWrite(s, n); }
PA_COLD void print(const char *s)           { Hal::dbgWrite(s, strlen(s)); }
PA_COLD void nl()                           { print("\r\n"); }

PA_COLD void writeLine(const char *s)
{
    print(s);
    nl();
}

static PA_COLD void emit(const char *fmt, va_list ap)
{
    char      b[CFG_DEBUG_LINE_MAX];
    const int len = Fmt::vformat(b, sizeof(b), fmt, ap);

    if (len <= 0) {
        return;
    }

    /* vsnprintf returns what it WOULD have written, so this is the one place
     * that can tell. SAY SO rather than dropping the tail quietly: the first
     * boot report lost its "boot #N ==\r\n" that way and glued the header to
     * the first rung, which looked like a framing fault and was not. */
    if ((size_t)len >= sizeof(b)) {
        Hal::dbgWrite(b, sizeof(b) - 1u);
        Hal::dbgWrite("<TRUNC>\r\n", 9);
        return;
    }

    Hal::dbgWrite(b, (size_t)len);
}

PA_COLD void printf(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    emit(fmt, ap);
    va_end(ap);
}

PA_COLD void line(const char *tag, const char *fmt, ...)
{
    Debug::printf("[%s] ", tag);
    va_list ap;
    va_start(ap, fmt);
    emit(fmt, ap);
    va_end(ap);
    nl();
}

PA_COLD void row(const char *phase, const char *name, const char *status,
         uint16_t time01ms, const char *detail)
{
    /* Time is kept in 0.1 ms units, so this is fixed-point too - there is no
     * float printf anywhere in this firmware. */
    if (time01ms == kNoTime) {
        Debug::printf("[%-5s] %-17s%-4s%10s", phase, name, status, "--");
    } else {
        char t[12];
        Fmt::format(t, sizeof(t), "%lu.%lu", (unsigned long)(time01ms / 10u),
                 (unsigned long)(time01ms % 10u));
        Debug::printf("[%-5s] %-17s%-4s%7s ms", phase, name, status, t);
    }

    if (detail && detail[0] != '\0') {
        Debug::printf("  %s", detail);
    }
    nl();
}

PA_COLD void rule(char c)
{
    char l[kRuleLen + 3];
    memset(l, c, kRuleLen);
    l[kRuleLen]     = '\r';
    l[kRuleLen + 1] = '\n';
    l[kRuleLen + 2] = '\0';
    print(l);
}

PA_COLD char *fixed(char *buf, size_t n, int32_t value, uint8_t decimals)
{
    uint32_t scale = 1u;
    for (uint8_t i = 0; i < decimals; i++) {
        scale *= 10u;
    }

    const bool     neg = (value < 0);
    const uint32_t mag = neg ? (uint32_t)(-(int64_t)value) : (uint32_t)value;

    if (decimals == 0u) {
        Fmt::format(buf, n, "%s%lu", neg ? "-" : "", (unsigned long)mag);
    } else {
        Fmt::format(buf, n, "%s%lu.%0*lu", neg ? "-" : "",
                 (unsigned long)(mag / scale), (int)decimals,
                 (unsigned long)(mag % scale));
    }
    return buf;
}

/* Rotating slots so "%s / %s" with two helpers in one printf still works. */
static char    s_slot[CFG_FIXED_SLOTS][CFG_FIXED_WIDTH];
static uint8_t s_next;

static char *slot()
{
    char *p = s_slot[s_next];
    s_next = (uint8_t)((s_next + 1u) % CFG_FIXED_SLOTS);
    return p;
}

PA_COLD const char *mv(int32_t millivolts) { return fixed(slot(), CFG_FIXED_WIDTH, millivolts, 3); }
PA_COLD const char *pct(int32_t tenths)    { return fixed(slot(), CFG_FIXED_WIDTH, tenths, 1); }
PA_COLD const char *degC10(int32_t tenths) { return fixed(slot(), CFG_FIXED_WIDTH, tenths, 1); }

}  // namespace Debug
