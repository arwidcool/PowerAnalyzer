#include "HardwareSerial.h"

#include <PeripheralClock.h>

namespace {

struct ConfigBits {
    uint16_t wordLength;
    uint16_t parity;
    uint16_t stopBits;
};

// Parity, when enabled, occupies the top bit of USART_WordLength on this
// SPL (matches STM32-style USART) - e.g. "8E1" = 8 data bits + 1 parity bit
// = USART_WordLength_9b with USART_Parity_Even, not USART_WordLength_8b.
// Verified against ref/EXAM/USART/USART_Interrupt's USARTx_CFG() for the
// plain 8N1 case (WordLength_8b/Parity_No/StopBits_1).
ConfigBits decodeConfig(uint16_t config) {
    switch (config) {
        case SERIAL_5N1: return {USART_WordLength_5b, USART_Parity_No, USART_StopBits_1};
        case SERIAL_6N1: return {USART_WordLength_6b, USART_Parity_No, USART_StopBits_1};
        case SERIAL_7N1: return {USART_WordLength_7b, USART_Parity_No, USART_StopBits_1};
        case SERIAL_8N1: return {USART_WordLength_8b, USART_Parity_No, USART_StopBits_1};
        case SERIAL_5N2: return {USART_WordLength_5b, USART_Parity_No, USART_StopBits_2};
        case SERIAL_6N2: return {USART_WordLength_6b, USART_Parity_No, USART_StopBits_2};
        case SERIAL_7N2: return {USART_WordLength_7b, USART_Parity_No, USART_StopBits_2};
        case SERIAL_8N2: return {USART_WordLength_8b, USART_Parity_No, USART_StopBits_2};
        case SERIAL_5E1: return {USART_WordLength_6b, USART_Parity_Even, USART_StopBits_1};
        case SERIAL_6E1: return {USART_WordLength_7b, USART_Parity_Even, USART_StopBits_1};
        case SERIAL_7E1: return {USART_WordLength_8b, USART_Parity_Even, USART_StopBits_1};
        case SERIAL_8E1: return {USART_WordLength_9b, USART_Parity_Even, USART_StopBits_1};
        case SERIAL_5O1: return {USART_WordLength_6b, USART_Parity_Odd, USART_StopBits_1};
        case SERIAL_6O1: return {USART_WordLength_7b, USART_Parity_Odd, USART_StopBits_1};
        case SERIAL_7O1: return {USART_WordLength_8b, USART_Parity_Odd, USART_StopBits_1};
        case SERIAL_8O1: return {USART_WordLength_9b, USART_Parity_Odd, USART_StopBits_1};
        case SERIAL_9N1: return {USART_WordLength_9b, USART_Parity_No, USART_StopBits_1};
        default: return {USART_WordLength_8b, USART_Parity_No, USART_StopBits_1};
    }
}

// USART1..USART8, in IRQn_Type declaration order, for the ISR dispatch
// table below.
constexpr int kNumUsarts = 8;

int usartIndex(USART_TypeDef *instance) {
    if (instance == USART1) return 0;
    if (instance == USART2) return 1;
    if (instance == USART3) return 2;
    if (instance == USART4) return 3;
    if (instance == USART5) return 4;
    if (instance == USART6) return 5;
    if (instance == USART7) return 6;
    return 7; // USART8
}

HardwareSerial *g_instances[kNumUsarts] = {nullptr};

} // namespace

HardwareSerial::HardwareSerial(USART_TypeDef *instance, PeripheralPin txPin, PeripheralPin rxPin)
    : instance_(instance), txPin_(txPin), rxPin_(rxPin) {}

void HardwareSerial::begin(unsigned long baud, uint16_t config) {
    arduino_compat::enableUsartClock(instance_);

    // TX: alternate-function push-pull output. RX: floating input (the AF
    // mux still routes the peripheral's receiver off this pin; it must NOT
    // be driven as an AF push-pull output). Matches
    // ref/EXAM/USART/USART_Interrupt/.../hardware.c's USARTx_CFG().
    arduino_compat::configureAlternateFunctionPin(txPin_, GPIO_Mode_AF_PP);
    arduino_compat::configureAlternateFunctionPin(rxPin_, GPIO_Mode_IN_FLOATING);

    ConfigBits bits = decodeConfig(config);
    USART_InitTypeDef init = {0};
    init.USART_BaudRate = baud;
    init.USART_WordLength = bits.wordLength;
    init.USART_StopBits = bits.stopBits;
    init.USART_Parity = bits.parity;
    init.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
    init.USART_Mode = USART_Mode_Tx | USART_Mode_Rx;
    USART_Init(instance_, &init);

    rxHead_ = rxTail_ = 0;
    g_instances[usartIndex(instance_)] = this;

    USART_ITConfig(instance_, USART_IT_RXNE, ENABLE);
    NVIC_EnableIRQ(arduino_compat::usartIRQn(instance_));

    USART_Cmd(instance_, ENABLE);
    began_ = true;
}

void HardwareSerial::end() {
    USART_ITConfig(instance_, USART_IT_RXNE, DISABLE);
    NVIC_DisableIRQ(arduino_compat::usartIRQn(instance_));
    USART_Cmd(instance_, DISABLE);
    g_instances[usartIndex(instance_)] = nullptr;
    began_ = false;
}

int HardwareSerial::available() {
    return static_cast<int>((rxHead_ - rxTail_ + SERIAL_RX_BUFFER_SIZE) % SERIAL_RX_BUFFER_SIZE);
}

int HardwareSerial::read() {
    if (rxHead_ == rxTail_) return -1;
    uint8_t b = rxBuffer_[rxTail_];
    rxTail_ = (rxTail_ + 1) % SERIAL_RX_BUFFER_SIZE;
    return b;
}

int HardwareSerial::peek() {
    if (rxHead_ == rxTail_) return -1;
    return rxBuffer_[rxTail_];
}

void HardwareSerial::flush() {
    while (USART_GetFlagStatus(instance_, USART_FLAG_TC) == RESET) {
    }
}

size_t HardwareSerial::write(uint8_t b) {
    while (USART_GetFlagStatus(instance_, USART_FLAG_TXE) == RESET) {
    }
    USART_SendData(instance_, b);
    return 1;
}

void HardwareSerial::handleIRQ() {
    if (USART_GetITStatus(instance_, USART_IT_RXNE) != RESET) {
        uint8_t b = static_cast<uint8_t>(USART_ReceiveData(instance_));
        uint16_t nextHead = (rxHead_ + 1) % SERIAL_RX_BUFFER_SIZE;
        if (nextHead != rxTail_) { // drop the byte silently on overflow, like Arduino's ring buffer
            rxBuffer_[rxHead_] = b;
            rxHead_ = nextHead;
        }
    }
}

// One ISR per possible USART instance, dispatching to whichever
// HardwareSerial object (if any) currently owns that peripheral. Declared
// extern "C" with WCH's fast-interrupt attribute so the linker resolves the
// startup vector table's weak USARTx_IRQHandler symbols to these, exactly
// like ref/EXAM/USART/USART_Interrupt's hand-written handlers.
extern "C" {

#define DEFINE_USART_IRQ_HANDLER(n)                                    \
    void USART##n##_IRQHandler(void) __attribute__((interrupt("WCH-Interrupt-fast"))); \
    void USART##n##_IRQHandler(void) {                                 \
        if (g_instances[n - 1] != nullptr) g_instances[n - 1]->handleIRQ(); \
    }

DEFINE_USART_IRQ_HANDLER(1)
DEFINE_USART_IRQ_HANDLER(2)
DEFINE_USART_IRQ_HANDLER(3)
DEFINE_USART_IRQ_HANDLER(4)
DEFINE_USART_IRQ_HANDLER(5)
DEFINE_USART_IRQ_HANDLER(6)
DEFINE_USART_IRQ_HANDLER(7)
DEFINE_USART_IRQ_HANDLER(8)

#undef DEFINE_USART_IRQ_HANDLER

} // extern "C"
