/*
 * Arduino_v203.cpp - main(), the 1 ms tick and the GPIO calls of the front panel image. See Arduino_v203.h.
 *
 * The startup (startup_ch32v20x_D6.S) runs __libc_init_array() (C++ globals) and SystemInit() (HSI 8 MHz, see
 * platformio.ini) before main().
 */
#include "system/Arduino_v203.h"

#include "board_config.h"
#include "pa_irq.h"

namespace {

volatile uint32_t s_ms;
volatile uint32_t s_ms_polled;            /* ticks counted by millis() because the interrupt was not taken */
volatile uint32_t s_tickPerUs = CFG_HSI_HZ / 1000000u;
void (*volatile s_tickHook)(uint32_t ms);   /* board/Matrix: one key row per tick */

/* SysTick CTLR (QingKe V4B manual, STK): STE bit 0, STIE bit 1, STCLK bit 2 (1 = HCLK), STRE bit 3 (reload at CMP).
 * Counts up to CMP, then 0. SR bit 0 = CNTIF. */
constexpr uint32_t kStkCtlr = (1u << 0) | (1u << 1) | (1u << 2) | (1u << 3);

GPIO_TypeDef *const kPorts[4] = {GPIOA, GPIOB, GPIOC, GPIOD};

void tickInit(uint32_t hclk)
{
    SysTick->CTLR = 0u;
    SysTick->SR   = 0u;
    SysTick->CNT  = 0u;
    SysTick->CMP  = hclk / CFG_TICK_HZ - 1u;
    s_tickPerUs   = hclk / 1000000u;
    SysTick->CTLR = kStkCtlr;
    NVIC_EnableIRQ(SysTick_IRQn);
}

/* 4 config bits per pin (RM 10.3.1): MODE[1:0] then CNF[1:0]. */
void setCfg(uint8_t pin, uint32_t cfg)
{
    GPIO_TypeDef     *p  = pinPort(pin);
    const uint8_t     b  = pin & 15u;
    volatile uint32_t *r = b < 8u ? &p->CFGLR : &p->CFGHR;
    const uint32_t    sh = (uint32_t)(b & 7u) * 4u;
    *r = (*r & ~(0xFu << sh)) | (cfg << sh);
}

uint32_t getCfg(uint8_t pin)
{
    GPIO_TypeDef *p = pinPort(pin);
    const uint8_t b = pin & 15u;
    return ((b < 8u ? p->CFGLR : p->CFGHR) >> ((b & 7u) * 4u)) & 0xFu;
}

/* CNF:MODE values. Outputs at 2 MHz (MODE 10b): slow edges, the panel's lines are levels, not buses. */
constexpr uint32_t kAnalog   = 0x0u;
constexpr uint32_t kFloat    = 0x4u;
constexpr uint32_t kPull     = 0x8u;
constexpr uint32_t kOutPP    = 0x2u;
constexpr uint32_t kOutOD    = 0x6u;
constexpr uint32_t kAfPP50   = 0xBu;   /* alternate push-pull, 50 MHz: UART, timer outputs */

/* CSR 0x800 (GINTENR) is the global-enable view __disable_irq() clears; save and restore it whole. */
inline uint32_t irqOff()
{
    uint32_t g;
    __asm volatile("csrr %0, 0x800" : "=r"(g));
    __disable_irq();
    return g;
}

inline void irqOn(uint32_t g) { __asm volatile("csrw 0x800, %0" : : "r"(g)); }

}  // namespace

extern "C" void SysTick_Handler(void) PA_IRQ;
extern "C" void SysTick_Handler(void)
{
    if (SysTick->SR & 1u) {   /* millis() may have counted this tick already */
        SysTick->SR = 0u;
        s_ms++;
        if (s_tickHook) {
            s_tickHook(s_ms);
        }
    }
}

int main(void)
{
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOB | RCC_APB2Periph_GPIOC |
                               RCC_APB2Periph_GPIOD | RCC_APB2Periph_AFIO,
                           ENABLE);
    tickInit(CFG_HSI_HZ);
    setup();
    for (;;) {
        loop();
    }
}

void tickRetune(uint32_t hclk_hz)
{
    const uint32_t g = irqOff();
    tickInit(hclk_hz);
    irqOn(g);
}

/* Counts a tick the interrupt has not taken yet, so deadlines and the console never depend on the interrupt. */
uint32_t millis()
{
    if (SysTick->SR & 1u) {
        const uint32_t g = irqOff();
        if (SysTick->SR & 1u) {
            SysTick->SR = 0u;
            s_ms++;
            s_ms_polled++;
            if (s_tickHook) {
                s_tickHook(s_ms);   /* same tick, same work: interrupts are off here as in the handler */
            }
        }
        irqOn(g);
    }
    return s_ms;
}

uint32_t tickPolled() { return s_ms_polled; }

void tickHook(void (*fn)(uint32_t ms)) { s_tickHook = fn; }

/* One consistent read, no retry loop: interrupts off, and a tick that wrapped the counter but is not
 * counted yet is added here (the counter is then re-read past the wrap). */
uint32_t micros()
{
    const uint32_t g = irqOff();
    uint32_t ms  = s_ms;
    uint32_t cnt = (uint32_t)SysTick->CNT;
    if (SysTick->SR & 1u) {
        ms++;
        cnt = (uint32_t)SysTick->CNT;
    }
    const uint32_t tpu = s_tickPerUs;
    irqOn(g);
    return ms * 1000u + cnt / tpu;
}

GPIO_TypeDef *pinPort(uint8_t pin) { return kPorts[(pin >> 4) & 3u]; }
uint16_t      pinMask(uint8_t pin) { return (uint16_t)(1u << (pin & 15u)); }

void pinMode(uint8_t pin, uint8_t mode)
{
    if (pin == NC) {
        return;
    }
    switch (mode) {
        case INPUT:             setCfg(pin, kFloat); break;
        case INPUT_PULLUP:      pinPort(pin)->BSHR = pinMask(pin); setCfg(pin, kPull); break;
        case INPUT_PULLDOWN:    pinPort(pin)->BCR = pinMask(pin);  setCfg(pin, kPull); break;
        case INPUT_ANALOG:      setCfg(pin, kAnalog); break;
        case OUTPUT:            setCfg(pin, kOutPP); break;
        case OUTPUT_OPEN_DRAIN: setCfg(pin, kOutOD); break;
        default: break;
    }
}

void pinAlternate(uint8_t pin, bool output) { setCfg(pin, output ? kAfPP50 : kFloat); }

void digitalWrite(uint8_t pin, uint8_t val)
{
    if (pin == NC) {
        return;
    }
    if (val) {
        pinPort(pin)->BSHR = pinMask(pin);
    } else {
        pinPort(pin)->BCR = pinMask(pin);
    }
}

int digitalRead(uint8_t pin)
{
    if (pin == NC) {
        return LOW;
    }
    return (pinPort(pin)->INDR & pinMask(pin)) ? HIGH : LOW;
}

uint8_t pinModeRead(uint8_t pin)
{
    const uint32_t c = getCfg(pin);
    if ((c & 3u) == 0u) {   /* input */
        switch (c >> 2) {
            case 0u: return INPUT_ANALOG;
            case 1u: return INPUT;
            default: return (pinPort(pin)->OUTDR & pinMask(pin)) ? INPUT_PULLUP : INPUT_PULLDOWN;
        }
    }
    switch (c >> 2) {
        case 0u: return OUTPUT;
        case 1u: return OUTPUT_OPEN_DRAIN;
        default: return ALTERNATE;
    }
}

const char *pinModeName(uint8_t mode)
{
    switch (mode) {
        case INPUT:             return "in";
        case OUTPUT:            return "out";
        case INPUT_PULLUP:      return "in-pu";
        case INPUT_PULLDOWN:    return "in-pd";
        case INPUT_ANALOG:      return "analog";
        case OUTPUT_OPEN_DRAIN: return "out-od";
        case ALTERNATE:         return "af";
        default:                return "?";
    }
}
