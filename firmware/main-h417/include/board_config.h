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
#define CFG_DEBUG_BAUD           921600u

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
#define CFG_CONSOLE_TABLES_MAX       32u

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
/*  RM 3.3.1 Figure 3-2 and RCC_CFGR0: SYSCLK -> HPRE -> V5F     */
/*  core; then FPRE -> HCLK -> V3F core, the HB bus, memory, DMA */
/*  and every peripheral. So peripherals run on HCLK whichever   */
/*  core drives them: derive every peripheral clock from         */
/*  CFG_HCLK_HZ, never from SystemCoreClock (400 MHz on V5F).    */
/* ============================================================ */
/* Clock (owner 2026-12-15, RESULTS item 13): default 400/200, PA_HCLK_200 = 1, for 30 fps on the display.
 * Fallback 400/100: PA_HCLK_200 = 0 (envs main_v3f_100 / main_v5f_100). Every peripheral constant below derives from CFG_HCLK_HZ and has a static_assert
 * on its limit. reports/CLK-200-report.md */
#ifndef PA_HCLK_200
#define PA_HCLK_200 1
#endif
#define CFG_SYSCLK_HZ         400000000u  /* SYSCLK_400M_CoreCLK_V5F_400M_V3F_100M_HSE: PLL 25 MHz x 16 */
#define CFG_V5F_HZ            400000000u  /* SYSCLK / HPRE 1 */
#if PA_HCLK_200
#define CFG_FPRE_DIV                  2u  /* v3f/main.cpp switches FPRE 4 -> 2 after the SDK SystemInit */
#define CFG_FLASH_DIV                 4u  /* FLASH_ACTLR SCK_CFG 10: flash clock HCLK / 4 = 50 MHz */
#else
#define CFG_FPRE_DIV                  4u  /* the SDK SystemInit preset */
#define CFG_FLASH_DIV                 2u  /* SDK preset, SCK_CFG 01: flash clock HCLK / 2 = 50 MHz */
#endif
#define CFG_HCLK_HZ           (CFG_SYSCLK_HZ / CFG_FPRE_DIV)  /* bus and peripheral clock, = V3F core clock */
#define CFG_V3F_HZ            CFG_HCLK_HZ
/* DS Table 3-2: F_HCLK max 160 MHz at LDO_VDDK 011 (rated), 200 MHz at 101 (performance). V3F sets 101 at boot.
 * RM 46.4.1 SCK_CFG: flash read at 75 MHz per clock at most. */
#define CFG_HCLK_MAX_HZ       200000000u
#define CFG_SYS_CFGR0_ADDR   0x5003C000u  /* RM 2.4.3: LDO_VDDK [6:4], every other bit kept */
#define CFG_LDO_VDDK_MASK          0x70u
#define CFG_LDO_VDDK_PERF          0x50u  /* 101: for TA up to 70 C */
#define CFG_FLASH_MAX_HZ       75000000u
#define CFG_SDMMC_SRC_HZ      CFG_SYSCLK_HZ  /* RM Figure 3-2: SYSPLL_SEL feeds the SDMMC, before HPRE */
#define CFG_UART_BAUD_TOL_PCT         2u
/* USART on HCLK, 16x oversampling: BRR = HCLK / baud rounded, at least 16 (mantissa 1), 16 bits. The baud error
 * stays inside CFG_UART_BAUD_TOL_PCT. Checked by static_assert where each USART starts. */
#define CFG_UART_BRR(baud)     ((CFG_HCLK_HZ + (baud) / 2u) / (baud))
#define CFG_UART_BAUD_OK(baud) (CFG_UART_BRR(baud) >= 16u && CFG_UART_BRR(baud) <= 0xFFFFu &&                       \
                                (CFG_HCLK_HZ / CFG_UART_BRR(baud) > (baud) ? CFG_HCLK_HZ / CFG_UART_BRR(baud) - (baud) \
                                                                          : (baud) - CFG_HCLK_HZ / CFG_UART_BRR(baud)) * 100u <= \
                                    (baud) * CFG_UART_BAUD_TOL_PCT)

/* ============================================================ */
/*  board/Vio - VIO18 hard-tied to VDDIO (+3.3V) on the board.   */
/*  RM PWR_CTLR: VIO_SW_CR bit 9, VSEL_VIO18 bits 12:10.         */
/*  111b = internal LDO off: the RM note for a shorted VIO18.    */
/* ============================================================ */
#define CFG_VIO_VSEL            PWR_CTLR_VSEL_VIO18_MODE7

/* ============================================================ */
/*  board/Cores - the two cores (owner 2026-12-14): V5F main,    */
/*  V3F boot + display. include/shared_mailbox.hpp              */
/* ============================================================ */
#define CFG_V3F_UP_TIMEOUT_MS       250u  /* V3F's display loop beats within this of V5F's start */
#define CFG_V3F_TICK_HZ            1000u  /* TIM7 update interrupt on V3F: its tick and beat. TIM7 = HCLK (RM Fig 3-2) */
#define CFG_V3F_BEAT_MS              20u  /* the V3F beat must move within this */
#define CFG_V3F_LOST_MS             500u  /* beat still for this long after boot: FAULT_V3F_LOST */
#define CFG_MBOX_MAGIC        0x50413537u  /* "PA57": the mailbox layout version (panel status, SD file) */
#define CFG_LIVE_PERIOD_MS           16u  /* values to the display: twice per 30 fps frame */
#define CFG_REQ_TIMEOUT_MS          500u  /* a display request not acknowledged by then: reported */
#define CFG_LIVE_MAX_AGE_MS         500u  /* an older reading is shown as no reading */

/* ============================================================ */
/*  DMA allocation: DMA1 channel n = DMAMUX channel n (RM 10.2.3) */
/*  Request numbers: RM Table 10-2, 1-based                      */
/* ============================================================ */
#define CFG_DMA_DBG_TX_CH          1u   /* DMA1 ch1: USART7 TX */
#define CFG_DMA_DBG_RX_CH          2u   /* DMA1 ch2: USART7 RX, circular */
#define CFG_DMA_SPI2_TX_CH         3u   /* DMA1 ch3: SPI2 TX */
#define CFG_DMA_SPI2_RX_CH         4u   /* DMA1 ch4: SPI2 RX, completes the transfer */
#define CFG_DMAREQ_USART7_TX      97u
#define CFG_DMAREQ_USART7_RX      98u
#define CFG_DMAREQ_SPI2_TX        65u
#define CFG_DMAREQ_SPI2_RX        66u

/* ============================================================ */
/*  system/DbgUart - USART7 console on DMA, never blocks          */
/* ============================================================ */
#define CFG_DBG_TX_RING          8192u  /* power of 2; full = bytes dropped and counted, never a wait */
#define CFG_DBG_COPY_MAX             16u   /* console bytes copied at a time with interrupts off */
#define CFG_DBG_RX_RING           256u  /* power of 2; DMA circular */
#define CFG_REBOOT_DRAIN_MS        20u  /* `reboot`: wait this long at most for the TX ring to drain */

/* ============================================================ */
/*  board/Spi2 - SPI2 on PB13 SCK / PB14 MISO / PB15 MOSI, AF5   */
/*  Shared by the DAC8551 (VSET) and later the TPC51701 ADC      */
/* ============================================================ */
#define CFG_SPI2_AF                 5u
#define CFG_SPI2_MAX_BYTES         32u  /* largest single transfer */
#define CFG_SPI2_MARGIN_US        200u  /* a transfer this long past its frame time is stalled (F27) */
#define CFG_SPI2_RETRIES            3u  /* restarts before FAULT_SPI2 */
#define CFG_DAC8551_MAX_HZ   20000000u  /* part max 30 MHz; SCK = HCLK / 2^(BR+1) at or under this */
#define CFG_DAC8551_PART_MAX_HZ 30000000u

/* ============================================================ */
/*  board/ChargePump - range-FET gate supply on CHRG_PWM (PE0)    */
/*  400 kHz, 16 % high, locked to the ADC stream                  */
/* ============================================================ */
#define CFG_TIM11_AF               13u  /* PE0 = TIM11_CH1 (DS pin table) */
/* Half the ADC rate and locked to it (owner 2026-12-16): each channel samples at one fixed point of the pump period, so
 * the pump ripple is a constant offset, not noise. At 250 kHz it folded to 150 and 100 kHz (HW-26 26.14). */
#define CFG_PUMP_HZ      (CFG_ACQ_SPS / 2u)
/* 0.4 us high charges 3.3 nF through 33 R (0.11 us), 2.1 us low lifts it through 470 R (1.66 us): the most output.
 * The 470 R takes about 115 mW of its 250 mW; a higher duty burns it. */
#define CFG_PUMP_DUTY_PCT          16u
#define CFG_PUMP_START_MIN_MV    7000u  /* with the LDO off: at boot and before EN_COS, the pump must reach this */
#define CFG_PUMP_TEST_MS           50u  /* boot: up within this, the pump charges its capacitors */
#define CFG_PUMP_LOW_MS             2u  /* output on, under OUT+ + CFG_PUMP_K1_MIN_MV this long: output off. It stays 9 V over in ramps and range changes [V] */
#define CFG_PUMP_PHASE_NS           600u  /* pump period time at a current sample, 200 ns after the pulse (HW-26 26.17); 'pump phase' tries others */

/* ============================================================ */
/*  board/Setpoints - S1: reference, VSET DAC8551, ISET MCU DAC1 */
/* ============================================================ */
#define CFG_VREF_UV             2500000u  /* +2.5_VREF, ADR3425 */
#define CFG_DAC8551_BITS             16u
#define CFG_SETPOINTS_BUDGET_MS     5u  /* boot: VSET 0 written over SPI2 + DMA */
/* VSET ramp, CURRENT-SPEC firmware req #22: at most 1 V/ms at OUT+ (a step spikes 5.3 V). Every VSET change
 * ramps, up and down; only the safe state jumps to 0 (EN_COS is off first). */
#define CFG_CV_GAIN_PPM         159824u   /* VSET / OUT+ (TEST-PLAN F6, CFG_CV_GAIN 0.159824) */
#define CFG_VSET_RAMP_UV_PER_MS 1000000u  /* at OUT+ */
#define CFG_CV_OFFSET_UV           8501u  /* VSENSE = gain x OUT+ + 8.501 mV (CS 3) */
#define CFG_VOUT_MAX_MV           15200u  /* settable to 15.2 V: holds at 3 A to ~15.25 V, the rest is lead-drop headroom
                                             (owner, 2026-12-15, S10 sag sweep at 24 V in; was 15.4 V) */
/* CC law (CS 2): ISET = (V_zero + 0.4 V/A x I) / 0.5495, senses the 20 mOhm range only. Uncalibrated. */
#define CFG_CC_ZERO_UV            50080u
#define CFG_CC_UV_PER_MA            400u
#define CFG_ISET_MAX_MA            3300u
#define CFG_VSET_RAMP_TICK_US       100u  /* one DAC write per tick: 0.1 V steps at OUT+. TIM2 update interrupt, only while VSET moves */
#define CFG_VSET_TIM_HZ         1000000u  /* TIM2 count rate; HB1 timers on HCLK (RM Fig 3-2) */
/* F27: the ramp charges the output caps (I = C x dV/dt). 1 V/ms into 47 uF is 47 mA, which tripped the F21 guard
 * at a 20 mA limit. The ramp is slowed so the charge current stays at this share of the current limit. */
#define CFG_OUT_CAP_UF               47u  /* output capacitance at OUT+ [I] */
#define CFG_VSET_RAMP_LIMIT_PCT      75u  /* charge current, % of the limit (the margin) */
#define CFG_VSET_RAMP_STEP_CODES  ((uint32_t)(((uint64_t)CFG_VSET_RAMP_UV_PER_MS * CFG_CV_GAIN_PPM / 1000000u \
                                   * 65536u / CFG_VREF_UV) * CFG_VSET_RAMP_TICK_US / 1000u))  /* 418 */
/* S11 12-15: a DUT capacitor draws C x dV/dt on top. The ramp starts slow and speeds up while the current is low. Near
 * the limit the setpoint stays at most CFG_RAMP_LEAD_MV over the measured OUT+ and the CC loop charges the capacitor.
 * The short guard waits while OUT+ goes CFG_RAMP_GAIN_MV over its highest at least once per CFG_RAMP_GAIN_US.
 * Proven on a model: test/ramp_test.cpp. */
#define CFG_RAMP_START_Q12          512u  /* 1/8 rate */
#define CFG_RAMP_MIN_Q12             64u  /* 1/64 rate: the slowest after readings over the limit */
#define CFG_RAMP_GROW_LOW             8u  /* per current reading: + 1/8 under half the limit, + 1/128 over it */
#define CFG_RAMP_GROW_HIGH          128u
#define CFG_RAMP_LEAD_MV            400u  /* under the OVP window's 500 mV */
#define CFG_RAMP_OUT_MAX_MS           5u  /* OUT+ reading no older than this */
#define CFG_RAMP_GAIN_MV              4u
#define CFG_RAMP_GAIN_US          40000u  /* twice the longest gap between highs on the full board model: 19 ms, 1000 uF at 20 mA */
#define CFG_RAMP_DONE_MV             50u  /* OUT+ this close to the target: charged */
/* S10.7 12-15: VSET shaping in MID and HIGH. 3.3 nF across the 1 M of the OUT+ divider makes a 3.3 ms closed-loop
 * pole; this is its inverse (S10-7-slow-pole-report.md: r 6.26, tp = 3.3 ms / r = 0.527 ms). Rising setpoints only. */
#define CFG_VSET_SHAPE_GAIN_Q8     1347u  /* (r - 1) x 256 */
#define CFG_VSET_SHAPE_TAU_US      3300u  /* 1 M x 3.3 nF */
/* HW-26 low-noise parts fitted (12-16): 1. Board as built: 0. They add a 4.7 ms pole (100 k x 47 nF): two stages, r 3 each, every range.
 * Model: LOW 5 to 5.1 V settles to 1 % in 6.5 ms, as built 14 ms. */
#ifndef CFG_HW_NOISE_FIX
#define CFG_HW_NOISE_FIX              1
#endif
#define CFG_VSET_LEAD1_GAIN_Q8      512u  /* (r - 1) x 256 */
#define CFG_VSET_LEAD1_TAU_US      3300u
#define CFG_VSET_LEAD2_GAIN_Q8      512u
#define CFG_VSET_LEAD2_TAU_US      5200u
#define CFG_ISET_DAC_BITS            12u  /* MCU DAC1 on PA4, VREF+ = +2.5_VREF */
#define CFG_ISET_DIV_PPM         549500u  /* CC_REF = 0.5495 x ISET (82 k / 100 k + buffer) */

/* ============================================================ */
/*  S5 - OUT+ buffer self-test and firmware OVP window           */
/*  board/I2c4, Ads1115, Adc51701, SelfTest, Ovp                 */
/*  docs/bringup/S5-firmware-notes.md has every source           */
/* ============================================================ */
/* DMA1 ch5/ch6 = I2C4 (RM Table 10-2: I2C4_TX 79, I2C4_RX 80) */
#define CFG_DMA_I2C4_TX_CH          5u
#define CFG_DMA_I2C4_RX_CH          6u
#define CFG_DMAREQ_I2C4_TX         79u
#define CFG_DMAREQ_I2C4_RX         80u

/* I2C4 on SCL PD12 / SDA PD13, AF4 (DS pin table). Fast mode, duty 2: SCL = HCLK / (3 x CCR) (RM 21.12.8).
 * I2C4 runs on HCLK (RM 3.3.1 Figure 3-2), also when V5F drives it. FREQ field capped at 60 (RM 21.12.2). */
#define CFG_I2C4_AF                 4u
#define CFG_I2C_HZ             400000u  /* ADS1115 and BL24C32: fast mode */
#define CFG_I2C_FREQ_MHZ   ((CFG_HCLK_HZ / 1000000u) > 60u ? 60u : (CFG_HCLK_HZ / 1000000u))  /* RM: 4..60 */
#define CFG_I2C_CCR        ((CFG_HCLK_HZ + 3u * CFG_I2C_HZ - 1u) / (3u * CFG_I2C_HZ))  /* 84 / 167: 396.8 / 399.2 kHz */
#define CFG_I2C_TRISE      (CFG_HCLK_HZ / 1000000u * 300u / 1000u + 1u)  /* 300 ns fast-mode rise + 1: 31 / 61, max 63 */
#define CFG_I2C_TIMEOUT_MS          5u  /* a transfer still open after this is reset */
#define CFG_I2C_MAX_BYTES          34u  /* S14: 2 address bytes + a 32 B EEPROM page */

/* ADS1115: ADDR pin on GND = 0x48 (netlist, DS Table 7-2). BL24C32 EEPROM, A2..A0 on GND = 0x50. */
#define CFG_ADS_ADDR             0x48u
#define CFG_EEPROM_ADDR          0x50u
#define CFG_ADS_REG_CONV            0u
#define CFG_ADS_REG_CFG             1u
#define CFG_ADS_REG_LO              2u
#define CFG_ADS_REG_HI              3u
#define CFG_ADS_LO_RDY         0x0000u  /* Lo MSB 0, Hi MSB 1: ALERT/RDY is conversion ready (DS 8.1.4) */
#define CFG_ADS_HI_RDY         0x8000u
/* OS=1 start, MODE=1 single shot, DR=111 860 SPS, COMP_POL=0 (RDY falls at end), COMP_QUE=00 (pin on).
 * MUX = 100b + channel (single-ended) at bit 12, PGA at bit 9 (DS Table 8-3). */
#define CFG_ADS_CFG_SINGLE     0x81E0u
#define CFG_ADS_MUX_SE              4u
#define CFG_ADS_PGA_AIN0            2u  /* +-2.048 V: SENSE_DIV, 2.03 V at 16.24 V out */
#define CFG_ADS_PGA_AIN1            2u  /* +-2.048 V: OUT_DIV */
#define CFG_ADS_PGA_AIN2            2u  /* +-2.048 V: SENSE- through 4.7 k */
#define CFG_ADS_PGA_AIN3            1u  /* +-4.096 V: +2.5_VREF */
#define CFG_ADS_FSR_UV(pga)  ((pga) == 0u ? 6144000u : (4096000u >> ((pga) - 1u)))
#define CFG_ADS_CONV_TIMEOUT_MS     3u  /* 1/860 s + 10 % + 25 us power-up, at 1 ms tick resolution */
#define CFG_ADS_SETTLE_MS          46u  /* 41 k x 100 nF on each tap: 45.6 ms to 1 LSB (CS 3aa) */
#define CFG_ADS_BOOT_BUDGET_MS     20u
#define CFG_ADS_SCAN_TIMEOUT_MS    50u  /* a 4-channel scan takes about 6 ms */
#define CFG_DIV_OUT_PPM        125000u  /* OUT_DIV and SENSE_DIV: 7 x 47 k over 47 k */

/* TPC51701 on SPI2, CNV on ADC_CONVERSION (PB12) as the frame select. Mode 0. CFG readback on (RB=0), so every
 * 32-bit frame returns 16 data bits then the 14-bit CFG of that conversion (TPC51701 ds p13-15). */
#define CFG_TPC51701_MAX_HZ  15000000u  /* tSCK >= tDSDO + 2 ns: 55 MHz part max; 12.5 MHz here */
#define CFG_TPC51701_PART_MAX_HZ 55000000u
#define CFG_ADC_CFG_BASE       0x3C58u  /* CFG=1, INCC=111 unipolar to GND, BW full, REF=011 ext + buffer, RB=0 */
#define CFG_ADC_CH_SHIFT            7u
#define CFG_ADC_RB_MASK        0x1FFEu  /* compared on readback: INCC, INx, BW, REF, SEQ */
#define CFG_ADC_FRAME_BYTES         4u
#define CFG_ADC_MAX_FRAMES          4u  /* a channel change needs 2 frames, power-up 2 dummy conversions */
#define CFG_ADC_TCYC_US             2u  /* CNV high to next frame: tCONV 668 ns, at 1 us micros() resolution */
#define CFG_ADC_CHANNELS            8u
#define CFG_ADC_BITS               16u  /* full scale = +2.5_VREF on REFIN, buffered */
#define CFG_ADC_CH_LDO_VOLT         3u
#define CFG_ADC_CH_PSU              4u
#define CFG_ADC_BOOT_BUDGET_MS      5u
#define CFG_DIV_LDO_VOLT_PPM   153976u  /* 1 M / 182 k on OUT+_BUF, buffer, 22 R */
#define CFG_DIV_PSU_PPM         83326u  /* 100 k / 9.09 k, buffer, 22 R */

/* SelfTest: CAL_VOLT_MOS closes the photo-MOS across OUT+ and SENSE+; SENSE_DIV and OUT_DIV must agree. */
#define CFG_SELFTEST_TOL_PPM     5000u  /* 0.5 % (TEST-PLAN 5.2) */
#define CFG_SELFTEST_FLOOR_UV    2500u  /* at the divider: 20 mV at OUT+, ADS offsets near 0 V */
#define CFG_SELFTEST_POSTS_UV   12500u  /* K1 open, posts charged: up to 100 mV at OUT+ across the cal switch (its
                                         * on-resistance x the ~10 mA minimum-load sinks; 42 mV on the bench, S11 11.5a) */
#define CFG_SELFTEST_POSTS_MAX_MV 2500u  /* most volts the cal switch closes onto: ~4 Ohm, 200 mA part, into 47 uF */
#define CFG_SELFTEST_POSTS_MS    1000u  /* SENSE+ read period with K1 open: is the DUT side charged */
#define CFG_SELFTEST_PERIOD_MS  10000u  /* re-run while the LDO is on (CS 3aa: at start and periodically) */
#define CFG_SELFTEST_TIMEOUT_MS   200u  /* settle + scan; longer = FAIL */
#define CFG_SELFTEST_MOVE_MV       10u  /* OUT+ moved by more during the scan: its two readings cannot be compared */
#define CFG_SELFTEST_MOVED_MS     100u  /* ... so again after this */

/* Ovp: firmware window on LDO_VOLT, then EN_COS low, K1 open, VSET 0 (CS 3g). */
#define CFG_OVP_LIMIT_MIN_MV      100u
#define CFG_OVP_LIMIT_MAX_MV    16000u  /* LDO_VOLT full scale 16.236 V */
#define CFG_OVP_DEFAULT_MV      16000u
#define CFG_OVP_MARGIN_MV         500u  /* window above the setpoint: + 0.5 V + 3 %, uncalibrated */
#define CFG_OVP_MARGIN_PPM      30000u
#define CFG_OVP_FALL_MV_PER_MS     50u  /* setpoint envelope decay, under the 72.5 V/s no-load fall */
#define CFG_OVP_HOLD_MA             5u  /* sourcing no more than this: OUT+ is held up by the DUT, not by the LDO */
#define CFG_OVP_HOLD_AGE_MS        10u
#define CFG_OVP_PERIOD_US         100u  /* stream off only: the one ADC is shared with the current and 24 V reads */
#define CFG_OVP_TRIP_COUNT          2u  /* samples in a row over the window */
#define CFG_OVP_BAD_MAX             8u  /* failed reads in a row with the source on: trip */

/* ============================================================ */
/*  board/Retain - fault log, counts and boot table kept over   */
/*  every reset but power-on (.noinit in RETAIN, ldscripts)     */
/* ============================================================ */
#define CFG_RETAIN_BYTES          496u  /* RETAIN region length in CH32H417_v3f_shared.ld; the last 16 B are the loader's request (boot_map.h) */
#define CFG_RETAIN_MAGIC    0x52544E33u  /* "RTN3": bump when the Block layout changes or a kept value must go */

/* ============================================================ */
/*  board/Relay - test stage S6: K1 (OUT+ to PWR_OUT)           */
/*  RLY1 + RLY_FET discharge path held off                      */
/* ============================================================ */
#define CFG_RELAY_WINDOW_MV       500u  /* 'k1 1' needs OUT+ within this of the setpoint (TEST-PLAN S6) */
#define CFG_RELAY_SAMPLE_MAX_MS     5u  /* the OUT+ reading used for that check is no older than this */

/* S11 discharge path: RLY1 (Omron G5NB-1A, coil from +12V, low side RELAY_CTRL_FET) then RLY_FET.
 * PWR_OUT -> RLY1 contact -> 2 x 47 R -> RLY_FET -> GND: 94 R, 160 mA and 2.4 W at 15 V (TEST-PLAN S11). */
/* Guard time-out of one pulse, from RLY_FET on: catches a DUT that keeps driving the posts. The pulse normally ends
 * by itself below CFG_DISCHARGE_STOP_MV. R73/R74 are 2 W each, 1.3 W at 15.6 V continuous (owner 12-14). */
#define CFG_DISCHARGE_MAX_MS    10000u
#define CFG_DISCHARGE_RLY1_MS      10u  /* RLY1 coil on to RLY_FET on: G5NB operate 7 ms max + margin [I: from memory, no datasheet in the repo] */
#define CFG_DISCHARGE_FET_OFF_MS    1u  /* RLY_FET low to RLY1 coil low, so the contact opens with no current [I] */
/* Minimum run: about 10 tau of 1000 uF on 94 R, so 15 V falls below 1 mV. Without the sense lead on the cap SENSE+
 * reads about 0 and the 0.5 V check proves nothing: the path then runs this fixed time. R73/R74 are rated continuous. */
#define CFG_DISCHARGE_MIN_MS    1000u
#define CFG_DISCHARGE_AUTO_WAIT_MS 2000u  /* auto discharge waits this long for K1 open, VSET 0 and no self-test, then gives up [I] */
#define CFG_DISCHARGE_STOP_MV     500u  /* early stop: SENSE+ below this (TEST-PLAN 11.3) */

/* ============================================================ */
/*  S7 - board/PumpMon: CHR_PMP_VMON (PC5 = ADC_IN15) on ADC1   */
/*  board/OutCurrent: output current from TPC51701 IN2          */
/*  docs/bringup/S7-firmware-notes.md has every source          */
/* ============================================================ */
/* ADC1 reference: VREFP (QFN128 pin 32) is on +2.5_VREF, not VDD33A (netlist 2026-12-13). Full scale 2.5 V. */
#define CFG_PUMP_ADC_CH            15u  /* PC5 = ADC_IN15 (DS pin table, QFN128 pin 44) */
#define CFG_PUMP_ADC_BITS          12u
#define CFG_PUMP_ADC_MAX_CODE    4095u
#define CFG_PUMP_VMON_DIV_PPM   90909u  /* 10 k / (100 k + 10 k) on CHR_PMP_VCC */
/* ADCCLK = HCLK / PPRE2 / ADCPRE (RM 3.4.2 RCC_CFGR0, SDK RCC_ADCHCLKCLKAsSourceConfig). ADCSRC 0 = HCLK,
 * ADCPRE from CFG_PUMP_ADCPRE_DIV, PPRE2 0xx = /1 (SystemInit clears it; TIM1/8/9/10 share it: read, never written here). */
#define CFG_ADCCLK_MAX_HZ    80000000u  /* DS Table 3-48, RM 3.4.2 ADCPRE note */
#define CFG_ADCCLK_MIN_HZ    14000000u
/* ADCPRE /2, /4, /6, /8 (RM 3.4.2): the smallest that keeps ADCCLK at or under 80 MHz. /2 at 100 MHz, /4 at 200. */
#define CFG_PUMP_ADCPRE_DIV  (CFG_HCLK_HZ / 2u <= CFG_ADCCLK_MAX_HZ ? 2u : CFG_HCLK_HZ / 4u <= CFG_ADCCLK_MAX_HZ ? 4u : \
                              CFG_HCLK_HZ / 6u <= CFG_ADCCLK_MAX_HZ ? 6u : 8u)
#define CFG_PUMP_ADCPRE_BITS ((CFG_PUMP_ADCPRE_DIV / 2u - 1u) << 14)   /* RCC_CFGR0 ADCPRE[15:14] */
#define CFG_PUMP_ADCCLK_HZ   (CFG_HCLK_HZ / CFG_PUMP_ADCPRE_DIV)  /* 50 MHz at both clocks; DS Table 3-48: 14..80 MHz */
#define CFG_RCC_PPRE2_DIV_BIT  0x00002000u  /* PPRE2[2] = 1: HCLK divided before the ADC */
/* CTLR2 bits the SDK header does not name (RM 11.3.3) */
#define CFG_ADC_CTLR2_LP       0x00000080u  /* ADC_LP: low power, for under 2 MHz sampling */
#define CFG_ADC_CTLR2_CAL_AUTO 0x00000040u  /* CAL_AUTO: results have the calibrated offset taken off */
#define CFG_ADC_CTLR2_CAL_VOL  0x00000000u  /* CAL_VOL 00 = 0.3 x Vref (recommended) */
#define CFG_ADC_EXTSEL_SWSTART 0x000E0000u  /* EXTSEL 111 = SWSTART */
/* Sample time: 9.09 k source (divider Thevenin, no cap on CHR_PMP_VMON). 239.5 cycles = 4.79 us at 50 MHz:
 * DS 3.3.30 R_AIN formula allows about 108 k. Calibration needs >= 1 us (RM 11.2.2). */
#define CFG_PUMP_ADC_SMP          7u   /* SMPx 111 = 239.5 cycles */
#define CFG_PUMP_ADC_SMP_SHIFT   15u   /* SMP15 in SAMPTR1 [17:15] */
#define CFG_ADC_SAMPTR1_CALSMP  (7u << 27)  /* SDK ADC_StartCalibration writes this; RM marks [31:24] reserved */
#define CFG_PUMP_ADC_STAB_US      2u   /* tSTAB 1 us (DS Table 3-48) + 2 ADCCLK before calibration */
#define CFG_PUMP_ADC_CAL_TIMEOUT_US 1000u  /* tCAL 2 us at 14 MHz (DS Table 3-48) */
#define CFG_PUMP_ADC_CONV_TIMEOUT_US 100u  /* tCONV 252 cycles = 5.04 us at 50 MHz */
#define CFG_PUMP_VMON_MAX_AGE_MS 50u   /* 'pump' prints only a reading this fresh */
#define CFG_PUMP_BOOT_BUDGET_MS   5u

/* Output current from the 20 mOhm shunt: TPC51701 IN2, net INA_IN_LOW (CS 3: names track gain, read backwards).
 * It carries the whole output current in every range. INA240A1 x 20 on 20 mOhm = 0.4 V/A on the INA_REF pedestal. */
#define CFG_ADC_CH_SHUNT_20MR     2u
#define CFG_INA_REF_UV        50080u   /* INA_REF pedestal (CS 3a) */
#define CFG_SHUNT_20MR_UV_PER_MA 400u
#define CFG_IOUT_PERIOD_MS        2u   /* stream off only: each IN2 read takes the one ADC from OVP. Streaming: every sample, every pass */
#define CFG_IOUT_AVG_SHIFT       12u   /* mean for the no-load checks: time constant 2^12 us = 4 ms */
#define CFG_IOUT_SHOW_SHIFT      15u   /* mean for the display: 33 ms, one frame */
#define CFG_IOUT_MAX_AGE_MS      10u   /* older = no reading */
#define CFG_PUMP_OFF_MAX_MA      20u   /* 'pump 0' refused above this with K1 closed (TEST-PLAN 7.10, hazard 1) */
#define CFG_PUMP_K1_MIN_MV     5000u   /* K1 closes only with CHR_PMP_VCC this far over OUT+ (S7 7.3b: +10.46 V up) */

/* S8 range comparators (board/RangeCmp) */
#define CFG_RANGECMP_LOG        256u  /* edge ring, power of two */
#define CFG_RANGECMP_PRINT_MAX  64u   /* edges printed per 'cmp' */
#define CFG_SWEEP_US_DEFAULT    4000u /* us per VSET code: 47 uF x 0.24 mV / 4 ms = 2.8 uA displacement */
#define CFG_SWEEP_US_MIN        200u

/* S8 mid hold: HIGH_CMP chatter at the LOW/MID boundary (about 0.35-0.43 mA) holds MID, IN1 decides the release */
#define CFG_ADC_CH_SHUNT_2R       1u     /* TPC51701 IN1 = INA_IN_MID: 2 R shunt amplifier, 40 V/A on INA_REF */
/* The comparator holds below run only with the sample stream stopped by hand or no calibration: the software range
 * decides otherwise. Their times are those of the comparators' own RC filters. */
#define CFG_HOLD_EDGES            6u     /* HIGH_CMP edges ... [I] */
#define CFG_HOLD_WINDOW_MS       50u     /* ... within this: chatter [I] (bench: bursts every 6-12 ms, ~160 Hz) */
#define CFG_HOLD_SETTLE_MS       10u     /* IN1 reads ignored after the hold engages: ms-long range transient [I] */
#define CFG_HOLD_AVG             64u     /* IN1 reads per average: 4-6 mV per read -> ~0.7 mV [I] */
#define CFG_HOLD_AVG_PERIOD_US  500u     /* one IN1 read at most this often: ADC left to OVP and IN2 */
#define CFG_HOLD_REL_LO_UV    63000u     /* IN1 average below: clearly LOW, release [I] to be calibrated */
#define CFG_HOLD_REL_HI_UV    72000u     /* IN1 average above: clearly MID, release [I] to be calibrated */
#define CFG_HOLD_RETRY_MS      250u     /* release anyway after this, doubled while chatter returns */
#define CFG_HOLD_RETRY_MAX_MS 4000u
#define CFG_HOLD_REARM_X         4u     /* chatter back within CFG_HOLD_WINDOW_MS x this of a retry: double */
#define CFG_HOLD_QUIET_MS     2000u     /* quiet this long after a release: backoff back to CFG_HOLD_RETRY_MS */

/* S8 high hold: MID_CMP chatter at the MID/HIGH boundary (bench 2026-12-14: ~27.5-33 mA, ~65 flips/s at 30 mA)
 * holds HIGH; same CFG_HOLD_EDGES / _WINDOW_MS / _SETTLE_MS / _AVG / _AVG_PERIOD_US / retry and backoff constants */
#define CFG_HOLD_HI_REL_MA       24u     /* IN2 (INA_IN_LOW, 20 mR) average below: load left the band, release [I] to be calibrated */
#define CFG_HOLD_HI_WINDOW_MS    150u    /* MID_CMP chatter: CFG_HOLD_EDGES edges within this; bench 2026-12-14 ~65 flips/s at 30 mA */
#define CFG_HOLD_HI_SETTLE_MS     50u    /* IN2 reads ignored after the high hold engages: output and load recover first [I] */
#define CFG_HOLD_HI_MID_MS         5u    /* high release: forced MID this long so the 2 R amp filter (HIGH_CMP) sees the current [I] */
#define CFG_HOLD_HI_MID_MAX_MA    40u    /* forced MID step only at or below this (40 mA x 2 R = 80 mV); above, MID_CMP picks HIGH [I] */
#define CFG_HOLD_HI_FAST_N         8u    /* high hold fast release: running average of the last this many IN2 reads [I] */
#define CFG_HOLD_HI_FAST_MA       12u    /* ... below this: load dropped (DUT asleep), release at once via forced MID [I] */
#define CFG_HOLD_MID_FAST_N        8u    /* mid hold fast release: running average of the last this many IN1 reads [I] */
#define CFG_HOLD_MID_FAST_UV   56000u    /* ... below this (~0.15 mA on INA_IN_MID): load dropped, release at once [I] */

/* Limits of the software auto-range. Off until the zero-load tables are calibrated ('cal step zl'). */
#define CFG_FINE_LOW_UA             400   /* default limit of LOW (owner 12-16): 80 mV over the 200 R */
#define CFG_FINE_LOW_SUM_UA         550   /* load + zero-load current in the 200 R at most: under full scale */
#define CFG_FINE_LOW_WIDE_NA  575000u     /* wide limit, raw reading: just under full scale (0.61 mA) */
#define CFG_FINE_MID_UA           40000   /* default limit of MID (owner 12-16): 80 mV over the 2 R */
#define CFG_FINE_MID_SUM_UA       52000
#define CFG_FINE_MID_WIDE_NA  58000000u   /* full scale 61 mA; hardware limit while OUT+ recharges after LOW */
#define CFG_SOFT_RECHARGE_NS      48000   /* 47 uF nominal through the 2 R: decay of the reading after LOW [V] 26.53 */
#define CFG_FINE_IN_PCT              90   /* engage under this much of the limit: no back and forth at the edge */
#define CFG_FINE_STALE_MS            10u   /* no new reading this long: no hold */

/* Software auto-range (board/SoftRange.h, RangeCmp): up by the range trip, down by the newest samples */
#define CFG_SOFT_SLOW_HALVES        128u  /* just under the limit the sample noise is wider than the room: mean over 0.64 ms, updated every 5 us */
#define CFG_SOFT_MID_HALVES           3u  /* out of HIGH 47 uF feeds the load through the 2 R at first: 15 us of samples before LOW */
#define CFG_SOFT_DECAY_Q16        62141u  /* exp(-5 us / 94 us) x 65536: 47 uF and 2 R, per pair of samples */
#define CFG_SOFT_FAST_PCT            60   /* fast way down: under this much of the limit ... */
#define CFG_SOFT_FAST_LOW_UA        160   /* ... and at least this far under it, 5 times the MID noise */
#define CFG_SOFT_QUICK_PCT           40   /* quick way out of MID, on 1 or 2 samples: under this much of the limit ... */
#define CFG_SOFT_QUICK_LOW_UA       240   /* ... and at least this far under it, 5 times the MID noise of one sample */
#define CFG_SOFT_FAST_MID_UA      20000   /* ... the same for HIGH to MID, 6 times the HIGH noise at 15 V */
/* A bypass FET turns off slowly: its gate empties through 470 k (200 R) or 220 k (2 R) [V] 26.124: 3.7 ms after the pins
 * said LOW the 200 R still read 0. Until then the coarser shunt is read: it carries the whole current all the time. */
#define CFG_GATE_OFF_LOW_US        6000u
#define CFG_GATE_OFF_MID_US        3000u
#define CFG_SETTLE_LOW_UA           300   /* trip while the gate empties: the limit plus 6 times the noise of one MID sample */
#define CFG_SETTLE_MID_UA         20000   /* ... the same with HIGH samples */
#define CFG_SOFT_WINDOW_NS          200u  /* the sample goes on to the window this long after it reached TIM1 */
#define CFG_DMA2_WINDOW_CH            6u  /* DMA2 ch6: TIM1 CH4CVR to the window of 4 samples, circular */
#define CFG_DMAREQ_TIM12_CH2         58u  /* RM Table 10-2 */
#define CFG_RLIM_LOW_MIN_UA         200   /* settable limits ('range limit'); the ceiling is the ADC full scale */
#define CFG_RLIM_LOW_MAX_UA         450
#define CFG_RLIM_MID_MIN_MA          20
#define CFG_RLIM_MID_MAX_MA          50
#define CFG_RTIME_BACK             1000u  /* 'range time': samples searched back for the first one over the limit (2.5 ms) */
#define CFG_RTIME_SHOWN             100u  /* ... and shown before it at most, in frames */
#define CFG_RTIME_AFTER              12u  /* ... and shown after the switch */

/* F20 range trip (board/RangeTrip.h): every current sample goes by DMA into TIM1's compare, TIM1 drives the pin */
#define CFG_TIM1_AF                   1u  /* PA11 = TIM1_CH4 AF1 (DS pin table) [V] */
#define CFG_TRIP_EXTI_BIT            11u  /* PA11's line: the pin falling is the trip interrupt */
#define CFG_TRIP_RELOAD_CNT           8u  /* TIM3 reloads TIM1 this often: 40 ns, the limit is sharp to 8 codes (0.08 uA in LOW) */
#define CFG_TRIP_SETTLE_READS        16u  /* pin reads after a register write in the boot test: over 2 reloads */
#define CFG_TRIP_TEST_LO            100u  /* boot test of the compare: at and over these limits */
#define CFG_TRIP_TEST_HI          40000u
#define CFG_DMA2_TRIP_CH              5u  /* DMA2 ch5: current sample to TIM1 CH4CVR */
#define CFG_DMAREQ_TIM12_CH1         57u  /* RM Table 10-2 */
#define CFG_TRIP_ARM_NS               0u  /* the next sample, however near: its copy can run late, never early. More than 0 can ask
                                          for over one TIM12 round, then it copied 20 ms old samples [V] 12-16 */

/* ============================================================ */
/*  F23/F24 display: ILI9488 (ER-TFT035-6) on FSMC bank 1,       */
/*  8080 8-bit, RGB565. board/LcdBus_h417, board/Display,        */
/*  src/display (portable). reports/F23-F24-board-report.md       */
/* ============================================================ */
#define CFG_LCD_W                 320u   /* panel native width (portrait) */
#define CFG_LCD_H                 480u
#define CFG_LCD_ROTATION            1u   /* 0..3; 1 = landscape 480 x 320 (DISPLAY-UI-SPEC). MADCTL table in Ili9488.cpp */
#define CFG_LCD_BGR                 1u   /* MADCTL D3: panel colour filter order [I] bench check: 'lcd screen bars' */
#define CFG_LCD_INVERT              0u   /* 1 = INVON (21h) [I] bench check: 'bars' white must read white */
#define CFG_LCD_BYTE_ORDER          0u   /* bytes per pixel on the bus: 0 = R,G,B (ILI9488 4.7.3.2), 1 = B,G,R [I] */
/* OPT-V3F: the panel refresh is the frame clock (one frame per TE edge), so it must be at least 30 Hz. FRS 0001 gave
 * 29.17 Hz with TE (F23 note): under 30 fps. FRS 0010 = 32.17 Hz nominal, about 30.9 Hz with TE [I] (ILI9488 5.3.2).
 * [HW] 'lcd te' must read >= 30.0 Hz; if not, 0x30 (34.29 Hz nominal). */
#define CFG_LCD_FRMCTR1          0x20u   /* B1h p1: FRS 0010, DIVA 00 */
#define CFG_LCD_RTNA             0x11u   /* B1h p2: default */
#define CFG_LCD_RESET_LOW_MS        1u   /* tRW >= 10 us (ILI9488 13.4) */
#define CFG_LCD_RESET_WAIT_MS     120u   /* tRT <= 120 ms (ILI9488 13.4) */
#define CFG_LCD_SLPOUT_WAIT_MS    120u   /* 5 ms min before the next command (ILI9488 5.2.13); 120 ms before DISPON */
/* ---- OPT-V3F display (12-15): band drawing, no frame buffer. src/display/Frame.h, reports/OPT-V3F-display-report.md */
#define CFG_LCD_BAND_PX        15360u   /* pixels per band buffer, two buffers (60 KB): 48 panel rows of 320. Bench
                                           (tools/rv32cycles): full redraw 14-20 ms at 200 MHz, 24 rows 15-22 ms */
#define CFG_LCD_SCAN_ORDER         1u   /* 1 = bands in the panel's refresh order (MADCTL without MV): no tearing.
                                           0 = logical rows with the rotation in MADCTL (F23) [HW] */
#define CFG_LCD_FRAME_BUDGET_US 25000u  /* owner: 30 fps with >= 20 % margin. Frames over it are counted */
#define CFG_LCD_TE_FALLBACK_US  33333u  /* no TE edges seen: one frame per this */
#define CFG_SHOT_SEQ_MS         3000u   /* 'shot' bands: no next request for this long ends the sequence */
/* ---- end OPT-V3F band drawing ---- */

/* FSMC bank 1 NE1 = CSX (PD7), NWE = WRX (PD5), A19 = D/CX (PE3), D0-D7. All AF12 (DS0 AF table). RD is tied high. */
#define CFG_LCD_FSMC_AF            12u
#define CFG_LCD_CMD_ADDR   0x60000000u   /* D/CX = A19 low */
#define CFG_LCD_DATA_ADDR  0x60080000u   /* D/CX = A19 high: 8-bit bus, HADDR[25:0] 1:1 (RM Table 40-3) */
/* ---- OPT-V3F display (12-15): bus timing. reports/OPT-V3F-display-report.md ----
 * Mode 1 write (RM 40.4, Fig 40-4), one HCLK = 10 ns at 100 MHz, 5 ns at 200 (FMC on HCLK: RM 3.3.1 Figure 3-2):
 * ADDSET with NWE high, DATAST with NWE low, then 1 HCLK hold. Cycle = ADDSET + DATAST + 1. No BUSTURN between two
 * writes to the same bank (RM BTR BUSTURN). ILI9488 17.4.1 limits against 2 + 2 + 1 = 5 HCLK = 50 ns (20 MB/s):
 *   twc >= 30: 50 ns   twrl >= 15: DATAST 20 ns   twrh >= 15: hold + ADDSET 30 ns   tcs >= 15: ADDSET 20 ns
 *   tdst >= 10: DATAST 20 ns   tdht >= 10: hold 10 ns (as before).
 * Every line passes the 74LVC16244A (tpd 1.5-4.5 ns at 3.3 V, output skew <= 1 ns, NXP datasheet [I]) and 100 R into
 * the 120 mm FFC: edges shift together, pulse widths lose about 1-3 ns [I]. twrl 20 ns keeps 5 ns over the limit. [HW]
 * Fallback if 'lcd screen bars' shows wrong pixels: ADDSET 2 DATAST 3 (60 ns), then 3 / 5 (90 ns, the F23 value). */
/* ADDSET and DATAST from these phase times (2 / 2 at 100 MHz, 4 / 4 = 45 ns per byte at 200 MHz). */
#define CFG_LCD_ADDSET_NS          20u   /* tcs >= 15 ns + 5 ns for the buffer and FFC */
#define CFG_LCD_DATAST_NS          20u   /* twrl >= 15 ns + 5 ns */
#define CFG_LCD_TDHT_NS            10u   /* ILI9488 17.4.1 data hold; the FMC holds 1 HCLK (RM Fig 40-4) */
#define CFG_LCD_HCLK_NS     (1000000000u / CFG_HCLK_HZ)
#define CFG_LCD_ADDSET     ((CFG_LCD_ADDSET_NS + CFG_LCD_HCLK_NS - 1u) / CFG_LCD_HCLK_NS)
#define CFG_LCD_DATAST     ((CFG_LCD_DATAST_NS + CFG_LCD_HCLK_NS - 1u) / CFG_LCD_HCLK_NS)   /* RM: > 0 in mode 1 */
#define CFG_LCD_BUSTURN             1u   /* only between different banks or read/write: never inside a stream */
#define CFG_LCD_BYTE_NS   ((CFG_LCD_ADDSET + CFG_LCD_DATAST + 1u) * CFG_LCD_HCLK_NS)   /* 50 ns, 45 ns at 200 */
/* ---- end OPT-V3F bus timing ---- */
#define CFG_LCD_DMA_WORDS           1u   /* 1 = 32-bit DMA beats, FMC splits each into 4 byte writes, ascending address (RM 40.3) */

/* DMA2 ch1: memory to FSMC, MEM2MEM (no request), fixed destination = the data address (RM 10.2). Own controller
 * since F27 (12-14): on DMA1 ch7 the FSMC beats made the V5F's SPI2 RX DMA miss a byte (overrun, bus froze). */
#define CFG_DMA_LCD_CH              1u

/* TE: panel tearing output on PD8, EXTI line 8, rising edge. EXTI15_8 is one interrupt line shared with RDY_AD, so it
 * belongs to V5F (board/Ads1115), which counts line 8 into the mailbox for the V3F. */
#define CFG_LCD_TE_RATE_MS       1000u   /* 'lcd te' rate window */
#define CFG_LCD_FRAME_MS           33u   /* V3F: live screen at 30 fps, drawn when a value changed */
#define CFG_LCD_FAULT_RGB565   0xB000u   /* no fonts: the whole panel this solid colour (dark red), no text */

/* F24 shot: framebuffer to the PC over the console UART (USART7, DMA). Pieces of this many bytes. */
#define CFG_SHOT_CHUNK           4096u   /* <= 65535 (DMA CNTR); CRC is computed this many bytes per pass */

/* ============================================================ */
/*  F21 Fold short guard, supply-drop fault (board/Protect)     */
/*  F22 LDO power limit (owner 2026-12-17)                        */
/* ============================================================ */
#define CFG_ILIM_TRIP_MARGIN_MA    15u   /* over the applied limit by more than this: counts [I] CC offset is +3 mA (S9.1b) */
#define CFG_ILIM_TRIP_SLOW_US    5000u   /* ... for this long: trip. A load that snaps on overshoots the limit for over 1 ms (26.92). Owner 12-17 */
#define CFG_ILIM_FAST_MA          500u   /* over the limit by more than this: a hard overload */
#define CFG_ILIM_TRIP_MS            1u   /* ... trips after this. The CC loop needs up to 1 ms to take over (S11 11.1) */
#define CFG_ILIM_SAMPLE_US        250u   /* stream off only: IN2 read period while the guard is armed, the ADC is shared with OVP */
#define CFG_ILIM_AVG_SHIFT         8u   /* guard filter, 256 us: CC loop ripple is no short. Every sample goes in as it lands */
#define CFG_RAMP_RATE_US         250u   /* one ramp rate step per this: the output needs the time to answer the last one */
#define CFG_ILIM_MAX_GAP_US       600u   /* a longer hole between reads restarts the count */
#define CFG_ILIM_HOLDOFF_US      5000u   /* after the limit drops by the step below: the loop needs time */
#define CFG_ILIM_HOLDOFF_STEP_MA   20u

/* F22: the LDO gets VPRE - VLDO times the current. VPRE follows VLDO down to its floor, so under about 3 V out the heat
 * at 3 A goes over what the heatsink takes (83 C settled at 5.3 W, S9 9.6). */
#define CFG_LDO_P_MAX_MW         5000u   /* owner 12-17 */
#define CFG_LDO_P_MIN_MW         1000u   /* lowest the console takes */
#define CFG_LDO_P_AVG_SHIFT        17u   /* mean over 131 ms: a load that starts or a capacitor that charges is no heat. Every
                                            sample goes in as it lands, the LDO and heatsink take seconds to warm up */
#define CFG_LDO_P_DT_MAX_US      2000u   /* a longer hole between readings counts as this */
#define CFG_LDO_P_STEP_MA           4u   /* the limit moves in steps of at least this: 5 codes of the ISET DAC */
#define CFG_VPRE_FLOOR_MV        4800u   /* R103 to R105 (CURRENT-SPEC) */
#define CFG_LDO_DROP_MIN_MV       400u   /* VPRE over VLDO when it tracks */

#define CFG_SUPPLY_LOW_MV       17000u   /* 24 V input under this with the buck on: fault [I] buck needs 15.8 V + dropout */
#define CFG_SUPPLY_HYST_MV        500u   /* back above LOW + this: re-armed */
#define CFG_SUPPLY_PERIOD_MS       10u   /* TPC51701 read: each one takes an OUT+ sample from OVP. PA6 (RailMon) watches all the time */
#define CFG_SUPPLY_RAIL_MS          2u   /* PA6 under CFG_SUPPLY_LOW_MV this long: fault. Over the dip of a load step [I] */
#define CFG_SUPPLY_MAX_AGE_MS     100u   /* a reading older than this is not used */
#define CFG_SUPPLY_OK_MS            CFG_SUPPLY_RAIL_MS   /* PSU_OK low this long: fault. Same 24 V input as PA6, same load step dip */
#define CFG_SUPPLY_PG_MS           30u   /* PG_LMR low this long after it was high: fault (tracking dip is 9 ms, S4) */

/* ============================================================ */
/*  V3F SD card (v3f/SdCard, v3f/Fat32, v3f/SdFonts): FONTS.BIN  */
/*  The card pins (SD_CLK PC12, SD_CMD PD2, SD_D0-D3 PC8-PC11)   */
/*  are the SDMMC controller's default map (DS Table 2-2-12, RM  */
/*  9.2.11.5 SDMMC_RM = 00). The SDIO block cannot reach them.   */
/*  SDCLK = SYSPLL_SEL / DIV (high speed) or / DIV / 64 (RM 33.3.12) */
/* ============================================================ */
#define CFG_SD_DIV_INIT            16u   /* low-speed mode: 400 MHz / 16 / 64 = 390.6 kHz, under 400 kHz */
#define CFG_SD_DIV_RUN             16u   /* high-speed mode: 400 MHz / 16 = 25 MHz, SD default speed */
#define CFG_SD_INIT_MAX_HZ     400000u   /* SD 4.2 identification clock */
#define CFG_SD_RUN_MAX_HZ    25000000u   /* SD default speed */
#define CFG_SD_DIV_FAST             8u   /* 400 MHz / 8 = 50 MHz, SD high speed (CMD6) */
#define CFG_SD_FAST_MAX_HZ   50000000u   /* SD high speed */
#define CFG_SD_TOCNT               15u   /* data timeout, the longest: 15 x 4194304 clocks (RM 33.3.5), >= 157 ms on any clock; SD read access <= 100 ms */
#define CFG_SD_POWER_MS             2u   /* 74 clocks at 390 kHz = 0.19 ms after the clock starts (SD 6.4.1) */
#define CFG_SD_CMD_TIMEOUT_MS      20u   /* a command with no flag by then: the card is gone */
#define CFG_SD_ACMD41_MS         1000u   /* the card leaves busy within this (SD spec: 1 s) */
#define CFG_SD_ACMD41_RETRY_MS     10u
#define CFG_SD_READ_TIMEOUT_MS   1500u   /* one read command, all its blocks */
#define CFG_SDT_READ_BLOCKS     16800u   /* 'fonts test': 8.6 MB read */
#define CFG_SDT_REGIONS            16u   /* ... and 16 x 60 KB written, twice each */
#define CFG_SD_MAX_BLOCKS         128u   /* blocks per read command: 64 KB */
/*  Clips from the SD card (v3f/Play): 320 x 480 RGB565 = 600 blocks a frame, 9.2 MB/s at 30 frames a second */
#define CFG_PLAY_PIECE_BLOCKS      60u   /* one LCD DMA transfer: 48 panel rows, 1.4 ms */
#define CFG_PLAY_PIECES             8u   /* ring = 240 KB, 27 ms of 30 fps: rides over the card's slow moments */
#define CFG_PLAY_START_BLOCKS     420u   /* in RAM before a frame starts; the card brings the rest while it goes out */
#define CFG_PLAY_START_SLOW       180u   /* the same on a slow panel: only its own row scan must not catch up */
#define CFG_PLAY_SLOW_US        27000u   /* panel refresh time from which that holds: 600 blocks at 25 MHz take 28 ms */
#define CFG_PLAY_READ_BLOCKS      120u   /* one card read: long, so the wait before it counts little */
#define CFG_PLAY_EXTENTS          256u   /* pieces a clip may be split into on the card */
#define CFG_PLAY_RETRIES            3u
#define CFG_PLAY_STEPS             16u   /* panel steps a pass */
#define CFG_PLAY_FPS100_MIN       100u
#define CFG_PLAY_FPS100_MAX      3000u
#define CFG_FONT_PACK_MAX       49152u   /* V3F RAM for FONTS.BIN (46,631 B today), a multiple of 512. OPT-V3F: 64 -> 48 KB;
                                           a bigger pack loads as "file too big": raise this with it */
#define CFG_FONT_FILE_NAME   "FONTS   BIN" /* 8.3 directory name in the root */


/* ============================================================ */
/*  S12 / F14 board/Acq - TPC51701 continuous acquisition        */
/*  TIM9_CH3 drives CNV on ADC_CONVERSION (PB12, AF8). TIM4 CC1, */
/*  in step with it, writes the next CFG word (DMA1 ch7); the    */
/*  SPI2 RX DMA (DMA1 ch8) fills a ring in DTCM. TIM10 counts    */
/*  TIM9 periods. reports/S12-acq-report.md                      */
/* ============================================================ */
#define CFG_ACQ_SPS              800000u  /* aggregate, 2-channel scan: 400 kSPS each (decided 2026-10-15) */
#define CFG_TIM9_AF                   8u  /* PB12 = TIM9_CH3 AF8 (DS alternate function table) [V] */
#define CFG_ACQ_TIM_HZ      CFG_HCLK_HZ   /* TIM9 / TIM10 on HB2 = HCLK, PPRE2 0xx (RM RCC_CFGR0) */
#define CFG_ACQ_PERIOD_CNT  (CFG_ACQ_TIM_HZ / CFG_ACQ_SPS)   /* 125 counts = 1.25 us (250 at 200 MHz) */
#define CFG_ACQ_NS_CNT(ns)  (((ns) * (CFG_ACQ_TIM_HZ / 1000000u) + 999u) / 1000u)   /* ns to timer counts, rounded up */
/* Read after conversion (TPC51701 ds Fig 7, no busy indicator): CNV rises at count 0 (conversion N starts) and stays
 * high past tCONV max, so the busy indicator is off; its fall puts the MSB of N on SDO (tEN 20 ns) and the TIM4 CC1
 * DMA request starts the 16-clock frame that reads N and writes the CFG for N+1. Read during conversion fails: the frame
 * must end within tDATA 263 ns of the CNV rise (F28 12-15: every code read ~0). */
#define CFG_ACQ_CNV_HIGH_NS         680u  /* CNV high: tCONV 668 ns max + 12 (TPC51701 ds timing table) */
#define CFG_ACQ_CNV_HIGH_CNT  CFG_ACQ_NS_CNT(CFG_ACQ_CNV_HIGH_NS)   /* 3 / 6 */
#define CFG_ACQ_SCK_MAX_HZ     50000000u  /* 16 clocks = 320 ns. tSCK >= tDSDO 15 + 2 ns (58 MHz), part max 55 MHz. Needs
                                              SPI2 HSRXEN (RM 23.4.10): mode 0 samples SDO on the rising edge, 10 ns
                                              after the falling edge at 50 MHz, under tDSDO 15 ns */
#define CFG_ACQ_FRAME_BITS           16u  /* 16 data bits out, 14 CFG bits in, RB = 1 (no read-back) */
#define CFG_ACQ_DMA_LAT_NS          200u  /* CC3 to first SCK, DMA + SPI start, budget [I] */
#define CFG_ACQ_QUIET_NS             40u  /* last SCK to the next CNV rise: tQUIET 40 ns min (TPC51701 ds) */
#define CFG_ACQ_DMA_LAT_CNT   CFG_ACQ_NS_CNT(CFG_ACQ_DMA_LAT_NS)   /* 20 / 40 */
#define CFG_ACQ_REQ_GUARD_CNT CFG_ACQ_NS_CNT(100u)   /* a DAC pause starts and ends at least this long before the CNV fall */
#define CFG_ACQ_QUIET_CNT     CFG_ACQ_NS_CNT(CFG_ACQ_QUIET_NS)     /* 20 / 40 */
#define CFG_ACQ_CFG_RB                1u  /* CFG bit 0: 1 = no read-back */
#define CFG_ADC_CH_GND                5u  /* IN5 on GND: the lag probe's zero */
#define CFG_ACQ_RING              16384u  /* frames per ring, power of 2: 20.5 ms at 800 kSPS */
#define CFG_ACQ_FILL_GUARD            8u  /* CFG words are written at least this many frames ahead of the DMA */
#define CFG_ACQ_FILL_STEP            16u  /* ... this many at a time with interrupts off: a range change never waits for more */
#define CFG_ACQ_FILL_AHEAD         4096u  /* ... and at most this many (5.1 ms). A late pass leaves the plan of the last lap: wrong channel [V] 26.125 */
#define CFG_ACQ_FILL_NEAR           512u  /* a range change rewrites this many at once, task() the rest */
#define CFG_ACQ_PASS_MAX           8192u  /* frames the reader takes per task() pass */
#define CFG_ACQ_LAG                   2u  /* frames from a CFG word to its data: 2 measured (F28, read after conversion); the probe measures it */
#define CFG_ACQ_LAG_MAX               4u
#define CFG_ACQ_PROBE_AT             16u  /* lag probe: one IN4 word at this frame, IN5 (GND) in the others */
#define CFG_ACQ_PROBE_MIN_CODE    16384u  /* IN4 at 24 V in = 2.0 V = 52 k codes; GND reads near 0 */
#define CFG_ACQ_RESUME_DROP           3u  /* frames dropped after a start or a DAC pause: the pipeline refills */
#define CFG_ACQ_PAUSE_LONG            8u  /* periods: a DAC pause is 4 to 6, longer ones are counted ('acq') */
#define CFG_ACQ_DUE_WAIT             12u  /* a DAC write waits this many frames at most while a range change is due: 15 us */
#define CFG_ACQ_SWITCH_GUARD          2u  /* range change: the new channel's words go in this many frames ahead of the DMA */
#define CFG_ACQ_RANGE_SETTLE          8u  /* current samples dropped after a range change (10 us) [I] */
#define CFG_ACQ_SAT_CODE          65000u  /* a current code at or over this is out of range */
#define CFG_ACQ_EPOCHS              128u  /* range changes queued for the reader, power of 2 */
#define CFG_ACQ_RESUMES              64u  /* DAC pauses queued for the reader, power of 2 */
#define CFG_ACQ_CONT_MAX     0x40000000u  /* longest unbroken stretch reported, frames (22 min). Frame numbers are compared in 31 bits */
#define CFG_ACQ_READ_TIMEOUT_US    2000u  /* a single read is served from the stream within this, else no reading */
#define CFG_ACQ_PAUSE_MAX_US        200u  /* a DAC pause longer than this: fault, acquisition stops, the bus goes back */
#define CFG_ACQ_START_TIMEOUT_MS     20u  /* the bus and the converter free within this, and the probe done */
#define CFG_ACQ_GAP_CHECK_MS        100u  /* self check of two hardware counters: a gap stays counted, however late it is compared */
#define CFG_ACQ_NOISE_LEN {1u, 2u, 8u, 40u, 400u, 4000u}   /* 'acq noise' block lengths: 400 k, 200 k, 50 k, 10 k, 1 k, 100 SPS */
#define CFG_ACQ_NOISE_MIN_MS        100u
#define CFG_ACQ_NOISE_MAX_MS      20000u
#define CFG_ACQ_LOG_MAX            2048u  /* 'log' snapshot, 4 B a sample */
#define CFG_ACQ_TRIP_STRIDE          7u  /* guard trip trace: every 7th frame, 2048 in 17.9 ms. Odd, so both channels are in it */
#define CFG_ACQ_LOG_LINES_PASS        1u  /* 'log' lines queued per task() pass at most: 8 held the loop over 0.64 ms */
#define CFG_DMA_ACQ_TX_CH             7u  /* DMA1 ch7: CFG words to SPI2 DATAR, on TIM4 CC1 */
#define CFG_DMA_ACQ_RX_CH             8u  /* DMA1 ch8: SPI2 DATAR to the ring, circular */
#define CFG_DMAREQ_TIM4_CH1          20u  /* RM Table 10-2 */
#define CFG_DMAMUX_PARK            0x7Fu  /* mux field value with no request behind it (RM Table 10-2 ends at 123) [I] */
/* Current from each INA240A1 (x 20): pin nV per uA. IN0 INA_IN_HIGH = 200 R, IN1 INA_IN_MID = 2 R, IN2 = 20 mR. */
#define CFG_ADC_CH_SHUNT_200R         0u
#define CFG_SHUNT_200R_NV_PER_UA 4000000u  /* 200 R x 20 = 4 mV/uA, full scale 0.61 mA */
#define CFG_SHUNT_2R_NV_PER_UA     40000u  /* 2 R x 20 = 40 mV/mA (S6) */
#define CFG_SHUNT_20MR_NV_PER_UA     400u  /* 20 mR x 20 = 0.4 V/A (S6) */

/* S13 remote sense (board/Sense) and ADS1115 continuous mode (board/Ads1115), S15 RailMon (board/RailMon) ------ */
#define CFG_ADS_MODE_SINGLE        0x0100u  /* Config bit 8: power-down single-shot mode */
#define CFG_ADS_DR_STREAM              7u   /* DR 111 = 860 SPS: about 0.3 step rms of its own noise [V DS], so a mean resolves far under one step */
#define CFG_ADS_STREAM_CFG(ch) ((uint16_t)(((CFG_ADS_MUX_SE + (ch)) << 12) | ((uint16_t)CFG_ADS_PGA_AIN0 << 9) | (CFG_ADS_DR_STREAM << 5)))   /* AIN0, AIN1: same range */
#define CFG_ADS_OUT_UV_STEP          500   /* one code at OUT+ or SENSE+: 62.5 uV x 8 */
#define CFG_ADS_STOP_MS               10u   /* after the stop write: the running conversion ends (7.8 ms + margin) [I] */
#define CFG_ADS_STREAM_TIMEOUT_MS     50u   /* no RDY_AD edge this long: stream lost */
#define CFG_SENSE_MAX_DROP_V           1u   /* most the loop adds to VSET, V at OUT+ [I]; more = leads off */
#define CFG_SENSE_MAX_DROP_MV   (CFG_SENSE_MAX_DROP_V * 1000u)
#define CFG_SENSE_GAIN_PCT            50u   /* each step removes this % of the error [I] */
#define CFG_VTRIM_N                  512u   /* local: readings behind the one nudge after a new set voltage, 0.6 s. Slow ADC step 0.5 mV */
#define CFG_VTRIM_REMOTE_N           128u   /* remote: per correction, the lead drop follows the load */
#define CFG_VTRIM_FIRST_MS          1000u   /* from the end of the ramp to the first reading: the tap capacitor creeps, after 0.3 s it was up to 0.9 mV out [V] */
#define CFG_VTRIM_FIRST_MS_PER_V     200u   /* and this much more per volt stepped: the creep follows the step, 11 V down left 0.35 mV after 1 s [V] */
#define CFG_VTRIM_HOLD_N            1024u   /* locked: mean of 1.2 s */
#define CFG_VTRIM_RELEASE_UV        1000   /* owner 12-16: one nudge, then keep it. Moved again only when OUT+ is 1 mV or more off the set voltage */
#define CFG_VTRIM_RELEASE_TIMES        2u   /* local: that many means in a row */
#define CFG_VTRIM_AIM_UV             150   /* aim on the readback; the Keithley then reads about +0.25 mV (owner 12-16: 0 to +0.5 mV) */
#define CFG_VTRIM_LO_UV               10   /* no step while the mean is between LO and HI: one DAC code is 239 uV, so no hunting */
#define CFG_VTRIM_HI_UV              290
#define CFG_VTRIM_MIN_MV             100u  /* under this OUT+ is near its 70 mV floor */
#define CFG_VTRIM_MAX_MV              60   /* most the loop moves OUT+ without sense leads; a larger error is a limit or a fault, not drift */
#define CFG_VTRIM_KEEP_PPM           400   /* most of the learned correction carried to the next setpoint: warm-up drift is 200 ppm [V] */
#define CFG_VTRIM_FULL_CODES          20   /* remote: corrections up to 5 mV go in one step, larger ones by CFG_SENSE_GAIN_PCT */
#define CFG_VTRIM_LEARN_MV          2000u  /* drift learned from here up: one DAC code is 120 ppm of 2 V */
#define CFG_SENSE_OVP_GUARD_MV       500u   /* OUT+ never trimmed above the OVP limit minus this */
#define CFG_SENSE_MIN_OUT_MV         500u   /* setpoint under this: no correction */
#define CFG_SENSE_MAX_AGE_MS         100u   /* stream sample older than this: ADS lost */
#define CFG_SENSE_RETRY_MS          2000u   /* after a fallback to local: try the leads again */
#define CFG_SENSE_DROP_PERIOD_MS    1000u   /* AIN0-AIN2 scan for the lead-drop display */
#define CFG_SENSE_SAT_CODE         32700u   /* ADS code at or over this: pin at full scale (leads open) */
#define CFG_RAILS_ADC_CH               6u   /* PA6 = ADC_IN6 on ADC2 */
#define CFG_RAILS_SMP_SHIFT           18u   /* SMP6 in SAMPTR2 [20:18] */
#define CFG_RAILS_MAX_AGE_MS          50u
#define CFG_RAILS_BOOT_BUDGET_MS       5u
#define CFG_RAILS_DIV_PPM          83326u   /* PSU_VMON = 24 V x 100 k / 9.09 k, buffer (x0.0833) [V NL] */
#define CFG_RAILS_XCHECK_MV         1000u   /* PA6 and TPC51701 IN4 further apart than this ... */
#define CFG_RAILS_XCHECK_MS          500u   /* ... for this long: fault RAILS */
#define CFG_RAILS_XCHECK_MIN_MV     5000u   /* only checked above this */
/* S17 front-panel link: USART2, PA2 TX / PA3 RX AF7, 1 Mbaud, DMA2 ch2 TX and ch3 RX (DMA1 is full). DATA/PANEL_LINK.md */
#define CFG_PANEL_BAUD             1000000u
#define CFG_PANEL_AF                  7u   /* PA2 USART2_TX, PA3 USART2_RX (DS alternate function table) [V] */
#define CFG_DMA2_PANEL_TX_CH          2u   /* DMA2 ch2: USART2 TX, one frame at a time */
#define CFG_DMA2_PANEL_RX_CH          3u   /* DMA2 ch3: USART2 RX, circular */
#define CFG_DMAREQ_USART2_TX         87u   /* RM Table 10-2 */
#define CFG_DMAREQ_USART2_RX         88u
#define CFG_PANEL_RX_RING           256u   /* power of 2; 2.5 ms of line at 1 Mbaud */
#define CFG_PANEL_PAYLOAD_MAX        32u   /* type + payload bytes in a frame */
#define CFG_PANEL_VER                 2u   /* protocol version in HELLO. 2: theme, brightness, buzzer, fan, STATUS */
/* Link v2 settings (PANEL-H417-BRIEF.md section 3). Kept in the EEPROM, sent again on every panel HELLO. */
#define CFG_PANEL_THEMES             12u   /* theme ids 0 to 11, 0 = brand */
#define CFG_PANEL_THEME_CUSTOM     0xFFu   /* THEME payload: own effect, two colours, period */
#define CFG_PANEL_FX                  8u   /* effect ids 0 to 7 */
#define CFG_PANEL_PERIOD_MIN_MS     200u
#define CFG_PANEL_PERIOD_MAX_MS   60000u
#define CFG_PANEL_BRIGHT_DEF         32u   /* key LED brightness 0 to 255 */
#define CFG_PANEL_FAN_AUTO         0xFFu   /* FAN mode: the panel follows its NTC; 0 to 100 = fixed % */
#define CFG_PANEL_NTC_NONE       0x7FFF    /* STATUS ntc_dC: no sensor */
#define CFG_PSET_ADDR_A          0x0900u   /* panel settings copies, 16 B + 16 B header each (the old settings version 1 slot) */
#define CFG_PSET_ADDR_B          0x0940u
#define CFG_PSET_MAGIC       0x50535431u   /* "PST1" */
#define CFG_PSET_VER                  1u
/* Panel update relay (brief section 4): PANEL.BIN from the SD card, sent with the panel loader's own frames. */
#define CFG_PANEL_FILE_NAME   "PANEL   BIN"   /* 8.3, card root: the panel build's panel_app.bin */
#define CFG_PANEL_IMG_MAX        0xE000u   /* panel firmware range, = BOOT_APP_BYTES in front-panel-v203/include/boot_map.h */
#define CFG_PANEL_UPD_DATA          128u   /* firmware bytes per DATA frame, = BOOT_DATA_BYTES there */
#define CFG_PANEL_TX_MAX  (CFG_PANEL_UPD_DATA + 5u)   /* type + offset + data: the longest frame we send */
#define CFG_PANEL_UPD_ANS_MS       1000u   /* per answer */
#define CFG_PANEL_UPD_END_MS       5000u   /* END: the loader checks the whole CRC and writes the record */
#define CFG_PANEL_UPD_TRIES           3u
#define CFG_PANEL_UPD_READY_MS      500u   /* after the UPDATE answer: the panel resets into its loader */
#define CFG_PANEL_UPD_FILE_MS      5000u   /* V3F reads the file from the card */
#define CFG_PANEL_UPD_HELLO_MS     5000u   /* after BOOT: the new firmware says HELLO */
#define CFG_PANEL_UPD_POLL_MS        20u   /* file state in the mailbox: shared SRAM is never polled faster */
#define CFG_PANEL_UPD_CRC_WORDS      64u   /* image CRC32: words per main-loop pass */
#define CFG_PANEL_UPD_LINE_BYTES   4096u   /* one progress line per this many bytes */
#define CFG_PANEL_HELLO_MS          500u   /* HELLO period while no panel answers */
#define CFG_PANEL_PING_MS          1000u   /* PING period while up */
#define CFG_PANEL_LOST_MS          3000u   /* no frame for this long: link down, FAULT_PANEL */
#define CFG_PANEL_PARTIAL_MS         20u   /* a frame that stops half way is dropped after this */
#define CFG_PANEL_LEDS               25u   /* 24 key LEDs and the POWER LED */

/* S18 logic port and trigger. Trigger on TIM10 CH4 (PF7 AF9): TIM10 counts TIM9 periods, so a timestamp is an
 * acquisition frame (CFG_ACQ_PERIOD_CNT HCLK counts). Capture and pulse run on DMA2 ch4, nothing in an interrupt. */
#define CFG_TIM10_AF                  9u   /* PF7 = TIM10_CH4 AF9 (DS alternate function table) [V] */
#define CFG_DMA2_TRIG_CH              4u
#define CFG_DMAREQ_TIM10_CH4         48u   /* RM Table 10-2 */
#define CFG_TRIG_RING                32u   /* power of 2: 32-bit timestamps */
#define CFG_TRIG_FILTER_NS           80u   /* input filter: rejects pulses under this */
/* IC4F (RM 15.4 CHCTLR2, CKD 0 so fDTS = HCLK): 0011 = 8 samples at HCLK, 0101 = 8 at HCLK / 2, 0111 = 8 at / 4 */
#define CFG_TRIG_FILTER   (8000u / (CFG_HCLK_HZ / 1000000u) >= CFG_TRIG_FILTER_NS ? 3u : \
                           16000u / (CFG_HCLK_HZ / 1000000u) >= CFG_TRIG_FILTER_NS ? 5u : 7u)   /* 3 / 5 */
#define CFG_TRIG_FILTER_CLKS (CFG_TRIG_FILTER == 3u ? 8u : CFG_TRIG_FILTER == 5u ? 16u : 32u)
#define CFG_TRIG_LEAD_CNT             8u   /* a pulse starts at least this many frames ahead (10 us) */
#define CFG_TRIG_MIN_WIDTH_CNT        2u   /* the DMA rewrites the compare value between the two edges */
#define CFG_TRIG_OUT_DEFAULT_US      10u

/* ============================================================ */
/*  S15-PD / F18 board/UsbPd - USB-C PD sink, 21 V 3 A only      */
/*  On-chip USBPD (RM ch. 24), CC1 PB3 / CC2 PB4 AF4 (DS Table   */
/*  2-2-17). TIM6 one-shot times the GoodCRC reply. Owner lock   */
/*  2026-11-14: any other offer is refused, output stays off.    */
/*  reports/S15-usbpd-report.md                                  */
/* ============================================================ */
#define CFG_PD_MV                 21000u  /* the one contract voltage (locked) */
#define CFG_PD_MA                  3000u  /* the one contract current (locked) */
#define CFG_PD_5V_MA                500u  /* refusal: vSafe5V request with Capability Mismatch, MCU only */
#define CFG_PD_CC_AF                  4u  /* PB3 = CC1, PB4 = CC2, AF4 (DS Table 2-2-17) */
#define CFG_PD_BIT_HZ            300000u  /* BMC 300 kbps (PD spec fBitRate 270-330 k) */
/* RM 24.2.3: TX count = HCLK / bit rate / 2, RX count = HCLK / bit rate / 4 x 3, minus 1 as in the WCH header */
#define CFG_PD_TX_CNT  ((CFG_HCLK_HZ / CFG_PD_BIT_HZ + 1u) / 2u - 1u)        /* 167 - 1: 299 kbps (333 - 1 at 200) */
#define CFG_PD_RX_CNT  (CFG_HCLK_HZ * 3u / (CFG_PD_BIT_HZ * 4u) - 1u)        /* 250 - 1 (500 - 1) */
#define CFG_PD_CNT_MAX              511u  /* BMC_CLK_CNT[8:0] (RM 24.2.3) */
#define CFG_PD_BIT_MIN_HZ        270000u  /* PD fBitRate */
#define CFG_PD_BIT_MAX_HZ        330000u
#define CFG_PD_BUF_RX               512u  /* PHY max packet 510 B (RM 24.1), no length limit register */
#define CFG_PD_RXQ                    4u  /* received messages queued for task(), power of 2 */
#define CFG_PD_IFG_US                30u  /* tInterFrameGap >= 25 us, then GoodCRC (tTransmit <= 195 us) */
#define CFG_PD_TIM_HZ           1000000u  /* TIM6 count rate; basic timers on HCLK (RM Fig 3-2) */
#define CFG_PD_GC_WAIT_US          1100u  /* tReceive 0.9-1.1 ms: no GoodCRC by then, retry */
#define CFG_PD_TX_MAX_US           5000u  /* longest SPR message is about 1.3 ms on the wire: no TX_END by then, PHY reset */
#define CFG_PD_RETRIES                2u  /* nRetryCount (PD3) */
#define CFG_PD_CC_POLL_MS             1u  /* CC comparators, debounced 10 ms and more by the PD standard */
#define CFG_PD_ATTACH_MS            150u  /* tCCDebounce 100-200 ms */
#define CFG_PD_DETACH_MS             20u  /* tPDDebounce 10-20 ms, CC low the whole time */
#define CFG_PD_CC_QUIET_MS            2u  /* comparator level moved only this long after bus traffic */
#define CFG_PD_WAIT_CAPS_MS         620u  /* tTypeCSinkWaitCap 310-620 ms */
#define CFG_PD_SENDER_RESP_MS        30u  /* tSenderResponse 24-30 ms */
#define CFG_PD_PS_TRANS_MS          550u  /* tPSTransition 450-550 ms (SPR) */
#define CFG_PD_SINK_REQ_MS          100u  /* tSinkRequest after Wait */
#define CFG_PD_HR_RECOVER_MS       3000u  /* after a Hard Reset: VBUS off, back on, caps again */
#define CFG_PD_RESETS                 2u  /* nHardResetCount; Soft_Reset tries on USB power alone */
#define CFG_PD_PPS_REFRESH_MS      8000u  /* PPS request repeated within tPPSTimeout 10 s */
#define CFG_PD_PPS_TXNG_MAX_MS     1500u  /* PD3: SinkTxNG holds the refresh at most this long */
/* S14 EEPROM, calibration and settings store (BL24C32 on I2C4, board/Eeprom, Store, Cal, Settings) */
#define CFG_EEPROM_PAGE              32u
#define CFG_EEPROM_BYTES           4096u
#define CFG_EEPROM_WRITE_MS           5u  /* BL24C32 write cycle, max: the task waits it out, then polls for the ACK */
#define CFG_EEPROM_POLL_MS           25u  /* no ACK after this: the write failed */
#define CFG_EEPROM_SCRATCH       0x0FD0u  /* S19 test area 0xFD0-0xFFF, crosses the page at 0xFE0 */
#define CFG_CAL_ADDR_A           0x0100u  /* calibration copies: 0x400 apart */
#define CFG_CAL_ADDR_B           0x0500u
#define CFG_SET_ADDR_A           0x0980u  /* settings copies: 0x40 apart. 0x0900: version 1, no longer read */
#define CFG_SET_ADDR_B           0x09C0u
#define CFG_VTAB_ADDR_A          0x0A00u  /* output voltage table copies, 534 B each */
#define CFG_VTAB_ADDR_B          0x0C20u
#define CFG_VTAB_MAGIC       0x56544231u  /* "VTB1" */
#define CFG_VTAB_VER                  1u
#define CFG_VTAB_N                  251u  /* one point per 256 DAC codes, to code 64000 (15.2 V is 63907) */
#define CFG_VTAB_SHIFT                8u
#define CFG_VTRIM_CC_DIV              16u  /* current within 1/16 of the limit: the current loop has the output, no correction */
#define CFG_VSET_UP_UV              100   /* first guess, before the correction loop: this much over the asked voltage */
#define CFG_ATAB_ADDR_A          0x0E40u  /* OUT_DIV readback table copies, 160 B each */
#define CFG_ATAB_ADDR_B          0x0EE0u
#define CFG_ATAB_MAGIC       0x41544231u  /* "ATB1" */
#define CFG_ATAB_N                   64u  /* one point per 2^18 uV at OUT+, to 16.5 V */
#define CFG_ATAB_SHIFT               18u
#define CFG_CAL_ADS_N               256u  /* slow ADC readings averaged per guided-cal point: 0.3 s */
#define CFG_CAL_ADS_TIMEOUT_MS     2000u
#define CFG_LTAB_ADDR_A          0x0400u  /* LDO_VOLT readback table copies, 156 B each, behind the calibration copies */
#define CFG_LTAB_ADDR_B          0x0800u
#define CFG_LTAB_MAGIC       0x4C544231u  /* "LTB1" */
#define CFG_CTAB_ADDR_A          0x04A0u  /* output capacitor model copies, 48 B each, behind the fast readback table */
#define CFG_CTAB_ADDR_B          0x08A0u
#define CFG_CTAB_MAGIC       0x43544232u  /* "CTB2": with hysteresis */
#define CFG_ZTAB_ADDR_A          0x0380u  /* LOW zero fine table copies, 128 B each (55 points: the slot is full): behind calibration copy A */
#define CFG_ZTAB_ADDR_B          0x0780u  /* ... behind calibration copy B */
#define CFG_ZTAB_MAGIC       0x5A544231u  /* "ZTB1" */
#define CFG_ZARC_ADDR_A          0x0000u  /* LOW zero arch table copies, 112 B + 16 B header each: the EEPROM's first 256 B */
#define CFG_ZARC_ADDR_B          0x0080u
#define CFG_ZARC_MAGIC       0x5A414331u  /* "ZAC1" */
#define CFG_CAL_ZARC_UNIT_NA          4   /* arch table unit: +-508 nA. The own draw is curved between the points: -313 nA
                                           * at 1.25 V, -195 at 4.4 V, 0 on the points, and the tables are full [V] 26.258 */
#define CFG_CAL_ZF_N                 55u  /* fine points: one per zero-load point, 1 nA each (the table is 16 nA) */
#define CFG_ZLIVE_SHIFT              13u  /* live zero: learns with 8.2 s per point (1 ms steps), 400 nA per ms noise -> about 3 nA [V] 26.137 */
#define CFG_ZLIVE_FAST_N           8192u  /* the first steps after power-on are a plain mean (8.2 s: 400 nA / sqrt(8192) = 4.4 nA); the 8.2 s filter alone took 45 s from +300 nA [V] 26.227 */
#define CFG_ZLIVE_HOLD_US      60000000u  /* learns at most 60 s after the last move: at 5 s the soak error (150 nA) and at 20 s (up to 200 nA, 12 V read +200 later) were learned into the zero [V] 26.151, 26.159 */
#define CFG_ZLIVE_HOLD_MIN_US   5000000u  /* and at least 5 s */
#define CFG_ZLIVE_HOLD_US_PER_MV   4000u  /* 4 s per volt moved: 0.5 V 7 s, 5 V 25 s, 12 V 53 s [V] raw-8 */
#define CFG_ZLIVE_MAX_NA        2000000   /* one step's error is clipped to this before it is learned (HIGH reads 2 mA idle) [V] 26.109 */
#define CFG_UZ_BLOCK_SHIFT            7u  /* manual zero (cal uz, the Zero button): a running mean kept in blocks of 128 steps of 1 ms ... */
#define CFG_UZ_BLOCKS                16u  /* ... the last 16 of them, 2 s: a click applies it at once. 0.5 s left 30 nA of noise at 12 V [V] 26.287 */
#define CFG_UZ_CLIP_NA            1000000  /* one step is clipped to this: 2048 of them fit 32 bits */
#define CFG_CAP_OUT_AGE_US          20000u  /* OUT+ of the capacitor model's last step is fresh this long (steps every 1 ms) */
#define CFG_POST_NA_PER_KV              0u  /* pA per V. The 96.9 nA/V of raw-5 was the Keithley DCV input on the posts (10 MOhm), a real load: shown. The board itself adds +5 to +20 nA at 1-8 V [V] zkr-1 */
#define CFG_ZLIVE_BAND_LO_MV       3265u  /* no learning near the INA240 jump (3.283-3.296 V) [V] 26.136 */
#define CFG_ZLIVE_BAND_HI_MV       3335u
#define CFG_CAP_STEP_US            1000u  /* capacitor model step: the fastest branch takes 20 ms */
#define CFG_CAP_MOVE_UV            1000   /* OUT+ moves by more than this in one step: it charges the 47 uF. Under it is noise */
#define CFG_CAP_STILL_UV           3000   /* ... while the setpoint stands still: OUT+ reads 0.65 mV rms per ms at 15 V, so 1 mV was noise [V] 26.132 */
#define CFG_CAP_TAIL_US          200000u  /* ... and for this long after: the slow end of a ramp */
#define CFG_CAP_LAG_US               60   /* series resistance x 47 uF, from 800 kSPS ramps [V] 26.126 */
#define CFG_CAP_BAND_PM             100   /* while it charges: a load change under this much of the charging current cannot be told from it, 1/1000 ... */
#define CFG_CAP_BAND_NA               0   /* ... plus this in LOW */
#define CFG_CAP_BAND_MID_NA      100000   /* ... in MID: up to 70 uA off just after HIGH [V] 26.132 */
#define CFG_CAP_BAND_HIGH_NA    2000000   /* ... in HIGH */
#define CFG_CAP_HIGH_CHARGE_NA 10000000   /* in HIGH while the 47 uF takes more than this: the reading is held [V] 26.212 */
#define CFG_CAP_BAND_ACC_PM         300   /* ... plus this much of the change of the charging current since the last step */
#define CFG_CAP_SLACK_NA_V   20000, 3000, 100   /* allowance after a step, nA per volt, fading with 12, 60, 900 ms [V] 26.132 */
#define CFG_CAP_ARM_NA            60000   /* ... from the moment the setpoint starts to move */
#define CFG_CAP_QUIET_NA             30   /* ... under this it is over */
#define CFG_CAP_EMPTY_UV         250000u  /* LDO off and OUT+ over this: the 47 uF is still emptying. It stands at 94 mV with all off [V] */
#define CFG_CAP_RECOVER               6u  /* steps of 1 ms the LOW amplifier needs to leave its floor [V] 26.132 */
#define CFG_CAP_FLOOR_NA          11000   /* LOW reads no lower than INA_REF / (200 R x 20) = -12.5 uA before its line */
#define CFG_FAST_DRIFT_PPM           500  /* most the slow ADC moves the MEAS voltage: the fast ADC drifts 170 ppm while it warms up [V] */
#define CFG_FAST_DRIFT_MIN_MV       1000u  /* learned from here up */
#define CFG_CAL_MAGIC        0x43414C31u  /* "CAL1" */
#define CFG_SET_MAGIC        0x53455431u  /* "SET1" */
#define CFG_CAL_VER                   1u
#define CFG_SET_VER                   2u   /* 2: fixed IP address */
#define CFG_STORE_BUF               640u  /* one record image: 16 B header + payload */
#define CFG_CAL_BOOT_BUDGET_MS      150u  /* two copies of each record read at boot */
#define CFG_CAL_ZL_MAX               64u  /* zero-load table points per range */
#define CFG_CAL_ZL_UNIT_NA           16   /* zero-load table unit, LOW and MID */
#define CFG_CAL_ZL_UNIT_HI_NA      1024   /* ... HIGH: the offset is milliamps, past -8.4 mA above 5.5 V [V]. Holds +-33 mA */
#define CFG_CAL_ZL_JUMP_NA        20000   /* LOW zero-load step bigger than this between close points = the INA bias jump [V] 26.134 */
#define CFG_CAL_ZL_JUMP_SPAN_MV      20u  /* ... when the two points are at most this far apart */
#define CFG_CAL_ZL_BAND_UP_UV      1000u  /* INA always on its high side 1 mV above the upper point (3.296 V) [V] 26.134 */
#define CFG_CAL_ZL_BAND_DOWN_UV    7000u  /* always on its low side 7 mV below the lower point (3.283 V) [V] 26.134 */
#define CFG_CAL_ZL_STILL_UV        3000u  /* OUT+ reading this close to its smoothed value: settled (single readings scatter about 2 mV) */
#define CFG_CAL_ZL_UV_SMOOTH          4   /* smoothing of OUT+ for that, 2^n steps */
#define CFG_CAL_ZL_SETTLE_STEPS       2u  /* settled 1 ms steps in LOW before the reading counts: the capacitor current is already taken off, its rest is far under the 45 uA jump */
#define CFG_CAL_ZL_JUMP_TOL_DIV       8   /* in the band a LOW step within 1/8 of the jump is the INA flipping */
#define CFG_CAL_ZL_TOL_MV           150u  /* 'cal zl' refuses when OUT+ is farther than this from the point */
/* HIGH reads lower with a load as OUT+ rises, which the no-load zero table does not hold. 6 to 12 V, straight, repeats to 0.1 mA [V] 26.97 */
#define CFG_CAL_HI_UA_PER_V         540   /* added per volt over CFG_CAL_HI_REF_MV */
#define CFG_CAL_HI_REF_MV          5400
#define CFG_CAL_HI_MIN_MV          4500   /* not measured below: held */
#define CFG_CAL_HI_KNEE_UA       250000   /* full from here up, in proportion below, none at zero load */
/* Auto-zero: every range once at start, output off (Cal.cpp). */
#define CFG_CAL_AZ_APER_US        50000u  /* one LOW mean, 20000 samples */
#define CFG_CAL_AZ_SETTLED_NA         3   /* two means CFG_CAL_AZ_APART apart this close: settled. They repeat within 1.5 nA [V] S19 */
#define CFG_CAL_AZ_APART             40   /* means, 2 s: after power-up LOW goes 115, 70, 57 nA at 1.6, 3.5, 9 s [V] 26.113 */
#define CFG_CAL_AZ_ROUNDS             8   /* x CFG_CAL_CAP_N reads, MID and HIGH */
#define CFG_CAL_AZ_TIMEOUT_MS     30000u
#define CFG_CAL_AZ_REST_MS        20000u  /* output off this long before the zero is followed: the 47 uF gives its charge back first */
#define CFG_CAL_AZ_IDLE_MS         2000u  /* pause between two idle zeros: MID and HIGH take samples from LOW */
/* Output off, OUT+ rests where the VSET DAC leaves it: 76.9 mV at code 0, 68.4 mV at any other code, 94 mV before the
 * first write. The LOW reading follows it: 74 nA at 76.9 mV, 54.5 nA at 68.4 mV, 4 times each [V] 26.192. */
#define CFG_CAL_AZ_IDLE_UV        76900   /* the zero is taken to this rest voltage */
#define CFG_CAL_AZ_IDLE_NA_V       2230   /* nA per volt of rest voltage above it (94 mV after a restart), the table taken out */
#define CFG_CAL_AZ_IDLE_NA_V_LOW   1820   /* and under it (68 mV with a setpoint) */
#define CFG_CAL_AZ_IDLE_MOVE_UV     500   /* the rest voltage moved: the capacitor follows through the shunt, the zero waits */
#define CFG_CAL_AZ_IDLE_MOVE_MS    3000u  /* 45 nA at 0.5 s, 21 nA at 0.75 s after a setpoint change with the output off [V] 26.192 */
#define CFG_CAL_AZ_BACK_NA           10   /* idle zero only while the capacitor gives back less (model): -87 nA at 20 s, -35 at 60 s, -11 at 150 s after a 15 V walk [V] 26.192 */
#define CFG_CAL_AZ_LOW_NA         10000   /* a larger move is a fault, not drift */
#define CFG_CAL_AZ_MID_NA        100000
#define CFG_CAL_AZ_HIGH_UA         3000
#define CFG_CAL_CAP_N              1024u  /* reads averaged per guided-cal point: HIGH noise 3.5 mA to 0.1 mA */
/* ============================================================ */
/*  S16 board/Usb - USB 3.0 SuperSpeed vendor device (USBSS)     */
/*  RM chapter 27; WCH EVT USBSS/DEVICE/CH372Device V1.0.4       */
/* ============================================================ */
/* OWNER: SET VID/PID. 0x1209/0x0001 is the pid.codes test pair, private testing only. */
#define CFG_USB_VID              0x1209u
#define CFG_USB_PID              0x0001u
#define CFG_USB_BCD_DEVICE       0x0100u
#define CFG_USB_MS_VENDOR          0x20u  /* bMS_VendorCode: Windows reads the MS OS 2.0 set with it */
#define CFG_USB_PLL_REF_25M        0x20u  /* RCC_USBSSPLLRefer_25M: HSE 25 MHz [X1] (RM RCC PLLCFGR2 bits 6:4) */
#define CFG_USB_PLL_BUDGET_MS        10u  /* USBSS PLL lock, ladder budget [I] */
#define CFG_USB_RESET_US            100u  /* PHY and link held in reset (EVT Delay_Us(100)) */
#define CFG_USB_RECOVERY_US         100u  /* PHY reg 0x12 restored this long after Recovery (EVT) */
#define CFG_USB_RETRY_MS            500u  /* link Disabled or Inactive: full restart after this */
#define CFG_USB_LINK_FAILS            5u  /* restarts in a row before FAULT_USB_LINK */
#define CFG_USB_EP0_BYTES           512u  /* SuperSpeed EP0 max packet */
#define CFG_USB_PKT                1024u  /* bulk max packet */
#define CFG_USB_CMD_BYTES          1024u  /* command OUT buffer: one packet of lines */
#define CFG_USB_REPLY_BUFS            4u  /* console text to the host: 4 x 1023 B queued (help is about 3 KB) */
#define CFG_USB_STREAM_BURST         16u  /* bMaxBurst + 1 on the stream endpoint */
/* Stream frame: 1024 B header, then CFG_USB_FRAME_SAMPLES codes (2 B) and flags (1 B), straight from the Acq rings.
 * 2048 samples = 2.56 ms at 800 kSPS, 7 KB, 2.8 MB/s. Whole packets only, so a frame never ends a host read early. */
#define CFG_USB_FRAME_SAMPLES      2048u
#define CFG_USB_HDR_BYTES          1024u
#define CFG_USB_IDLE_BYTES           64u  /* header alone when acq is off: a short packet */
#define CFG_USB_IDLE_MS             100u
#define CFG_USB_FRESH_FRAMES       4096u  /* arm a frame only with this many frames (5.1 ms) before its overwrite */
#define CFG_USB_LAP_MARGIN          512u  /* frame counted bad if sent later than its overwrite less this */
#define CFG_USB_MAGIC        0x31534150u  /* "PAS1" */
#define CFG_USB_PROTO                1u
/* ============================================================ */
/*  Ethernet: board/Eth (MAC, PHY), net/ (IPv4, TCP, SCPI, HiSLIP, stream)  */
/*  RM chapter 31; WCH EVT ETH/NetLib eth_driver_100M.c V1.0.0  */
/* ============================================================ */
#define CFG_ETH_PHY_ADDR              1u  /* the built-in 10/100 PHY */
#define CFG_ETH_RX_BUFS               8u
#define CFG_ETH_TX_BUFS               8u
#define CFG_ETH_BUF_BYTES          1536u  /* a multiple of 32 (RM: receive buffer size) */
#define CFG_ETH_HW_CSUM               1u  /* the MAC fills the checksums; 0 = the stack does [HW] */
#define CFG_ETH_BUDGET_MS            60u  /* PLL lock, PHY out of reset, DMA soft reset, each [I] */
#define CFG_ETH_POLL_MS              20u  /* link state sits in the PHY, read over MDIO (EVT). Frames: every pass */
#define CFG_ETH_PHY_RESET_MS          2u  /* after a PHY reset, before its registers are used (EVT) */
#define CFG_ETH_MII_TIMEOUT_US      200u  /* one MDIO frame is 64 bits at 2.4 MHz = 27 us */
#define CFG_ETH_PN_MS               300u  /* link down with the polarity bit set this long: swap the pair (EVT) */
#define CFG_ETH_PHY_MISS              5u  /* PHY state bad this many looks in a row: PHY reset (EVT) */
#define CFG_ETH_PORT_SCPI          5025u  /* TCPIP::<ip>::5025::SOCKET */
#define CFG_ETH_PORT_HISLIP        4880u  /* TCPIP::<ip>::hislip0::INSTR */
#define CFG_ETH_PORT_CONSOLE       5024u  /* console lines, as the USB command endpoint */
#define CFG_ETH_PORT_STREAM        5026u  /* sample stream, as the USB stream endpoint */
#define CFG_ETH_TCP_BUF            2048u  /* receive and send ring of a command connection, power of 2 */
#define CFG_ETH_STREAM_TX         32768u  /* stream send ring, power of 2: 13 ms at 800 kSPS */
#define CFG_ETH_STREAM_HDR           64u  /* header bytes in a stream frame: Usb::Hdr without the packet padding */
#define CFG_ETH_STREAM_PASS           2u  /* frames copied per task() pass at most */
#define CFG_SCPI_LINE               256u  /* one command line */
#define CFG_SCPI_OUT               1024u  /* one answer, every error text included */
#define CFG_SCPI_TEXT               128u
#define CFG_SCPI_ERRORS               8u  /* error queue */
#define CFG_SCPI_APER_US          10000u  /* MEAS averages this long */
#define CFG_SCPI_APER_MIN_US         10u
#define CFG_SCPI_APER_MAX_US     100000u  /* 40000 samples: code sums stay in 32 bits */
#define CFG_SCPI_RANGE_LOW_UA       600u  /* top of the 200 R range */
#define CFG_SCPI_RANGE_MID_UA     60000u  /* top of the 2 R range */
#define CFG_HISLIP_VENDOR        0x5041u  /* "PA". OWNER: VXIplug&play vendor prefixes are registered */
#define CFG_HISLIP_MAX_MSG         1024u  /* message size we ask the client to keep to */
/* Output on and off as one step (board/OutputSeq), for SCPI */
#define CFG_OUTSEQ_TIMEOUT_MS      5000u  /* from OUTP ON to K1 closed [I] */
#define CFG_OUTSEQ_SETTLE_MV         30u  /* OUT+ this near the setpoint counts as there */
#define CFG_OUTSEQ_SETTLE_MS       2000u  /* *OPC? stops waiting for a setpoint the load holds back */
#define CFG_MEAS_TIMEOUT_MS         500u  /* MEAS: no samples */
#define CFG_MEAS_KEEP_MS           2000u  /* acquisition started for MEAS stays on this long after it */
