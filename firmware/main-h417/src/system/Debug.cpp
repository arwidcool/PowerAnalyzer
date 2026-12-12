#include "system/Debug.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "system/Hal.h"

namespace Debug {

/* 73 columns, the CIE V2.1 width. Rows may run wider than the rule - the
 * detail column is free-form and that is true on the CIE too. */
static const uint8_t kRuleLen = 73;

void begin()
{
    Hal::dbgBegin(Board::kDebugBaud);

    /* Wait out the debugger's reset burst before transmitting into it, then
     * open with blank lines so anything already in the host's buffer lands on
     * its own line. Measured, not guessed - FIELD_UNIT_FIRMWARE.md 10.6.
     * Cold boot only; Stop 2 resumes without re-entering setup(). */
#if CFG_CONSOLE_SETTLE_MS > 0u
    Hal::delayMs(CFG_CONSOLE_SETTLE_MS);
#endif
    print("\r\n\r\n\r\n");
}

void end()    { Hal::dbgEnd(); }
void resume() { Hal::dbgBegin(Board::kDebugBaud); }

void write(const char *s, size_t n) { Hal::dbgWrite(s, n); }
void print(const char *s)           { Hal::dbgWrite(s, strlen(s)); }
void nl()                           { print("\r\n"); }

void writeLine(const char *s)
{
    print(s);
    nl();
}

static void emit(const char *fmt, va_list ap)
{
    char      b[CFG_DEBUG_LINE_MAX];
    const int len = vsnprintf(b, sizeof(b), fmt, ap);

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

void printf(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    emit(fmt, ap);
    va_end(ap);
}

void line(const char *tag, const char *fmt, ...)
{
    Debug::printf("[%s] ", tag);
    va_list ap;
    va_start(ap, fmt);
    emit(fmt, ap);
    va_end(ap);
    nl();
}

void row(const char *phase, const char *name, const char *status,
         uint16_t time01ms, const char *detail)
{
    /* Time is kept in 0.1 ms units, so this is fixed-point too - there is no
     * float printf anywhere in this firmware. */
    if (time01ms == kNoTime) {
        Debug::printf("[%-5s] %-17s%-4s%10s", phase, name, status, "--");
    } else {
        char t[12];
        snprintf(t, sizeof(t), "%lu.%lu", (unsigned long)(time01ms / 10u),
                 (unsigned long)(time01ms % 10u));
        Debug::printf("[%-5s] %-17s%-4s%7s ms", phase, name, status, t);
    }

    if (detail && detail[0] != '\0') {
        Debug::printf("  %s", detail);
    }
    nl();
}

void rule(char c)
{
    char l[kRuleLen + 3];
    memset(l, c, kRuleLen);
    l[kRuleLen]     = '\r';
    l[kRuleLen + 1] = '\n';
    l[kRuleLen + 2] = '\0';
    print(l);
}

char *fixed(char *buf, size_t n, int32_t value, uint8_t decimals)
{
    uint32_t scale = 1u;
    for (uint8_t i = 0; i < decimals; i++) {
        scale *= 10u;
    }

    const bool     neg = (value < 0);
    const uint32_t mag = neg ? (uint32_t)(-(int64_t)value) : (uint32_t)value;

    if (decimals == 0u) {
        snprintf(buf, n, "%s%lu", neg ? "-" : "", (unsigned long)mag);
    } else {
        snprintf(buf, n, "%s%lu.%0*lu", neg ? "-" : "",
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

const char *mv(int32_t millivolts) { return fixed(slot(), CFG_FIXED_WIDTH, millivolts, 3); }
const char *pct(int32_t tenths)    { return fixed(slot(), CFG_FIXED_WIDTH, tenths, 1); }
const char *degC10(int32_t tenths) { return fixed(slot(), CFG_FIXED_WIDTH, tenths, 1); }

}  // namespace Debug
