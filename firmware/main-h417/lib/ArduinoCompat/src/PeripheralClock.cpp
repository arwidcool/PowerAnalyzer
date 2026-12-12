#include "PeripheralClock.h"

namespace arduino_compat {

static void enableGpioPortClock(GPIO_TypeDef *port) {
    uint32_t bit = 0;
    if (port == GPIOA) bit = RCC_HB2Periph_GPIOA;
    else if (port == GPIOB) bit = RCC_HB2Periph_GPIOB;
    else if (port == GPIOC) bit = RCC_HB2Periph_GPIOC;
    else if (port == GPIOD) bit = RCC_HB2Periph_GPIOD;
    else if (port == GPIOE) bit = RCC_HB2Periph_GPIOE;
    else if (port == GPIOF) bit = RCC_HB2Periph_GPIOF;
    // All GPIO ports (and AFIO) are on HB2 - see ch32h417_rcc.h.
    RCC_HB2PeriphClockCmd(bit | RCC_HB2Periph_AFIO, ENABLE);
}

void configureAlternateFunctionPin(const PeripheralPin &p, GPIOMode_TypeDef mode, GPIOSpeed_TypeDef speed) {
    enableGpioPortClock(p.port);

    uint8_t pinSource = static_cast<uint8_t>(__builtin_ctz(p.pin));
    GPIO_PinAFConfig(p.port, pinSource, p.af);

    GPIO_InitTypeDef init = {0};
    init.GPIO_Pin = p.pin;
    init.GPIO_Speed = speed;
    init.GPIO_Mode = mode;
    GPIO_Init(p.port, &init);
}

void enableUsartClock(USART_TypeDef *instance) {
    if (instance == USART1) RCC_HB2PeriphClockCmd(RCC_HB2Periph_USART1, ENABLE);
    else if (instance == USART2) RCC_HB1PeriphClockCmd(RCC_HB1Periph_USART2, ENABLE);
    else if (instance == USART3) RCC_HB1PeriphClockCmd(RCC_HB1Periph_USART3, ENABLE);
    else if (instance == USART4) RCC_HB1PeriphClockCmd(RCC_HB1Periph_USART4, ENABLE);
    else if (instance == USART5) RCC_HB1PeriphClockCmd(RCC_HB1Periph_USART5, ENABLE);
    else if (instance == USART6) RCC_HB1PeriphClockCmd(RCC_HB1Periph_USART6, ENABLE);
    else if (instance == USART7) RCC_HB1PeriphClockCmd(RCC_HB1Periph_USART7, ENABLE);
    else if (instance == USART8) RCC_HB1PeriphClockCmd(RCC_HB1Periph_USART8, ENABLE);
}

void enableSpiClock(SPI_TypeDef *instance) {
    if (instance == SPI1) RCC_HB2PeriphClockCmd(RCC_HB2Periph_SPI1, ENABLE);
    else if (instance == SPI2) RCC_HB1PeriphClockCmd(RCC_HB1Periph_SPI2, ENABLE);
    else if (instance == SPI3) RCC_HB1PeriphClockCmd(RCC_HB1Periph_SPI3, ENABLE);
    else if (instance == SPI4) RCC_HB1PeriphClockCmd(RCC_HB1Periph_SPI4, ENABLE);
}

void enableI2CClock(I2C_TypeDef *instance) {
    if (instance == I2C1) RCC_HB1PeriphClockCmd(RCC_HB1Periph_I2C1, ENABLE);
    else if (instance == I2C2) RCC_HB1PeriphClockCmd(RCC_HB1Periph_I2C2, ENABLE);
    else if (instance == I2C3) RCC_HB1PeriphClockCmd(RCC_HB1Periph_I2C3, ENABLE);
    else if (instance == I2C4) RCC_HB2PeriphClockCmd(RCC_HB2Periph_I2C4, ENABLE);
}

IRQn_Type usartIRQn(USART_TypeDef *instance) {
    if (instance == USART1) return USART1_IRQn;
    if (instance == USART2) return USART2_IRQn;
    if (instance == USART3) return USART3_IRQn;
    if (instance == USART4) return USART4_IRQn;
    if (instance == USART5) return USART5_IRQn;
    if (instance == USART6) return USART6_IRQn;
    if (instance == USART7) return USART7_IRQn;
    return USART8_IRQn;
}

IRQn_Type spiIRQn(SPI_TypeDef *instance) {
    if (instance == SPI1) return SPI1_IRQn;
    if (instance == SPI2) return SPI2_IRQn;
    if (instance == SPI3) return SPI3_IRQn;
    return SPI4_IRQn;
}

IRQn_Type i2cEventIRQn(I2C_TypeDef *instance) {
    if (instance == I2C1) return I2C1_EV_IRQn;
    if (instance == I2C2) return I2C2_EV_IRQn;
    if (instance == I2C3) return I2C3_EV_IRQn;
    return I2C4_EV_IRQn;
}

IRQn_Type i2cErrorIRQn(I2C_TypeDef *instance) {
    if (instance == I2C1) return I2C1_ER_IRQn;
    if (instance == I2C2) return I2C2_ER_IRQn;
    if (instance == I2C3) return I2C3_ER_IRQn;
    return I2C4_ER_IRQn;
}

} // namespace arduino_compat
