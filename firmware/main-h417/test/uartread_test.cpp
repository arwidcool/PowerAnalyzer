// uartread_test.cpp - bytes of the logic port's UART asked for more than once in one command line: what does not fit into the answer stays
// for the next question, nothing is lost. The real net/ScpiDig.cpp and the real queue of board/DigMath.h. Build: test/host_tests.bat.
#include <stdio.h>
#include <string.h>

#include <string>

#include "board/DigMath.h"
#include "../src/net/ScpiDig.cpp"

static std::string g_q;   // bytes received and not taken; a new piece every 8
static uint32_t    g_at, g_lost = 3u, g_bad = 2u;
namespace DigIo {
Res mode(Bus) { return {0, nullptr}; }
Bus mode() { return Bus::Uart; }
Res dir(uint8_t) { return {0, nullptr}; }
uint8_t dir() { return 0u; }
void out(uint8_t, uint8_t) {}
uint8_t out() { return 0u; }
Res pulse(uint8_t, uint32_t) { return {0, nullptr}; }
void uart(const Uart &) {}
const Uart &uart() { static Uart u; return u; }
void spi(const Spi &) {}
const Spi &spi() { static Spi s; return s; }
void i2c(uint32_t) {}
uint32_t i2c() { return 0u; }
Res start(const void *, Do, uint8_t, const uint8_t *, uint16_t, uint16_t) { return {0, nullptr}; }
bool done(const void *, Res &, const uint8_t *&, uint16_t &) { return true; }
void drop(const void *) {}
uint32_t run() { return 4000000000u; }
uint32_t marks() { return 0u; }
Mark mark(uint32_t) { return Mark{}; }
uint32_t freed() { return 0u; }
Res uartSend(const uint8_t *, uint16_t) { return {0, nullptr}; }
uint16_t uartTake(uint8_t *d, uint16_t max, uint32_t &lost, uint32_t &bad)
{
    const uint16_t n = (uint16_t)(g_q.size() < max ? g_q.size() : max);
    memcpy(d, g_q.data(), n);
    g_q.erase(0, n);
    g_at += n;
    lost = g_lost; bad = g_bad; g_lost = g_bad = 0u;
    return n;
}
uint16_t uartTimed(uint8_t *d, uint16_t max, uint32_t &lost, uint32_t &bad, Got (&g)[kGot], uint8_t &n)
{
    const uint16_t m = uartTake(d, max, lost, bad);
    n = 0u;
    for (uint32_t i = 0; i < m; i += 8u) g[n++] = {i + 8u < m ? i + 8u : m, 4000000000u + i};
    return m;
}
}  // namespace DigIo

// ---- as in net/Scpi.cpp
static int g_err;
void Scpi::error(Session &, int16_t, const char *) { g_err++; }
void Scpi::answer(Session &s, const char *t)
{
    if (s.outN && s.outN < CFG_SCPI_OUT - 2u) s.out[s.outN++] = ';';
    while (*t && s.outN < CFG_SCPI_OUT - 2u) s.out[s.outN++] = *t++;
}

static uint32_t num(const std::string &s, size_t &p)
{
    uint32_t v = 0u;
    while (p < s.size() && s[p] >= '0' && s[p] <= '9') v = v * 10u + (uint32_t)(s[p++] - '0');
    p++;
    return v;
}

int main()
{
    int bad = 0;
    for (int timed = 0; timed < 2; timed++) for (uint32_t have = 0; have <= 700u; have += 5u) for (int asks = 1; asks <= 4; asks++) {
        static Scpi::Session s;
        memset((void *)&s, 0, sizeof s);
        g_q.clear(); g_err = 0; g_lost = 3u; g_bad = 2u;
        std::string sent, got;
        for (uint32_t i = 0; i < have; i++) sent += (char)(i * 31u + (i >> 8));
        g_q = sent;
        bool ok = true;
        for (int line = 0; line < 12 && (line == 0 || !g_q.empty()); line++) {   // the same line until nothing is left
            s.outN = 0u;
            uint32_t lost = 0u, wrong = 0u;
            for (int k = 0; k < asks; k++) {
                char none[1] = {0};
                ok = ScpiDig::unit(s, timed ? "DIG:UART:TREA" : "DIG:UART:READ", true, none) && ok;
            }
            const std::string a(s.out, s.outN);
            for (size_t p = 0; p < a.size();) {   // one answer after the other
                const size_t e = a.find(';', p) == std::string::npos ? a.size() : a.find(';', p);
                const std::string u = a.substr(p, e - p);
                size_t q = 0;
                lost += num(u, q); wrong += num(u, q);
                if (timed) { ok = num(u, q) == 4000000000u && ok; for (uint32_t n = num(u, q); n != 0u; n--) { num(u, q); ok = num(u, q) >= 4000000000u && ok; } }
                ok = ok && q <= u.size() && (u.size() - q) % 2u == 0u;
                for (; q + 1u < u.size(); q += 2u) got += (char)strtoul(u.substr(q, 2).c_str(), nullptr, 16);
                p = e + 1u;
            }
            ok = ok && lost == (line ? 0u : 3u) && wrong == (line ? 0u : 2u);
        }
        ok = ok && got == sent;
        if (!ok && bad++ < 6) printf("FAIL  %s asked %d times in a line, %u bytes there: %u arrived, %u left, %d errors\n", timed ? "TREAd?" : "READ?", asks, (unsigned)have, (unsigned)got.size(), (unsigned)g_q.size(), g_err);
    }
    printf(bad ? "UART READ TEST FAIL: %d\n" : "UART READ TEST PASS\n", bad);
    return bad ? 1 : 0;
}
