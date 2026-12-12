#pragma once
/*
 * Shared helpers so HardwareSerial/Wire/SPI don't each reimplement "which
 * RCC bus (HB1 or HB2) is this peripheral instance on" and "which GPIO pin
 * needs which alternate-function setup". All facts here (bus assignment,
 * IRQn numbers, GPIO_PinAFConfig needing the AFIO clock too) are taken
 * directly from ch32h417_rcc.h, ch32h417.h's IRQn_Type, and the vendor's
 * own USART_Printf_Init() in framework-wch-noneos-sdk/Debug/ch32h417/debug.c
 * (which enables RCC_HB2Periph_AFIO alongside the GPIO port clock whenever
 * it calls GPIO_PinAFConfig - not just the port clock alone).
 */

#include <ch32h417.h>

#include "PeripheralPin.h"

namespace arduino_compat {

// Enables the RCC clock for the GPIO port itself (GPIOA..GPIOF) plus AFIO,
// then configures the pin for alternate-function push-pull use at the
// requested AF number. Safe to call more than once for the same port -
// RCC peripheral clock enables are idempotent.
void configureAlternateFunctionPin(const PeripheralPin &p,
                                    GPIOMode_TypeDef mode = GPIO_Mode_AF_PP,
                                    GPIOSpeed_TypeDef speed = GPIO_Speed_Very_High);

// Enables the RCC clock for a USART/SPI/I2C peripheral instance, on
// whichever bus (HB1 or HB2) it actually lives on.
void enableUsartClock(USART_TypeDef *instance);
void enableSpiClock(SPI_TypeDef *instance);
void enableI2CClock(I2C_TypeDef *instance);

// Interrupt vector numbers for a given peripheral instance, for
// NVIC_EnableIRQ()/NVIC_SetPriority().
IRQn_Type usartIRQn(USART_TypeDef *instance);
IRQn_Type spiIRQn(SPI_TypeDef *instance);
IRQn_Type i2cEventIRQn(I2C_TypeDef *instance);
IRQn_Type i2cErrorIRQn(I2C_TypeDef *instance);

} // namespace arduino_compat
