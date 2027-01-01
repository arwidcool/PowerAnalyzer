/*
 * acqirq_test.cpp - the end of the blank after a range change, on the real board/Acq.cpp and the real chip header, memory at the
 * registers' addresses. TIM10 CH1 is modelled as RM 4.7.3.2 describes the controller: it keeps a request by itself, clearing the
 * timer's flag does not take it back. A change that comes between the event and the handler must get its whole blank.
 */
#include <initializer_list>
#include <stdarg.h>
#include <stdio.h>
#define __asm
#define volatile(...)
#include "../src/system/Debug.h"
#undef __asm
#undef volatile
#include "../src/system/Arduino_h417.h"
static struct { volatile uint32_t CTLR, ISR; volatile uint64_t CNT, CMP; } g_tick;
#define SysTick0 (&g_tick)
inline void __disable_irq() {}
inline void NVIC_SetPendingIRQ(int) {}
inline void NVIC_SetPriority(int, int) {}
#define __asm
#define volatile(...)
#include "../src/board/Acq.cpp"
#include "../src/board/Adc51701.h"

extern "C" __declspec(dllimport) void *__stdcall VirtualAlloc(void *, size_t, unsigned long, unsigned long);

/* ---- what Acq.cpp calls */
static bool     g_forced;   /* the trip pin */
static unsigned g_limit;
void RangeTrip::force(bool on) { g_forced = on; }
void RangeTrip::arm() { g_forced = false; }
void RangeTrip::limit(uint16_t l) { g_limit = l; }
bool RangeTrip::ok() { return true; }
bool RangeTrip::forcedOrHigh() { return g_forced; }
void RangeTrip::edgeOff() {}
void RangeTrip::clearSample() {}
void RangeTrip::sample(uint16_t) {}
volatile void *RangeTrip::sampleReg() { return &TIM1->CH1CVR; }
void  Debug::printf(const char *, ...) {}
char *Debug::fixed(char *b, size_t, int32_t, uint8_t) { return b; }
int   Fmt::format(char *, size_t, const char *, ...) { return 0; }
void  DMA_Init(DMA_Channel_TypeDef *, DMA_InitTypeDef *) {}
void  DMA_StructInit(DMA_InitTypeDef *) {}
void  RCC_HBPeriphClockCmd(uint32_t, FunctionalState) {}
void  RCC_HB1PeriphClockCmd(uint32_t, FunctionalState) {}
void  RCC_HB2PeriphClockCmd(uint32_t, FunctionalState) {}
void  pinMode(uint8_t, uint8_t) {}
void  digitalWrite(uint8_t, uint8_t) {}
void  pinAlternate(uint8_t, uint8_t, GPIOMode_TypeDef, GPIOSpeed_TypeDef) {}
uint32_t millis() { return 0u; }
uint32_t micros() { return 0u; }
bool Adc51701::up() { return true; }
bool Adc51701::idle() { return true; }
void Adc51701::rearm() {}
namespace DacSlot {
Snap     g_snap[4];
uint32_t g_snapN;
void begin() {}
void halt() {}
void end() {}
bool on() { return false; }
bool arm(const uint8_t *) { return false; }
bool tryStart() { return false; }
void finish() {}
uint32_t eth() { return 0u; }
bool framesApart() { return true; }
bool besideFrames() { return true; }
void tune(uint8_t, uint32_t) {}
const Turns &turns() { static Turns t; return t; }
const Stats &stats() { static Stats s; return s; }
}
void Eth::writeOver() {}
void Usb::writeOver() {}
bool ChargePump::pumpOn() { return true; }
void ChargePump::align(uint32_t) {}
ChargePump::Range ChargePump::rangeNow() { return Range::Mid; }
ChargePump::Hold  ChargePump::holdNow() { return Hold(); }
RangeCmp::Range RangeCmp::decided() { return Range(); }
const char *RangeCmp::name(Range) { return ""; }
namespace Spi2 {
bool busy() { return false; }
bool lend(void (*)(void), uint8_t) { return true; }
void unlend() {}
bool parked() { return false; }
const uint8_t *toSlot(void (*)(void)) { return nullptr; }
void slotBack() {}
bool inSlot() { return false; }
bool claim() { return true; }
void release() {}
void runParked(void (*)(void)) {}
}
size_t DbgUart::room() { return 0u; }
void Dma2::setup(uint8_t, uint32_t, volatile void *, bool, bool, uint8_t, uint32_t) {}
void Fault::raise(uint8_t, uint16_t, Sev) {}
Fault::Sev faultRuntimeSeverity(uint8_t) { return Fault::Warn; }
bool SourceEnable::cosOn() { return true; }
volatile bool Gates::g_fast;

/* ---- TIM10 and its line in the controller */
static bool g_pend;
static void periods(unsigned n)
{
    while (n--) {
        TIM10->CNT_32 = TIM10->CNT_32 + 1u;
        if (TIM10->CNT_32 == TIM10->CH1CVR_32) {
            TIM10->INTFR = (uint16_t)(TIM10->INTFR | TIM_CC1IF);
            g_pend       = true;
        }
    }
}
static void serve()
{
    if (g_pend) {
        g_pend = false;
        TIM10_IRQHandler();
    }
}

int main()
{
    if (VirtualAlloc((void *)0x40000000ull, 0x60000u, 0x3000u /* reserve, commit */, 4u /* read, write */) == nullptr) {
        puts("no memory at the registers");
        return 1;
    }
    constexpr uint32_t kFrames = 8u;
    int                bad = 0;
    for (const bool late : {false, true}) {   /* the second change comes before the event of the first; between it and the handler */
        s_state  = St::Run;
        s_wOn    = true;
        s_wLimit = 30000u;
        blankFor(kFrames);
        periods(late ? kFrames : kFrames - 1u);
        blankFor(kFrames);   /* the next change */
        serve();
        uint32_t k = 0u;   /* periods until samples count again */
        while (s_wBlank && k < 99u) { periods(1u); serve(); k++; }
        const bool ok = k == kFrames && !g_forced && g_limit == 30000u;
        bad += !ok;
        printf("%s  second range change %s: samples count after %u periods, right %u\n", ok ? "PASS" : "FAIL", late ? "between event and handler" : "before the event", k, kFrames);
    }
    puts(bad ? "ACQIRQ FAIL" : "ACQIRQ PASS");
    return bad != 0;
}
