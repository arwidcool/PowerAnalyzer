/*
 * Arduino_v203.h - the Arduino-core calls this project's modules use, on the WCH noneos SDK (CH32V203).
 *
 * Same names and meanings as main-h417's Arduino_h417.h: pin names, pinMode/digitalWrite/digitalRead,
 * millis/micros, and main() calling setup()/loop(). Only what this project uses.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include <ch32v20x.h>
#undef FAIL

/* A pin is port * 16 + bit. The V203C8 (LQFP-48) has ports A, B, C13-15 and D0-1. */
enum PinName : uint8_t {
    PA0 = 0x00, PA1, PA2, PA3, PA4, PA5, PA6, PA7, PA8, PA9, PA10, PA11, PA12, PA13, PA14, PA15,
    PB0 = 0x10, PB1, PB2, PB3, PB4, PB5, PB6, PB7, PB8, PB9, PB10, PB11, PB12, PB13, PB14, PB15,
    PC13 = 0x2D, PC14, PC15,
    PD0 = 0x30, PD1,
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

/** Set the level first, then the mode: an output comes up at its level, with no glitch. */
void pinMode(uint8_t pin, uint8_t mode);
void digitalWrite(uint8_t pin, uint8_t val);
int  digitalRead(uint8_t pin);

uint32_t millis();
uint32_t tickPolled();   /* ticks millis() had to count itself: rising fast = tick interrupt not taken */
uint32_t micros();
/* No delay(): the MAIN RULE (AGENTS.md) forbids waiting. Use a deadline checked in task(). */

/** The tick follows HCLK: board/Clock calls this the moment it switches SYSCLK. */
void tickRetune(uint32_t hclk_hz);

/** Called once per 1 ms tick, with interrupts off, from the tick interrupt or from millis(). Keep it short. */
void tickHook(void (*fn)(uint32_t ms));

/* Not Arduino - what a verify() needs: the mode read back from the port registers, and its name. */
uint8_t       pinModeRead(uint8_t pin);
const char   *pinModeName(uint8_t mode);
GPIO_TypeDef *pinPort(uint8_t pin);
uint16_t      pinMask(uint8_t pin);
/** Hands a pin to a peripheral: push-pull alternate output, or a floating input for a peripheral input. */
void          pinAlternate(uint8_t pin, bool output);

/* The sketch, in src/panel/main.cpp - called by main(), as on stm32duino. */
void setup();
void loop();
