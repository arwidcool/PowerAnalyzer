/*
 * board_pins.h - PIN_<NET> for every V203 net on the front panel.
 *
 * Source: netlists/live/Netlist_FrontPanel_V1.0_2026-11-26b.tel (research/B-netlist.md section 1).
 * Hand-written for the first build; tools/gen_board_pins.py replaces it once ported to the panel netlist.
 * Re-check against a fresh EasyEDA export before the pin table is trusted.
 */
#pragma once

#include "system/Arduino_v203.h"

#define BOARD_MCU "CH32V203C8T6"

/* power */
#define PIN_PWR_KEY        PA0    /* POWER key, high = pressed, 100 k pull-down */
#define PIN_IN_PSU_V       PA1    /* ADC_IN1, input / 11 */
#define PIN_BUZZER_PWM     PA2    /* TIM2_CH3 */
#define PIN_PWR_HOLD       PA3    /* switch FET gate driver, high = instrument on */
#define PIN_OUT_PSU_V      PA4    /* ADC_IN4, switched output / 11 */
/* debug header H3 */
#define PIN_DEBUG_TX       PA5    /* UART4_TX remap, H3 pin 5 */
#define PIN_DEBUG_RX       PB5    /* UART4_RX remap, H3 pin 7 */
/* encoder */
#define PIN_ENC_B          PA6    /* TIM3_CH1 */
#define PIN_ENC_A          PA7    /* TIM3_CH2 */
/* LEDs */
#define PIN_LED_MCU        PA8    /* 24 key LEDs, TIM1_CH1 */
#define PIN_LED_PWR        PB15   /* POWER LED, TIM1_CH3N */
/* link to the H417 (CN1) */
#define PIN_TX_TO_BOARD    PA9    /* USART1_TX, through the buffer to CN1.5 */
#define PIN_RX_FROM_BOARD  PA10   /* USART1_RX, CN1.4, 100 k pull-down */
#define PIN_INT_CH         PA15   /* CN1.7, high-Z until the H417 is up */
/* key matrix: rows open drain, columns pull-up */
#define PIN_KEY_ROW1       PA11
#define PIN_KEY_ROW2       PB1
#define PIN_KEY_ROW3       PB3
#define PIN_KEY_ROW4       PB4
#define PIN_KEY_ROW5       PB8
#define PIN_KEY_COL1       PB10
#define PIN_KEY_COL2       PB11
#define PIN_KEY_COL3       PB12
#define PIN_KEY_COL4       PB13
#define PIN_KEY_COL5       PB14
/* analog and timers */
#define PIN_NTC            PB0    /* ADC_IN8 */
#define PIN_PWM_BACKLIGHT  PB6    /* TIM4_CH1, high = backlight on */
#define PIN_FAN_PWM        PB7    /* TIM4_CH2 */
#define PIN_FAN_TACH       PB9    /* EXTI9 */
/* no net */
#define PIN_SPARE_PC13     PC13
#define PIN_SPARE_PA12     PA12
