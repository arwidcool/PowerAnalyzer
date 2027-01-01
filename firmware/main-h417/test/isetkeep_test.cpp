/*
 * isetkeep_test.cpp - the correction of the current limit, learned in CC mode, over a new limit. The real board/Setpoints.cpp, linked with
 * /FORCE:UNRESOLVED: only what setting a limit calls is here. Build: test/host_tests.bat
 */
#include <initializer_list>
#include <stdarg.h>
#include <stdio.h>

#include "system/Debug.h"   /* before the chip header */
#include "system/Arduino_h417.h"
static struct { uint32_t CNT, CMP; } g_tick;
#define SysTick0 (&g_tick)
static void __disable_irq() {}
static void NVIC_SetPendingIRQ(int) {}
#define __asm   /* as in test/stub/panelloss: the interrupt lock is no matter here */
#define volatile(...)
#include "../src/board/Setpoints.cpp"
#undef volatile
#undef __asm

static uint16_t g_dac;
void     DAC_SetChannel1Data(uint32_t, uint16_t d) { g_dac = d; }
uint32_t millis() { return 0u; }
uint32_t micros() { return 0u; }
namespace Hal { uint32_t irqDisable() { return 0u; } void irqRestore(uint32_t) {} }
uint32_t Cal::isetReqUa(uint32_t ua) { return ua; }
void     Debug::printf(const char *, ...) {}
void     Debug::print(const char *) {}

static uint16_t set(uint32_t ua) { Setpoints::isetSetUa(ua, true, true); return g_dac; }
static void     learn(uint32_t limit, uint32_t reads)   /* CC mode at this limit, the unit reads so much */
{
    for (uint32_t t = 0u; t < 400000u; t += 250u) {
        if (s_ccTrim.sample(t, reads, limit, 0u, true)) {
            isetApply(true);
            return;
        }
    }
}

int main()
{
    int bad = 0;
    const auto check = [&](bool ok, const char *what) { printf("%s  %s\n", ok ? "PASS" : "FAIL", what); bad += !ok; };
    const uint16_t five = set(5000u), three = set(3000u);
    learn(3000u, 6900u);
    printf("      DAC %u for 3 mA, %u corrected by %ld uA; %u for 5 mA\n", three, g_dac, (long)s_ccTrim.ua(), five);
    const uint16_t corrected = g_dac;
    check(s_ccTrim.ua() < -2000 && corrected < three, "learned at 3 mA");
    check(set(3000u) == corrected, "the same limit again, as OUTP ON sends it: kept");
    const uint16_t now = set(5000u);
    printf("      5 mA after it: DAC %u\n", now);
    check(now == five, "another limit starts without it: 5 mA gave 2.6 for good");
    printf("isetkeep_test: %s\n", bad ? "FAIL" : "pass");
    return bad != 0;
}
