#include "SPI.h"

#include <PeripheralClock.h>

SPIClass::SPIClass(SPI_TypeDef *instance, PeripheralPin sckPin, PeripheralPin mosiPin, PeripheralPin misoPin)
    : instance_(instance), sckPin_(sckPin), mosiPin_(mosiPin), misoPin_(misoPin) {}

void SPIClass::begin() {
    arduino_compat::enableSpiClock(instance_);

    // SCK/MOSI drive the bus (AF push-pull); MISO is an input (floating) -
    // matches ref/EXAM/SPI/2Lines_FullDuplex's master-mode SPI_FullDuplex_Init().
    arduino_compat::configureAlternateFunctionPin(sckPin_, GPIO_Mode_AF_PP);
    arduino_compat::configureAlternateFunctionPin(mosiPin_, GPIO_Mode_AF_PP);
    arduino_compat::configureAlternateFunctionPin(misoPin_, GPIO_Mode_IN_FLOATING);

    began_ = true;
    beginTransaction(SPISettings()); // sensible default: 4MHz, MSBFIRST, MODE0
    endTransaction();                // beginTransaction() enables the peripheral; leave it configured but idle until a real transaction
}

void SPIClass::end() {
    SPI_Cmd(instance_, DISABLE);
    began_ = false;
}

uint16_t SPIClass::computePrescaler(uint32_t desiredHz) {
    RCC_ClocksTypeDef clocks;
    RCC_GetClocksFreq(&clocks);
    uint32_t busHz = clocks.HCLK_Frequency;

    // SPI_BaudRatePrescaler_ModeN divides the bus clock by 2<<N. Pick the
    // smallest prescaler whose resulting SCK does not exceed desiredHz,
    // matching Arduino SPISettings' "maximum speed" semantics.
    static const uint16_t modes[8] = {
        SPI_BaudRatePrescaler_Mode0, SPI_BaudRatePrescaler_Mode1,
        SPI_BaudRatePrescaler_Mode2, SPI_BaudRatePrescaler_Mode3,
        SPI_BaudRatePrescaler_Mode4, SPI_BaudRatePrescaler_Mode5,
        SPI_BaudRatePrescaler_Mode6, SPI_BaudRatePrescaler_Mode7,
    };
    for (uint8_t i = 0; i < 8; ++i) {
        uint32_t divider = 2u << i;
        if (busHz / divider <= desiredHz) return modes[i];
    }
    return SPI_BaudRatePrescaler_Mode7; // slowest available, if desiredHz is below what the bus can reach
}

void SPIClass::applySettings(const SPISettings &settings) {
    SPI_InitTypeDef init = {0};
    init.SPI_Direction = SPI_Direction_2Lines_FullDuplex;
    init.SPI_Mode = SPI_Mode_Master;
    init.SPI_DataSize = SPI_DataSize_8b;
    init.SPI_CPOL = (settings.dataMode_ == SPI_MODE2 || settings.dataMode_ == SPI_MODE3) ? SPI_CPOL_High : SPI_CPOL_Low;
    init.SPI_CPHA = (settings.dataMode_ == SPI_MODE1 || settings.dataMode_ == SPI_MODE3) ? SPI_CPHA_2Edge : SPI_CPHA_1Edge;
    init.SPI_NSS = SPI_NSS_Soft;
    init.SPI_BaudRatePrescaler = computePrescaler(settings.clockHz_);
    init.SPI_FirstBit = (settings.bitOrder_ == LSBFIRST) ? SPI_FirstBit_LSB : SPI_FirstBit_MSB;
    init.SPI_CRCPolynomial = 7;
    SPI_Init(instance_, &init);

    // Software NSS management: force the internal NSS signal high so the
    // peripheral doesn't see itself as selected/idle-faulted in master mode.
    SPI_NSSInternalSoftwareConfig(instance_, SPI_NSSInternalSoft_Set);

    current_ = settings;
}

void SPIClass::beginTransaction(SPISettings settings) {
    applySettings(settings);
    SPI_Cmd(instance_, ENABLE);
}

void SPIClass::endTransaction() {
    // Left enabled: this SPL's SPI peripheral has no meaningful per-
    // transaction disable/enable cost, and Arduino's endTransaction() only
    // needs to release any interrupt lock this port took (none here, see
    // usingInterrupt()). Matches leaving the bus configured and idle
    // between transfers, ready for the next beginTransaction()/transfer().
}

uint8_t SPIClass::transfer(uint8_t data) {
    while (SPI_I2S_GetFlagStatus(instance_, SPI_I2S_FLAG_TXE) == RESET) {
    }
    SPI_I2S_SendData(instance_, data);
    while (SPI_I2S_GetFlagStatus(instance_, SPI_I2S_FLAG_RXNE) == RESET) {
    }
    return static_cast<uint8_t>(SPI_I2S_ReceiveData(instance_));
}

uint16_t SPIClass::transfer16(uint16_t data) {
    // Matches Arduino's own transfer16(): two 8-bit transfers over this
    // peripheral, byte order depending on the currently configured bit
    // order. (SPI_FirstBit only reorders the bits *within* each byte on the
    // wire; it doesn't decide which byte of a 16-bit value goes first.)
    uint8_t hi = static_cast<uint8_t>(data >> 8);
    uint8_t lo = static_cast<uint8_t>(data & 0xFF);
    uint16_t result;
    if (current_.bitOrder_ == LSBFIRST) {
        uint8_t rLo = transfer(lo);
        uint8_t rHi = transfer(hi);
        result = static_cast<uint16_t>((rHi << 8) | rLo);
    } else {
        uint8_t rHi = transfer(hi);
        uint8_t rLo = transfer(lo);
        result = static_cast<uint16_t>((rHi << 8) | rLo);
    }
    return result;
}

void SPIClass::transfer(void *buffer, size_t count) {
    uint8_t *buf = static_cast<uint8_t *>(buffer);
    for (size_t i = 0; i < count; ++i) {
        buf[i] = transfer(buf[i]);
    }
}

void SPIClass::setBitOrder(uint8_t bitOrder) {
    current_.bitOrder_ = bitOrder;
    if (began_) applySettings(current_);
}

void SPIClass::setDataMode(uint8_t dataMode) {
    current_.dataMode_ = dataMode;
    if (began_) applySettings(current_);
}

void SPIClass::setClockDivider(uint8_t divider) {
    RCC_ClocksTypeDef clocks;
    RCC_GetClocksFreq(&clocks);
    current_.clockHz_ = clocks.HCLK_Frequency / (divider == 0 ? 1 : divider);
    if (began_) applySettings(current_);
}
