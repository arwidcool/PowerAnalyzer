#pragma once
/*
 * Arduino-compatible SPIClass for the WCH CH32H417, built directly on the
 * ch32h417_spi SPL. Public API (SPISettings, beginTransaction/
 * endTransaction, transfer/transfer16, and the legacy setBitOrder/
 * setDataMode/setClockDivider calls some older libraries still make
 * directly) matches Arduino's SPI library.
 *
 * Like real Arduino cores, this class does NOT drive a chip-select pin -
 * ref/EXAM/SPI/2Lines_FullDuplex's own master-mode example uses
 * SPI_NSS_Soft (software-managed NSS) for exactly this reason. Toggle your
 * own CS pin with digitalWrite-equivalent GPIO_WriteBit() calls around
 * transfer() calls, same as you would on a real Arduino.
 *
 * Declare your own instance naming any of SPI1-SPI4 and any SCK/MOSI/MISO
 * pin triple those pins support at the right alternate function (see
 * PeripheralPin.h). Example:
 *
 *   SPIClass SPI1(SPI2, {GPIOB, GPIO_Pin_13, GPIO_AF5},   // SCK
 *                        {GPIOC, GPIO_Pin_1, GPIO_AF5},   // MOSI
 *                        {GPIOC, GPIO_Pin_2, GPIO_AF5});  // MISO
 *   void setup() { SPI1.begin(); }
 */

#include <ch32h417.h>
#include <cstddef>

#include "PeripheralPin.h"

#define SPI_MODE0 0 // CPOL=0, CPHA=0
#define SPI_MODE1 1 // CPOL=0, CPHA=1
#define SPI_MODE2 2 // CPOL=1, CPHA=0
#define SPI_MODE3 3 // CPOL=1, CPHA=1

#define MSBFIRST 1
#define LSBFIRST 0

class SPISettings {
public:
    SPISettings() : clockHz_(4000000), bitOrder_(MSBFIRST), dataMode_(SPI_MODE0) {}
    SPISettings(uint32_t clockHz, uint8_t bitOrder, uint8_t dataMode)
        : clockHz_(clockHz), bitOrder_(bitOrder), dataMode_(dataMode) {}

private:
    uint32_t clockHz_;
    uint8_t bitOrder_;
    uint8_t dataMode_;
    friend class SPIClass;
};

class SPIClass {
public:
    SPIClass(SPI_TypeDef *instance, PeripheralPin sckPin, PeripheralPin mosiPin, PeripheralPin misoPin);

    void begin();
    void end();

    void beginTransaction(SPISettings settings);
    void endTransaction();

    uint8_t transfer(uint8_t data);
    uint16_t transfer16(uint16_t data);
    void transfer(void *buffer, size_t count); // in-place, like Arduino's bulk transfer() overload

    // Legacy pre-1.0 Arduino SPI API, still called directly by some
    // libraries instead of SPISettings/beginTransaction.
    void setBitOrder(uint8_t bitOrder);
    void setDataMode(uint8_t dataMode);
    void setClockDivider(uint8_t divider); // one of 2,4,8,16,32,64,128,256

    // Arduino API compatibility stub - this library has no interrupt-driven
    // transfer mode to guard against, so there is nothing for this to do.
    void usingInterrupt(int interruptNumber) { (void)interruptNumber; }

private:
    void applySettings(const SPISettings &settings);
    uint16_t computePrescaler(uint32_t desiredHz);

    SPI_TypeDef *instance_;
    PeripheralPin sckPin_;
    PeripheralPin mosiPin_;
    PeripheralPin misoPin_;
    bool began_ = false;
    // Tracks the last-applied settings so the legacy setBitOrder()/
    // setDataMode()/setClockDivider() calls (which each touch only one
    // field, unlike beginTransaction(SPISettings)) don't reset the other
    // two back to defaults.
    SPISettings current_;
};
