/*
 * board_config.h - EVERY constant for the front panel firmware (CH32V203C8T6).
 *
 * A number in a .cpp is a bug (AGENTS.md). Append in your own group's section; never reorder.
 */
#pragma once

/* ============================================================ */
/*  core - Debug, Console, Ladder, Fault sizing                  */
/*  (same meaning as main-h417 and the Water Meter projects)     */
/* ============================================================ */
#define CFG_DEBUG_BAUD           115200u   /* bring-up plan P1: debug UART at 115200 */

#define CFG_DEBUG_LINE_MAX          160u
#define CFG_FIXED_SLOTS               4u
#define CFG_FIXED_WIDTH              12u

/* 32 rungs = fault codes 0..31. Runtime faults are 32..63 (include/board_faults.h). */
#define CFG_LADDER_MAX_RUNGS         32u
#define CFG_LADDER_DETAIL_MAX        64u

#define CFG_FAULT_LOG_ENTRIES        16u
#define CFG_FAULT_MIRROR_QUEUE        4u

#define CFG_CONSOLE_LINE_MAX         64u
#define CFG_CONSOLE_ARGS_MAX          6u
#define CFG_CONSOLE_TABLES_MAX       16u

#ifndef CFG_CONSOLE_SETTLE_MS
#define CFG_CONSOLE_SETTLE_MS        50u
#endif
#define CFG_WDG_PERIOD_MS          1000u  /* no watchdog yet (FIRMWARE-LIST item 16); named for Console.h */
#define CFG_REBOOT_DRAIN_MS          20u  /* `reboot`: wait this long at most for the TX ring to drain */

/* ============================================================ */
/*  clock - board/Clock.cpp, system/Arduino_v203.cpp             */
/* ============================================================ */
#define CFG_HSI_HZ             8000000u   /* reset clock: SystemInit leaves HSI on, HCLK = PCLK1 = PCLK2 */
#define CFG_HSE_HZ            25000000u   /* panel crystal on PD0/PD1 (netlist XI, XO) */
#define CFG_PLL_MUL                  5u   /* RM CFGR0 PLLMUL 0011b = x5 (CH32V20x_D6) */
#define CFG_HCLK_HZ  (CFG_HSE_HZ * CFG_PLL_MUL)   /* 125 MHz, under the 144 MHz limit */
#define CFG_PCLK1_DIV                2u   /* PCLK1 = 62.5 MHz: UART4 (debug), TIM2-4 */
#define CFG_PCLK2_DIV                1u   /* PCLK2 = 125 MHz: USART1 (link, 1 Mbaud = BRR 125 exact), TIM1, ADC */
#define CFG_HSE_BUDGET_MS           50u   /* HSE start and PLL lock (DS: HSE start 2.5 ms typical); checked in Clock::verify */
/* The switch holds the console DMA and waits only for the bytes already in the USART (DbgUart::pauseTx). FP.3 12-20:
 * waiting for the whole boot banner to drain cost ~80 ms. */
#define CFG_CLOCK_BUDGET_MS  (CFG_HSE_BUDGET_MS + 1u)   /* clock rung: crystal, PLL, 3 byte times at 115200 */
#define CFG_TICK_HZ               1000u   /* SysTick: millis() resolution */

/* ============================================================ */
/*  key matrix - board/Matrix.cpp                                */
/*  5 x 5, no diodes, rows open-drain, columns internal pull-up  */
/* ============================================================ */
#define CFG_KEY_ROWS                 5u
#define CFG_KEY_COLS                 5u
#define CFG_KEY_COL_SHIFT           10u   /* KEY_COL1..5 = PB10..PB14, one read of GPIOB */
/* Hardware scan (owner 12-20): TIM1 steps at CFG_KEY_STEP_HZ; DMA ch2 on TIM1 CC1 (start of the step) writes the GPIOB
 * rows to BSHR, DMA ch3 on TIM1 CC2 (late in the step) reads GPIOB INDR (columns). TIM1 is also the LED timer: an LED
 * frame (about 0.8 ms) takes TIM1 and ch2, then hands them back (owner 12-20: TIM2 stays the buzzer's alone).
 * ROW1 (PA11, the only row on GPIOA) is held low as a level: a third DMA transfer per step has no free channel. Step 0
 * drives no GPIOB row and reads the SOFT keys; steps 1-4 drive ROW2-ROW5. While a SOFT key is held, keys below it in
 * its column cannot be read. */
#define CFG_KEY_STEP_HZ           2700u   /* 370 us a step, 1.85 ms a scan */
#define CFG_KEY_READ_EIGHTHS         7u   /* columns read at 7/8 of the step: 324 us after the rows changed */
#define CFG_DMA_KEY_ROWS_CH          2u   /* TIM1_CH1, RM Table 11-5 (also the LED data channel) */
#define CFG_DMA_KEY_COLS_CH          3u   /* TIM1_CH2 */
/* Buzzer (item 10, owner 12-20: TIM2 is the buzzer's alone). TIM2 CH3 PWM; CC4 fires a DMA burst (ch7) each period
 * that loads ATRLR (pitch) and CH3CVR (volume as duty). PSC 3: 31.25 MHz count, periods from 500 Hz up. */
#define CFG_BUZ_PSC                  3u
#define CFG_DMA_BUZ_CH               7u   /* TIM2_CH4, RM Table 11-5 */
#define CFG_BUZ_HALF_PERIODS        48u   /* periods per half buffer: 12-48 ms of sound per refill */
#define CFG_BUZ_MIN_HZ             500u
#define CFG_BUZ_MAX_HZ            8000u
#define CFG_BUZ_VOLUME             255u   /* 0-255, scales the duty */

#define CFG_KEY_DEBOUNCE_SCANS       5u   /* 5 steps = 1.85 ms a scan; 5 equal scans = 9.3 ms (plan 5-10 ms) */
#define CFG_KEY_GHOST_MAX            2u   /* no diodes: 3 or more keys down can show a phantom, new presses ignored */
#define CFG_KEY_LONG_MS            600u   /* owner decision D6 (proposed) */
#define CFG_KEY_REPEAT_START_MS    400u   /* D6 */
#define CFG_KEY_REPEAT_MS           50u   /* D6 */
#define CFG_KEY_EVENTS              32u   /* power of 2; full = event dropped and counted */
#define CFG_KEY_NONE              0xFFu   /* matrix position with no key */
#define CFG_KEY_POWER_ID          0x40u   /* POWER key on its own pin (PA0); the link sends it as a POWER frame, not KEY */

/* ============================================================ */
/*  encoder - board/Encoder.cpp, TIM3 encoder mode, PA6/PA7      */
/* ============================================================ */
#define CFG_ENC_COUNTS_PER_DETENT    4u   /* EC11: one full quadrature cycle a detent [I], `enc` shows the raw count */
#define CFG_ENC_DIR                 (-1)  /* A on CH2, B on CH1 (swapped): sign so clockwise is positive [I] */
#define CFG_ENC_FILTER             0xFu   /* ICxF: fDTS/32, N = 8 = 2 us at 125 MHz; the 10 k / 10 nF RC does the debounce */
#define CFG_ENC_ACC_X4_MS           15u   /* detent sooner than this after the last: counts 4 (D6, proposed) */
#define CFG_ENC_ACC_X2_MS           40u   /* sooner than this: counts 2 */
#define CFG_ENC_SEND_MS              5u   /* PANEL_LINK.md: ENC frame at most every 5 ms */

/* ============================================================ */
/*  debug console - system/DbgUart_v203.cpp                      */
/*  UART4 remapped: TX PA5 (H3 pin 5), RX PB5 (H3 pin 7)         */
/*  DMA1 ch1 TX, ch8 RX: RM Table 11-5, CH32V20x_D6 [V by RM]    */
/* ============================================================ */
#define CFG_DBG_TX_RING          2048u   /* power of 2; full = bytes dropped and counted, never a wait */
#define CFG_DBG_COPY_MAX           16u   /* console bytes copied at a time with interrupts off */
#define CFG_DBG_RX_RING           128u   /* power of 2; DMA circular */
#define CFG_DMA_DBG_TX_CH            1u
#define CFG_DMA_DBG_RX_CH            8u
#define CFG_AFIO_PCFR2_USART4_RM0 (1u << 16)   /* RM AFIO_PCFR2 bit 16: TX PA5, RX PB5 (CK PA6, CTS PA7, RTS PA15 stay off) */

/* ============================================================ */
/*  power state kept over a non-power-on reset (board/Pins.cpp)  */
/* ============================================================ */
#define CFG_BKP_POWER_MAGIC      0xA5u   /* BKP DATAR1 high byte; low byte = PWR_HOLD level */
