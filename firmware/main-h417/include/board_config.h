/*
 * board_config.h - EVERY constant for the main board firmware (CH32H417QEU6).
 *
 * A number in a .cpp is a bug (AGENTS.md). Append in your own group's section; never reorder.
 */
#pragma once

/* ============================================================ */
/*  core - Debug, Console, Ladder, Fault sizing                  */
/*  (same meaning as the Water Meter projects)                   */
/* ============================================================ */
#define CFG_DEBUG_BAUD           115200u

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
#define CFG_CONSOLE_TABLES_MAX       12u

#ifndef CFG_CONSOLE_SETTLE_MS
#define CFG_CONSOLE_SETTLE_MS        50u
#endif

#define CFG_WDG_PERIOD_MS          1000u  /* no watchdog yet; named for Console.h */

/* ============================================================ */
/*  system/ H417 core - tick                                     */
/* ============================================================ */
#define CFG_TICK_HZ                1000u  /* SysTick0: millis() resolution */

/* ============================================================ */
/*  board/Clock - HSE 25 MHz [X1], PLL 400 MHz                   */
/* ============================================================ */
#define CFG_SYSCLK_HZ         400000000u  /* SYSCLK_400M_CoreCLK_V5F_400M_V3F_100M_HSE */
#define CFG_V3F_HCLK_HZ       100000000u
#define CFG_UART_BAUD_TOL_PCT         2u

/* ============================================================ */
/*  board/Vio - VIO18 hard-tied to VDDIO (+3.3V) on the board.   */
/*  RM PWR_CTLR: VIO_SW_CR bit 9, VSEL_VIO18 bits 12:10.         */
/*  111b = internal LDO off: the RM note for a shorted VIO18.    */
/* ============================================================ */
#define CFG_VIO_VSEL            PWR_CTLR_VSEL_VIO18_MODE7

/* ============================================================ */
/*  board/Cores - V5F wake and handshake                         */
/* ============================================================ */
#define CFG_V5F_UP_TIMEOUT_MS       200u  /* V5F sets its ready flag within this after the wake */
#define CFG_MBOX_MAGIC        0x50413533u  /* "PA53": the mailbox layout version */
