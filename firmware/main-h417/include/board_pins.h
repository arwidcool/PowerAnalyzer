/*
 * board_pins.h - main board pins used so far.
 *
 * [!] HAND-WRITTEN for M1 from the bring-up manual (24 November netlist). The Water Meter projects generate
 * this file from DATA/pinmap.json (tools/gen_board_pins.py). Do the same here from a fresh EasyEDA netlist
 * before adding more pins. Pins are cited by net, not designator.
 */
#pragma once

#include "system/Arduino_h417.h"

#define BOARD_MCU          "CH32H417QEU6"
#define BOARD_LONG_NAME    "PowerAnalyzer SMU main board V1.0"
#define BOARD_HAS_HSE      1               /* [X1] 25 MHz, 20 pF load caps */

/* Debug UART on [H1]: USART7, TX pin 5, RX pin 7. DS0 AF table: PB6 TX AF14, PB5 RX AF14. */
#define PIN_DBG_TX         PB6
#define PIN_DBG_RX         PB5
#define DBG_USART          USART7
#define DBG_AF             GPIO_AF14

/* SWD on [H1]: PB9 SWDIO, PB8 SWCLK. The debugger owns them. Never in a Pins table. */

/* No pull resistor on the board: driven low first (manual stage 3 caution). [HW] check on the board. */
#define PIN_MOS_CTR1       PA12
#define PIN_MOS_CTR2       PA10
