// port_test.cpp - the real board/Logic.cpp, board/DigIo.cpp and shared/Gpio_h417.cpp on the real chip header, memory at the
// registers' addresses. A DMA transfer and a port's BSHR take effect in step(). Build: test/host_tests.bat.
#include <initializer_list>
#include <stdarg.h>
#include <stdio.h>

#include "system/Debug.h"   /* before the chip header */

#include "../src/board/Logic.cpp"

extern "C" __declspec(dllimport) void *__stdcall VirtualAlloc(void *, size_t, unsigned long, unsigned long);

static int  g_bad;
static bool g_lend = true;   /* UsbPd gives its DMA channel */
static void check(bool ok, const char *name)
{
    printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
    g_bad += ok ? 0 : 1;
}

void GPIO_SetBits(GPIO_TypeDef *p, uint16_t m) { p->BSHR = m; }
void GPIO_WriteBit(GPIO_TypeDef *p, uint16_t m, BitAction v) { p->BSHR = v == Bit_RESET ? (uint32_t)m << 16 : m; }
uint8_t GPIO_ReadInputDataBit(GPIO_TypeDef *p, uint16_t m) { return (p->INDR & m) != 0u; }
void GPIO_EXTILineConfig(uint8_t, uint8_t) {}
void RCC_HB1PeriphClockCmd(uint32_t, FunctionalState) {}
void RCC_HB2PeriphClockCmd(uint32_t, FunctionalState) {}
void Dma2::setup(uint8_t n, uint32_t, volatile void *periph, bool, bool, uint8_t, uint32_t) { ch(n)->PADDR = (uint32_t)(uintptr_t)periph; }
uint32_t millis() { return 0u; }
uint32_t micros() { return 0u; }
namespace Hal { uint32_t irqDisable() { return 0u; } void irqRestore(uint32_t) {} }
void Debug::printf(const char *, ...) {}
void Debug::print(const char *) {}
static unsigned g_trigFault;   /* the last count told */
namespace Fault { void raise(uint8_t c, uint16_t a, Sev) { g_trigFault = c == FAULT_TRIG ? a : g_trigFault; } void clear(uint8_t) {} bool isLive(uint8_t) { return false; } uint64_t live() { return 0u; } }
Fault::Sev faultRuntimeSeverity(uint8_t) { return Fault::Warn; }
bool UsbPd::lendDma(uint8_t, bool on) { return !on || g_lend; }
namespace Acq { bool running() { return true; } uint32_t runId() { return 1u; } uint32_t place() { return 0u; } bool nextFrame(uint32_t &, uint32_t &) { return false; } }

static void step()   /* what was written to BSHR is on the pins */
{
    for (uint8_t k = 0u; k < 6u; k++) {
        GPIO_TypeDef *const p = pinPort((uint8_t)(k << 4));
        const uint32_t w = p->BSHR;
        p->OUTDR = p->INDR = (p->OUTDR & ~(w >> 16)) | (w & 0xFFFFu);
        p->BSHR  = 0u;
    }
}
static bool pin(uint8_t i) { return (pinPort(kIo[i])->INDR & pinMask(kIo[i])) != 0u; }
static void pulseOver()   /* TIM10 reached the count: the DMA writes the word, the next pass sees it */
{
    if (s_mode == Trig::Pin) {
        *(volatile uint32_t *)(uintptr_t)Dma2::ch(kCh)->PADDR = s_pinEnd;
        Dma2::ch(kCh)->CNTR = 0u;
    }
    step();
    Logic::task();
    step();
}

static void edges(unsigned n)   /* the capture's DMA puts n edges into its ring, 3 counts apart */
{
    DMA_Channel_TypeDef *const c = Dma2::ch(kCh);
    while (n--) {
        TIM10->CNT_32 = TIM10->CNT_32 + 3u;
        s_ts[(CFG_TRIG_RING - c->CNTR) & (CFG_TRIG_RING - 1u)] = TIM10->CNT_32;
        c->CNTR = c->CNTR == 1u ? CFG_TRIG_RING : c->CNTR - 1u;
    }
}

int main()
{
    if (VirtualAlloc((void *)0x40000000ull, 0x60000u, 0x3000u /* reserve, commit */, 4u /* read, write */) == nullptr) {
        printf("no memory at the registers\n");
        return 1;
    }
    (void)Logic::begin();
    Logic::enable(true);
    step();

    // a pulse by itself: up and back
    check(DigIo::dir(0x81u).code == 0, "D0 and D7 are outputs");
    DigIo::out(0xFFu, 0u);
    check(DigIo::pulse(0u, 1000u).code == 0, "a pulse on D0");
    step();
    check(pin(0u) && !pin(7u), "D0 is high during it");
    pulseOver();
    check(!pin(0u), "and low after it");

    // the line set during its pulse keeps what was set
    DigIo::pulse(0u, 1000u);
    step();
    DigIo::out(0x01u, 0x01u);
    step();
    check(pin(0u), "set high during the pulse");
    pulseOver();
    check(pin(0u) == ((DigIo::out() & 1u) != 0u), "D0 is what DIG:OUT? says after the pulse");
    DigIo::out(0x01u, 0x00u);
    step();

    // another line set during the pulse leaves it alone
    DigIo::pulse(0u, 1000u);
    step();
    DigIo::out(0x80u, 0x80u);
    step();
    check(pin(0u) && pin(7u), "D7 set during a pulse on D0: both high");
    pulseOver();
    check(!pin(0u) && pin(7u), "the pulse ends as it should");

    // SPI takes D0 as chip select, at rest high: the end of an old pulse must not select the chip
    DigIo::pulse(0u, 1000u);
    step();
    check(DigIo::mode(DigIo::Bus::Spi).code == 0, "SPI on during a pulse on D0");
    step();
    check(pin(0u), "CS at rest");
    pulseOver();
    check(pin(0u), "CS still at rest after the pulse's time");
    (void)DigIo::mode(DigIo::Bus::Off);
    step();

    // the trigger port without its DMA channel: say so
    check(Logic::trigIn(true) == nullptr && Logic::trigMode() == 1u, "trigger in");
    Logic::trigOff();
    check(Logic::trigOut(0u, 10u) == nullptr && Logic::trigMode() == 2u, "trigger out");
    Logic::trigOff();

    // more edges in one pass than the ring holds: the newest stay, the others are counted as lost
    Logic::task();
    check(Logic::trigIn(true) == nullptr, "trigger in, for the edges");
    for (const unsigned n : {1u, 5u, 31u, 32u, 33u, 40u, 63u, 2u, 32u}) {
        const uint32_t had = s_n, lost = s_ovf;
        g_trigFault = 0u;
        edges(n);
        Logic::task();
        const unsigned kept = n < CFG_TRIG_RING ? n : CFG_TRIG_RING, gone = n - kept;
        bool           order = Logic::pulseAt(0u) == 0u;   /* the newest, no time after it */
        for (uint8_t k = 1u; k < CFG_TRIG_KEEP && k < kept; k++) {
            order = order && Logic::pulseAt((uint8_t)(k - 1u)) - Logic::pulseAt(k) == 3u;
        }
        char b[96];
        snprintf(b, sizeof(b), "%u edges: %u kept, %u lost, fault %u", n, (unsigned)(s_n - had), (unsigned)(s_ovf - lost), g_trigFault);
        check(s_n - had == kept && s_ovf - lost == gone && order && g_trigFault == (gone ? s_ovf : 0u), b);
        const uint32_t was = s_n;
        Logic::task();
        check(s_n == was && s_ovf - lost == gone, "... and nothing more in the next pass");
    }
    Logic::trigOff();
    g_lend = false;
    check(Logic::trigIn(true) != nullptr && Logic::trigMode() == 0u, "no channel: trigger in is refused");
    check(Logic::trigOut(0u, 10u) != nullptr && Logic::trigMode() == 0u, "no channel: trigger out is refused");
    printf(g_bad ? "PORT TEST FAIL\n" : "PORT TEST PASS\n");
    return g_bad ? 1 : 0;
}
