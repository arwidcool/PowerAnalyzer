#pragma once
/*
 * Arduino-compatible TwoWire (I2C) for the WCH CH32H417, built directly on
 * the ch32h417_i2c SPL. Public API matches Arduino's Wire object
 * (begin/setClock/beginTransmission/write/endTransmission/requestFrom/
 * available/read/peek) so pre-made Arduino sensor/display libraries that
 * take a TwoWire& (or just use the global Wire) work unmodified.
 *
 * MASTER MODE ONLY. Arduino's I2C slave mode (Wire.begin(address),
 * onReceive()/onRequest() callbacks) is NOT implemented - it needs a full
 * interrupt-driven I2C event state machine (EVT1-EVT4 from
 * ch32h417_i2c.h), which is real additional scope beyond master-mode
 * "talk to a sensor/EEPROM/RTC chip" use, the overwhelmingly common case
 * for pre-made libraries. begin(address) is deliberately not provided, so
 * attempting to use it is a compile error rather than a silent no-op.
 *
 * Declare your own instance naming any of I2C1-I2C4 and any SDA/SCL pin
 * pair those pins support at the right alternate function (see
 * PeripheralPin.h). Example:
 *
 *   TwoWire Wire1(I2C2, {GPIOC, GPIO_Pin_1, GPIO_AF9},   // SDA
 *                        {GPIOC, GPIO_Pin_0, GPIO_AF9}); // SCL
 *   void setup() { Wire1.begin(); }
 */

#include <Stream.h>
#include <ch32h417.h>

#include "PeripheralPin.h"

#ifndef WIRE_BUFFER_LENGTH
#define WIRE_BUFFER_LENGTH 32
#endif

class TwoWire : public Stream {
public:
    TwoWire(I2C_TypeDef *instance, PeripheralPin sdaPin, PeripheralPin sclPin);

    void begin();
    void end();
    void setClock(uint32_t clockHz);

    void beginTransmission(uint8_t address);
    size_t write(uint8_t b) override;
    using Print::write;
    // Arduino's endTransmission() return codes:
    //   0 = success, 1 = data too long for buffer, 2 = NACK on address,
    //   3 = NACK on data, 4 = other error.
    uint8_t endTransmission(bool sendStop = true);

    uint8_t requestFrom(uint8_t address, uint8_t quantity, bool sendStop = true);

    int available() override;
    int read() override;
    int peek() override;
    void flush() override {}

private:
    I2C_TypeDef *instance_;
    PeripheralPin sdaPin_;
    PeripheralPin sclPin_;
    uint32_t clockHz_ = 100000;
    bool began_ = false;

    uint8_t txAddress_ = 0;
    uint8_t txBuffer_[WIRE_BUFFER_LENGTH];
    uint8_t txLength_ = 0;

    uint8_t rxBuffer_[WIRE_BUFFER_LENGTH];
    uint8_t rxLength_ = 0;
    uint8_t rxIndex_ = 0;
};
