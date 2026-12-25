#pragma once
/* The SDMMC registers for sdcard_test.cpp: each write goes to the controller model there. Values from ch32h417.h. */
#include <stdint.h>

#define __attribute__(x)

enum : int { rARG, rCMD, rCONT, rCONTROL, rTIMEOUT, rFG, rEN, rBEG1, rCFG, rMODE, rCLK, rRO };
void     regWrite(int id, uint32_t v);
uint32_t regRead(int id);
template <int ID, typename T> struct Reg {
    operator T() const { return (T)regRead(ID); }
    Reg &operator=(uint32_t v) { regWrite(ID, v); return *this; }
};
struct Regs {
    Reg<rARG, uint32_t> ARGUMENT;     Reg<rCMD, uint16_t> CMD_SET;   Reg<rRO, uint32_t> RESPONSE3;
    Reg<rCONT, uint32_t> WRITE_CONT;  Reg<rCONTROL, uint16_t> CONTROL; Reg<rTIMEOUT, uint8_t> TIMEOUT;
    Reg<rRO + 1, uint32_t> STATUS;    Reg<rFG, uint16_t> INT_FG;     Reg<rEN, uint16_t> INT_EN;
    Reg<rBEG1, uint32_t> DMA_BEG1;    Reg<rCFG, uint32_t> BLOCK_CFG; Reg<rMODE, uint32_t> TRAN_MODE;
    Reg<rCLK, uint16_t> CLK_DIV;
};
extern Regs g_sdmmc;
#define SDMMC (&g_sdmmc)

#define SDMMC_CKCRC       0x0400u
#define SDMMC_LW_MASK_0   0x0001u
#define SDMMC_ALL_CLR     0x0004u
#define SDMMC_RST_LGC     0x0010u
#define SDMMC_DMAEN       0x0008u
#define SDMMC_DAT0STA     0x00020000u
#define SDMMC_IF_RE_TMOUT 0x0001u
#define SDMMC_IF_RECRC_WR 0x0002u
#define SDMMC_IF_CMDDONE  0x0008u
#define SDMMC_IF_DATTMO   0x0010u
#define SDMMC_IF_TRANERR  0x0020u
#define SDMMC_IF_TRANDONE 0x0040u
#define SDMMC_IF_BKGAP    0x0080u
#define SDMMC_DMA_DIR     0x00000001u
#define SDMMC_GAP_STOP    0x00000002u
#define SDMMC_AUTOGAPSTOP 0x00000010u
#define SDMMC_DULEDMA_EN  0x00010000u
#define SDMMC_DIV_MASK    0x0000001Fu
#define SDMMC_CLKOE       0x00000100u
#define SDMMC_CLKMode     0x00000200u

uint32_t millis();
/* pins and clocks: nothing to model */
struct GPIO_InitTypeDef { uint32_t GPIO_Pin, GPIO_Mode, GPIO_Speed; };
struct PortStub { uint32_t INDR, PCFR1; };
extern PortStub g_port;
#define GPIOC (&g_port)
#define GPIOD (&g_port)
#define AFIO  (&g_port)
#define AFIO_PCFR1_SDMMC_REMAP 0u
#define RCC_HBPeriphClockCmd(a, b)  ((void)0)
#define RCC_HBPeriphResetCmd(a, b)  ((void)0)
#define RCC_HB2PeriphClockCmd(a, b) ((void)0)
#define GPIO_Mode_AF_PP 0u
#define GPIO_Speed_Very_High 0u
#define GPIO_Init(p, g) ((void)(p), (void)(g))
#define NVIC_EnableIRQ(n) ((void)0)
inline uint16_t  pinMask(uint8_t) { return 0; }
inline PortStub *pinPort(uint8_t) { return &g_port; }
