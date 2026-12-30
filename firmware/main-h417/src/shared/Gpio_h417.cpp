/*
 * Gpio_h417.cpp - the GPIO calls of system/Arduino_h417.h, in both images (V5F control, V3F display).
 *
 * Cross-core rule (DATA/DUAL_CORE.md "How this project uses the cores"): pinMode() and pinAlternate() read-modify-write
 * the shared RCC, GPIO CFGxR and AFIO registers. V3F makes every such call before it wakes V5F; after the wake only
 * V5F does. digitalWrite() is one BSHR/BCR write and safe from either core at any time.
 */
#if defined(CH32H417)

#include "pa_cold.h"
#include "shared/PinSet.h"
#include "system/Arduino_h417.h"

static_assert(GPIO_Mode_IPD == 0x28 && GPIO_Mode_IPU == 0x48, "PinSet::mode");

namespace {

uint16_t s_od[6];   /* per port: pins in OUTPUT_OPEN_DRAIN */

/* Port A is bit 2 of the clock register, B to F follow (RM RCC_HB2PCENR). */
static_assert(RCC_HB2Periph_GPIOB == RCC_HB2Periph_GPIOA << 1 && RCC_HB2Periph_GPIOC == RCC_HB2Periph_GPIOA << 2 &&
              RCC_HB2Periph_GPIOD == RCC_HB2Periph_GPIOA << 3 && RCC_HB2Periph_GPIOE == RCC_HB2Periph_GPIOA << 4 &&
              RCC_HB2Periph_GPIOF == RCC_HB2Periph_GPIOA << 5, "port clock bits");
uint32_t portClock(uint8_t pin) { return RCC_HB2Periph_GPIOA << ((pin >> 4) % 6u); }

void gpioInit(uint8_t pin, GPIOMode_TypeDef mode)
{
    RCC->HB2PCENR |= portClock(pin);
    PinSet::mode(*pinPort(pin), pin & 15u, mode, GPIO_Speed_Low);
}

}  // namespace

PA_COLD void pinAlternate(uint8_t pin, uint8_t af, GPIOMode_TypeDef mode, GPIOSpeed_TypeDef speed)
{
    RCC->HB2PCENR |= portClock(pin) | RCC_HB2Periph_AFIO;
    PinSet::alternate(*AFIO, (pin >> 4) % 6u, pin & 15u, af);
    PinSet::mode(*pinPort(pin), pin & 15u, mode, speed);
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

#if defined(Core_V5F)
PA_COLD   /* start checks and console only. V3F: its RAM, an update must not read flash there */
#endif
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

PA_COLD const char *pinModeName(uint8_t mode)
{
    static const char *const kName[] = {"input", "OUTPUT", "pull-up", "pull-down", "analog", "open-drain", "AF"};
    return mode < sizeof(kName) / sizeof(kName[0]) ? kName[mode] : "?";
}

#endif  /* CH32H417 */
