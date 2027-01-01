/*
 * board_config.h - EVERY constant for the main board firmware (CH32H417QEU6).
 *
 * A number in a .cpp is a bug. Append in your own group's section; never reorder.
 */
#pragma once

/* ============================================================ */
/*  core - Debug, Console, Ladder, Fault sizing                  */
/*  (same meaning on every board)                   */
/* ============================================================ */
#define CFG_DEBUG_BAUD           921600u

#define CFG_DEBUG_LINE_MAX          160u
#define CFG_FIXED_WIDTH              12u

/* 32 rungs = fault codes 0..31. Runtime faults are 32..63 (include/board_faults.h). */
#define CFG_LADDER_MAX_RUNGS         32u
#define CFG_LADDER_DETAIL_MAX        64u

#define CFG_FAULT_LOG_ENTRIES        16u

#define CFG_CONSOLE_KEYS_MAX        160u  /* commands with a key in RAM, 1 B each; more are compared by name */
#define CFG_CONSOLE_LINE_MAX         64u
#define CFG_CONSOLE_ARGS_MAX          6u
#define CFG_CONSOLE_TABLES_MAX       36u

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
 * on its limit. */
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
#define CFG_V5F_ICACHE                1u  /* the V5F's instruction cache, for code in flash. 0 = as before 12-24 */
#define CFG_V3F_TICK_HZ            1000u  /* TIM7 update interrupt on V3F: its tick and beat. TIM7 = HCLK (RM Fig 3-2) */
#define CFG_V3F_BEAT_MS              20u  /* the V3F beat must move within this */
#define CFG_V3F_LOST_MS             500u  /* beat still for this long after boot: FAULT_V3F_LOST */
#define CFG_MBOX_MAGIC        0x50413633u  /* "PA63": the mailbox layout version (SharedUi: pick, State::battMv) */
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
#define CFG_DAC8551_MAX_HZ   25000000u  /* over the part's 20 MHz at 3.3 V, owner's OK 12-23: a DAC write stops the ADC for less time. SCK = HCLK / 2^(BR+1) at or under this */
#define CFG_DAC8551_PART_MAX_HZ 30000000u

/* ============================================================ */
/*  board/ChargePump - range-FET gate supply on CHRG_PWM (PE0)    */
/*  400 kHz, 16 % high, locked to the ADC stream                  */
/* ============================================================ */
#define CFG_TIM11_AF               13u  /* PE0 = TIM11_CH1 (DS pin table) */
/* Half the ADC rate and locked to it (owner 2026-12-16): each channel samples at one fixed point of the pump period, so
 * the pump ripple is a constant offset, not noise. At 250 kHz it folded to 150 and 100 kHz (HW-26 26.14). */
#define CFG_PUMP_HZ      (CFG_ACQ_FIVE ? CFG_ACQ_SPS : CFG_ACQ_SPS / 2u)   /* five: every slot at the same pump phase (26.575) */
/* 0.4 us high charges 3.3 nF through 33 R (0.11 us), 2.1 us low lifts it through 470 R (1.66 us): the most output.
 * The 470 R takes about 115 mW of its 250 mW; a higher duty burns it. */
#define CFG_PUMP_DUTY_PCT          (CFG_ACQ_FIVE ? 32u : 16u)   /* five: the same 320 ns pulse, twice as often */
#define CFG_PUMP_START_MIN_MV    7000u  /* with the LDO off: at boot and before EN_COS, the pump must reach this */
#define CFG_PUMP_AGAIN_MS         500u  /* the start check runs again once the input was good for this long */
#define CFG_PUMP_POLL_MS            5u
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
#define CFG_VSET_RAMP_UV_PER_MS  700000u  /* at OUT+. 47 uF draws 33 mA at this rate: with no load the rise stays in MID (12-22, was 1 V/ms) */
#define CFG_FALL_SLOW_CODES        2095u  /* falls up to 0.5 V stay in MID, larger ones go at full speed and are read in HIGH (owner 12-25: 270 ms for 9 to 3.3 V is too slow) */
#define CFG_FALL_SLOW_STEP            9u  /* ... codes per tick: 21 mV/ms, the 47 uF gives 1 mA back, MID reads down to -1.25 mA */
#define CFG_FALL_LOW_CODES        14300u  /* ... under 3.4 V: the INA240 reads lower there, MID was at its lower end for 99 ms in 117 steps [V] 26.445 */
#define CFG_FALL_LOW_STEP             7u  /* ... so 16 mV/ms, 0.8 mA */
#define CFG_FALL_FLOOR_NA       1150000   /* ... raw, under this (a DUT with its own capacitor) it goes on in HIGH */
#define CFG_FALL_FLOOR_HALVES        20u  /* ... for 100 us: the change out of LOW swings there for 70 us [V] 26.401 */
#define CFG_MOVE_RANGE_CODES         42u  /* a move over 10 mV takes its range before it starts (RangeCmp::moveStart) */
#define CFG_MOVE_LOW_NA           20000   /* raw. 10 uA is no better: rises 0.98 to 1.20 mA [V] 26.716. A move in LOW takes MID when LOW reads under this (board/MoveWait.h): least charge from the 200 R into the 47 uF [V] */
#define CFG_DIP_STEP                 36u  /* before a rise: codes down per tick, 86 mV/ms. OUT+ itself goes down about 1 mV [simulated] */
#define CFG_DIP_KICK                400   /* codes over it in the first tick of the way back, 0.1 ms: the LDO stands off until its loop is up again. -1050 uA without, at once and in one piece -660, with 300 -420, 450 -310 but +415, 800 +775 [V] 26.1070 */
#define CFG_DIP_TICKS_MAX            25u  /* ... 2.5 ms at most, then MID as it is */
#define CFG_OFF_TAIL_MS            1200u  /* output off: the range switches stay driven this long, the 47 uF gives mA back and LOW reads nothing under -12.5 uA */
#define CFG_FALL_AGAIN_CODES         3u  /* a fall, MID tried too early: HIGH's mean has to be this much higher, 0.29 mA ... */
#define CFG_FALL_AGAIN_LONG          1u  /* ... over this many times 0.5 ms: noise 1.7 codes. Two were 1.6 ms of HIGH after MID could read [V] 12-28 */
#define CFG_UNDER_HALVES              4u  /* at rest: LOW or MID at its lower end for this many pairs of samples (20 us) goes up a range, as over its limit (owner 12-27: always the right range, up or down) */
#define CFG_BACK_HALVES  (CFG_ACQ_FIVE ? 20u : 16u)  /* after a move, LOW at its lower end this long (80 us) goes back to MID */
#define CFG_BACK_NA                11500  /* ... raw, under this: LOW reads nothing under -12.5 uA */
#define CFG_BACK_WATCH_US        200000u  /* ... watched this long after the way into LOW */
#define CFG_BACK_SWING_US          2500u  /* ... from here on, counted from the pins. MID's amplifier is read until then */
#define CFG_BACK_LONG                8u  /* MID to LOW after a fall: the mean over this many times 0.5 ms ... */
#define CFG_BACK_KICK_HALVES       200u  /* ... from 1 ms after the change on: 55 mA through 2 R and 47 uF are 1 uA then */
#define CFG_BACK_SURE_NA          9000   /* ... over this, below zero. LOW reads to -12.5 uA, MID's zero is good to 2 uA */
#define CFG_BACK_SURE_N              6u  /* after this many tries (1.3 s) as at first: MID's zero may be off */
#define CFG_BACK_MAX                 40u  /* ... tries per move */
#define CFG_FALL_BACK_US          20000u  /* a fall of the set voltage is over once LOW reads for this long, six times the 3.3 ms of OUT+ */
#define CFG_FALL_LEFT_MV            200u  /* OUT+ under this: nothing left that flows back */
#define CFG_FALL_LEFT_AGE_MS        500u
#define CFG_MOVE_TAIL_US           4000u  /* no finer range this long after the ramp: OUT+ follows with 3.3 ms */
#define CFG_RISE_LAST_US         300000u  /* MID after a rise waits for LOW by the rule of the rise this long */
#define CFG_CV_OFFSET_UV           8501u  /* VSENSE = gain x OUT+ + 8.501 mV (CS 3) */
#define CFG_VOUT_MAX_MV           15200u  /* settable to 15.2 V: holds at 3 A to ~15.25 V, the rest is lead-drop headroom
                                             (owner, 2026-12-15, S10 sag sweep at 24 V in; was 15.4 V) */
/* CC law (CS 2): ISET = (V_zero + 0.4 V/A x I) / 0.5495, senses the 20 mOhm range only. Uncalibrated. */
#define CFG_CC_ZERO_UV            50080u
#define CFG_CC_UV_PER_MA            400u
#define CFG_ISET_MAX_MA            3300u
#define CFG_VSET_RAMP_TICK_US       100u  /* one DAC write per tick: 0.1 V steps at OUT+. TIM2 update interrupt, only while VSET moves */
#define CFG_VSET_SUB                  2u  /* ... in so many equal parts, while a write costs no sample: every step puts charge into the 44 uF, 10 kHz saw teeth of 40 to 60 uA [V] 26.1068 */
#define CFG_VSET_SEND_EACH            1u  /* ramp ticks per DAC write, between two frames (DacSlot) */
#define CFG_VSET_SEND_PAUSED          2u  /* the same while a write pauses the ADC: 2 % of the samples of a ramp instead of 4 [V] 26.641 */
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
#define CFG_RAMP_EASE_Q4            100u  /* codes x 16 a tick: the rise gets faster or slower by this at most, 0.7 mA of the 47 uF. It stopped in steps of 3.3 mA [V] 26.763 */
#define CFG_RAMP_LEAD_CAP_MV        400u  /* with a capacitor the setpoint waits this far over OUT+, under the OVP window's 500 mV */
#define CFG_RAMP_EASE_PCT            90u  /* the last tenth of that lead brakes */
#define CFG_RAMP_CHARGE_PCT          60u  /* a capacitor charges with this much of the limit: the ramp does not run into it */
#define CFG_RAMP_FIT_MIN_MV          16u  /* OUT+ must rise this much in 2 ms to tell the capacitor */
#define CFG_RAMP_CAP_MIN_Q12        512u  /* the measured rate never goes under this: 12 V in 0.14 s with any load */
#define CFG_RAMP_RISE_MV              8u  /* OUT+ gains this much ... */
#define CFG_RAMP_STILL_N             40u  /* ... in this many readings, 10 ms, or the setpoint waits no longer for it */
#define CFG_RAMP_SOFT_X              3u  /* limit under 171 mA: the ramp starts and charges at this x limit (mA), rateQ12: 1000 uF take half the limit. At 50 mA it ran to 116 mA for 3 ms [V] 26.873 */
#define CFG_RAMP_SOFT_MIN_MA        44u  /* under this limit the full rate is already less (rampStep) */
#define CFG_RAMP_FEEL_N              48u  /* ... every 12 ms a look if it may be a quarter faster */
#define CFG_RAMP_GROW_SOFT          16u  /* + 1/16 a reading there */
#define CFG_RAMP_SEEN_MA              6u  /* current over twice what the 47 uF takes: something is on the posts */
#define CFG_RAMP_SEEN_SWAY_MA        12u  /* ... and this for a load that draws already: the electronic load wanders by 10 mA, at any current [V] */
#define CFG_RAMP_OWN_SHIFT            4u  /* 4 ms: the output follows a faster setpoint this late */
#define CFG_RAMP_EVEN_Q12           700u  /* the even speed with a capacitor: 120 V/s, 125 mA into 1000 uF, OUT+ under the lead */
#define CFG_RAMP_EVEN_SHIFT           3u  /* to it in 2 ms ... */
#define CFG_RAMP_EVEN_CUT            32u  /* a reading over the limit takes this part off */
#define CFG_RAMP_EVEN_STEP           24u  /* ... and faster by this much a reading at most */
#define CFG_RAMP_LOAD_MIN_MA         10u  /* current over what the 47 uF takes: something is on the posts */
#define CFG_RAMP_LEAD_MV            400u  /* under the OVP window's 500 mV */
#define CFG_RAMP_OUT_MAX_MS           5u  /* OUT+ reading no older than this */
#define CFG_RAMP_GAIN_MV              4u
#define CFG_RAMP_GAIN_US          40000u  /* twice the longest gap between highs on the full board model: 19 ms, 1000 uF at 20 mA */
#define CFG_RAMP_HELD_US           5000u  /* the limit still has the output this long after its last sign: a swing's period is 0.8 ms */
#define CFG_RAMP_AHEAD_MV           100u  /* the setpoint this far over OUT+: the limit holds it. A rise under 4 mV/ms lags 34 mV */
#define CFG_RAMP_HELD_MV            150u  /* OUT+ rising this far on its own is no swing: out of CC */
#define CFG_RAMP_PARK_US          20000u  /* near the limit and OUT+ still this long: the ramp rests */
#define CFG_RAMP_PARK_MV             80u  /* ... until OUT+ has moved this much, or the current falls */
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
#define CFG_VSET_LEAD2_TAU_US      5040u  /* was 5200: OUT+ ran 22 mV over at the end of a rise [V] 26.857; under it is right (owner 12-25) */
#define CFG_ISET_DAC_BITS            12u  /* MCU DAC1 on PA4, VREF+ = +2.5_VREF */
/* CC mode (26.480): damping and the slow correction of the limit. One ISET code = 0.61 mV = 0.84 mA. */
#define CFG_CC_TICK_US               25u  /* TIM5. The swing is 1.2 to 1.4 kHz, the DAC settles in about 4 us: faster gains nothing */
#define CFG_CC_RAMP_TICKS            40u  /* a new limit gets there in 1 ms: peak 203 instead of 229 mA from 50 to 200 mA (model) */
#define CFG_CC_RAMP_JUMP              6u  /* ISET codes, 5 mA: the correction and small steps go at once */
#define CFG_CC_VOLTS  (CFG_ACQ_FIVE ? 4u : 8u)  /* newest OUT+ samples averaged: 12 to 18 us */
#define CFG_CC_GAIN_MA_V            600u  /* the output feeds the swing with 120 to 160 mA per V [V]. 300 left 6 of 24 starts 0.1 V over the load swinging, 600 none [V] 26.559 */
#define CFG_CC_GAIN_MAX_MA_V       1000u
#define CFG_CC_STEEP_CODES           323   /* codes x 16: 5 mV. A swing of OUT+ over this gets more gain, the noise (0.7 mV) never */
#define CFG_CC_STEEP_TICKS           24u  /* 0.6 ms after a rise a fall still belongs to the swing */
#define CFG_CC_STEEP_MA_V           700u
#define CFG_CC_LIFT_TICKS            40u  /* more current for 1 ms at most. Half a swing is 0.35 to 0.45 ms [V] */
#define CFG_CC_WAKE_MA              300u  /* over the limit with OUT+ still up: the limit is this much lower, so the CC amplifier is there in 0.2 instead of 1.5 ms */
#define CFG_CC_WAKE_OVER_MA           4u  /* ... from 1 % and this much over it */
#define CFG_CC_WAKE_FALL            388   /* codes x 16: 6 mV under where OUT+ was, the limit has it */
#define CFG_CC_WAKE_NEAR           9645u  /* codes x 16: 150 mV under the setpoint */
#define CFG_CC_WAKE_ZERO            223u  /* VSET code of 0 V: 8.5 mV of 2.5 V */
#define CFG_CC_WAKE_OUT_Q10       15713u  /* OUT+ codes x 16 per VSET code x 1024: 64290 a volt over 4190 */
#define CFG_CC_WAKE_UP_SHIFT          7u  /* 3.2 ms */
#define CFG_CC_WAKE_ARM              80u  /* calls of CFG_CC_TICK_US with the current under 96 % of the limit: 2 ms */
#define CFG_CC_HP_SHIFT               5u  /* high-pass, 0.8 ms = 200 Hz */
#define CFG_CC_HP2_SHIFT              3u  /* the second, 0.2 ms = 800 Hz: a steady fall is no swing. 4 and up trip the guard (ccdamp_test) */
#define CFG_CC_HP_MAX             65535   /* codes x 16: 1 V. Keeps the product in 32 bits up to 1000 mA per V */
#define CFG_CC_CODES_Q20             19u  /* ISET codes per (OUT+ code / 16) and mA/V, x 2^20: 0.2477 mV / 16 / 1000 / 0.8395 mA */
#define CFG_CC_CAP_PCT              100u  /* largest term, % of the limit ... */
#define CFG_CC_CAP_MA               300u  /* ... and in mA: under CFG_ILIM_FAST_MA */
#define CFG_CC_OUT_UNDER_MV          50u  /* OUT+ this far under the set voltage: the limit has the output */
#define CFG_CC_CODE16_MV_Q10      65830u  /* OUT+ codes x 16 per mV, x 1024. 66132 by the parts (0.153976 / 2500 mV x 65536 x 16); the raw samples read 0.35 % low [V], so at 12 V OUT+ sat on the mark of CC 26.856 */
#define CFG_CC_OUT_TICKS             80u  /* over the mark for 2 ms: out of CC. A swing's period is 0.8 ms */
#define CFG_CC_OUT_HYST            1940u  /* codes x 16: 30 mV, out again 20 mV under it */
#define CFG_CC_TRIM_MAX_UA        12000   /* correction of the limit from the unit's own reading, at most: under CFG_ILIM_TRIP_MARGIN_MA */
#define CFG_CC_TRIM_DEAD_UA         500   /* closer than this: left alone, one code is 0.84 mA */
#define CFG_CC_TRIM_WIN_US        50000u  /* mean over this much, then one step */
#define CFG_CC_TRIM_STEADY_UA      1000   /* + 0.4 % of the limit: two windows this close, or the load still moves */
#define CFG_CC_HOLDS_TICKS          400u  /* in CC for 10 ms: OUT+ is the load's, its moves are no ramp of ours (CapModel) */
#define CFG_CC_TRIM_WAIT_TICKS      800u  /* in CC for 20 ms first */
#define CFG_CC_TRIM_MIN_MV         1000u  /* foldback holds the current under this, not the limit */
#define CFG_CC_MARK_SHIFT             8u  /* battery, sequence: the mark's two low-passes, 6.4 ms each. The output's own are 3.3 and 5.2 */
#define CFG_CC_CODE_UA_Q16           78   /* codes per uA x 65536 */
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
#define CFG_UI_WEAK_MS       8000u   /* USB-C without 20 V 3 A this long: said on the display. A good charger has it 5.2 s after POWER at most [V] */
#define CFG_I2C_TIMEOUT_MS          5u  /* a transfer still open after this is reset */
#define CFG_I2C4_FREE_AF        2u   /* TIM4_CH1 on PD12, DS timer table */
#define CFG_I2C_FREE_US       200u   /* 20 clocks: two bytes, the chip is out of its answer after 9 at most */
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
#define CFG_ADC_CH_INA_MID          1u
#define CFG_ADC_CH_INA_HIGH         2u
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
#define CFG_SELFTEST_POSTS_MS    1000u  /* SENSE+ read period with K1 open: is the DUT side charged */
#define CFG_SELFTEST_PERIOD_MS  10000u  /* re-run while the LDO is on (CS 3aa: at start and periodically) */
#define CFG_SELFTEST_PUMP_MAX_MV 12500u  /* CHR_PMP_VCC over the OUT+ reading: 10.8 V at 0 to 4 V, 8.5 V at 15 V [V]. OUT+ buffer dead: the LDO goes to VPRE, 4.8 V at least, so 15.5 V */
#define CFG_SELFTEST_PUMP_MS     2000u  /* over it this long: a fall leaves the pump's capacitor high for a while */
#define CFG_SELFTEST_TIMEOUT_MS   200u  /* settle + scan; longer = FAIL */
#define CFG_SELFTEST_MOVE_MV       10u  /* OUT+ moved by more during the scan: its two readings cannot be compared */
#define CFG_SELFTEST_MOVED_MS     100u  /* ... so again after this */
#define CFG_SELFTEST_LOOKS          2u   /* looks before a FAIL, SENSE+ over OUT+: a dead buffer */
#define CFG_SELFTEST_LOOKS_UNDER    4u   /* SENSE+ under OUT+ with K1 closed: the load can step between two looks */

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
#define CFG_RETAIN_MAGIC    0x52544E34u  /* "RTN4": bump when the Block layout changes or a kept value must go */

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
/* OUTPUT OFF: the output relay stays closed until OUT+ is down (board/LetDown.h) */
#define CFG_LETDOWN_LOW_MV         50u
#define CFG_LETDOWN_RISE_MV        50u
#define CFG_LETDOWN_LOOK_MS       100u  /* it must fall by CFG_LETDOWN_FALL_MV in this time, else something holds it up */
#define CFG_LETDOWN_FALL_MV        20u
#define CFG_LETDOWN_DIS_MS       1000u  /* with the discharge relay on: 1000 uF from 15 V are down in 540, 94 ohm */
#define CFG_LETDOWN_MAX_MS        300u  /* 4 V with nothing connected is down in 270. A device with its own capacitors held the relay for seconds (owner 12-27: too long) */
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
#define CFG_CHIP_T_CH            16u  /* chip temperature sensor = ADC_IN16 (RM 11.2.6) */
#define CFG_CHIP_T_SMP_SHIFT     18u  /* SMP16 in SAMPTR1 [20:18] */
#define CFG_CHIP_T_EVERY         32u  /* two of this many ADC1 conversions: the first settles (17.1 us sampling asked for, 239.5 cycles give 4.8), the second counts */
#define CFG_CHIP_T_N           1024u  /* readings in one mean: noise far under one step of 0.14 C */
#define CFG_CHIP_T_V25_UV   1400000   /* at 25 C, 1.34 to 1.46 V, slope -4.3 mV/C, 3.8 to 4.8 (DS Table 3-57): good for changes only */
#define CFG_CHIP_T_UV_C        4300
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
#define CFG_RANGE_TRACE        256u   /* 'range log': entries of 8 bytes */
#define CFG_RANGE_TRACE_PRINT   40u   /* ... shown per call */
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
#define CFG_FINE_MID_UA           20000   /* default limit of MID (owner 12-25, was 40000 of 12-16): 40 mV over the 2 R, OUT+ jumps by half of it when a load comes on */
#define CFG_FINE_MID_SUM_UA       52000
#define CFG_FINE_MID_WIDE_NA  58000000u   /* full scale 61 mA; hardware limit while OUT+ recharges after LOW */
#define CFG_SOFT_RECHARGE_NS      48000   /* 47 uF nominal through the 2 R: decay of the reading after LOW [V] 26.53 */
#define CFG_FINE_IN_PCT              90   /* engage under this much of the limit: no back and forth at the edge */
#define CFG_FINE_STALE_MS            10u   /* no new reading this long: no hold */

/* Software auto-range (board/SoftRange.h, RangeCmp): up by the range trip, down by the newest samples */
#define CFG_SOFT_SLOW_HALVES        128u  /* just under the limit the sample noise is wider than the room: 128 pairs of samples, 0.5 ms (0.64 at 800 kSPS) */
#define CFG_SOFT_CALM_HALVES  (CFG_ACQ_FIVE ? 10u : 8u)  /* 40 us: the fast way while the slow way waits */
#define CFG_SOFT_EDGE_HALVES  (CFG_ACQ_FIVE ? 38u : 30u)  /* 150 to 190 us after a trip into HIGH: only a load asleep goes down */
#define CFG_SOFT_TAIL_PCT            60   /* after a charge LOW comes under this much of its limit ... */
#define CFG_SOFT_RISE_PCT            97   /* after a rise of the voltage: LOW from under this much of its limit, 6 times LOW's noise */
#define CFG_SOFT_RISE_SWING_UA      150   /* ... and this far under full scale: the current swings over as LOW comes in, and at 12 V it left LOW again [V] 26.1189 */
#define CFG_SOFT_TAIL_MS           2000u  /* ... this long */
#define CFG_SOFT_FLOOR_LOW_NA      7500   /* raw. LOW reads nothing under -12.5 uA, MID nothing under 100 times that. A move goes finer over this */
#define CFG_SOFT_FLOOR_MID_NA     750000   /* raw. MID reads nothing under -1.25 mA and is left at -1.15: HIGH after a fall goes finer over this. At -0.75 mA HIGH stayed 3 ms after MID could read [V] m223, one run */
#define CFG_MOVE_HALVES              64u  /* after a move the mean of this many pairs of samples decides, 0.26 ms. With 128 LOW came 0.8 ms after a rise's current fitted [V] m223 */
#define CFG_SOFT_MID_HALVES  (CFG_ACQ_FIVE ? 4u : 3u)  /* out of HIGH 47 uF feeds the load through the 2 R at first: 15 us of samples before LOW */
#define CFG_SOFT_DECAY_Q16  (CFG_ACQ_FIVE ? 62806u : 62141u)  /* exp(-4 or 5 us / 94 us) x 65536: 47 uF and 2 R, per pair of samples */
#define CFG_SOFT_FAST_PCT            60   /* fast way down: under this much of the limit ... */
#define CFG_SOFT_FAST_LOW_UA        160   /* ... and at least this far under it, 5 times the MID noise */
#define CFG_SOFT_QUICK_PCT           40   /* quick way out of MID, on 1 or 2 samples: under this much of the limit ... */
#define CFG_SOFT_QUICK_LOW_UA       240   /* ... and at least this far under it, 5 times the MID noise of one sample */
#define CFG_SOFT_FAST_MID_UA      20000   /* ... the same for HIGH to MID, 6 times the HIGH noise at 15 V */
/* A bypass FET turns off slowly: its gate empties through 470 k (200 R) or 220 k (2 R) [V] 26.124: 3.7 ms after the pins
 * said LOW the 200 R still read 0. Until then the coarser shunt is read: it carries the whole current all the time. */
#define CFG_GATE_OFF_LOW_US        5000u
#define CFG_GATE_OFF_MID_US        2300u
/* Fast gates: R108 4.7 k, R107 220 R instead of 470 k and 220 k ('range parts new', CURR:RANG:PART NEW). board/FastRange.h.
 * All of it from the model of 12-26, simulations/low-gate-2026-12-26 and low-gate-smooth-2026-12-27 [I] until the parts are in. */
#define CFG_FAST_OFF_LOW_US         100u  /* the gate is empty after 26 to 65 us */
#define CFG_FAST_OFF_MID_US          40u
#define CFG_FAST_KICK_UA           4000   /* MID trip until then: the gate's charge comes back through the 2 R, 1.2 mA for 40 us */
#define CFG_FAST_WIDE_US           5000u  /* LOW trips at full scale this long: its current swings in */
#define CFG_FAST_STEADY_US          300u  /* LOW only this long after the last MID sample over its limit ... */
#define CFG_FAST_SETTLE_US         1000u  /* ... and up to this long if MID still moves: after a fall from mA the 47 uF recharges with 94 us */
#define CFG_FAST_AFTER_LOW_US      5000u  /* ... after a trip out of LOW, or twice over it ... */
#define CFG_FAST_TWICE_US         20000u  /* ... within this */
#define CFG_FAST_APART_US           200u  /* samples over the limit further apart than this are two times */
#define CFG_FAST_OVER_CODES         150u  /* a MID sample counts as a load over LOW's limit from this far over it, 143 uA, 4.5 times the noise of one. A third of the
                                              limit alone was 60 uA with LOW up to 200 uA: noise kept MID with nothing drawn [V] 12-28 */
#define CFG_FAST_AFTER_HIGH_US     1000u  /* no LOW this long after HIGH */
#define CFG_FAST_REPEAT_US         5000u  /* a trip into HIGH this soon after the last one: HIGH stays ... */
#define CFG_FAST_HIGH_HOLD_US      3000u  /* ... until the load was under MID's limit this long */
#define CFG_FAST_MEAN_HALVES  (CFG_ACQ_FIVE ? 25u : 20u)  /* pairs of samples in 0.1 ms */
#define CFG_FAST_STEADY_CODES        21   /* MID codes, 20 uA: two means of 0.1 ms this near = the load stands still */
#define CFG_FAST_STEP_CODES          80   /* two samples this far from the last mean: the load stepped. 4 times the noise of one */
#define CFG_FAST_STILL_CODES          8   /* ... nearer than this it is only noise, twice that of the two means */
/* The set voltage helps (board/LowLift.h) */
#define CFG_LIFT_LEAD_US             45u  /* it starts this long before the pins */
#define CFG_LIFT_MIN_UA              20u  /* less moves nothing worth it */
#define CFG_LIFT_MAX_UA             600u  /* LOW's full scale */
#define CFG_LIFT_CODE_MAX         65400u  /* the DAC ends at 65535 */
/* The wrong parts set (PartsGuard) */
#define CFG_PARTS_EMPTY_US          400u  /* LOW has the load by then */
#define CFG_PARTS_SOON_US          2000u  /* the 200 R of the old parts reads nothing for 4 ms: a load read before this is on the new ones */
#define CFG_PARTS_LATE_US         10000u  /* the old parts let go of the 200 R after 4 ms: what comes later is a new load */
#define CFG_PARTS_EMPTY_MIN_UA      100u  /* a load under this proves nothing */
#define CFG_PARTS_EMPTY_N             5u  /* LOW late so many times in a row: the old parts are fitted */
#define CFG_PARTS_KICK_US            60u  /* a trip this soon after the pins ... */
#define CFG_PARTS_KICKS              32u  /* ... so many times in a row ... */
#define CFG_PARTS_LOOK_US          2000u  /* ... and nothing over the limit in MID this long: the new parts are fitted */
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
/*  src/display (portable).                                      */
/* ============================================================ */
#define CFG_LCD_W                 320u   /* panel native width (portrait) */
#define CFG_LCD_H                 480u
#define CFG_LCD_ROTATION            1u   /* 0..3; 1 = landscape 480 x 320 (DISPLAY-UI-SPEC). MADCTL table in Ili9488.cpp */
#define CFG_LCD_BGR                 1u   /* MADCTL D3: panel colour filter order [I] bench check: 'lcd screen bars' */
#define CFG_LCD_INVERT              0u   /* 1 = INVON (21h) [I] bench check: 'bars' white must read white */
#define CFG_LCD_BYTE_ORDER          0u   /* bytes per pixel on the bus: 0 = R,G,B (ILI9488 4.7.3.2), 1 = B,G,R [I] */
/* The panel refresh is the frame clock, one frame per TE edge (owner 12-23: 60 a second). ILI9488 5.3.2, with TE on:
 * 18 MHz / (RTNA x 2 (CNT + 1) x 504 lines). FRS 1011 (CNT 15) and 18 clocks a line: 62.0 Hz, 16.1 ms.
 * Before: FRS 0010, 17 clocks, 30.9 Hz. [HW] 'lcd te' must read 60 or more; if not, RTNA 0x11 (65.6 Hz nominal). */
#define CFG_LCD_FRMCTR1          0xB0u   /* B1h p1: FRS 1011, DIVA 00 */
#define CFG_LCD_RTNA             0x12u   /* B1h p2: 18 clocks a line */
#define CFG_LCD_BLANK_LINES        24u   /* with TE on the panel makes VBP + VFP 24 lines (5.3.2); TE rises at their start (7.1.1) */
/* No tearing (display/Frame): a band goes out behind the row the panel is reading and ahead of its next pass. */
#define CFG_LCD_WRITE_PS        67600u   /* one byte on the bus at HCLK 200 MHz, measured (FP.35) */
#define CFG_LCD_SCAN_MIN_US     10000u   /* refresh time taken as real: 100 Hz ... */
#define CFG_LCD_SCAN_MAX_US     45000u   /* ... to 22 Hz */
#define CFG_LCD_SCAN_EDGES         64u   /* TE edges the refresh time is measured over */
#define CFG_LCD_SCAN_LOOK_US     1500u   /* ... from edges seen within this */
#define CFG_LCD_SCAN_DRIFT_US      80u   /* a refresh may differ this much from the measured one */
#define CFG_LCD_TE_LOST_US     200000u   /* no edge for this long: paced by the clock */
#define CFG_LCD_RESET_LOW_MS        1u   /* tRW >= 10 us (ILI9488 13.4) */
#define CFG_LCD_RESET_WAIT_MS     120u   /* tRT <= 120 ms (ILI9488 13.4) */
#define CFG_LCD_SLPOUT_WAIT_MS    120u   /* 5 ms min before the next command (ILI9488 5.2.13); 120 ms before DISPON */
/* ---- OPT-V3F display (12-15): band drawing, no frame buffer. src/display/Frame.h */
#define CFG_LCD_BAND_PX        15360u   /* pixels per band buffer, two buffers (60 KB): 48 panel rows of 320. Bench
                                           (tools/rv32cycles): full redraw 14-20 ms at 200 MHz, 24 rows 15-22 ms */
#define CFG_LCD_SCAN_ORDER         1u   /* 1 = bands in the panel's refresh order (MADCTL without MV): no tearing.
                                           0 = logical rows with the rotation in MADCTL (F23) [HW] */
#define CFG_LCD_FRAME_BUDGET_US 25000u  /* owner: 30 fps with >= 20 % margin. Frames over it are counted */
#define CFG_LCD_TE_FALLBACK_US  16667u  /* no TE edges seen: one frame per this */
#define CFG_SHOT_SEQ_MS         3000u   /* 'shot' bands: no next request for this long ends the sequence */
/* ---- end OPT-V3F band drawing ---- */

/* FSMC bank 1 NE1 = CSX (PD7), NWE = WRX (PD5), A19 = D/CX (PE3), D0-D7. All AF12 (DS0 AF table). RD is tied high. */
#define CFG_LCD_FSMC_AF            12u
#define CFG_LCD_CMD_ADDR   0x60000000u   /* D/CX = A19 low */
#define CFG_LCD_DATA_ADDR  0x60080000u   /* D/CX = A19 high: 8-bit bus, HADDR[25:0] 1:1 (RM Table 40-3) */
/* ---- OPT-V3F display (12-15): bus timing. ----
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
#define CFG_LCD_BYTE_NS   ((CFG_LCD_ADDSET + CFG_LCD_DATAST + 1u) * CFG_LCD_HCLK_NS)   /* pin timing: 50 ns, 45 ns at 200. By DMA a byte takes 67.6 ns at 200 (FP.35) */
/* ---- end OPT-V3F bus timing ---- */
#define CFG_LCD_DMA_WORDS           1u   /* 1 = 32-bit DMA beats, FMC splits each into 4 byte writes, ascending address (RM 40.3) */

/* DMA2 ch1: memory to FSMC, MEM2MEM (no request), fixed destination = the data address (RM 10.2). Own controller
 * since F27 (12-14): on DMA1 ch7 the FSMC beats made the V5F's SPI2 RX DMA miss a byte (overrun, bus froze). */
#define CFG_DMA_LCD_CH              1u

/* TE: panel tearing output on PD8, EXTI line 8, rising edge. EXTI15_8 is one interrupt line shared with RDY_AD, so it
 * belongs to V5F (board/Ads1115), which counts line 8 into the mailbox for the V3F. */
#define CFG_LCD_TE_RATE_MS       1000u   /* 'lcd te' rate window */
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

/* board/Watchdog: a held main loop or a silent power limit switches the output off. Without Q13 (HW-28) a dead short is up
 * to 13.6 W then. From a settled 5 W the LDO has room for about 0.2 s of it [I], so everything together stays under 0.1 s.
 * Longest pass today 1.9 to 4.4 ms, longest time without a reading 13.8 ms (26.615, 26.677, 26.740) [V]. */
#define CFG_WDG_STALE_MS           30u   /* no pass, or no power limit step, for this long: K1 open, EN_COS low */
#define CFG_WDG_RELOAD            525u   /* IWDG counts of LSI / 4. LSI 25 to 60 kHz, 40 typical (DS Table 3-14) */
#define CFG_WDG_IWDG_MIN_MS   (CFG_WDG_RELOAD * 4u / 60u)   /* 35 */
#define CFG_WDG_IWDG_MAX_MS   (CFG_WDG_RELOAD * 4u / 25u)   /* 84 */
#define CFG_WDG_ARM_MS           2000u   /* after a start: the first passes are longer. The LDO never comes on before it */

/* "At the limit" (board/LimitLogic.h). Fold back:
 * - under 1 V is a short: a red LED needs 1.6 V, a 1 Ohm winding at 1 A gives 1 V. Set under 2 V: half the set voltage
 * - OUT+ not rising from one 20 ms window to the next: 4 mV a window is 10 mF at 2 mA. Two windows, 40 ms, are 0.58 J in the LDO at 3 A
 * - 100 mA: over the 67 to 92 mA Q13 leaves in a short (S9 9.1), so the short guard has nothing to see. 0.5 W in the LDO
 * - the full limit is tried once a second for a load that takes over 100 mA near 0 V: 1.1 W mean in all at 3 A */
#define CFG_FOLD_MV              1000u
#define CFG_FOLD_WIN_US         20000u
#define CFG_FOLD_MA               100u
#define CFG_FOLD_TRY_US       1000000u
#define CFG_FOLD_SHOW_US       200000u  /* OUT+ up for this long: no longer shown as folded. A try at a load near 1 V lasts 0.07 s */
/* Turn off. Default 100 ms: 1000 uF to 12 V at 0.12 A, a load step (6 ms) never */
#define CFG_LIMOFF_MS             100u
#define CFG_LIMOFF_MIN_MS           1u
#define CFG_LIMOFF_MAX_MS       10000u

#define CFG_SUPPLY_LOW_MV       17000u   /* 24 V input under this with the buck on: fault [I] buck needs 15.8 V + dropout */
#define CFG_SUPPLY_HIGH_MV      26000u   /* shown red over this (owner 12-30), as the front panel's CFG_IN_GOOD_MAX_MV */
#define CFG_SUPPLY_HYST_MV        500u   /* back above LOW + this: re-armed */
#define CFG_SUPPLY_PERIOD_MS       10u   /* TPC51701 read: each one takes an OUT+ sample from OVP. PA6 (RailMon) watches all the time */
#define CFG_SUPPLY_RAIL_MS          2u   /* PA6 under CFG_SUPPLY_LOW_MV this long: fault. Over the dip of a load step [I] */
#define CFG_SUPPLY_MAX_AGE_MS     100u   /* a reading older than this is not used */
#define CFG_SUPPLY_OK_MS            CFG_SUPPLY_RAIL_MS   /* PSU_OK low this long: fault. Same 24 V input as PA6, same load step dip */
#define CFG_SUPPLY_PG_MS           30u   /* PG_LMR low this long after it was high: fault (tracking dip is 9 ms, S4) */
#define CFG_VPRE_UF              250u   /* VPRE capacitors at most: 91 + 44 uF added 12-13 and those on the board [I] */
#define CFG_SUPPLY_PG_MAX_MS    5000u   /* PG_LMR low is a fault after this, whatever the load drew */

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
#define CFG_SD_MAX_WRITE          176u   /* blocks per write command: CFG_SPILL_OP chunks */
#define CFG_SD_MAX_BLOCKS         128u   /* blocks per read command: 64 KB */
/*  Clips from the SD card (v3f/Play): 320 x 480 RGB565 = 600 blocks a frame, 9.2 MB/s at 30 frames a second */
#define CFG_PLAY_PIECE_BLOCKS      60u   /* one LCD DMA transfer: 48 panel rows, 1.4 ms */
#define CFG_PLAY_PIECES             8u   /* ring = 240 KB, 27 ms of 30 fps: rides over the card's slow moments */
#define CFG_PLAY_START_BLOCKS     420u   /* in RAM before a frame starts; the card brings the rest while it goes out */
#define CFG_PLAY_START_SLOW       180u   /* the same on a slow panel: only its own row scan must not catch up */
#define CFG_PLAY_SLOW_US        27000u   /* panel refresh time from which that holds: 600 blocks at 25 MHz take 28 ms */
#define CFG_PLAY_FRAME_US       (CFG_LCD_W * CFG_LCD_H * 2u / 1000u * CFG_LCD_WRITE_PS / 1000u)   /* a whole frame on the bus: 20.8 ms */
#define CFG_PLAY_BEHIND_US       1800u   /* panel faster than that: start this long after TE, behind its row scan ... */
#define CFG_PLAY_SPARE_US        3000u   /* ... and end this long before its next pass comes by */
#define CFG_PLAY_READ_BLOCKS      120u   /* one card read: long, so the wait before it counts little */
#define CFG_PLAY_EXTENTS          256u   /* pieces a clip may be split into on the card */
#define CFG_PLAY_RETRIES            3u
#define CFG_PLAY_STEPS             16u   /* panel steps a pass */
#define CFG_PLAY_FPS100_MIN       100u
#define CFG_PLAY_FPS100_MAX      3000u
/*  Intro at power-on (owner 12-22): V3F plays the clip once the fonts are in, V5F sends the jingle at its first frame */
#define CFG_INTRO_CLIP       "INTRO   PAV" /* 8.3, card root. Not there: straight to the home screen */
#define CFG_INTRO_JINGLE           15u   /* front panel jingle number */
#define CFG_INTRO_CUT_HZ          200u   /* intro ended by a key: this tone replaces the jingle */
#define CFG_INTRO_CUT_MS           10u
#define CFG_INTRO_LATE_MS         150u   /* panel link not up by then after the first frame: no jingle, it would run behind */
#define CFG_FONT_PACK_MAX       49152u   /* V3F RAM for FONTS.BIN (46,631 B today), a multiple of 512. OPT-V3F: 64 -> 48 KB;
                                           a bigger pack loads as "file too big": raise this with it */
#define CFG_FONT_FILE_NAME   "FONTS   BIN" /* 8.3 directory name in the root */


/* ============================================================ */
/*  S12 / F14 board/Acq - TPC51701 continuous acquisition        */
/*  TIM9_CH3 drives CNV on ADC_CONVERSION (PB12, AF8). TIM4 CC1, */
/*  in step with it, writes the next CFG word (DMA1 ch7); the    */
/*  SPI2 RX DMA (DMA1 ch8) fills a ring in DTCM. TIM10 counts    */
/*  TIM9 periods.                                                */
/* ============================================================ */
#define CFG_ACQ_SPS             (PA_HCLK_200 ? 1000000u : 800000u)  /* conversions a second. 1000000: 800 k current, 200 k voltage (owner 12-22). 800000: 400 k each, the order until 12-23 */
#define CFG_ACQ_FIVE   (CFG_ACQ_SPS == 1000000u)   /* 50 frames, OUT+ in ten odd ones 4 and 6 us apart, every even one current (board/SlotOrder.h). Else I V */
#define CFG_ACQ_I_SPS  (CFG_ACQ_FIVE ? 800000u : CFG_ACQ_SPS / 2u)   /* current samples a second */
#define CFG_ACQ_PAUSE_STEPS           0   /* 1 = 'acq' shows where the time of a DAC pause goes. Trial builds */
/* What the channel before leaves in a sample at 332 ns acquisition, 1/65536 of the difference of the two channels
 * (26.575): a voltage sample keeps some of the current before it (ChannelCarryTab.h), the first current sample after a voltage reads CARRY_1
 * towards it, the second CARRY_2 away from it. Taken off sample by sample (Acq settle()), nothing averaged. */
#define CFG_ACQ_CARRY_1             197
#define CFG_ACQ_CARRY_2             190
#define CFG_ACQ_LOW_CODE              8   /* under this a current sample is at the lower end: more flows back than the range reads */
#define CFG_ACQ_TUNE                  0   /* 1 = bench trial build with 'acq tune', never in a build that stays */
#define CFG_TIM9_AF                   8u  /* PB12 = TIM9_CH3 AF8 (DS alternate function table) [V] */
#define CFG_ACQ_TIM_HZ      CFG_HCLK_HZ   /* TIM9 / TIM10 on HB2 = HCLK, PPRE2 0xx (RM RCC_CFGR0) */
#define CFG_ACQ_PERIOD_CNT  (CFG_ACQ_TIM_HZ / CFG_ACQ_SPS)   /* 125 counts = 1.25 us (250 at 200 MHz) */
#define CFG_ACQ_NS_CNT(ns)  (((ns) * (CFG_ACQ_TIM_HZ / 1000000u) + 999u) / 1000u)   /* ns to timer counts, rounded up */
/* Read after conversion (TPC51701 ds Fig 7, no busy indicator): CNV rises at count 0 (conversion N starts) and stays
 * high past tCONV max, so the busy indicator is off; its fall puts the MSB of N on SDO (tEN 20 ns) and the TIM4 CC1
 * DMA request starts the 16-clock frame that reads N and writes the CFG for N+1. Read during conversion fails: the frame
 * must end within tDATA 263 ns of the CNV rise (F28 12-15: every code read ~0). */
#define CFG_ACQ_CNV_HIGH_NS         670u  /* CNV high: tCONV 668 ns max (TPC51701 ds timing table) */
#define CFG_ACQ_CNV_HIGH_CNT  CFG_ACQ_NS_CNT(CFG_ACQ_CNV_HIGH_NS)   /* 3 / 6 */
#define CFG_ACQ_SCK_MAX_HZ     66700000u  /* 16 clocks = 240 ns, over the part's 55 MHz with the owner's OK (12-23), values right on the bench [V] 26.573. tSCK >= tDSDO 15 + 2 ns (58 MHz), part max 55 MHz. Needs
                                              SPI2 HSRXEN (RM 23.4.10): mode 0 samples SDO on the rising edge, 10 ns
                                              after the falling edge at 50 MHz, under tDSDO 15 ns */
#define CFG_ACQ_FRAME_BITS           16u  /* 16 data bits out, 14 CFG bits in, RB = 1 (no read-back) */
#define CFG_ACQ_REQ_LEAD_NS          40u  /* the frame's DMA request comes this long before the CNV fall: 15 to 60 all read right [V] 26.573 */
#define CFG_ACQ_DMA_LAT_NS           90u  /* that request to the first SCK: what is left of the period [I] */
#define CFG_ACQ_SENT_NS             200u  /* after it the TX DMA has certainly sent the frame's word [I] */
#define CFG_ACQ_QUIET_NS             40u  /* last SCK to the next CNV rise: tQUIET 40 ns min (TPC51701 ds) */
#define CFG_ACQ_DMA_LAT_CNT   CFG_ACQ_NS_CNT(CFG_ACQ_DMA_LAT_NS)   /* 20 / 40 */
#define CFG_ACQ_REQ_GUARD_CNT CFG_ACQ_NS_CNT(100u)   /* a DAC pause starts and ends at least this long before the CNV fall */
#define CFG_ACQ_REQ_CNT       (CFG_ACQ_CNV_HIGH_CNT - CFG_ACQ_NS_CNT(CFG_ACQ_REQ_LEAD_NS))
#define CFG_ACQ_QUIET_CNT     CFG_ACQ_NS_CNT(CFG_ACQ_QUIET_NS)     /* 20 / 40 */
#define CFG_ACQ_CFG_RB                1u  /* CFG bit 0: 1 = no read-back */
#define CFG_ADC_CH_GND                5u  /* IN5 on GND: the lag probe's zero */
#define CFG_ACQ_RING              16384u  /* frames per ring, power of 2: 20.5 ms at 800 kSPS */
#define CFG_ACQ_FILL_GUARD            8u  /* CFG words are written at least this many frames ahead of the DMA */
#define CFG_ACQ_FILL_STEP            16u  /* ... this many at a time with interrupts off: a range change never waits for more */
#define CFG_ACQ_FILL_AHEAD         4096u  /* ... and at most this many (4.1 ms at 1 MSPS). A late pass leaves the plan of the last lap: wrong channel [V] 26.125 */
#define CFG_ACQ_FILL_LOW          1536u  /* fewer than this left: the 1 ms tick has SW_Handler fill up to it, the main loop is late: 0.5 ms are left at the next
                                          * tick. All 4096 after every range change took 0.42 ms, changes every 0.35 ms: more than the processor has [V] 12-29 */
#define CFG_ACQ_FILL_NEAR           256u  /* a range change rewrites this many at once, SW_Handler the rest */
#define CFG_ACQ_SLICE               512u  /* ... and after this many it looks again how far the DMA is: 0.6 ms at the slowest, 2 ms are left */
#define CFG_ACQ_PASS_MAX           8192u  /* frames the reader takes per task() pass */
#define CFG_ACQ_LAG                   2u  /* frames from a CFG word to its data: 2 measured (F28, read after conversion); the probe measures it */
#define CFG_ACQ_LAG_MAX               4u
#define CFG_ACQ_PROBE_AT             16u  /* lag probe: one IN4 word at this frame, IN5 (GND) in the others */
#define CFG_ACQ_PROBE_MIN_CODE    16384u  /* IN4 at 24 V in = 2.0 V = 52 k codes; GND reads near 0 */
#define CFG_ACQ_RESUME_DROP   (CFG_ACQ_FIVE ? 0u : 2u)   /* five: a pause starts between two current samples and its first frame gets its real tag: none is lost.
                                                          * Else: */
#define CFG_ACQ_RESUME_WATCH  (CFG_ACQ_FIVE ? 1u : CFG_ACQ_RESUME_DROP)   /* the range watch starts this many frames after a pause */
#define CFG_ACQ_PAUSE_FLAG(n)  ((((n) & 6u) << 5) | (((n) & 1u) << 3))   /* flag bits 7, 6, 3: periods without a frame before this sample (a DAC write); over 7: the rest in the samples after it */
#define CFG_ACQ_PAUSE_LONG            8u  /* periods: a DAC pause is 4 to 6, longer ones are counted ('acq') */
#define CFG_ACQ_DUE_WAIT  (CFG_ACQ_FIVE ? 16u : 12u)  /* a DAC write waits this many frames at most while a range change is due: 15 us */
#define CFG_ACQ_SWITCH_GUARD          2u  /* range change: the new channel's words go in this many frames ahead of the DMA */
#define CFG_ACQ_RANGE_SETTLE         10u  /* current samples dropped after a range change (10 us) [I] */
#define CFG_ACQ_SAT_CODE          65000u  /* a current code at or over this is out of range */
/* A fixed LOW or MID over its end (board/OverRange.h) */
#define CFG_OVER_BACK_N              128u  /* pairs that all fit the finer range before it is read again: 0.3 ms */
#define CFG_OVER_SHOW_MS            1000u  /* "Over range" shows this long after the last sample: the page asks twice a second, a radio's pulse takes 2 ms */
#define CFG_OVER_SOON_N            25600u  /* pairs, 64 ms: up again within this after the way down is too soon */
#define CFG_ACQ_LAG_FIXED         0x80u  /* in the frame header's lag, for the PC: the range pins stand still, so a change of amplifier gives no recharge */
#define CFG_OVER_BACK_LONG           12u  /* times 0.32 ms: the mean for the tries after a failed one, current that comes back */
#define CFG_OVER_TRY_N              1500u  /* times 0.32 ms: 0.5 s, the longest wait of the way down */
/* A fixed LOW or MID left under load: the drop over the shunts is on the LDO's side and half of it went to the posts at once, +0.76 V
 * at 0.3 A [V] 26.816. One shunt at a time, and the setpoint goes down by that much first */
#define CFG_LEAVE_MIN_UA           5000u  /* under this the drop is what auto-range has too */
#define CFG_LEAVE_LOW_MV            190u  /* LOW to MID: this ... 0.21 V at 0.06 A, 0.23 at 0.3, 0.32 at 1 [V] 26.818 */
#define CFG_LEAVE_LOW_PCT            15u  /* ... plus mV per 100 mA ... */
#define CFG_LEAVE_LOW_MAX_MV        400u  /* ... up to this */
#define CFG_LEAVE_MID_PCT            88u  /* MID to HIGH: mV per 100 mA ... */
#define CFG_LEAVE_MID_MAX_MV        420u  /* ... up to this: the FET's own diode */
#define CFG_LEAVE_SAG_PCT           108u  /* of it asked for, so that the wait ends */
#define CFG_SAG_STEP ((uint32_t)CFG_VSET_RAMP_STEP_CODES)   /* a ramp tick, 70 mV in 0.1 ms: the RC of VSET is worked against as in a ramp [V] 26.818 */
#define CFG_LEAVE_NEAR_MV            20u  /* down far enough */
#define CFG_LEAVE_WAIT_US         10000u  /* the load has not taken it down: go on */
#define CFG_OVER_LEAVE_MA            250u  /* a fixed LOW or MID goes to HIGH over this ... The 2 R is a 0.25 W 1206: 0.35 A */
#define CFG_OVER_LEAVE_MS           1000u  /* ... for this long */
#define CFG_OVER_FAST_MA            1000u  /* over this the two bypass FETs take over 0.8 W each in their body diodes ... */
#define CFG_OVER_FAST_MS             300u  /* ... for this long */
#define CFG_ACQ_EPOCHS              128u  /* range changes queued for the reader, power of 2 */
#define CFG_ACQ_RESUMES             256u  /* DAC pauses queued for the reader, power of 2: a whole ring of ramp ticks. 64 overflowed in a 6.5 ms pass [V] 26.449 */
#define CFG_ACQ_CONT_MAX     0x40000000u  /* longest unbroken stretch reported, frames (22 min). Frame numbers are compared in 31 bits */
#define CFG_ACQ_READ_TIMEOUT_US    6000u  /* two long passes: 2 ms gave up on 3 % of them [V] 26.578. a single read is served from the stream within this, else no reading */
#define CFG_ACQ_PAUSE_MAX_US        200u  /* a DAC pause longer than this: fault, acquisition stops, the bus goes back */
#define CFG_ACQ_START_TIMEOUT_MS     20u  /* the bus and the converter free within this, and the probe done */
#define CFG_ACQ_GAP_CHECK_MS        100u  /* self check of two hardware counters: a gap stays counted, however late it is compared */
#define CFG_ACQ_NOISE_LEN {1u, 2u, 8u, 40u, 400u, 4000u}   /* 'acq noise' block lengths: 400 k, 200 k, 50 k, 10 k, 1 k, 100 SPS */
#define CFG_ACQ_NOISE_MIN_MS        100u
#define CFG_ACQ_NOISE_MAX_MS      20000u
#define CFG_ACQ_LOG_MAX            2048u  /* 'log' snapshot, 3 B a sample */
#define CFG_ACQ_TRIP_STRIDE          7u  /* guard trip trace: every 7th frame, 2048 in 17.9 ms. Odd, so both channels are in it */
#define CFG_ACQ_LOG_LINES_PASS        1u  /* 'log' lines queued per task() pass at most: 8 held the loop over 0.64 ms */
#define CFG_DMA_ACQ_TX_CH             7u  /* DMA1 ch7: CFG words to SPI2 DATAR, on TIM4 CC1 */
#define CFG_DMA_ACQ_RX_CH             8u  /* DMA1 ch8: SPI2 DATAR to the ring, circular */
#define CFG_DMAREQ_TIM4_CH1          20u  /* RM Table 10-2 */
/* board/DacSlot: the DAC write between two ADC frames, counts of 5 ns from the CNV rise */
#define CFG_SLOT_USE                  1u
#define CFG_DMAREQ_TIM8_CH1          32u  /* RM Table 10-2 */
#define CFG_DMAREQ_TIM8_CH2          33u
#define CFG_TIM9_CH4_AF               9u  /* PB11, DS alternate function table */
#define CFG_SLOT_BR                     1u  /* HCLK / (BR + 2) with HSRXEN: 66.7 MHz, over the part on the owner's OK. 11 codes within 1 LSB of 50 MHz [V] 12-24 */
#define CFG_SLOT_ROUNDS               5u
#define CFG_SLOT_ROUND_CNT             28u  /* a byte takes 24. With 24 the mode comes back too soon after the last byte [V] 12-24 */
#define CFG_SLOT_CTL_CNT              1u
#define CFG_SLOT_BYTE_CNT             9u  /* 7 to 13 right, 5 comes before the mode write [V] 12-24 */
#define CFG_SLOT_START_CNT            203u  /* 192 to 214 right, 190 and 217 not [V] 12-24. At 50 MHz only 192 to 196 was: one slip in about 100,000 writes */
#define CFG_SLOT_LEAD_CNT             4u  /* from reading TIM9 to TIM8 running [I], see 'acq' phase */
#define CFG_SLOT_SYNC_CNT             9u  /* DAC_SYNCH falls, next period */
#define CFG_SLOT_CHECK_FROM          25u  /* the last word has come out of the SPI (frame end 192, 10 to 20 later) ... */
#define CFG_SLOT_CHECK_TO           118u  /* ... and the next request is at 126 */
#define CFG_SLOT_FLY_FROM           155u  /* a frame is on its way for certain (asked for at 126, snaps show it from 144 on [V] 12-24) ... */
#define CFG_SLOT_FLY_TO             185u  /* ... and has not ended (192) */
#define CFG_SLOT_LATE_N               3u  /* one word behind in this many periods, no right look between: lost, not late */
#define CFG_SLOT_SLIPS                3u  /* this many slips ... */
#define CFG_SLOT_SLIP_MS          60000u  /* ... within this: the slot goes off, a DAC write pauses the ADC again */
#define CFG_SLOT_PHASE_MIN              -8  /* -4 to -1 seen; the window is 11 to each side */
#define CFG_SLOT_PHASE_MAX               6  /* see above */
#define CFG_SLOT_HW_CNT                0u  /* start by TIM4 CC4 instead of by code, TIM4 count of the first round. 0 = by code. NOT tried on the unit: 'acq slot 1 6 <count>' */
#define CFG_SLOT_FIRE_CNT            150u  /* ... the match that starts TIM8. After CFG_SLOT_TO_CNT, before any count worth trying */
#define CFG_SLOT_FROM_CNT            12u  /* after CFG_SLOT_SYNC_CNT: the match of this period is over */
#define CFG_SLOT_TO_CNT             135u  /* later than this: next period */
#define CFG_SLOT_CLEAR_US             4u  /* a write starts only this long before the earliest end of a frame being sent: 1.7 of its own, 1 for whole us, 1 spare */
#define CFG_SLOT_HOLD_MAX           150u  /* periods a write waits for a frame at most (a full one takes 122 us), then it goes and is counted: Spi2 sends it again after 200 us */
#define CFG_SLOT_STUCK_MS          20u   /* a DAC write that has not started by then: its sample clock is dead. Network frames wait for it [V] 26.756 */
#define CFG_SLOT_FRAME_RULE          32u  /* 0: a write starts only with no frame out. 32: also while one is being sent, well before its end (board/FrameTurn.h) */
#define CFG_ETH_LOAD_US              10u  /* rule 32: not this soon after a frame's start, the DMA fetches and loads it [I] */
#define CFG_USB_TURN_US            60u  /* a USB packet the PC has not taken for this long: it is not asking, a write goes. Taken in 1 to 20 us while it reads [I] */
#define CFG_ETH_AFTER_US              2u  /* a write starts this long after an end was seen, whole us: 1 to 2 [I] */
#define CFG_ETH_AGAIN                20u  /* the end interrupt asks for itself again while the DMA closes a frame, this often at most */
#define CFG_ETH_REKICK_US            50u  /* a frame is out and the DMA rests this long: it is asked again */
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
#define CFG_ADS_STOP_MS               10u   /* after the stop write, before a single reading of the same channel: its tap comes back from the 1 % */
#define CFG_ADS_STOP_SHORT_MS          3u   /* the same for a channel the stream was not on: one conversion is 1.3 ms at most (DS: 860 SPS, 10 %) */
#define CFG_ADS_READ_US              400u   /* asking for a conversion and taking it over the bus takes less */
#define CFG_TAP_CONV_US             1163u   /* one conversion at 860 SPS */
#define CFG_TAP_MIN_N                  4    /* board/TapEnd: readings at least */
#define CFG_TAP_TOL_PCT               15    /* ... its 100 nF and the 1 % of the resistors are this much off at most [I] */
#define CFG_ADS_STREAM_TIMEOUT_MS     50u   /* no RDY_AD edge this long: stream lost */
#define CFG_SENSE_MAX_DROP_V           1u   /* most the loop adds to VSET, V at OUT+ [I]; more = leads off */
#define CFG_SENSE_MAX_DROP_MV   (CFG_SENSE_MAX_DROP_V * 1000u)
#define CFG_VTRIM_N                  512u   /* local: readings behind the one nudge after a new set voltage, 0.6 s. Slow ADC step 0.5 mV */
#define CFG_VTRIM_REMOTE_N           128u   /* remote: per correction, the lead drop follows the load */
#define CFG_VTRIM_REMOTE_FAST_N       32u   /* remote, not on its voltage yet: 37 ms */
#define CFG_VTRIM_REMOTE_OUT_UV      150    /* remote: outside 0 to +0.5 mV by this, twice in a row: at once. One mean of 128 is within 0.1 mV */
#define CFG_VTRIM_REMOTE_MEANS         8u   /* remote, steady: that many of them, 1024 readings as CFG_VTRIM_HOLD_N, against 0 to +0.5 mV */
#define CFG_LEAD_MS                   10u   /* remote: mean current for the wire drop, 100 a second (owner 12-29) */
#define CFG_LEAD_MIN_UA             5000   /* the resistance is taken from this current ... */
#define CFG_LEAD_MIN_UV             3000   /* ... and this drop up: the two taps differ by up to 0.7 mV [V] 26.1550 */
#define CFG_LEAD_MAX_R          10737418   /* 10 ohm */
#define CFG_LEAD_STILL_DIV            12   /* the current stands still: in 10 ms the drop changed by this share of what is to be made up at most */
#define CFG_SENSE_STEP_MS              2    /* from OUT+ standing still to the first reading that counts for the end of the tap */
#define CFG_SENSE_SURE_UV            300    /* the end is known this well: a mean like any other */
#define CFG_SENSE_TAIL_MS             20u   /* OUT+ came back from a dip: 5 times the tap's 4.1 ms */
#define CFG_SENSE_RAISE_MS            10u   /* ... our own raise is there in this time: no dip */
#define CFG_SENSE_STILL_UV          1500    /* OUT+ may move this far behind the readings, ms means */
#define CFG_SENSE_QUIET_UV           250    /* ... less than this is its noise */
#define CFG_SENSE_FALL_DIV            64    /* ... and the current fall by this share */
#define CFG_SENSE_FILL_N              32    /* ... it falls so many times as far again: 0.8 ohm and 50 mF take 40 ms, the readings 5 */
#define CFG_SENSE_NOISE_DIV         8192    /* ... less than this is its noise */
#define CFG_SENSE_QUICK_N             16   /* wires not known yet: readings behind the first correction, 19 ms */
#define CFG_SENSE_QUICK_LOAD_MS       25   /* ... after a load step: the tap settles, 4.1 ms */
#define CFG_SENSE_SAG_MV              30   /* OUT+ this far under what VSET asks: a limit holds it, SENSE+ says nothing */
#define CFG_LEAD_BIG_CODES             5   /* a step this big: SENSE+ settles again before it is read */
#define CFG_SENSE_DROP_NEW_UV        700   /* a lead drop this far off the last: another load */
#define CFG_VTRIM_FIRST_MS          1000u   /* from the end of the ramp to the first reading: the tap capacitor creeps, after 0.3 s it was up to 0.9 mV out [V] */
#define CFG_VTRIM_FIRST_MS_PER_V     200u   /* and this much more per volt stepped: the creep follows the step, 11 V down left 0.35 mV after 1 s [V] */
#define CFG_VTRIM_HOLD_N            1024u   /* locked: mean of 1.2 s */
#define CFG_VTRIM_RELEASE_UV        1000   /* owner 12-16: one nudge, then keep it. Moved again only when OUT+ is 1 mV or more off the set voltage */
#define CFG_VTRIM_RELEASE_TIMES        2u   /* local: that many means in a row */
#define CFG_VTRIM_AIM_UV             250   /* where the output ends: the middle of 0 to +0.5 mV (owner 12-16). The slow ADC reads within 0.14 mV of the Keithley [V] 12-24 */
#define CFG_VTRIM_CREEP_UV          130   /* OUT+ creeps on this much after the nudge, the way it moved: 110 to 180 uV on 7 of 9 steps, 0 and 300 on two [V] 26.722 */
#define CFG_VTRIM_CREEP_MV         4000   /* ... from a step this big, in proportion below */
#define CFG_VTRIM_LO_UV              130   /* no step while the mean is between LO and HI: one DAC code is 239 uV, so no hunting */
#define CFG_VTRIM_HI_UV              370
#define CFG_VTRIM_MIN_MV             100u  /* under this OUT+ is near its 70 mV floor */
#define CFG_VTRIM_MAX_MV              60   /* most the loop moves OUT+ without sense leads; a larger error is a limit or a fault, not drift */
#define CFG_VTRIM_KEEP_PPM           400   /* most of the learned correction carried to the next setpoint: warm-up drift is 200 ppm [V] */
#define CFG_VTRIM_LEARN_MV          500u  /* drift learned from here up */
#define CFG_DFIT_P_OFF            250000  /* DriftFit, uV^2: offset 0.5 mV at first */
#define CFG_DFIT_P_PPM             10000  /* ppm^2: slope 100 ppm at first, warm-up is 200 ppm [V] */
#define CFG_DFIT_P_OFF_MAX       2250000  /* the doubt grows to these and no further: x 256 stays in 31 bits */
#define CFG_DFIT_P_PPM_MAX         20000
#define CFG_DFIT_Q_OFF              2500  /* and 50 uV ... */
#define CFG_DFIT_Q_PPM               100  /* ... and 10 ppm more doubt per nudge */
#define CFG_DFIT_R                 40000  /* one voltage against the line: 0.2 mV */
#define CFG_DFIT_OFF_MAX_UV         3000
#define CFG_DFIT_LEFT_MAX_UV        1500
#define CFG_SENSE_OVP_GUARD_MV       100u   /* OUT+ never trimmed above the OVP limit minus this. 500: 4.0 V under a limit of 4.35 V got no correction at all [V] 26.1552 */
#define CFG_SENSE_MIN_OUT_MV         500u   /* setpoint under this: no correction */
#define CFG_SENSE_MAX_AGE_MS         100u   /* stream sample older than this: ADS lost */
#define CFG_SENSE_RETRY_MS          2000u   /* after a fallback to local: try the leads again */
#define CFG_SENSE_OPEN_MV           1000   /* SENSE- over this: lead not on. Open 1638 to 1645 mV, on the DUT 1 mV [V] S5 5.2b, S11 11.0, 12-30 */
#define CFG_SENSE_OPEN_PERIOD_MS    2500u   /* leads not on: looked at again, long enough for the nudge's 1.2 s mean between two looks */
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
/* Link v2 settings (DATA/PANEL_LINK.md). Kept in the EEPROM, sent again on every panel HELLO. */
#define CFG_PANEL_THEMES             12u   /* theme ids 0 to 11, 0 = brand */
#define CFG_PANEL_THEME_CUSTOM     0xFFu   /* THEME payload: own effect, two colours, period */
#define CFG_PANEL_FX                  8u   /* effect ids 0 to 7 */
#define CFG_PANEL_PERIOD_MIN_MS     200u
#define CFG_PANEL_PERIOD_MAX_MS   60000u
#define CFG_PANEL_BL_DEF             60u   /* % screen backlight, the panel's own default (its CFG_BL_DEFAULT) */
#define CFG_PANEL_BRIGHT_DEF         32u   /* key LED brightness 0 to 255 */
#define CFG_PANEL_REST_DEF            5u   /* %: a key that is not pressed (owner 12-30) */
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
#define CFG_PANEL_UPD_HELLO_MS     8000u   /* after BOOT: the new firmware says HELLO, or its loader READY: 3 starts, or BOOT_TRIAL_LINK_MS there */
#define CFG_PANEL_UPD_POLL_MS        20u   /* file state in the mailbox: shared SRAM is never polled faster */
#define CFG_PANEL_UPD_CRC_WORDS      64u   /* image CRC32: words per main-loop pass */
#define CFG_PANEL_UPD_LINE_BYTES   4096u   /* one progress line per this many bytes */
#define CFG_PANEL_RESUME_MS          50u  /* RESUME not answered by then: again */
#define CFG_PANEL_RESUME_TRIES        3u
#define CFG_PANEL_HELLO_MS          500u   /* HELLO period while no panel answers */
#define CFG_PANEL_PING_MS          1000u   /* PING period while up */
#define CFG_PANEL_LOST_MS          3000u   /* no frame for this long: link down, FAULT_PANEL */
#define CFG_PANEL_PARTIAL_MS         20u   /* a frame that stops half way is dropped after this */
#define CFG_PANEL_LEDS               25u   /* 24 key LEDs and the POWER LED */
#define CFG_PANEL_LED_OUTPUT         23u   /* the light under OUTPUT, chain order from the panel PCB */

/* S18 logic port and trigger. Trigger on TIM10 CH4 (PF7 AF9): TIM10 counts TIM9 periods, so a timestamp is an
 * acquisition frame (CFG_ACQ_PERIOD_CNT HCLK counts). Capture and pulse run on DMA2 ch4, nothing in an interrupt. */
#define CFG_TIM10_AF                  9u   /* PF7 = TIM10_CH4 AF9 (DS alternate function table) [V] */
#define CFG_DMA2_TRIG_CH              4u
#define CFG_DMAREQ_TIM10_CH4         48u   /* RM Table 10-2 */
#define CFG_TRIG_RING                32u   /* power of 2: 32-bit timestamps */
#define CFG_TRIG_KEEP                16u  /* newest pulses in, for TRIG:EVEN? */
#define CFG_TRIG_FILTER_NS           80u   /* input filter: rejects pulses under this */
/* IC4F (RM 15.4 CHCTLR2, CKD 0 so fDTS = HCLK): 0011 = 8 samples at HCLK, 0101 = 8 at HCLK / 2, 0111 = 8 at / 4 */
#define CFG_TRIG_FILTER   (8000u / (CFG_HCLK_HZ / 1000000u) >= CFG_TRIG_FILTER_NS ? 3u : \
                           16000u / (CFG_HCLK_HZ / 1000000u) >= CFG_TRIG_FILTER_NS ? 5u : 7u)   /* 3 / 5 */
#define CFG_TRIG_FILTER_CLKS (CFG_TRIG_FILTER == 3u ? 8u : CFG_TRIG_FILTER == 5u ? 16u : 32u)
#define CFG_TRIG_LEAD_CNT             8u   /* a pulse starts at least this many frames ahead (10 us) */
#define CFG_TRIG_MIN_WIDTH_CNT        2u   /* the DMA rewrites the compare value between the two edges */
#define CFG_TRIG_WIDTH_MIN_US         3u   /* CFG_TRIG_MIN_WIDTH_CNT, in whole us */
#define CFG_TRIG_PULSE_MAX_US    100000u   /* delay and width, as the console */
#define CFG_TRIG_OUT_DEFAULT_US      10u
/* The logic lines in the sample stream (board/LogicTap.h). TIM4 asks once a frame, after the frame's own request, so the
 * acquisition's transfers go first. The lines are read 0.88 us (I2C clock) and 0.98 us after the current sample's instant. */
#define CFG_DMA2_LOGIC_CH             7u   /* DMA2 ch7: port E, C or A, on TIM4 CC3, with the interrupt */
#define CFG_DMA2_LOGIC2_CH            8u   /* DMA2 ch8: port B (I2C clock), on TIM4 CC2 */
#define CFG_DMAREQ_TIM4_CH2          21u   /* RM Table 10-2 */
#define CFG_DMAREQ_TIM4_CH3          22u
#define CFG_LOGIC_CC2_CNT  (CFG_ACQ_REQ_CNT + CFG_ACQ_DMA_LAT_CNT)
#define CFG_LOGIC_CC3_CNT  (CFG_LOGIC_CC2_CNT + CFG_ACQ_NS_CNT(50u))
#define CFG_LOGIC_RAW               256u   /* frames in the raw rings, 2 B each: a half lands every 160 us */
/* The port as SPI4, I2C2 or USART6 (board/DigIo.h): DMA2 ch7 and ch8, as listening. RM Table 10-2, DS alternate functions. */
#define CFG_DMAREQ_SPI4_TX           69u
#define CFG_DMAREQ_SPI4_RX           70u
#define CFG_DMAREQ_I2C2_TX           75u
#define CFG_DMAREQ_I2C2_RX           76u
#define CFG_DMAREQ_TIM5_UP           30u   /* RM Table 10-2: every 25 us, always (CFG_CC_TICK_US). The clocks for a stuck I2C bus */
#define CFG_DMAREQ_USART6_TX         95u
#define CFG_DMAREQ_USART6_RX         96u
#define CFG_DIG_SPI_AF                5u
#define CFG_DIG_SDA_AF                9u
#define CFG_DIG_SCL_AF                4u
#define CFG_DIG_UART_AF               8u
#define CFG_DIG_UART_QUEUE         4096u   /* received bytes that wait for the PC: the memory of the packed lines, 0.35 s at 115200 */
#define CFG_DIG_UART_FEW            64u   /* bytes in the DMA ring that are worth a look at once */
#define CFG_DIG_LATE_US           25000u   /* a transfer this long past its bytes is late: two long main-loop passes for each step */
#define CFG_DIG_STUCK_US          25000u   /* SDA low this long before a transfer: a target holds it (SMBus gives up after the same time) */
#define CFG_DIG_SCAN_FIRST         0x08u   /* 7-bit addresses under and over these are reserved */
#define CFG_DIG_SCAN_LAST          0x77u
#define CFG_LOGIC_SLIPS               2u   /* the count is off this many looks in a row: out of step */

/* ============================================================ */
/*  S15-PD / F18 board/UsbPd - USB-C PD sink, 21 or 20 V at 3 A  */
/*  On-chip USBPD (RM ch. 24), CC1 PB3 / CC2 PB4 AF4 (DS Table   */
/*  2-2-17). Owner 2026-12-26: 21 V fixed, 21 V PPS, 20 V fixed,  */
/*  3 A each. Any other offer is refused, output stays off.      */
/* ============================================================ */
#define CFG_PD_MV                 21000u  /* first choice, fixed or PPS */
#define CFG_PD_LOW_MV             20000u  /* second, fixed (owner 2026-12-26) */
#define CFG_PD_MA                  3000u  /* never less */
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
/* The chip's PD receiver never gets a byte at HCLK 200 MHz, at 100 it does, WCH's example runs at 120 (26.973 to 26.976). So over
 * 120 MHz TIM6 and DMA2 ch8 or ch4 sample the comparator and board/PdSoftRx.h decodes. Sending stays with the chip. */
#define CFG_PD_SOFT_RX  (CFG_HCLK_HZ > 120000000u)
#ifndef CFG_PDRX_HZ
#define CFG_PDRX_HZ             3333333u  /* 5 samples in half a bit. 2.5 MHz loses messages at 330 kbit/s, 4 MHz gains nothing (pdrx_test) */
#define CFG_PDRX_GLITCH               2u  /* so many samples are no edge */
#endif
#define CFG_PDRX_RING               256u  /* 16 bits each: an interrupt every 38 us */
#define CFG_PDRX_GC_SAMPLES          95u  /* GoodCRC not before this many samples after a message: 28 us (tInterFrameGap 25), by the next interrupt */
#define CFG_DMAREQ_TIM6_UP          122u  /* RM Table 10-2 */
#define CFG_PD_DUP_US             10000u  /* the same header again this soon is a retry: nRetryCount tries are 4 ms apart at most */
#define CFG_PD_BUSY_US             8000u  /* our message waits this long for a free line, then it goes */
#define CFG_PD_STALL_MS              10u  /* main loop held longer: the first offer gets no GoodCRC, its Request would miss 24 ms */
#define CFG_PD_TRACE                 32u  /* `pd log`: the first half after the plug, and the newest half */
#define CFG_PD_CC_POLL_MS             1u  /* CC comparators, debounced 10 ms and more by the PD standard */
#define CFG_PD_ATTACH_MS            120u  /* tCCDebounce 100-200 ms */
#define CFG_PD_ATTACH_USB_MS         20u  /* on USB power alone the plug was in long before the start: no time to lose */
#define CFG_PD_CC_LOW_MS              5u  /* messages pull CC low for us: gone only when low this long */
#define CFG_PD_DETACH_MS             20u  /* tPDDebounce 10-20 ms, CC low the whole time */
#define CFG_PD_CMP_US                20u  /* the comparator settles before another level is read (WCH waits 2 us) */
#define CFG_PD_CC_QUIET_MS            2u  /* comparator level moved only this long after bus traffic */
#define CFG_PD_WAIT_CAPS_MS         620u  /* tTypeCSinkWaitCap 310-620 ms */
#define CFG_PD_SENDER_RESP_MS       100u  /* tSenderResponse 24-33 ms, and slow chargers: we do not cut them off (Linux waits 60) */
#define CFG_PD_PS_TRANS_MS          700u  /* tPSTransition 450-550 ms, same reason */
#define CFG_PD_SINK_REQ_MS          120u  /* tSinkRequest 100 ms at least, after Wait */
#define CFG_PD_HR_RECOVER_MS       3000u  /* after a Hard Reset: VBUS off, back on, caps again */
#define CFG_PD_RESETS                 2u  /* nHardResetCount */
#define CFG_PD_STAND_MS              40u  /* restarted under a contract: listen this long, then Soft_Reset */
#define CFG_PD_STAND_TRIES            6u  /* Soft_Reset and Get_Source_Cap in turn, about 2 s, before it is reported */
#define CFG_PD_REQ_ROUNDS             2u  /* a Request without GoodCRC: this many rounds of tries more, all within 15 ms */
#define CFG_PD_FAILS                  3u  /* a contract in place is given up after this many failed requests in a row */
#define CFG_PD_AGAIN_MS             300u  /* and tried again after this */
#define CFG_PD_WAITS                 10u  /* Wait this often in a row: 5 V for now */
#define CFG_PD_REJECT_MS           1000u  /* 21 or 20 V asked for again after a Reject */
#define CFG_PD_REJECT_SLOW_MS     30000u  /* later on */
#define CFG_PD_FAST_TRIES             4u
#define CFG_PD_SLOW_MS            10000u  /* a charger that went silent: asked again this often */
#define CFG_PD_PPS_REFRESH_MS      5000u  /* PPS request repeated, 10 s at most (tPPSRequest) */
#define CFG_PD_PPS_TXNG_MAX_MS     1500u  /* PD3: SinkTxNG holds our message at most this long */
#define CFG_PD_CHUNK_NS_MS           45u  /* tChunkingNotSupported 40-50 ms */
#define CFG_PD_QUIET                  1u  /* USB power, so many listening times without a word: Hard Reset once, if the panel brings us back. 3: 1.2 s longer on 5 V, 12-30 */
#define CFG_PD_ARM_MS               500u  /* the panel's answer by then */
/* S14 EEPROM, calibration and settings store (BL24C32 on I2C4, board/Eeprom, Store, Cal, Settings) */
#define CFG_EEPROM_PAGE              32u
#define CFG_EEPROM_BYTES           4096u
#define CFG_EEPROM_WRITE_MS           5u  /* BL24C32 write cycle, max: the task waits it out, then polls for the ACK */
#define CFG_EEPROM_POLL_MS           25u  /* no ACK after this: the write failed */
#define CFG_EEPROM_SCRATCH       0x0F80u  /* end of the tables; the panel's sweep copies (CFG_SWP_ADDR) follow */
#define CFG_EEPROM_TEST          0x04E0u  /* S19 test area, the page 0x4E0-0x4FF behind capacitor model copy A */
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
#define CFG_CAL_ADS_N                64u  /* single slow ADC readings averaged per guided-cal point: about 1 s */
#define CFG_CAL_ADS_TIMEOUT_MS     4000u
#define CFG_LTAB_ADDR_A          0x0400u  /* LDO_VOLT readback table copies, 156 B each, behind the calibration copies */
#define CFG_LTAB_ADDR_B          0x0800u
#define CFG_LTAB_MAGIC       0x4C544231u  /* "LTB1" */
#define CFG_CTAB_ADDR_A          0x04A0u  /* output capacitor model copies, 48 B + 16 B header each, behind the fast readback table */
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
#define CFG_CAL_SHOW_LINES            4u    /* lines of 'cal show zl' per loop pass: the stream's send ring lasts 13 ms */
#define CFG_CAL_ZF_N                 55u  /* fine points: one per zero-load point, 1 nA each (the table is 16 nA) */
#define CFG_ZLIVE_SHIFT              13u  /* live zero: learns with 8.2 s per point (1 ms steps), 400 nA per ms noise -> about 3 nA [V] 26.137 */
#define CFG_ZLIVE_FAST_N           8192u  /* the first steps after power-on are a plain mean (8.2 s: 400 nA / sqrt(8192) = 4.4 nA); the 8.2 s filter alone took 45 s from +300 nA [V] 26.227 */
#define CFG_ZLIVE_HOLD_US      60000000u  /* learns at most 60 s after the last move: at 5 s the soak error (150 nA) and at 20 s (up to 200 nA, 12 V read +200 later) were learned into the zero [V] 26.151, 26.159 */
#define CFG_ZLIVE_HOLD_MIN_US   5000000u  /* and at least 5 s */
#define CFG_ZLIVE_HOLD_US_PER_MV   4000u  /* 4 s per volt moved: 0.5 V 7 s, 5 V 25 s, 12 V 53 s [V] raw-8 */
#define CFG_ZLIVE_MAX_NA        2000000   /* one step's error is clipped to this before it is learned (HIGH reads 2 mA idle) [V] 26.109 */
#define CFG_UZ_BLOCK_SHIFT            7u  /* manual zero (cal uz, the Zero button): a running mean kept in blocks of 128 steps of 1 ms ... */
#define CFG_UZ_BLOCKS                16u  /* ... the last 16 of them, 2 s: a click applies it at once. 0.5 s left 30 nA of noise at 12 V [V] 26.287 */
#define CFG_UZ_CLIP_NA            1000000  /* relay open: the board's own zero takes no more than this */
#define CFG_UZ_MAX_NA          2000000000  /* the largest reference: a shown current less it fits 32 bits */
/* Calibrate current (board/CurCal.h) */
#define CFG_CCAL_MIN_MV             500u  /* points under it take the value of this one */
#define CFG_CCAL_WIDE_MV           1050u  /* a point is smoothed over this much on both sides */
#define CFG_CCAL_JUMP_LO_MV        3260u  /* the zero sweep measures this part finer */
#define CFG_CCAL_JUMP_HI_MV        3360u
#define CFG_CCAL_ISET_UA          50000u
#define CFG_CCAL_LOAD_NA           1000   /* LOW over this ... */
#define CFG_CCAL_LOAD_NA_V          400   /* ... plus this a volt: something is connected. A meter on 100 V draws 0.1 uA a volt, an electronic load that is off 1.7 */
#define CFG_CCAL_OWN_NA          150000   /* ... on a board whose own draw was never measured: 66 to 78 uA */
#define CFG_CCAL_CHECK_MV          5000u  /* looked at first, before the zero sweep */
#define CFG_CCAL_SETTLE_MS          600u
#define CFG_CGUIDE_SETTLE_MS       3500u  /* guided calibration: the nudge is over and OUT+ has stopped to creep, the 47 uF to soak */
#define CFG_CGUIDE_SETTLE_MS_V      400u  /* ... and this much more a volt moved */
#define CFG_CGUIDE_FINE_MS         1500u  /* ... the unit against itself: the tap of the slow ADC is there */
#define CFG_CGUIDE_JUMP_MV         3100u  /* LOW: no point from here to over CFG_CCAL_JUMP_HI_MV */
#define CFG_CGUIDE_OVP_MV           200u  /* points stay this far under the over-voltage limit */
#define CFG_CGUIDE_TEST_MV          500u  /* the wires are tried with this */
#define CFG_CGUIDE_LOAD_MV         6000u  /* for an electronic load: its least volts, and no heat in the LDO */
#define CFG_CGUIDE_HEAT_MW         4000u  /* in the LDO, its limit is CFG_LDO_P_MAX_MW */
#define CFG_CGUIDE_SURE_UV         4000   /* a value this far from the line of the points before it is asked about once */
#define CFG_CGUIDE_LOST_MS        90000u  /* no command: the PC is gone. A browser lets a hidden page ask once a minute */
#define CFG_CGUIDE_BLOCK            256u  /* bytes of the calibration in one line of hex */
#define CFG_CCAL_LOW_MS             150u
#define CFG_CCAL_MID_MS             200u
#define CFG_CCAL_HIGH_MS            700u
#define CFG_CCAL_POINT_MS          2250u  /* for the time left: a point, the sweep */
#define CFG_CCAL_SWEEP_MS         90000u
/* Zero with the output on, all three ranges (board/ZeroAll.h) */
#define CFG_ZALL_SKIP_MS            120u  /* after the change of range: the 47 uF has its charge back */
#define CFG_ZALL_HIGH_MS            500u  /* 4 uA of noise */
#define CFG_ZALL_MID_MS             200u
#define CFG_ZALL_LOW_MS             100u
#define CFG_ZALL_OWN_MID_NA      250000   /* more than MID or HIGH can be off beside the finer range */
#define CFG_ZALL_OWN_HIGH_NA    1000000
#define CFG_ZALL_STILL_LOW_NA      3000   /* a load that moves more than this from 10 ms to 10 ms: the ranges are not compared */
#define CFG_ZALL_STILL_MID_NA     15000
#define CFG_ZALL_STILL_HIGH_NA   400000
#define CFG_ZALL_LOW_UA             330u  /* LOW is measured under this, MID under the next */
#define CFG_ZALL_MID_UA           33000u
#define CFG_UZ_OWN_MID_NA           3000   /* a zero this small taken in MID or HIGH is that range's own error ... */
#define CFG_UZ_OWN_HIGH_NA        300000   /* ... and stays out of the other ranges */
#define CFG_CAP_OUT_AGE_US          20000u  /* OUT+ of the capacitor model's last step is fresh this long (steps every 1 ms) */
#define CFG_POST_NA_PER_KV              0u  /* pA per V. The 96.9 nA/V of raw-5 was the Keithley DCV input on the posts (10 MOhm), a real load: shown. The board itself adds +5 to +20 nA at 1-8 V [V] zkr-1 */
#define CFG_ZLIVE_BAND_LO_MV       3265u  /* no learning near the INA240 jump (3.283-3.296 V) [V] 26.136 */
#define CFG_ZLIVE_BAND_HI_MV       3335u
/* Disturbed state (board/DisturbLogic.h): rms at the ADC pin, normal and disturbed [V] 326 raw records */
/* The cause [V] 26.1046: +3.3V falls to 2.85 V and comes back 6600 times a second. Seen by the chip's supply detector (PVD). */
#define CFG_SUP_PVD_LEVEL             6u   /* DS, PVD thresholds, PLS 110: under 2.99 V, over 3.10 V again. Bad supply 38 to 53 % of the time, normal never */
#define CFG_SUP_FROM_MS             150u   /* after the start and with the full input voltage: the load that shows it is on */
#define CFG_SUP_BLOCK_MS             40u
#define CFG_SUP_BLOCKS                4u   /* good in all of them: not looked at again */
#define CFG_SUP_LOOKS_MIN            50u   /* looks in a block, one every main loop pass */
#define CFG_SUP_TRIES                10u   /* restarts in a row. 2 at most needed in 7 of 7 */
#define CFG_SUP_TRIES_ADDR    0x2017FFF8u  /* the last 8 bytes of MAILBOX: count and ~count, kept over a reset */
#define CFG_DISTURB_BLOCK  (CFG_ACQ_FIVE ? 200u : 400u)   /* OUT+ samples, 1 ms: seven periods, and a voltage ramp is still flat */
#define CFG_DISTURB_BLOCK_MAX  (10u * CFG_DISTURB_BLOCK)   /* a longer one (stream paused, main loop held up) is not judged */
#define CFG_DISTURB_OUT_UV          800u   /* over it in every block. Normal at rest 120 to 400, disturbed 1260 to 1420 */
#define CFG_DISTURB_OUT_MAX_UV     2500u   /* a step: not judged */
#define CFG_DISTURB_IN_UV          1200u   /* the 24 V input, over the same time. Normal 500 to 800, disturbed 1700 to 2200 */
#define CFG_DISTURB_IN_MIN           50u   /* samples of it, one every 10 ms */
#define CFG_DISTURB_DEV_X4            8u   /* the current pin moves over 2 times what OUT+ does: the device pulses. In the state 1.0 to 1.4, the pulsing device 4 and more */
#define CFG_DISTURB_DEV_MIN          50u   /* samples of that pin in the block */
#define CFG_DISTURB_DEV_BACK          8u   /* such a block takes back this many of the run */
#define CFG_DISTURB_FOUND_N  (1000u * CFG_DISTURB_BLOCK)   /* OUT+ samples: 1 s */
#define CFG_DISTURB_GONE_N  (10000u * CFG_DISTURB_BLOCK)   /* 10 s without it: the fault goes */
/* start-up zero sweep, K1 open: level and slope of LOW's own current (board/ZeroLine.h) */
#define CFG_ZSWEEP_N                 16u   /* stops kept */
#define CFG_ZSWEEP_MIN_N              6u   /* with 4 or 5 one far-off stop at the edge leaves the line undecided */
#define CFG_ZSWEEP_MIN_SPAN_MV     6000
#define CFG_ZSWEEP_MID_MV          7000    /* the level is the value here */
#define CFG_ZSWEEP_CLIP_NA        20000    /* the first auto-zero after a restart was 3.4 uA off, the 47 uF still gave charge back: 2000 left 1.5 uA of it in LOW [V] 12-24 26.708 */
#define CFG_ZSWEEP_SD_NA             15    /* one stop against the line [V] 26.356 */
#define CFG_ZSWEEP_HUBER_NA          25
#define CFG_ZSWEEP_LEVEL_NA         150    /* sd expected before a sweep; seen: 0 to +79 */
#define CFG_ZSWEEP_SLOPE_NA_V        20    /* seen: -2.8 to +10 */
#define CFG_ZSWEEP_PASSES            40u
#define CFG_ZSWEEP_MV   {1000u, 4000u, 7000u, 10000u, 13000u, 10000u, 7000u, 4000u, 1000u}   /* the same up and down: what the capacitor leaves mostly cancels */
/* a known error per stop, taken off. None: with this order the line is 7.9 to 11.3 nA rms from the truth without one, against
 * 12.8 to 23.3 for the order before (two 14 s records, one start-up [V] 12-23) */
#define CFG_ZSWEEP_DEV_NA {0, 0, 0, 0, 0, 0, 0, 0, 0}
/* the stops are run twice and only the second pass counts: after a rest the first reads 14 nA low, warm +4 [V] 26.464.
 * The board's level does not move inside one start (+-5 nA in 70 min), so its lines are averaged */
#define CFG_ZSWEEP_MEAN_N            4u
#define CFG_ZSWEEP_RAMP_CODES         2u  /* DAC codes a ramp tick between stops: 4.8 V/s, the 47 uF draws 0.22 mA and LOW reads it. At full rate every stop went through MID [V] 26.657 */
#define CFG_ZSWEEP_MOVE_MS         6000u  /* a move takes 0.63 s, from 13 V to 0 2.8 s */
#define CFG_ZSWEEP_STOP_MS         3500u   /* per stop */
#define CFG_ZSWEEP_SKIP_MS         1000u   /* of it not used: the capacitor model is worst just after a step */
#define CFG_ZSWEEP_MIN_STEPS       1000u   /* 1 ms readings a stop needs */
/* The zeros of MID and HIGH, at the first stops of the counting pass, relay open */
#define CFG_ZSWEEP_WIDE_N              5u  /* 1, 4, 7, 10, 13 V: the ripple of HIGH over the voltage, +-15 uA, mostly cancels [V] 26.796 */
#define CFG_ZSWEEP_WIDE_MIN_N        200u  /* 1 ms readings */
#define CFG_ZSWEEP_WIDE_MID_NA     50000   /* one sweep moves a zero by no more than this */
#define CFG_ZSWEEP_WIDE_HIGH_NA  1000000
/* MID and HIGH round the amplifiers' jumps at 3.29 and 3.30 V: over 100 uA within a few mV, and they move with the 3.3 V rail
 * [V] 26.810. Measured at the end of every sweep, on top of the table */
#define CFG_ZFINE_N                  25u
#define CFG_ZFINE_MV               3284u
#define CFG_ZFINE_STEP_MV             2u
#define CFG_ZFINE_SKIP_MS            90u
#define CFG_ZFINE_MID_MS            200u  /* a step, the skip in it */
#define CFG_ZFINE_HIGH_MS           400u
#define CFG_ZFINE_MIN_N              60u
#define CFG_ZFINE_UNIT_NA             4   /* MID, in 16 bits; HIGH 16 times that */
#define CFG_ZSWEEP_WIDE_SKIP_MS      100u  /* after the change of range */
#define CFG_ZSWEEP_MID_MS            400u
#define CFG_ZSWEEP_HIGH_MS          1100u  /* 1 s of samples: 3 uA of noise a stop */
#define CFG_ZSWEEP_QUIET_MS        1000u   /* output off this long before it starts */
/* The first sweep after a start: its first stops are short and give a line at about 10 s, taken over by the full passes.
 * With 4 stops 18 nA rms off the true line warm and 23 rested (20 sweeps), without a line mostly 40 to 180 nA [V] replay 12-23 */
#define CFG_ZSWEEP_QUICK_N           4u   /* 1, 4, 7, 10 V */
#define CFG_ZSWEEP_QUICK_MS       2000u   /* per stop: 1 to 2 s reads as 1 to 3.5 s does, 0.5 to 1.5 s is 5 nA worse [V] replay 12-23 */
#define CFG_ZSWEEP_QUICK_STEPS     400u   /* readings such a stop needs */
#define CFG_ZSWEEP_QUICK_NA_V        3    /* slope sd: true lines are -1.4 to +6.6 nA/V, 4 stops alone tilt more */
#define CFG_ZSWEEP_ISET_UA       100000u
#define CFG_ZSWEEP_AGAIN_MS     1800000u   /* older than 30 min: again once the output is off */
#define CFG_ZSWEEP_SECOND_MS     120000u   /* the first one after a start: again after 2 min, the capacitor's past was not known (26.367) */
#define CFG_CAP_STEP_US            1000u  /* capacitor model step: the fastest branch takes 20 ms */
#define CFG_CAP_EDGE_US           40000u  /* readings this long and longer take OUT+ at both ends from 4 ms on each side: 20 nA of its noise in 0.1 s otherwise */
#define CFG_CAP_CMD_US          1000000u  /* this long after a setpoint move a step may be the charge of the 47 uF */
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
#define CFG_CAP_SLACK_NA_V   0, 0, 0   /* allowance after a step, nA per volt: none, it held the reading for seconds over a model error [V] 26.309 */
#define CFG_CAP_ARM_NA            60000   /* ... from the moment the setpoint starts to move */
#define CFG_CAP_QUIET_NA             30   /* ... under this it is over */
#define CFG_CAP_EMPTY_UV         250000u  /* LDO off and OUT+ over this: the 47 uF is still emptying. It stands at 94 mV with all off [V] */
#define CFG_CAP_RECOVER               6u  /* steps of 1 ms the LOW amplifier needs to leave its floor [V] 26.132 */
#define CFG_CAP_FLOOR_NA          11000   /* LOW reads no lower than INA_REF / (200 R x 20) = -12.5 uA before its line */
#define CFG_FAST_DRIFT_P_OFF     2250000  /* DriftFit of the MEAS voltage, uV^2: offset 1.5 mV at first; the fast ADC drifts 170 ppm while it warms up [V] */
#define CFG_FAST_DRIFT_R         200000  /* one voltage against its line: 0.45 mV. Better than 0.6 and 0.2 on every list of the host tests */
#define CFG_FAST_DRIFT_MISS_UV      300  /* a lesson its limits keep out by more than this: 'sense' says so */
#define CFG_FAST_DRIFT_STILL_UV    10000  /* the 1 ms readings behind one slow mean stay within this, else nothing is learned from it */
/* LoadFix.h: the fast ADC's reading of OUT+ under load against the slow one, fastJ-1335, 1345, 1412.txt. 999: not measured */
#define CFG_LOADFIX_N                 9u  /* 0 to 16.384 V in steps of 2.048 V */
#define CFG_LOADFIX_OFF_UV   {160, -150, -779, -355, -971, -1812, -2839, -2206, 1638}
#define CFG_LOADFIX_SLOPE_UV {2407, 2693, 1579, 1614, 2018, 2981, 3994, 3403, -76}   /* per 1.024 A */
#define CFG_LOADFIX_TEST_V   {0.6, 1.0, 1.4, 1.8, 3.3, 5.0, 7.0, 9.0, 10.5, 12.0, 13.5, 15.0}   /* the measured points, for the host test */
#define CFG_LOADFIX_TEST_MV  {{0.64, 1.11, 2.3, 999}, {0.73, 1.39, 2.75, 999}, {0.59, 1.28, 2.6, 999}, {0.54, 1.16, 2.34, 3.81}, {-0.15, 0.36, 1.34, 2.4}, {-0.07, 0.26, 1.05, 1.76}, {-0.3, 0.2, 1.15, 1.94}, {-0.76, 0.05, 1.04, 2.21}, {-1.21, -0.44, 1.08, 2.6}, {-1.79, -0.75, 1.15, 2.87}, {-1.7, -0.59, 0.99, 2.96}, {-0.28, 0.03, 1.33, 2.34}}
#define CFG_FAST_DRIFT_MIN_MV       1000u  /* learned from here up */
#define CFG_CAL_MAGIC        0x43414C31u  /* "CAL1" */
#define CFG_SET_MAGIC        0x53455431u  /* "SET1" */
#define CFG_SRC_ADDR_A           0x0920u  /* front panel source, limits and trigger, 16 B + 16 B header each */
#define CFG_SRC_ADDR_B           0x0960u
#define CFG_SRC_MAGIC        0x53524331u  /* "SRC1" */
#define CFG_LIM_ADDR_A           0x09A0u  /* limits set by the PC, 16 B + 16 B header each: the free pages behind the settings copies */
#define CFG_LIM_ADDR_B           0x09E0u
#define CFG_LIM_MAGIC        0x4C494D31u  /* "LIM1" */
#define CFG_SWP_ADDR_A           0x0F80u  /* front panel sweep, 48 B + 16 B header each */
#define CFG_SWP_ADDR_B           0x0FC0u
#define CFG_SWP_MAGIC        0x53575031u  /* "SWP1" */
#define CFG_CAL_VER                   1u
#define CFG_SET_VER                   2u   /* 2: fixed IP address */
#define CFG_STORE_BUF               640u  /* one record image: 16 B header + payload */
#define CFG_CAL_BOOT_BUDGET_MS      150u  /* two copies of each record read at boot */
#define CFG_CAL_ZL_MAX               64u  /* zero-load table points per range */
#define CFG_CAL_ZL_UNIT_NA           16   /* zero-load table unit, LOW and MID */
#define CFG_CAL_ZL_UNIT_HI_NA      1024   /* ... HIGH: the offset is milliamps, past -8.4 mA above 5.5 V [V]. Holds +-33 mA */
#define CFG_CAL_ZL_JUMP_NA        20000   /* LOW zero-load step bigger than this between close points = the INA bias jump [V] 26.134 */
#define CFG_CAL_ZL_JUMP_SPAN_MV      20u  /* ... when the two points are at most this far apart */
/* The flip moves: 3.283 to 3.296 V on 12-17 [V] 26.134, 3.275 to 3.285 V on 12-22 [V] 26.322. The band covers both, 3.3 V is outside it */
#define CFG_CAL_ZL_BAND_UP_UV      9000u  /* always on its high side from here above the upper point (3.285 V) */
#define CFG_CAL_ZL_BAND_DOWN_UV   12000u  /* always on its low side from here below the lower point (3.280 V) */
/* The INA flips at 3.2847 V on the way up and 3.2736 V down on the fast OUT+, 3.2853 and 3.2748 on 12-22 [V] 26.322, 26.1039 */
#define CFG_CAL_ZL_PAST_UP_UV    7000u  /* over the upper point by this: flipped. On the calibrated OUT+, 5.5 mV over the fast one: the flip is at 3.290 V there */
#define CFG_CAL_ZL_PAST_DOWN_UV 10000u  /* under the lower point by this: back */
#define CFG_CAL_ZL_PAST_STEPS        8   /* ... for this many 1 ms steps: an overshoot is shorter */
#define CFG_CAL_ZL_STILL_UV        3000u  /* OUT+ reading this close to its smoothed value: settled (single readings scatter about 2 mV) */
#define CFG_CAL_ZL_UV_SMOOTH          4   /* smoothing of OUT+ for that, 2^n steps */
#define CFG_CAL_ZL_SETTLE_STEPS       2u  /* settled 1 ms steps in LOW before the reading counts: the capacitor current is already taken off, its rest is far under the 45 uA jump */
#define CFG_CAL_ZL_JUMP_TOL_DIV       8   /* in the band a LOW step within 1/8 of the jump is the INA flipping */
#define CFG_CAL_ZL_TOL_MV           150u  /* 'cal zl' refuses when OUT+ is farther than this from the point */
/* HIGH reads lower with a load as OUT+ rises, which the no-load zero table does not hold. 6 to 12 V, straight, repeats to 0.1 mA [V] 26.97 */
#define CFG_CAL_HI_UA_PER_V          28   /* added per volt over CFG_CAL_HI_REF_MV. The 36 Keithley points of 26.706 with the zero table of 26.772; 83 made up for the old noisy one */
#define CFG_CAL_HI_REF_MV       (-10930)
#define CFG_CAL_HI_KNEE_UA       100000   /* full from here up, in proportion below, none at zero load */
/* Auto-zero: every range once at start, output off (Cal.cpp). */
#define CFG_CAL_AZ_APER_US        50000u  /* one LOW mean, 20000 samples */
#define CFG_CAL_AZ_SETTLED_NA         3   /* two means CFG_CAL_AZ_APART apart this close: settled. They repeat within 1.5 nA [V] S19 */
#define CFG_CAL_AZ_APART             40   /* means, 2 s: after power-up LOW goes 115, 70, 57 nA at 1.6, 3.5, 9 s [V] 26.113 */
#define CFG_CAL_AZ_ROUNDS             8   /* x CFG_CAL_CAP_N reads, MID and HIGH */
#define CFG_CAL_AZ_QUICK_MID          1   /* the same for a quick zero: 1 uA of noise left in MID, 40 uA in HIGH, half a step of it */
#define CFG_CAL_AZ_QUICK_HIGH         4
#define CFG_CAL_AZ_USER_WAIT_MS    8000u  /* a zero asked for waits this long for the discharge and for the 47 uF: 1.2 s after OUTP OFF [V] 26.772 */
#define CFG_CAL_AZ_USER_REST_UV   50000   /* a quick zero with more than this left on OUT+ keeps the zero of LOW: the 47 uF gave it uA [V] 26.796 */
#define CFG_CAL_AZ_REF_ROUNDS        64   /* the reference of a calibration: 10 uA rms in HIGH */
#define CFG_CAL_AZ_HI_MEAN           16   /* HIGH's zero: mean of this many. One is 27 uA rms, a quick one 40, and it moved by up to 0.13 mA from zero to zero [V] 26.774 */
#define CFG_CAL_AZ_HI_SEED            4   /* the calibration's own reference counts as this many of them, also after a start */
#define CFG_CAL_AZ_HI_JUMP_UA       250   /* farther from the mean than this: it has moved, start again */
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
#define CFG_USB_BCD_DEVICE       0x0111u   /* counts up with every change of the descriptors: Windows keeps the old ones for a number */
#define CFG_USB_MS_VENDOR          0x20u  /* bMS_VendorCode: Windows reads the MS OS 2.0 set with it */
#define CFG_USB_PLL_REF_25M        0x20u  /* RCC_USBSSPLLRefer_25M: HSE 25 MHz [X1] (RM RCC PLLCFGR2 bits 6:4) */
#define CFG_USB_PLL_BUDGET_MS        10u  /* USBSS PLL lock, ladder budget [I] */
#define CFG_USB_RESET_US            100u  /* PHY and link held in reset (EVT Delay_Us(100)) */
#define CFG_USB_RECOVERY_US         100u  /* PHY reg 0x12 restored this long after Recovery (EVT) */
#define CFG_USB_RETRY_MS            500u  /* link Disabled or Inactive: full restart after this */
#define CFG_USB_LINK_FAILS            5u  /* restarts in a row before FAULT_USB_LINK */
#define CFG_USB_TICK_MS              10u  /* cable and speed looked at */
#define CFG_USB_SS_WAIT_MS         3000u  /* cable in, no SuperSpeed: USB 2.0 after this [I] */
#define CFG_USB_SS_SEEN_MS         6000u  /* the same when a SuperSpeed port answered [I] */
#define CFG_USB_HS_WAIT_MS         4000u  /* USB 2.0, the bus asleep and no PC: SuperSpeed again, then after twice the time ... */
#define CFG_USB_HS_WAIT_MAX_MS    60000u  /* ... up to this [I] */
#define CFG_USB_OUT_TICKS             5u  /* cable out: seen out this often in a row, 50 ms */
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
#define CFG_ETH_RX_BUFS              22u  /* a small frame (an ACK) takes one, a full one three. 8 of 1536 bytes dropped ACKs in a long pass */
#define CFG_ETH_RX_BYTES            512u
#define CFG_ETH_RX_SPARE              2u  /* behind the ring: the rest of a frame that goes over its end is copied here */
#define CFG_ETH_TX_BUFS               8u
#define CFG_PASS_CMD_US            1500u  /* a main loop pass this old starts no further command of the network ... */
#define CFG_PASS_HOLD                 3u  /* ... for this many passes at most (net/CmdTurn.h) */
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
#define CFG_ETH_STREAM_HDR           88u  /* header bytes in a stream frame: Usb::Hdr without the packet padding */
#define CFG_ETH_FRESH_FRAMES       1024u  /* a frame is copied out only with this many (1.3 ms) before its overwrite: the copy takes under 0.1 ms [I] */
#define CFG_ETH_LATE_US            4000u  /* the stream not looked at this long: a lost frame is the loop's, not the PC's */
#define CFG_WEB_WS_GROUP              5u  /* /ws/stream5: frames in one message. Each leaves at once as a piece of it (RFC 6455 5.4) */
#define CFG_WEB_WS_GROUP_US       12000u  /* a message is closed this long after its first frame at the latest */
#define CFG_ETH_STREAM_PASS           2u  /* frames copied per task() pass at most */
#define CFG_ETH_BEHIND_FRAMES      5120u  /* samples measured and not sent yet, from here on the unit is behind: in order a frame goes after 3 to 5 ms (Services::pump). Then
                                           * packed frames go plain, no time for packing: a rise took 6.6 ms a pass for 4.1 ms of samples */
#define CFG_ETH_LAST_FRAMES        9216u  /* from here on the next frame is lost within two passes: plain, however much waits in the line [V] 12-29 */
#define CFG_ETH_STREAM_CATCH          5u  /* ... and as many of those per pass at most */
#define CFG_SCPI_LINE               576u  /* one command line: DIG:I2C:WRRD? with 264 bytes in hex */
#define CFG_SCPI_OUT               1024u  /* one answer, every error text included */
#define CFG_SCPI_TEXT               128u
#define CFG_SCPI_ERRORS               8u  /* error queue */
#define CFG_HIDE_MAX_US         1000000u  /* SENS:CURR:HIDE: the longest time without a current reading after a voltage change */
#define CFG_SCPI_APER_US          10000u  /* MEAS averages this long */
#define CFG_SCPI_APER_MIN_US         10u
#define CFG_SCPI_APER_MAX_US     100000u  /* 80000 current samples: code sums under 2^33 */
#define CFG_SCPI_LIST                20u  /* MMEM:CAT?: files in one answer */
#define CFG_SCPI_CARD_MS           1000u  /* a card answer nobody takes this long is dropped */
#define CFG_SCPI_RANGE_LOW_UA       600u  /* top of the 200 R range */
#define CFG_SCPI_RANGE_MID_UA     60000u  /* top of the 2 R range */
#define CFG_HISLIP_VENDOR        0x5041u  /* "PA". OWNER: VXIplug&play vendor prefixes are registered */
#define CFG_HISLIP_MAX_MSG         1024u  /* message size we ask the client to keep to */
/* Web app on the SD card: net/Http (port 80, WebSockets), net/WebUpdate, v3f/SdIo + v3f/FatW (app/docs/DEVICE-WEB.md) */
#define CFG_WEB_PORT                 80u
#define CFG_WEB_SLOTS                 4u  /* port 80 connections: a page, its two WebSockets and one file at a time */
#define CFG_WEB_RX                 2048u  /* receive ring per connection, power of 2: headers and upload bodies stream through */
#define CFG_WEB_TX                 4096u  /* send ring per connection, power of 2: 2.8 segments in flight per file */
#define CFG_WEB_WS_TX             16384u  /* /ws/stream send ring, power of 2: 2.6 PAS1 frames, 13 ms at 400 kSPS */
#define CFG_NET_LOAN              65536u  /* stream send ring lent from the clip ring while no clip plays, power of 2: 10 frames */
#define CFG_WEB_IO_RING_MS         2000u  /* an upload keeps the clip ring this long after its last append */
#define CFG_SPILL_CHUNK           22528u  /* net/Spill, the stream's waiting line: 44 blocks, one card transfer */
#define CFG_SPILL_BUFS                8u  /* in the clip ring before CFG_NET_LOAN: 176 KB, 120 ms */
#define CFG_SPILL_OP                  4u  /* chunks in one write command at most: the card pauses by the command */
#define CFG_SPILL_READ_US          2000u  /* a chunk from the card and out to the PC: 1.7 ms of card */
#define CFG_SPILL_PAUSE_US         8000u  /* a transfer this long is the card's own pause (up to 81 ms [V]), one takes 4 */
#define CFG_SPILL_RECORD           8192u  /* a frame at its longest, with room */
#define CFG_SPILL_SECTORS          8096u  /* at the end of the card, 4 MB: 184 chunks, 2.3 s packed. Small: the card has 125 MB (owner 12-28) */
#define CFG_WEB_WS_SCPI               2u  /* /ws/scpi sessions at once: the driver and one reader */
#define CFG_WEB_NOTE_MS              50u  /* "!" to a page after a changed setting, at most this often */
#define CFG_WEB_LINE                128u  /* request and header line kept; longer header lines are skipped, not stored */
#define CFG_WEB_NEW_MS             2000u  /* a new connection without a request makes room for another only after this */
#define CFG_WEB_REQ_MS            10000u  /* a request's headers or body silent this long: dropped */
#define CFG_WEB_UPD_IDLE_MS       60000u  /* an update with no request this long is let go (DEVICE-WEB.md: 60 s; the staging folder stays) */
#define CFG_WEB_FILES_MAX            32u  /* files in one PA.VER */
#define CFG_WEB_HASH_PASS          2048u  /* SHA-256 bytes per task() pass: about 60 us at 400 MHz [I] */
#define CFG_WEB_PARSE_PASS            32u  /* PA.VER characters per task() pass: 2626 in one pass took 24.5 ms from flash [V], so about 0.3 ms [I] */
#define CFG_WEB_IO_BYTES           8192u  /* card data buffer of one operation (shared SRAM, V3F data), 16 blocks */
#define CFG_WEB_IO_POLL_US          200u  /* V5F looks for the card side's answer at most this often: a tight poll on
                                             shared SRAM starved the other core once (DUAL_CORE.md section 0) */
#define CFG_WEB_IO_TIMEOUT_MS      5000u  /* the card side does not even queue a request this long: V3F gone, IoError */
#define CFG_WEB_IO_RUN_MS         20000u  /* one card operation running this long: the card does not answer, IoError */
#define CFG_WEB_QUEUE_MS           3000u  /* a page file waiting for a clip or the panel update: 503 Retry-After with why */
#define CFG_WEB_STORE_QUEUE           6u  /* card buffer turn places: 4 connections, the update, one spare */
#define CFG_WEB_HDR_MS             5000u  /* a request's header lines must be complete this long after its first byte */
#define CFG_WEB_HOLD_MS             300u  /* a file send that cannot go on this long gives the card buffer back */
/* firmware update (net/FwUpdate) */
#define CFG_FW_BOARD        "SMU-MAIN-V1"  /* in the .pafw head: tools/fw_file.py BOARD */
#define CFG_FW_SUM_PASS            1024u  /* bytes summed (SHA-256 and CRC32) per task() pass: about 0.1 ms [I] */
#define CFG_FW_SHOW_MS             1500u  /* the page and the display show the restart before it comes */
#define CFG_FW_TRIAL_MS           10000u  /* a new firmware is good after this long without a complaint */
#define CFG_FW_WELL_MS            30000u  /* ... and is not after this long with one */
#define CFG_FW_PANEL_MS            5000u  /* the display core frees the clip ring for PANEL.BIN */
#define CFG_FW_END_MS              5000u  /* "Firmware updated" or "Update failed" on the display */
#define CFG_FW_STATUS               560u  /* GET /api/fw */

#define CFG_WEB_STALL_MS          10000u  /* a connection that takes nothing we send this long: dropped */
/* Output on and off as one step (board/OutputSeq), for SCPI */
#define CFG_OUTSEQ_TIMEOUT_MS      5000u  /* from OUTP ON to K1 closed [I] */
#define CFG_OUTSEQ_DOWN_MS        15000u  /* ... when OUT+ still has a charge to lose first: 47 uF against 0.1 mA from 15 V */
#define CFG_OUTSEQ_LOW_MV           200u  /* OUT+ under this before K1 closes; the LDO stops at 45 to 80 mV */
#define CFG_OUTSEQ_STEADY_GAP_MS      12u  /* between the two */
#define CFG_OUTSEQ_STEADY_MV          10u  /* two readings of the posts agree to this ... */
#define CFG_OUTSEQ_STEADY_MS         300u  /* ... or the last one counts after this */
#define CFG_OUTSEQ_HOLD_MS            2u  /* the limit at 0 this long before K1 closes: the CC amplifier has the output */
#define CFG_OUTSEQ_POSTS_MV          50u  /* posts this far over the set voltage: K1 waits for them to drain ... */
#define CFG_OUTSEQ_POSTS_MS         100u  /* SENSE+ read period while K1 waits */
#define CFG_OUTSEQ_DRAIN_MS        1000u  /* ... this long, then as with a battery */
#define CFG_OUTSEQ_THERE_MV          50u  /* OUT+ this near the set voltage: our own capacitor is charged */
#define CFG_OUTSEQ_NEED_US        30000u  /* the current this long after the ramp is still the capacitor's */
#define CFG_OUTSEQ_NEED_MID_NA   300000   /* a load of this keeps MID, */
#define CFG_OUTSEQ_NEED_HIGH_NA 15000000  /* and of this HIGH: the mark of a start does not wait for it */
#define CFG_OUTSEQ_THERE_MS           2u  /* ... for this long */
#define CFG_OUTSEQ_UP_MS            200u  /* the setpoint is up this long and OUT+ is not: at the limit, the start is over */
#define CFG_OUTSEQ_PULL_MS            3u  /* from the coil to the first contact of K1, for the mark in the stream */
#define CFG_OUTSEQ_CONTACT_MS        15u  /* K1's contacts closed and still [I], then the ramp */
#define CFG_OUTSEQ_LIFT_MS           30u  /* the filter of VSET, 3.3 and 5.2 ms, has the setpoint at the posts' charge */
#define CFG_OUTSEQ_FIRST_MIN_MV    1000u  /* set voltage under which K1 closes at 0 as always */
#define CFG_OUTSEQ_DIP_MV           100u  /* OUT+ this far down after K1 closed ... */
#define CFG_OUTSEQ_DIP_US           500u  /* ... for this long: an empty capacitor */
#define CFG_OUTSEQ_DIP_UA         20000u  /* current meanwhile */
#define CFG_OUTSEQ_CHARGE_MV         30u  /* OUT+ up by this as K1 closes: the posts hold a charge */
#define CFG_OUTSEQ_SETTLE_MV         30u  /* OUT+ this near the setpoint counts as there */
#define CFG_OUTSEQ_SETTLE_MS       2000u  /* *OPC? stops waiting for a setpoint the load holds back */
#define CFG_MEAS_TIMEOUT_MS         500u  /* MEAS: no samples */
/* Front panel screens (v5f/PanelUi, display/PanelScreen; mockup SMU/mockups/front-panel) */
#define CFG_UI_STEP_MS               10u  /* V5F takes key commands and samples the readings; they come from shared SRAM, never polled every pass */
#define CFG_UI_READ_MS              100u  /* one reading for the screens: 10 a second (owner 12-22) */
#define CFG_UI_DEF_MV              0u     /* after RESET ALL, and before the first reading */
#define CFG_UI_DEF_UA            500000u  /* shown and used while no current limit was set */
#define CFG_UI_DEF_VOL               40u   /* % */
#define CFG_UI_CC_PERMILLE          980u  /* current at or over this part of the limit: CC */
#define CFG_UI_SHORT_MV             300u  /* output held under this with over 1 V set, current flowing: SHORT */
#define CFG_UI_SHORT_NA        10000000u
#define CFG_UI_SETTLE_MS            500u  /* no SHORT while the output comes up */
#define CFG_UI_BL_MIN                 5u  /* %: the screen never goes black */
#define CFG_UI_POWER_MS            2500u  /* the intro waits this long for full power: a USB-C charger may restart us first, it played twice [V] 12-30 */
#define CFG_UI_SETTINGS_MS          600u  /* V3F waits this long for the saved settings before the intro starts anyway */
#define CFG_UI_SAVE_MS             2000u  /* panel settings are saved this long after the last change: one write for a turn of the knob */
#define CFG_UI_SAVE_FAR_MS        30000u  /* set by the page or a command: after this long without a change, a voltage sequence would wear the EEPROM */
#define CFG_UI_SAVE_MAX_MS        10000u  /* ... and at the latest now, if the output never settles */
#define CFG_UI_REC_MS             10000u  /* SYST:REC 1 waits this long for a sample stream */
#define CFG_UI_DEF_TRIG_SRC           3u  /* D3 */
#define CFG_UI_DEF_TRIG_PRE          20u  /* % */
#define CFG_UI_TREND_N               20u  /* 100 ms readings kept: the 200 ms and 2 s statistics */
#define CFG_UI_TREND_MID_N          100u  /* 0.2 s readings kept: the 20 s graph and its statistics */
/* The graph's lines from the 1 ms steps: lowest, highest and mean of every point, as the app's windows. */
#define CFG_UI_FINE_200MS_N         200u  /* 200 ms: a point every 1 ms */
#define CFG_UI_FINE_2S_N            250u  /* 2 s: every 8 ms */
#define CFG_UI_FINE_20S_N           200u  /* 20 s: every 100 ms */
#define CFG_UI_STEP_LOST_MS         100u  /* no 1 ms steps for this long: a gap in the line */
#define CFG_UI_STEP_OFF_MS          300u  /* ... and for this long: the line is drawn from the readings */
#define CFG_UI_TREND_SLOW_N         240u  /* 2.5 s readings kept: the 10 min graph */
#define CFG_UI_I_SPAN_NA             25u  /* least height of the current axis, never finer lines than 5 nA (owner 12-30) */
#define CFG_UI_LOG_N                 60u  /* events */
/* The knob (12-27). The panel sends one event a detent; how much a fast turn counts is decided on the display side, for
 * numbers and long lists only. A repeat comes 400 ms after the push went down, then every 50 ms. */
#define CFG_UI_KNOB_REST_MS         250u  /* no detent this long, or the other way round: 1 step a detent again */
#define CFG_UI_KNOB_SLOW_MS          60u  /* mean time between detents above this: always 1 step. 60 ms = half a turn a second */
#define CFG_UI_KNOB_GEAR_MS           5u  /* 1 step more for every 5 ms under that */
#define CFG_UI_KNOB_GEAR_MAX         10u
#define CFG_UI_KNOB_FINER_MS       5000u  /* pushed again this soon after a number was set: the next finer digit */
#define CFG_UI_KNOB_LEAVE_MS      30000u  /* an edit nobody touches this long is dropped, unchanged */
#define CFG_UI_KNOB_HIDE_MS       5000u  /* the frame goes when the knob is still this long; the next touch only shows it again */
#define CFG_UI_KNOB_IDLE_MS        1000u  /* a trip takes the frame only when the knob was still this long */
#define CFG_UI_KNOB_GONE_MS         500u  /* pushed and no repeat this long: the release was lost */
#define CFG_UI_HOLD_WARN_REP         13u  /* repeats: 1.0 s, says that holding on switches the output off */
#define CFG_UI_HOLD_OFF_REP          23u  /* 1.5 s: output off, from every screen */
/* ============================================================ */
/*  Battery emulation and sequence run: board/SourceMode, BattLogic.h, SeqLogic.h. Protection settings over SCPI  */
/* ============================================================ */
#define CFG_BATT_STEP_US           1000u  /* charge counted and set voltage worked out this often, from every sample since */
#define CFG_BATT_DT_MAX_US       100000u  /* no current samples this long: the mode stops, the charge is not known */
#define CFG_BATT_FIRST_US       1000000u  /* ... or this long after a start: the stream comes up first */
#define CFG_BATT_TAU_MIN_US        2000u  /* low-pass of the current for the resistance term */
#define CFG_BATT_C_UF              4750u  /* DUT capacitor it is stable with by design, the board's 47 uF included */
#define CFG_BATT_CUT_US          100000u  /* set voltage under the cut-off this long: empty */
#define CFG_BATT_MAX_UV        15000000u  /* never sets more */
#define CFG_BATT_RES_MAX_MOHM    200000u
#define CFG_BATT_CAP_MIN_UAH        100u
#define CFG_BATT_CAP_MAX_UAH 1000000000u  /* 1000 Ah: the charge counter has 62 bits */
#define CFG_SEQ_STEPS               256u  /* 20 B each */
#define CFG_SEQ_TICK_US  CFG_VSET_RAMP_TICK_US   /* the sequence runs in the VSET ramp interrupt */
#define CFG_SEQ_MIN_CODES             4u  /* 1 mV at OUT+: smaller steps of a ramp or sine wait for the next tick */
#define CFG_SEQ_MAX_TICKS     360000000u  /* 10 h: ramp and hold of one step */
#define CFG_SEQ_PERIOD_MIN           10u  /* sine and square: 1 ms */
#define CFG_SEQ_FALL_SLOW          true   /* a sequence falls like any set voltage: 21 mV/ms, 16 under 3.4 V. false = up to 700 mV/ms, read in HIGH */
#define CFG_SEQ_REPEATS           10000u
#define CFG_OCP_DELAY_MAX_US    1000000u  /* CURR:PROT:DEL */
#define CFG_OCP_DELAY_US           5000u
#define CFG_LAN_MASK_DEFAULT 0xFFFFFF00u  /* a fixed address without a mask yet */
#define CFG_RESTART_MS              500u  /* SYST:REB: output off, then this long for the answers to go out */
#define CFG_RESTART_MAX_MS         3000u  /* ... and at most this long for a save that still runs */
#define CFG_LIMIT_GAP_US           1000u  /* OUTP:MODE:EVEN?: under the limit this long ends an event */
#define CFG_LIMIT_DT_MAX_US      100000u  /* ... a longer pause between two readings is no limiting time */
#define CFG_LAN_APPLY_MS            500u  /* a new address waits this long: the answers of the line that set it go out first */
#define CFG_CLOCK_SET_MS           3000u  /* the panel's clock answers a set within this */
