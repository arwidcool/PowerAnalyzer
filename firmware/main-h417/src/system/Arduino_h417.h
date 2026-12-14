/*
 * Arduino_h417.h - the Arduino-core calls this project's modules use, on the WCH noneos SDK (CH32H417, both cores).
 *
 * Same names and meanings as the Water Meter's Arduino_wch.h (CH32X035) and stm32duino: pin names,
 * pinMode/digitalWrite/digitalRead, millis/micros/delay, and main() calling setup()/loop(). Only what this
 * project uses, not a port of the Arduino core.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include <ch32h417.h>
#undef FAIL   /* ch32h417_usbpd.h's return code - it would rewrite Ladder::FAIL */

/* A pin is port * 16 + bit. The H417 has 16-pin ports A to F. */
enum PinName : uint8_t {
    PA0 = 0x00, PA1, PA2, PA3, PA4, PA5, PA6, PA7, PA8, PA9, PA10, PA11, PA12, PA13, PA14, PA15,
    PB0 = 0x10, PB1, PB2, PB3, PB4, PB5, PB6, PB7, PB8, PB9, PB10, PB11, PB12, PB13, PB14, PB15,
    PC0 = 0x20, PC1, PC2, PC3, PC4, PC5, PC6, PC7, PC8, PC9, PC10, PC11, PC12, PC13, PC14, PC15,
    PD0 = 0x30, PD1, PD2, PD3, PD4, PD5, PD6, PD7, PD8, PD9, PD10, PD11, PD12, PD13, PD14, PD15,
    PE0 = 0x40, PE1, PE2, PE3, PE4, PE5, PE6, PE7, PE8, PE9, PE10, PE11, PE12, PE13, PE14, PE15,
    PF0 = 0x50, PF1, PF2, PF3, PF4, PF5, PF6, PF7, PF8, PF9, PF10, PF11, PF12, PF13, PF14, PF15,
    NC = 0xFF
};

/* stm32duino's values. ALTERNATE is readback only (a peripheral owns the pin). */
#define INPUT              0x0
#define OUTPUT             0x1
#define INPUT_PULLUP       0x2
#define INPUT_PULLDOWN     0x3
#define INPUT_ANALOG       0x4
#define OUTPUT_OPEN_DRAIN  0x5
#define ALTERNATE          0x6

#define LOW   0x0
#define HIGH  0x1

void pinMode(uint8_t pin, uint8_t mode);
void digitalWrite(uint8_t pin, uint8_t val);
int  digitalRead(uint8_t pin);

uint32_t millis();
uint32_t tickPolled();   /* ticks millis() had to count itself: rising fast = tick interrupt not taken */
uint32_t micros();
/* No delay(): the MAIN RULE (AGENTS.md) forbids waiting. Use a deadline checked in task(). */

/* Not Arduino - what a verify() needs: the mode read back from the port registers, and its name. */
uint8_t       pinModeRead(uint8_t pin);
const char   *pinModeName(uint8_t mode);
GPIO_TypeDef *pinPort(uint8_t pin);
/** Hands a pin to a peripheral: AF number and GPIO mode (GPIO_Mode_AF_PP, or GPIO_Mode_IN_FLOATING for an input). */
void          pinAlternate(uint8_t pin, uint8_t af, GPIOMode_TypeDef mode, GPIOSpeed_TypeDef speed);
uint16_t      pinMask(uint8_t pin);

/* The sketch, in src/v5f/main.cpp - called by the V5F main(), as on stm32duino. V3F has its own main(). */
void setup();
void loop();
