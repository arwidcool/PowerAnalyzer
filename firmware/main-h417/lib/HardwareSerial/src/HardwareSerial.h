#pragma once
/*
 * Arduino-compatible HardwareSerial for the WCH CH32H417, built directly on
 * the ch32h417_usart SPL. Public API (begin/end/available/read/peek/write/
 * print/println/flush, and the bool conversion) matches Arduino's
 * HardwareSerial so pre-made Arduino libraries that take a HardwareSerial&
 * (or call methods on a Serial-like object) work unmodified.
 *
 * Unlike a real Arduino board, this MCU has no fixed hardware Serial/
 * Serial1/... - you declare your own instance naming any of USART1-USART8
 * and any TX/RX pin pair that pin supports at the right alternate function
 * (see PeripheralPin.h for how to look that up). Example:
 *
 *   HardwareSerial Serial1(USART1, {GPIOA, GPIO_Pin_9, GPIO_AF7},
 *                                   {GPIOA, GPIO_Pin_10, GPIO_AF7});
 *   void setup() { Serial1.begin(115200); }
 *
 * RX is interrupt-driven into a ring buffer (default 64 bytes, matching
 * Arduino's SERIAL_RX_BUFFER_SIZE) so available()/read() are non-blocking,
 * exactly like a real Arduino Serial object. TX is a blocking busy-wait on
 * USART_FLAG_TXE per byte - simple and matches Arduino's own AVR
 * HardwareSerial::write() blocking behavior when the TX buffer is full.
 */

#include <Stream.h>
#include <ch32h417.h>

#include "PeripheralPin.h"

#ifndef SERIAL_RX_BUFFER_SIZE
#define SERIAL_RX_BUFFER_SIZE 64
#endif

// Data bits / parity / stop bits presets, named like Arduino's SERIAL_xxx
// macros. The numeric values are internal to this library (nothing outside
// it depends on their bit layout) - only the symbol names need to match for
// code written against a real Arduino to compile.
#define SERIAL_5N1 0
#define SERIAL_6N1 1
#define SERIAL_7N1 2
#define SERIAL_8N1 3
#define SERIAL_5N2 4
#define SERIAL_6N2 5
#define SERIAL_7N2 6
#define SERIAL_8N2 7
#define SERIAL_5E1 8
#define SERIAL_6E1 9
#define SERIAL_7E1 10
#define SERIAL_8E1 11
#define SERIAL_5O1 12
#define SERIAL_6O1 13
#define SERIAL_7O1 14
#define SERIAL_8O1 15
#define SERIAL_9N1 16

class HardwareSerial : public Stream {
public:
    HardwareSerial(USART_TypeDef *instance, PeripheralPin txPin, PeripheralPin rxPin);

    void begin(unsigned long baud, uint16_t config = SERIAL_8N1);
    void end();

    int available() override;
    int read() override;
    int peek() override;
    void flush() override;
    size_t write(uint8_t b) override;
    using Print::write;

    // Arduino idiom `if (Serial) { ... }` - true once begin() has run.
    // (This chip has no USB-CDC "is a terminal actually attached?" concept
    // for a plain UART, so unlike Arduino Leonardo/Due USB-serial, this
    // just reflects whether begin() was called, same as AVR HardwareSerial.)
    explicit operator bool() { return began_; }

    // Called from the extern "C" USARTx_IRQHandler for this instance. Not
    // part of the Arduino API surface - public only so the free-function
    // IRQ handler in HardwareSerial.cpp can reach it.
    void handleIRQ();

private:
    USART_TypeDef *instance_;
    PeripheralPin txPin_;
    PeripheralPin rxPin_;
    bool began_ = false;

    volatile uint8_t rxBuffer_[SERIAL_RX_BUFFER_SIZE];
    volatile uint16_t rxHead_ = 0;
    volatile uint16_t rxTail_ = 0;
};
