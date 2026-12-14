#pragma once
/*
 * Explicit pin+alternate-function descriptor used by the Arduino-compatible
 * HardwareSerial/Wire/SPI constructors to let you point a peripheral at
 * whichever GPIO pin your board actually wires it to.
 *
 * There is deliberately NO built-in "pin number -> AF" lookup table here.
 * The CH32H417 datasheet's AF assignment is per-pin (each of the 128 pins
 * lists its own AF0-AF15 function list), not a small fixed table like some
 * other chips - hand-transcribing all of it risks a silent wrong-AF
 * misconfiguration. Look up the AF number for your exact pin+peripheral in
 * datasheets/CH32H417DS0.md (search for e.g. "USART1_TX", "I2C1_SCL",
 * "SPI1_MOSI") and pass it in explicitly, e.g.:
 *
 *   PeripheralPin{GPIOA, GPIO_Pin_9, GPIO_AF7}   // PA9 = USART1_TX (AF7)
 */

#include <ch32h417.h>

struct PeripheralPin {
    GPIO_TypeDef *port;
    uint16_t pin;  // one of GPIO_Pin_0 .. GPIO_Pin_15
    uint8_t af;    // one of GPIO_AF0 .. GPIO_AF15
};
