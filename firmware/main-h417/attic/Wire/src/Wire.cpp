#include "Wire.h"

#include <PeripheralClock.h>

namespace {

// Vendor examples (ref/EXAM/I2C/I2C_EEPROM) wait on these events with a bare
// `while (!I2C_CheckEvent(...));` - an unresponsive/missing device (NACK,
// or a stuck bus) would hang forever. Arduino's Wire instead returns an
// error code from endTransmission()/requestFrom(), so every wait here is
// bounded and reports failure instead of hanging the core.
constexpr uint32_t kWaitIterations = 100000;

bool waitEvent(I2C_TypeDef *instance, uint32_t event) {
    for (uint32_t i = 0; i < kWaitIterations; ++i) {
        if (I2C_CheckEvent(instance, event) == SUCCESS) return true;
    }
    return false;
}

bool waitFlag(I2C_TypeDef *instance, uint32_t flag, FlagStatus want) {
    for (uint32_t i = 0; i < kWaitIterations; ++i) {
        if (I2C_GetFlagStatus(instance, flag) == want) return true;
    }
    return false;
}

} // namespace

TwoWire::TwoWire(I2C_TypeDef *instance, PeripheralPin sdaPin, PeripheralPin sclPin)
    : instance_(instance), sdaPin_(sdaPin), sclPin_(sclPin) {}

void TwoWire::begin() {
    arduino_compat::enableI2CClock(instance_);

    // I2C pins are always open-drain (the bus is wired-AND with external
    // pull-ups) - matches ref/EXAM/I2C/I2C_EEPROM's IIC_Init() (GPIO_Mode_AF_OD
    // on both SDA and SCL).
    arduino_compat::configureAlternateFunctionPin(sdaPin_, GPIO_Mode_AF_OD);
    arduino_compat::configureAlternateFunctionPin(sclPin_, GPIO_Mode_AF_OD);

    I2C_InitTypeDef init = {0};
    init.I2C_ClockSpeed = clockHz_;
    init.I2C_Mode = I2C_Mode_I2C;
    init.I2C_DutyCycle = I2C_DutyCycle_2;
    init.I2C_OwnAddress1 = 0;
    init.I2C_Ack = I2C_Ack_Enable;
    init.I2C_AcknowledgedAddress = I2C_AcknowledgedAddress_7bit;
    I2C_Init(instance_, &init);

    I2C_Cmd(instance_, ENABLE);
    began_ = true;
}

void TwoWire::end() {
    I2C_Cmd(instance_, DISABLE);
    began_ = false;
}

void TwoWire::setClock(uint32_t clockHz) {
    clockHz_ = clockHz;
    if (began_) begin(); // re-init with the new speed, same as Arduino cores that re-configure on setClock()
}

void TwoWire::beginTransmission(uint8_t address) {
    txAddress_ = address;
    txLength_ = 0;
}

size_t TwoWire::write(uint8_t b) {
    if (txLength_ >= WIRE_BUFFER_LENGTH) return 0;
    txBuffer_[txLength_++] = b;
    return 1;
}

uint8_t TwoWire::endTransmission(bool sendStop) {
    if (txLength_ > WIRE_BUFFER_LENGTH) return 1; // data too long

    while (I2C_GetFlagStatus(instance_, I2C_FLAG_BUSY) != RESET) {
    }
    I2C_GenerateSTART(instance_, ENABLE);
    if (!waitEvent(instance_, I2C_EVENT_MASTER_MODE_SELECT)) return 4;

    I2C_Send7bitAddress(instance_, txAddress_, I2C_Direction_Transmitter);
    if (!waitEvent(instance_, I2C_EVENT_MASTER_TRANSMITTER_MODE_SELECTED)) return 2; // NACK on address

    for (uint8_t i = 0; i < txLength_; ++i) {
        I2C_SendData(instance_, txBuffer_[i]);
        if (!waitEvent(instance_, I2C_EVENT_MASTER_BYTE_TRANSMITTED)) return 3; // NACK on data
    }

    if (sendStop) {
        I2C_GenerateSTOP(instance_, ENABLE);
    }
    txLength_ = 0;
    return 0;
}

uint8_t TwoWire::requestFrom(uint8_t address, uint8_t quantity, bool sendStop) {
    if (quantity == 0) return 0;
    if (quantity > WIRE_BUFFER_LENGTH) quantity = WIRE_BUFFER_LENGTH;

    while (I2C_GetFlagStatus(instance_, I2C_FLAG_BUSY) != RESET) {
    }
    I2C_AcknowledgeConfig(instance_, ENABLE);
    I2C_GenerateSTART(instance_, ENABLE);
    if (!waitEvent(instance_, I2C_EVENT_MASTER_MODE_SELECT)) return 0;

    I2C_Send7bitAddress(instance_, address, I2C_Direction_Receiver);
    if (!waitEvent(instance_, I2C_EVENT_MASTER_RECEIVER_MODE_SELECTED)) return 0;

    uint8_t received = 0;
    for (uint8_t i = 0; i < quantity; ++i) {
        bool isLast = (i == quantity - 1);
        if (isLast) {
            // Standard I2C master burst-read tail: NACK the final byte and
            // issue STOP (if requested) before actually reading it, so the
            // slave sees the NACK/STOP in time and releases the bus.
            I2C_AcknowledgeConfig(instance_, DISABLE);
            if (sendStop) I2C_GenerateSTOP(instance_, ENABLE);
        }
        if (!waitFlag(instance_, I2C_FLAG_RXNE, SET)) break;
        rxBuffer_[received++] = I2C_ReceiveData(instance_);
    }

    I2C_AcknowledgeConfig(instance_, ENABLE); // restore default ack state for the next transaction
    rxLength_ = received;
    rxIndex_ = 0;
    return received;
}

int TwoWire::available() { return rxLength_ - rxIndex_; }

int TwoWire::read() {
    if (rxIndex_ >= rxLength_) return -1;
    return rxBuffer_[rxIndex_++];
}

int TwoWire::peek() {
    if (rxIndex_ >= rxLength_) return -1;
    return rxBuffer_[rxIndex_];
}
