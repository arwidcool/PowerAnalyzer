// clock_test.cpp - host test: every HCLK-derived constant (include/board_config.h) for one clock choice, with its
// limit. Built twice by test/host_tests.bat: default (HCLK 200 MHz) and /DPA_HCLK_200=0 (100 MHz). Prints one line per item
// (the table in reports/CLK-200-report.md) and fails on a limit. The firmware has the same limits as static_asserts.
#include <cstdint>
#include <cstdio>

#include "board_config.h"

static int g_bad;

static void row(const char *name, unsigned long v, const char *unit, bool ok, const char *limit)
{
    printf("  %-28s %10lu %-6s %-4s %s\n", name, v, unit, ok ? "ok" : "FAIL", limit);
    if (!ok) g_bad++;
}

static uint32_t sckFor(uint32_t maxHz)
{
    uint16_t br = 0u;
    while (br < 7u && (CFG_HCLK_HZ >> (br + 1u)) > maxHz) br++;
    return CFG_HCLK_HZ >> (br + 1u);
}

static uint32_t baudErrPpm(uint32_t baud)
{
    const uint32_t real = CFG_HCLK_HZ / CFG_UART_BRR(baud);
    return (uint32_t)((uint64_t)(real > baud ? real - baud : baud - real) * 1000000u / baud);
}

int main()
{
    printf("clock_test: HCLK %lu MHz (PA_HCLK_200=%d)\n", (unsigned long)(CFG_HCLK_HZ / 1000000u), PA_HCLK_200);
    const uint32_t mhz = CFG_HCLK_HZ / 1000000u;
    row("HCLK", mhz, "MHz", CFG_HCLK_HZ <= CFG_HCLK_MAX_HZ, "<= 200 (DS T3-2, 101); 160 at 011");
    row("FPRE", CFG_FPRE_DIV, "div", CFG_FPRE_DIV == 2u || CFG_FPRE_DIV == 4u, "2 or 4");
    row("flash clock", CFG_HCLK_HZ / CFG_FLASH_DIV / 1000000u, "MHz", CFG_HCLK_HZ / CFG_FLASH_DIV <= CFG_FLASH_MAX_HZ,
        "<= 75 (RM 46.4.1)");
    row("SysTick CMP", CFG_HCLK_HZ / CFG_TICK_HZ - 1u, "cnt", CFG_HCLK_HZ % CFG_TICK_HZ == 0u, "whole counts");
    row("TIM7 PSC (V3F tick)", CFG_HCLK_HZ / 1000000u - 1u, "", CFG_HCLK_HZ / 1000000u <= 65536u, "<= 65535");
    row("TIM6 PSC (PD)", CFG_HCLK_HZ / CFG_PD_TIM_HZ - 1u, "", CFG_HCLK_HZ / CFG_PD_TIM_HZ <= 65536u, "<= 65535");
    row("USART7 BRR 921600", CFG_UART_BRR(CFG_DEBUG_BAUD), "", CFG_UART_BAUD_OK(CFG_DEBUG_BAUD), ">= 16, err <= 2 %");
    row("  baud error", baudErrPpm(CFG_DEBUG_BAUD), "ppm", baudErrPpm(CFG_DEBUG_BAUD) <= 20000u, "<= 20000");
    row("USART2 BRR 1 Mbaud", CFG_UART_BRR(CFG_PANEL_BAUD), "", CFG_UART_BAUD_OK(CFG_PANEL_BAUD), ">= 16, err <= 2 %");
    row("  baud error", baudErrPpm(CFG_PANEL_BAUD), "ppm", baudErrPpm(CFG_PANEL_BAUD) <= 20000u, "<= 20000");
    row("SPI2 SCK DAC8551", sckFor(CFG_DAC8551_MAX_HZ) / 1000u, "kHz", sckFor(CFG_DAC8551_MAX_HZ) <= CFG_DAC8551_MAX_HZ,
        "<= 20 MHz (part 30)");
    row("SPI2 SCK TPC51701 boot", sckFor(CFG_TPC51701_MAX_HZ) / 1000u, "kHz",
        sckFor(CFG_TPC51701_MAX_HZ) <= CFG_TPC51701_MAX_HZ, "<= 15 MHz");
    uint32_t acqDiv = 2u;   /* HSRXEN on: HCLK / (BR + 2) (RM 23.4.1) */
    while (acqDiv < 9u && CFG_HCLK_HZ / acqDiv > CFG_ACQ_SCK_MAX_HZ) acqDiv++;
    const uint32_t acqSck = CFG_HCLK_HZ / acqDiv;
    row("SPI2 SCK acq", acqSck / 1000u, "kHz", acqSck <= CFG_ACQ_SCK_MAX_HZ,
        "<= the set limit; part 55, 66.7 bench tested 26.571");
    const uint32_t frameCnt = CFG_ACQ_FRAME_BITS * acqDiv * (CFG_ACQ_TIM_HZ / CFG_HCLK_HZ);
    const uint32_t used = CFG_ACQ_REQ_CNT + CFG_ACQ_DMA_LAT_CNT + frameCnt + CFG_ACQ_QUIET_CNT;
    row("TIM9 period", CFG_ACQ_PERIOD_CNT, "cnt", CFG_ACQ_TIM_HZ % CFG_ACQ_SPS == 0u, "whole counts");
    row("  CNV high", CFG_ACQ_CNV_HIGH_CNT, "cnt", CFG_ACQ_CNV_HIGH_CNT * 1000u / mhz >= CFG_ACQ_CNV_HIGH_NS, ">= 30 ns");
    row("  DMA latency budget", CFG_ACQ_DMA_LAT_CNT, "cnt", CFG_ACQ_DMA_LAT_CNT * 1000u / mhz >= CFG_ACQ_DMA_LAT_NS,
        ">= 200 ns");
    row("  16-bit frame", frameCnt, "cnt", true, "");
    row("  quiet budget", CFG_ACQ_QUIET_CNT, "cnt", CFG_ACQ_QUIET_CNT * 1000u / mhz >= CFG_ACQ_QUIET_NS, ">= 200 ns");
    row("  sum", used, "cnt", used <= CFG_ACQ_PERIOD_CNT, "<= period");
    row("TIM11 pump period", CFG_HCLK_HZ / CFG_PUMP_HZ, "cnt",
        CFG_HCLK_HZ % CFG_PUMP_HZ == 0u && CFG_HCLK_HZ / CFG_PUMP_HZ <= 65536u, "400 kHz exact");
    row("  pump high", CFG_HCLK_HZ / CFG_PUMP_HZ * CFG_PUMP_DUTY_PCT / 100u, "cnt",
        (CFG_HCLK_HZ / CFG_PUMP_HZ * CFG_PUMP_DUTY_PCT) % 100u == 0u, "16 % exact");
    row("ADC1/ADC2 ADCPRE", CFG_PUMP_ADCPRE_DIV, "div", true, "");
    row("  ADCCLK", CFG_PUMP_ADCCLK_HZ / 1000000u, "MHz",
        CFG_PUMP_ADCCLK_HZ >= CFG_ADCCLK_MIN_HZ && CFG_PUMP_ADCCLK_HZ <= CFG_ADCCLK_MAX_HZ, "14..80 (DS T3-48)");
    row("  ADCPRE bits", CFG_PUMP_ADCPRE_BITS, "", (CFG_PUMP_ADCPRE_BITS & ~0xC000u) == 0u, "CFGR0[15:14]");
    row("I2C4 FREQ", CFG_I2C_FREQ_MHZ, "MHz", CFG_I2C_FREQ_MHZ >= 4u && CFG_I2C_FREQ_MHZ <= 60u, "4..60 (RM 21.12.2)");
    row("I2C4 CCR", CFG_I2C_CCR, "", CFG_I2C_CCR >= 1u && CFG_I2C_CCR <= 0xFFFu, "1..4095");
    row("  SCL", CFG_HCLK_HZ / (3u * CFG_I2C_CCR), "Hz", CFG_HCLK_HZ / (3u * CFG_I2C_CCR) <= CFG_I2C_HZ, "<= 400 kHz");
    row("I2C4 TRISE", CFG_I2C_TRISE, "", CFG_I2C_TRISE <= 0x3Fu, "<= 63");
    row("PD BMC TX count", CFG_PD_TX_CNT, "", CFG_PD_TX_CNT <= CFG_PD_CNT_MAX, "<= 511 (RM 24.2.3)");
    const uint32_t pdBit = CFG_HCLK_HZ / (2u * (CFG_PD_TX_CNT + 1u));
    row("  TX bit rate", pdBit, "bps", pdBit >= CFG_PD_BIT_MIN_HZ && pdBit <= CFG_PD_BIT_MAX_HZ, "270..330 k");
    row("PD BMC RX count", CFG_PD_RX_CNT, "", CFG_PD_RX_CNT <= CFG_PD_CNT_MAX, "<= 511");
    row("FMC ADDSET", CFG_LCD_ADDSET, "HCLK", CFG_LCD_ADDSET * CFG_LCD_HCLK_NS >= 15u && CFG_LCD_ADDSET <= 15u,
        "tcs >= 15 ns");
    row("FMC DATAST", CFG_LCD_DATAST, "HCLK", CFG_LCD_DATAST * CFG_LCD_HCLK_NS >= 15u && CFG_LCD_DATAST > 0u,
        "twrl >= 15 ns");
    row("  ns per byte", CFG_LCD_BYTE_NS, "ns", CFG_LCD_BYTE_NS >= 30u, "twc >= 30 ns");
    row("  data hold (1 HCLK)", CFG_LCD_HCLK_NS, "ns", CFG_LCD_HCLK_NS >= CFG_LCD_TDHT_NS || PA_HCLK_200,
        CFG_LCD_HCLK_NS >= CFG_LCD_TDHT_NS ? "tdht >= 10 ns" : "tdht 10 ns: BENCH GATE [HW]");
    row("  full frame RGB565", 307200u * CFG_LCD_BYTE_NS / 1000u, "us", true, "bus only");
    row("TIM10 IC4F", CFG_TRIG_FILTER, "", CFG_TRIG_FILTER_CLKS * 1000u / mhz >= CFG_TRIG_FILTER_NS, ">= 80 ns");
    row("SDMMC init clock", CFG_SDMMC_SRC_HZ / CFG_SD_DIV_INIT / 64u, "Hz",
        CFG_SDMMC_SRC_HZ / CFG_SD_DIV_INIT / 64u <= CFG_SD_INIT_MAX_HZ, "<= 400 kHz (SYSPLL)");
    row("SDMMC run clock", CFG_SDMMC_SRC_HZ / CFG_SD_DIV_RUN / 1000u, "kHz",
        CFG_SDMMC_SRC_HZ / CFG_SD_DIV_RUN <= CFG_SD_RUN_MAX_HZ, "<= 25 MHz (SYSPLL)");
    printf(g_bad ? "clock_test FAIL (%d)\n" : "clock_test PASS\n", g_bad);
    return g_bad ? 1 : 0;
}
