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
#define CFG_WDG_PERIOD_MS           330u  /* shortest IWDG period (CFG_IWDG_*, LSI at 60 kHz); named for Console.h */
#define CFG_REBOOT_DRAIN_MS          20u  /* `reboot`: wait this long at most for the TX ring to drain */

/* ============================================================ */
/*  clock - board/Clock.cpp, system/Arduino_v203.cpp             */
/* ============================================================ */
#define CFG_HSI_HZ             8000000u   /* reset clock: SystemInit leaves HSI on, HCLK = PCLK1 = PCLK2 */
#define CFG_HSE_HZ            25000000u   /* panel crystal on PD0/PD1 (netlist XI, XO) */
#define CFG_PLL_MUL                  4u   /* RM CFGR0 PLLMUL 0010b = x4. 12-20: 100 MHz, not 125: ADC clock under 14 MHz
                                           * (PCLK2/8 = 12.5) with the 1 Mbaud link divider still exact (BRR 100) */
#define CFG_HCLK_HZ  (CFG_HSE_HZ * CFG_PLL_MUL)   /* 100 MHz, under the 144 MHz limit */
#define CFG_HSI_PLL_MUL             12u   /* crystal lost while running: HSI x12 = 96 MHz, link BRR 96 exact (HSI +-2.2 %) */
#define CFG_HCLK_HSI_HZ (CFG_HSI_HZ * CFG_HSI_PLL_MUL)
#define CFG_PCLK1_DIV                2u   /* PCLK1 = 50 MHz: UART4 (debug); TIM2-4 count at 100 MHz */
#define CFG_PCLK2_DIV                1u   /* PCLK2 = 100 MHz: USART1 (link, 1 Mbaud = BRR 100 exact), TIM1, ADC (/8 = 12.5 MHz) */
#define CFG_HSE_BUDGET_MS           50u   /* HSE start and PLL lock (DS: HSE start 2.5 ms typical); checked in Clock::verify */
/* The switch holds the console DMA and waits only for the bytes already in the USART (DbgUart::pauseTx). FP.3 12-20:
 * waiting for the whole boot banner to drain cost ~80 ms. */
#define CFG_CLOCK_BUDGET_MS  (CFG_HSE_BUDGET_MS + 1u)   /* clock rung: crystal, PLL, 3 byte times at 115200 */
#define CFG_TICK_HZ               1000u   /* SysTick: millis() resolution */

/* ============================================================ */
/*  key matrix - board/Matrix.cpp                                */
/*  5 x 5, no diodes, rows open-drain, columns pull-up or let go */
/* ============================================================ */
#define CFG_KEY_ROWS                 5u
#define CFG_KEY_COLS                 5u
#define CFG_KEY_COL_SHIFT           10u   /* KEY_COL1..5 = PB10..PB14, one read of GPIOB */
/* Owner 12-27: no timer and no DMA for the keys. Rows open-drain, columns with their pull-up or let go. ROW1 is low at rest, a SOFT key pulls
 * its column low: falling edge, EXTI10-14. 12-28: an edge only starts a look (key_scan.h). The steps of a look are timed by the ADC group:
 * 1 conversion = 20 us (250.5 ADC clocks each at 12.5 MHz, RM 12.2.2). TIM1, DMA ch2 and ch6 are the lights' alone. */
#define CFG_DMA_LED_CH               2u   /* TIM1_CH1, RM Table 11-5: the 24 key lights */
#define CFG_DMA_PROBE_CH             3u   /* TIM1_CH2: `ledprobe` only */
/* Key LEDs + POWER LED (items 9, 6): SK6812MINI-EA, frames on TIM1. Bit times from the OPSCO
 * SK6812MINI-EA datasheet rev B/2 (LCSC C5378731) p.7: bit period 1.2 us min, T0H 0.20-0.40 us (typ 0.30),
 * T1H 0.70-1.00 us (typ 0.90), reset low > 200 us. 12-21: T1H was 0.6 us, under the 0.70 minimum, so LEDs read
 * some 1 bits as 0 (POWER LED: white showed green, blue showed dim red). */
#define CFG_DMA_PWR_LED_CH           6u   /* TIM1_CH3, RM Table 11-5 */
#define CFG_LED_BIT_HZ          800000u
#define CFG_LED_T0H_NS             300u
#define CFG_LED_T1H_NS             900u
#define CFG_LED_BRIGHT_DEFAULT      32u   /* 0-255; owner 12-21: 64 too bright */
#define CFG_LED_GLOW             13u   /* a key at rest, of 255: 5 % of full light, whatever the brightness of a pressed one (owner 12-30) */
#define CFG_LED_CHAIN_MA           500u   /* key chain current cap (FIRMWARE-LIST item 9) */
#define CFG_LED_MA_PER_CH           12u   /* one colour channel at full [I] */
/* A light keeps its colour only until something disturbs it. 12-27 [V]: a run of three rows went dark while keys were pressed and no
 * frame had gone out: the lights had lost it themselves; also on 12-24 (FP.54). CAUSE OPEN. The colours are sent again meanwhile. */
#define CFG_LED_REFRESH_MS         500u
#define CFG_LED_TOUCH_MS           120u   /* `keylight 1`: a key light stays on this long after the last contact */
#define CFG_LED_ANIM_MS             33u   /* frame period while a LED blinks or pulses: 30 fps */
#define CFG_LED_PULSE_MS          2000u
#define CFG_LED_SLOW_PULSE_MS     4000u   /* POWER LED standby, input good (owner 12-21: slow green pulse) */
#define CFG_LED_WALK_MS            500u
/* Themes and effects (owner 12-20): shown on every key LED not set on its own. */
#define CFG_LED_FX_FLOOR            16u   /* breathe and drift never go fully dark (of 256) */
#define CFG_LED_FX_TAIL              5u   /* comet: LEDs in the tail */
#define CFG_LED_FX_MIN_MS          200u   /* theme period limits, console and link v2 */
#define CFG_LED_FX_MAX_MS        60000u
#define CFG_LED_FX_BG_SHIFT          3u   /* background colour at 1/8 */
#define CFG_LED_FX_TWINKLE_DECAY   217u   /* twinkle: kept per frame, of 256 (about 0.4 s fade) */
#define CFG_LED_FX_WAVE_LEDS        12u   /* wave and rainbow: LEDs per colour cycle */
#define CFG_LED_BRAND_RGB     0xFF6B00u   /* PowerAnalyzer orange, as the display's kAccent (owner 12-20: default) */
#define CFG_LED_GAMMA_X10           26u   /* colour curve: LED light = (value/255)^2.6, so colours match the screen */

/* Sense (items 4, 13): ADC1 injected group, one a millisecond from the tick. Windows: research/A-docs.md F3/F5. */
#define CFG_SENSE_DIV               11u   /* IN_PSU_V and OUT_PSU_V are the rail / 11 (netlist) */
#define CFG_VREFINT_MV            1200u   /* datasheet typ 1.17-1.23 V */
#define CFG_SENSE_FILTER_SHIFT       3u   /* 1/8 per group: 8 ms at 1 kHz */
#define CFG_SENSE_HOLD_MS          100u   /* input class must hold this long before it counts */
#define CFG_IN_PRESENT_MV         2000u
#define CFG_IN_5V_MIN_MV          4500u
#define CFG_IN_5V_MAX_MV          5500u
#define CFG_IN_GOOD_MIN_MV       17000u   /* a 20 V charger may give 19 V, less the cable at 3 A; 15 V stays bad. The main board's CFG_SUPPLY_LOW_MV */
#define CFG_IN_GOOD_MAX_MV       26000u   /* owner 12-30: the AC-DC module gives 24.6 V */

/* POWER key and LED (items 5, 6): research/A-docs.md F3, F5 */
#define CFG_PWR_ACK_MS            3000u   /* press while on: wait this long for the H417, then off */
#define CFG_PD_TIMEOUT_MS         3000u   /* on, still 5 V after this: PD failed (pulsing yellow) */
#define CFG_RESUME_CLOCK_MS       1000u   /* after a reset: the RTC runs by then, or its mark counts for nothing (resume_rule.h) */
#define CFG_PWR_LED_BRIGHT          48u   /* 0-255, light level after the colour curve (12-21: was applied before it and before the key brightness, so the LED was dark) */

/* Watchdog (item 15): IWDG on LSI 40 kHz [I: datasheet typ, 30-60 kHz], /32, reload 625 = 0.5 s typ (0.33-0.67 s).
 * Fed once per App::task pass. Not stopped for the debugger: writing DBGMCU_CR (CSR 0x7C0) from the firmware left the
 * board silent (bench 12-20), so tools/flash_run.sh resets into halt before it programs. */
#define CFG_IWDG_PR                  3u   /* /32 */
#define CFG_IWDG_RELOAD            625u

/* RTC (item 14): LSE 32.768 kHz, 1 s count. BKP DATAR2 = CFG_BKP_RTC_VALID once the H417 or console set the time. */
#define CFG_RTC_LSE_MS            4000u   /* LSE start limit; LSE datasheet start time up to about 2 s [I] */
#define CFG_RTC_SYNC_MS            500u   /* register sync, 3 LSE clocks; longer: the crystal is dead */
#define CFG_RTC_STOP_MS           3000u   /* the 1 s count stands still this long: the clock has stopped */
#define CFG_RTC_PRESCALE         32767u
#define CFG_BKP_RTC_VALID       0x5A17u

/* H417 link (items 16, 18): USART1 PA9/PA10, frames in research/A-docs.md 2.2-2.5 (PANEL_LINK.md). */
#define CFG_LINK_BAUD          1000000u   /* PCLK2 100 MHz / 100 exact */
#define CFG_DMA_LINK_TX_CH           4u   /* USART1_TX, RM Table 11-5 */
#define CFG_DMA_LINK_RX_CH           5u   /* USART1_RX */
#define CFG_LINK_RX_BUF            256u   /* circular, bytes; HT/TC/IDLE interrupts take each piece as it lands. 128 B =
                                           * 1.28 ms at 1 Mbaud: how long other interrupts may hold them back (12-22) */
#define CFG_LINK_TX_BUF            256u   /* power of 2 */
#define CFG_LINK_TIMEOUT_MS       3000u   /* no frame from the H417 this long: link down (rule 4) */
#define CFG_LINK_UPDATE_MS       60000u   /* STATE 4: the screen stays lit this long at most without a frame */
#define CFG_LINK_FRAME_MS           20u   /* a frame that stops half way this long is dropped */
#define CFG_LINK_PROTO_VER           2u   /* v2 12-21: THEME, LED_BRIGHT, BUZZER, SOUND, FAN, STATUS (main-h417/PANEL-H417-BRIEF.md) */
#define CFG_LINK_NTC_NONE       0x7FFF   /* STATUS ntc_dC: no reading */

/* Fan + NTC (items 12, 13): research/A-docs.md F12-F14. Start values; the real fan is not measured yet. */
#define CFG_FAN_KICK_MS            200u   /* 100 % from a stop */
#define CFG_FAN_MIN_PCT             20u   /* lowest running duty [model] */
#define CFG_FAN_AUTO              0xFFu   /* Fan::mode and link FAN: duty from the NTC */
#define CFG_FAN_TACH_PER_REV         4u   /* dips per revolution, default */
#define CFG_FAN_TACH_TIMEOUT_MS    500u   /* no tach edge this long: 0 rpm */
#define CFG_FAN_TACH_MIN_US       1000u   /* 15000 rpm x 4: closer edges are noise */
#define CFG_FAN_STALL_MS          1500u   /* driven, no tach this long after the kick: stalled */
#define CFG_NTC_OFF_C10            350    /* AUTO: starts at 35.0 C */
#define CFG_NTC_HYST_C10            30    /* AUTO: once running, stops 3.0 C below that */
#define CFG_NTC_FULL_C10           600    /* AUTO: 60.0 C and above 100 % */

/* TIM4: backlight CH1 (item 11) and fan CH2 (item 12), one period. Netlist research B 4.1: PWM 20-25 kHz. */
#define CFG_BL_DEFAULT              60u   /* %, screen backlight once the H417 is good and has sent no level */
#define CFG_TIM4_HZ              25000u

/* Buzzer (item 10, owner 12-20: TIM2 is the buzzer's alone). TIM2 CH3 PWM; CC4 fires a DMA burst (ch7) each period
 * that loads ATRLR (pitch) and CH3CVR (volume as duty). PSC 7: 12.5 MHz count, periods from 200 Hz up (owner 12-21:
 * the chosen boot jingles go down to G#3, 208 Hz). */
#define CFG_BUZ_PSC                  7u
#define CFG_DMA_BUZ_CH               7u   /* TIM2_CH4, RM Table 11-5 */
#define CFG_BUZ_HALF_PERIODS        48u   /* periods per half buffer: 12-48 ms of sound per refill */
#define CFG_BUZ_MIN_HZ             200u   /* 12.5 MHz count, 16-bit ARR: 191 Hz is the floor */
#define CFG_BUZ_MAX_HZ            8000u
#define CFG_BUZ_TONE_MIN_MS        10u   /* one tone, console and link SOUND */
#define CFG_BUZ_TONE_MAX_MS      5000u
#define CFG_BUZ_VOLUME             255u   /* 0-255, scales the duty */
#define CFG_BUZ_VIB_RAMP_MS        250u   /* vibrato fades in over this after its delay */

/* A column let go is about 45 pF [I]: with the row on it falls below 1.2 V in 40 us through a contact up to about 0.7 MOhm. The same line falls
 * from a finger's charge as well (3 V are 0.15 nC), so contact is proved by a look, and a press by CFG_KEY_LOOKS in a row. A light press loses contact for 130 to 170 ms [V] 12-27, so the end of a SOFT press takes longer. */
#define CFG_KEY_SOFT_UP_MS         180u   /* SOFT key without contact: up. A tap sooner after the last one is lost; one press had gaps up to 170 ms [V] 12-27 */
#define CFG_KEY_UP_MS               80u   /* without contact: up. 50 ms gave one press twice in 18 [V] 12-27 */
#define CFG_KEY_LOOKS                2u   /* in a row, about 0.1 ms apart */
#define CFG_KEY_LOOKS_NOISY         16u   /* the same on a column that was low with no row on in the last CFG_KEY_NOISE_MS: 1.4 ms */
#define CFG_KEY_LOOKS_HELD           4u   /* on such a column a key that is down needs this many in a row to stay down */
#define CFG_KEY_NOISE_MS             8u
#define CFG_KEY_ON_STEPS             2u   /* the row is on for this many conversions of 20 us before the columns are read */
#define CFG_KEY_READ2_MS             5u
#define CFG_KEY_ROWS_PER_MS          2u   /* ROW2-ROW5: each every 2 ms */
#define CFG_KEY_GHOST_MS            10u   /* a key counts for that rule while its last contact is this new: every row is read each 2 ms */
#define CFG_KEY_GHOST_MAX            2u   /* no diodes: 3 or more keys down can show one that is not pressed, new presses wait */
/* `keytest`: a press is clean with contact in this share of the looks, under about 25 kOhm in this share of those, and no longer gap */
#define CFG_KEYTEST_CONTACT_PCT     95u
#define CFG_KEYTEST_FIRM_PCT        95u
#define CFG_KEYTEST_GAP_MS           8u
#define CFG_PWR_DEBOUNCE_MS         10u   /* POWER key: no edge this long, then its level is read */
#define CFG_KEY_LONG_MS            600u   /* owner decision D6 (proposed) */
#define CFG_KEY_REPEAT_START_MS    400u   /* D6 */
#define CFG_KEY_REPEAT_MS           50u   /* D6 */
#define CFG_KEY_EVENTS              32u   /* power of 2; full = event dropped and counted */
#define CFG_KEY_NONE              0xFFu   /* matrix position with no key */
#define CFG_KEY_POWER_ID          0x40u   /* POWER key on its own pin (PA0); the link sends it as a POWER frame, not KEY */

/* ============================================================ */
/*  encoder - board/Encoder.cpp, TIM3 encoder mode, PA6/PA7      */
/* ============================================================ */
#define CFG_ENC_COUNTS_PER_DETENT    2u   /* EC11, 15 pulses and 30 detents a turn: half a cycle [V datasheet]. `enc`: one turn = 30 detents, 60 counts */
#define CFG_ENC_DIR                 (-1)  /* A on CH2, B on CH1 (swapped): sign so clockwise is positive [I] */
#define CFG_ENC_FILTER             0xFu   /* ICxF: fDTS/32, N = 8 = 2.6 us at 100 MHz; the 10 k / 10 nF RC does the debounce */
#define CFG_ENC_STILL_MS            50u   /* no edge this long: the knob lies in a detent */
#define CFG_ENC_SEND_MS              5u   /* PANEL_LINK.md: ENC frame at most every 5 ms */

/* ============================================================ */
/*  debug console - system/DbgUart_v203.cpp                      */
/*  UART4 remapped: TX PA5 (H3 pin 5), RX PB5 (H3 pin 7)         */
/*  DMA1 ch1 TX, ch8 RX: RM Table 11-5, CH32V20x_D6 [V by RM]    */
/* ============================================================ */
#define CFG_DBG_TX_RING          2048u   /* power of 2; full = bytes dropped and counted, never a wait */
#define CFG_DBG_COPY_MAX           16u   /* console bytes copied at a time with interrupts off */
#define CFG_DBG_RX_RING           128u   /* power of 2; DMA circular */
#define CFG_DBG_RX_AWAKE_MS        100u   /* standby: awake this long after a console byte */
#define CFG_DMA_DBG_TX_CH            1u
#define CFG_DMA_DBG_RX_CH            8u
#define CFG_AFIO_PCFR2_USART4_RM0 (1u << 16)   /* RM AFIO_PCFR2 bit 16: TX PA5, RX PB5 (CK PA6, CTS PA7, RTS PA15 stay off) */

/* ============================================================ */
/*  power state kept over a non-power-on reset (board/Pins.cpp)  */
/* ============================================================ */
#define CFG_RETAIN_MAGIC   0x314E5450u   /* "PTN1": bump when board/Retain.cpp's Block changes */
#define CFG_RETAIN_BYTES         512u    /* .noinit in ldscripts/panel_app.ld */
#define CFG_BKP_POWER_MAGIC      0xA5u   /* BKP DATAR1 high byte; low byte: bit 0 = PWR_HOLD level, bits 7 to 1 = backlight % */
