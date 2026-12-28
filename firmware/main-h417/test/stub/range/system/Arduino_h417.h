/* PC stand-in for system/Arduino_h417.h: the clock, and registers nobody reads (test/rangeunit.h) */
#pragma once
#include <stddef.h>
#include <stdint.h>
uint32_t millis();
uint32_t micros();
#define HIGH 1
#define LOW 0
#define INPUT 0
inline void __disable_irq() {}
struct ExtiStub { uint32_t INTFR, RTENR, FTENR, INTENR; };
extern ExtiStub g_exti;
#define EXTI (&g_exti)
int  digitalRead(uint32_t pin);
inline void digitalWrite(uint32_t, int) {}
inline void pinMode(uint32_t, int) {}
inline int  pinModeRead(uint32_t) { return INPUT; }
inline void RCC_HB2PeriphClockCmd(uint32_t, int) {}
inline void GPIO_EXTILineConfig(uint8_t, uint8_t) {}
inline void NVIC_EnableIRQ(int) {}
enum { PF2 = 0x52, PC6 = 0x26 };
enum { RCC_HB2Periph_AFIO = 1, ENABLE = 1, EXTI7_0_IRQn = 1 };
