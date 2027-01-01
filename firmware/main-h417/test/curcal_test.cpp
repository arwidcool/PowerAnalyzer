/*
 * curcal_test.cpp - Calibrate current gives back what was set before it, on the real board/CurCal.cpp and board/OutputSeq.cpp. A limit
 * that was never set is not set after it: OUTP ON still asks for one.
 */
#include <initializer_list>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "../src/board/CurCal.cpp"
#include "outboard.h"

static int      g_bad;
static uint32_t g_ms = 1000u;
uint32_t millis() { return g_ms; }
uint32_t micros() { return g_ms * 1000u; }
int      digitalRead(uint32_t) { return 0; }

static uint16_t g_zl[40];
namespace Cal {
void guideOff() {}
int32_t     vsetReqUv(int32_t uv) { return uv; }
int32_t     outUvOf(uint32_t, int32_t uv) { return uv; }
uint32_t    isetReqUa(uint32_t ua) { return ua; }
uint16_t    zeroPoints(const uint16_t *&mv) { for (uint16_t k = 0u; k < 30u; k++) { g_zl[k] = (uint16_t)(k * 500u); } mv = g_zl; return 30u; }
int32_t     levelNa(uint8_t) { return 0; }
void        zeroTable(uint8_t, uint16_t, int32_t) {}
const char *guideSave(uint32_t) { return nullptr; }
bool        saveBusy() { return false; }
void        refClear() {}
bool        zeroing() { return false; }
bool        zeroKnown(Rng) { return true; }
}
namespace ZeroSweep { uint32_t count() { return 0u; } bool running() { return false; } uint8_t percent() { return 0u; } void request() {} void yield() {} void stop() {} }
void ChargePump::lend(Range) {}
void ChargePump::giveBack() {}
uint32_t OutCurrent::ua(uint32_t &seq) { seq = 0u; return 0u; }
namespace CalGuide { bool busy() { return false; } void abort() {} }
namespace Debug { void print(const char *) {} void printf(const char *, ...) {} }

int main()
{
    for (const uint32_t ua : {0u, 100000u}) {
        g_on = false;
        OutputSeq::forget();
        (void)OutputSeq::setUa(ua);
        (void)OutputSeq::setMv(5000u);
        const char *no = CurCal::start();
        uint32_t    mid = 0u;   /* its own limit: it has begun */
        for (int k = 0; k < 1700 && mid != CFG_CCAL_ISET_UA; k++) { g_ms++; CurCal::task(); mid = OutputSeq::ua(); }
        CurCal::stop();
        const char *on = OutputSeq::on();
        OutputSeq::off();
        const bool ok = !no && mid == CFG_CCAL_ISET_UA && OutputSeq::ua() == ua && OutputSeq::mv() == 5000u && (on != nullptr) == (ua == 0u);
        g_bad += !ok;
        printf("%-4s limit %u uA before: %u while it runs, %u after, %u mV, OUTP ON: %s\n", ok ? "ok" : "FAIL", ua, mid, (unsigned)OutputSeq::ua(), (unsigned)OutputSeq::mv(), on ? on : "starts");
    }
    puts(g_bad ? "CURCAL FAIL" : "CURCAL PASS");
    return g_bad != 0;
}
