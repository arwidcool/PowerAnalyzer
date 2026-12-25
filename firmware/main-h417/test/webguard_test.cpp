// webguard_test.cpp - host test: net/WebGuard tells an HTTP request line from a command line, byte by byte.
// Build: test/host_tests.bat.
#include <stdio.h>
#include <string.h>

#include <random>
#include <string>

#include "net/WebGuard.h"

static unsigned g_checks, g_bad;
static void is(bool got, bool want, const std::string &s)
{
    g_checks++;
    if (got != want) {
        g_bad++;
        printf("FAIL want %d: %.120s\n", (int)want, s.c_str());
    }
}

// refused before the end of the first line, as the ports use it
static bool refused(const std::string &s, size_t *at = nullptr)
{
    uint8_t st = WebGuard::kNew;
    for (size_t i = 0; i < s.size() && st != WebGuard::kDone; i++) {
        if (WebGuard::request(st, (uint8_t)s[i])) {
            if (at) *at = i;
            return true;
        }
    }
    return false;
}

// the same rule on the whole text: the first line that is not empty is TOKEN SP non-blanks SP "HTTP/1."...
static bool rule(const std::string &s)
{
    const size_t a = s.find_first_not_of("\r\n");
    if (a == std::string::npos) return false;
    const std::string l = s.substr(a, s.find_first_of("\r\n", a) - a);
    const size_t b = l.find(' '), c = b == std::string::npos ? b : l.find(' ', b + 1);
    if (c == std::string::npos || b == 0 || c == b + 1) return false;
    for (size_t i = 0; i < b; i++) {
        if (!strchr("!#$%&'*+-.^_`|~0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz", l[i])) return false;
    }
    return l.compare(c + 1, 7, "HTTP/1.") == 0;
}

int main()
{
    const std::string longT(100000, 'a');
    for (const char *m : {"GET", "HEAD", "POST", "OPTIONS", "PUT", "DELETE", "PATCH", "own-method", "x!#$%&'*+.^_`|~9"}) {
        for (const std::string &t : {std::string("/"), std::string("*"), std::string("/;*RST;"), std::string("/?a=HTTP/1.1"), "/" + longT}) {
            const std::string s = std::string(m) + " " + t + " HTTP/1.1\r\nHost: x\r\n\r\nVOLT 2.5\n";
            size_t at = 0;
            is(refused(s, &at) && at < s.find('\n'), true, s);
            is(refused("\r\n" + s), true, s);
            is(refused("\n\n" + s), true, s);
        }
    }
    for (const char *s : {"*IDN?\n", "VOLT 1\n", "VOLT 3.3;CURR 0.1;VOLT?;CURR?\n", "SOUR:VOLT:LEV:IMM:AMPL 5 V\n", "*ESE 32\r\n", "\n*IDN?\n", "GET\n", "POST /\n", "GET / \n",
                          "GET / HTTP\n", "GET / HTTP/2\n", "GET / http/1.1\n", "GET  HTTP/1.1\n", " GET / HTTP/1.1\n", "GET  / HTTP/1.1\n", "GET / x HTTP/1.1\n",
                          "SYST:COMM GET / HTTP/1.1\n", "SYST:TEXT / HTTP/1.1\n", "\"GET\" / HTTP/1.1\n", "*IDN?\nGET / HTTP/1.1\n", "pins 1\r", "eth ip 10.0.0.2 255.0.0.0\r\n",
                          "range limit low 400\n", "sweep 1 2 300\n", "lcd play CLIP once\n", "?\n", "", "\r\n\r\n", "HTTP/1.1 200 OK\n"}) {
        is(refused(s), false, s);
    }
    is(refused(longT + "\n"), false, "a long line that is no request");
    std::mt19937 rnd(1);
    static const char *const kBits[] = {"GET", "/", " ", " ", "HTTP/1.", "HTTP/", "1", "\n", "\r", "*", ":", "VOLT", "?", ";", "\"", "\xE5", "HTTP/1.1"};
    unsigned hits = 0;
    for (int k = 0; k < 2000000; k++) {
        std::string s;
        for (unsigned n = rnd() % 9u; n-- > 0u;) s += kBits[rnd() % (sizeof(kBits) / sizeof(kBits[0]))];
        const bool w = rule(s);
        hits += w;
        is(refused(s), w, s);
    }
    printf("webguard_test: %u checks, %u failed, %u of the random lines were requests\n%s\n", g_checks, g_bad, hits, g_bad ? "WEBGUARD FAIL" : "WEBGUARD PASS");
    return g_bad ? 1 : 0;
}
