/*
 * net/WebGuard.h - a web page can send an HTTP request to any port, and its body would run as commands. The raw command
 * ports look at the first line of a connection: an HTTP request line closes it before anything runs. Every byte is seen
 * as it comes, so neither segments nor a line longer than the line buffer hide it. Host test test/webguard_test.cpp.
 */
#pragma once

#include <stdint.h>

#include "pa_cold.h"

namespace WebGuard {

constexpr uint8_t kNew = 0u, kDone = 0xFFu;   /* a new connection; the first line is over and was no request */

/** The next byte of a connection that is not kDone. true: METHOD SP target SP "HTTP/1.", close it.
 *  No command has such a line: a valid one never has "HTTP/1." as its third word. */
PA_COLD static bool request(uint8_t &st, uint8_t b)
{
    enum : uint8_t { kMethod = 1u, kBlank, kTarget, kVersion };   /* kVersion + n: n letters of kHttp seen */
    static constexpr char kHttp[] = {'H', 'T', 'T', 'P', '/', '1', '.'};
    if (b == '\n' || b == '\r') {
        st = st == kNew ? kNew : kDone;   /* empty lines before the first one do not count */
    } else if (st <= kMethod) {   /* RFC 9110 5.6.2: letters, digits and these; a page may name its own method */
        const uint8_t u     = b & 0xDFu;
        bool          token = (u >= 'A' && u <= 'Z') || (b >= '0' && b <= '9');
        for (const char *p = "!#$%&'*+-.^_`|~"; *p != '\0' && !token; p++) {
            token = b == (uint8_t)*p;
        }
        st = token ? (uint8_t)kMethod : b == ' ' && st == kMethod ? (uint8_t)kBlank : kDone;
    } else if (st <= kTarget) {
        st = b != ' ' ? (uint8_t)kTarget : st == kTarget ? (uint8_t)kVersion : kDone;
    } else {
        st = b == (uint8_t)kHttp[st - kVersion] ? (uint8_t)(st + 1u) : kDone;
        return st == kVersion + sizeof(kHttp);
    }
    return false;
}

}  // namespace WebGuard
