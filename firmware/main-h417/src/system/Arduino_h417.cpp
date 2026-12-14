/*
 * Arduino_h417.cpp - main(), the 1 ms tick and the GPIO calls, for the V3F core. See Arduino_h417.h.
 *
 * Guarded on CH32H417 + Core_V3F so the V5F image never builds it.
 */
#if defined(CH32H417) && defined(Core_V3F)

#include "system/Arduino_h417.h"

#include "board/Vio.h"
#include "board_config.h"

namespace {

volatile uint32_t s_ms;
volatile uint32_t s_ms_polled;            /* ticks counted by millis() because the interrupt was not taken */
uint32_t          s_tick_per_us;          /* HCLK / 1 MHz, set once by tickInit() */
uint16_t          s_od[6];                /* per port: pins in OUTPUT_OPEN_DRAIN */

/* STK_CTLR_0 (RM 4.6.1.1): EN, IE, HCLK source, auto reload. Counts up to CMP, then 0. */
constexpr uint32_t kStkCtlr = (1u << 0) | (1u << 1) | (1u << 2) | (1u << 3);

void tickInit()
{
    s_tick_per_us   = SystemCoreClock / 1000000u;
    SysTick0->CTLR  = 0u;
    SysTick0->ISR  &= ~1u;
    SysTick0->CNT   = 0u;
    SysTick0->CMP   = SystemCoreClock / CFG_TICK_HZ - 1u;
    SysTick0->CTLR  = kStkCtlr;
    NVIC_EnableIRQ(SysTick0_IRQn);
}

void gpioInit(uint8_t pin, GPIOMode_TypeDef mode)
{
    static const uint32_t kClk[6] = {RCC_HB2Periph_GPIOA, RCC_HB2Periph_GPIOB, RCC_HB2Periph_GPIOC,
                                     RCC_HB2Periph_GPIOD, RCC_HB2Periph_GPIOE, RCC_HB2Periph_GPIOF};
    RCC_HB2PeriphClockCmd(kClk[(pin >> 4) % 6u], ENABLE);
    GPIO_InitTypeDef g = {};
    g.GPIO_Pin   = pinMask(pin);
    g.GPIO_Mode  = mode;
    g.GPIO_Speed = GPIO_Speed_Low;
    GPIO_Init(pinPort(pin), &g);
}

}  // namespace

extern "C" void SysTick0_Handler(void) __attribute__((interrupt("WCH-Interrupt-fast")));
extern "C" void SysTick0_Handler(void)
{
    if (SysTick0->ISR & 1u) {   /* millis() may have counted this tick already */
        SysTick0->ISR &= ~1u;
        s_ms++;
    }
}

extern "C" void __libc_init_array(void);

/* The V3F startup jumps here with the clock untouched. SystemInit() brings up HSE + PLL for both cores. */
int main(void)
{
    /* C++ global constructors (DebugSerial and the rest). WCH's startup is C-only and never calls this:
     * without it every global object is zero, so the console wrote to a null USART. */
    __libc_init_array();

    SystemInit();
    SystemAndCoreClockUpdate();
    Vio::begin();          /* I/O LDO off before any pin is configured (board/Vio.h) */
    tickInit();
    setup();
    for (;;) {
        loop();
    }
}

/* Counts a tick the interrupt has not taken yet, so deadlines and the console never depend on the interrupt.
 * Interrupts off around the check so the handler cannot count the same tick. */
uint32_t millis()
{
    if (SysTick0->ISR & 1u) {
        uint32_t gie;
        __asm volatile("csrr %0, 0x800" : "=r"(gie));
        __disable_irq();
        if (SysTick0->ISR & 1u) {
            SysTick0->ISR &= ~1u;
            s_ms++;
            s_ms_polled++;
        }
        __asm volatile("csrw 0x800, %0" : : "r"(gie));
    }
    return s_ms;
}

uint32_t tickPolled() { return s_ms_polled; }

/* One consistent read, no retry loop: interrupts off, and a tick that wrapped the counter but is not
 * counted yet is added here (the counter is then re-read past the wrap). */
uint32_t micros()
{
    uint32_t gie;
    __asm volatile("csrr %0, 0x800" : "=r"(gie));
    __disable_irq();
    uint32_t ms  = s_ms;
    uint32_t cnt = SysTick0->CNT;
    if (SysTick0->ISR & 1u) {
        ms++;
        cnt = SysTick0->CNT;
    }
    __asm volatile("csrw 0x800, %0" : : "r"(gie));
    return ms * 1000u + cnt / s_tick_per_us;
}

void pinAlternate(uint8_t pin, uint8_t af, GPIOMode_TypeDef mode, GPIOSpeed_TypeDef speed)
{
    static const uint32_t kClk[6] = {RCC_HB2Periph_GPIOA, RCC_HB2Periph_GPIOB, RCC_HB2Periph_GPIOC,
                                     RCC_HB2Periph_GPIOD, RCC_HB2Periph_GPIOE, RCC_HB2Periph_GPIOF};
    RCC_HB2PeriphClockCmd(kClk[(pin >> 4) % 6u] | RCC_HB2Periph_AFIO, ENABLE);
    GPIO_PinAFConfig(pinPort(pin), (uint8_t)(pin & 15u), af);
    GPIO_InitTypeDef g = {};
    g.GPIO_Pin   = pinMask(pin);
    g.GPIO_Mode  = mode;
    g.GPIO_Speed = speed;
    GPIO_Init(pinPort(pin), &g);
}

GPIO_TypeDef *pinPort(uint8_t pin)
{
    static GPIO_TypeDef *const kPort[6] = {GPIOA, GPIOB, GPIOC, GPIOD, GPIOE, GPIOF};
    return kPort[(pin >> 4) % 6u];
}

uint16_t pinMask(uint8_t pin) { return (uint16_t)(1u << (pin & 15u)); }

void pinMode(uint8_t pin, uint8_t mode)
{
    uint16_t &od = s_od[(pin >> 4) % 6u];
    od = (uint16_t)(od & ~pinMask(pin));
    switch (mode) {
        case OUTPUT:            gpioInit(pin, GPIO_Mode_Out_PP);      break;
        case INPUT_PULLUP:      gpioInit(pin, GPIO_Mode_IPU);         break;
        case INPUT_PULLDOWN:    gpioInit(pin, GPIO_Mode_IPD);         break;
        case INPUT_ANALOG:      gpioInit(pin, GPIO_Mode_AIN);         break;
        case OUTPUT_OPEN_DRAIN: od = (uint16_t)(od | pinMask(pin));   /* real open drain on this part */
                                GPIO_SetBits(pinPort(pin), pinMask(pin));
                                gpioInit(pin, GPIO_Mode_Out_OD);      break;
        default:                gpioInit(pin, GPIO_Mode_IN_FLOATING); break;
    }
}

void digitalWrite(uint8_t pin, uint8_t val)
{
    GPIO_WriteBit(pinPort(pin), pinMask(pin), val == LOW ? Bit_RESET : Bit_SET);
}

int digitalRead(uint8_t pin) { return GPIO_ReadInputDataBit(pinPort(pin), pinMask(pin)) ? HIGH : LOW; }

uint8_t pinModeRead(uint8_t pin)
{
    GPIO_TypeDef  *p   = pinPort(pin);
    const uint8_t  bit = pin & 15u;
    const uint32_t cfg = (bit < 8u) ? p->CFGLR : p->CFGHR;
    const uint32_t nib = (cfg >> ((bit & 7u) * 4u)) & 0xFu;
    if ((nib & 3u) != 0u) {                                  /* MODE != 0: an output */
        if (nib & 8u) return ALTERNATE;
        return (nib & 4u) ? OUTPUT_OPEN_DRAIN : OUTPUT;
    }
    switch (nib >> 2) {
        case 0u:  return INPUT_ANALOG;
        case 1u:  return INPUT;
        default:  return (p->OUTDR & pinMask(pin)) ? INPUT_PULLUP : INPUT_PULLDOWN;
    }
}

const char *pinModeName(uint8_t mode)
{
    static const char *const kName[] = {"input", "OUTPUT", "pull-up", "pull-down", "analog", "open-drain", "AF"};
    return mode < sizeof(kName) / sizeof(kName[0]) ? kName[mode] : "?";
}

#endif  /* CH32H417 && Core_V3F */
