/*
 * v3f/SdCard.cpp - SDMMC host (RM chapter 33; SD Physical Layer Simplified Specification 4.1.2).
 *
 * Registers (SDK ch32h417.h SDMMC_TypeDef, RM 33.3):
 *   CMD_SET: index [5:0], response type [9:8] (00 none, 01 136-bit, 10 48-bit, 11 48-bit busy), CKCRC, CKIDX.
 *            Writing it sends the command (RM 33.2.2).
 *   RESPONSE3: the 32 bits of a 48-bit response. RESPONSE0-3: a 136-bit response.
 *   INT_FG: write 1 to clear. RE_TMOUT, RECRC_WR, REIDX_ER, CMDDONE, DATTMO, TRANERR, TRANDONE.
 *   Read (RM 33.2.3): CONTROL bus width + DMAEN, TIMEOUT, DMA_BEG1 = destination, BLOCK_CFG = size and count,
 *            TRAN_MODE direction "SD to controller", then CMD17/18. TRANDONE when the last block is in RAM.
 *   CLK_DIV: DIV [4:0], CLKOE (clock out on SD_CLK), CLKMode 1 = SYSPLL_SEL / DIV, 0 = SYSPLL_SEL / DIV / 64.
 *   Write (RM 33.2.4): CMD24/25 first, then DMA_BEG1 once, then BLOCK_CFG starts block 1. After each block (BKGAP) the
 *            controller stops until WRITE_CONT is written: the interrupt does that (RM 33.3.9 note).
 * Every step is one call of task(): a command is sent, then its flags are looked at on later passes.
 */
#if defined(CH32H417) && defined(Core_V3F)

#include "v3f/SdCard.h"

#include "system/Arduino_h417.h"

#include "board_config.h"
#include "board_pins.h"
#include "shared_mailbox.hpp"

namespace {

using SdCard::State;

/* CMD_SET response types (SDK ch32h417_sdmmc.h SDMMC_Resp_*) and checks */
constexpr uint16_t kNone = 0x0000u, kR2 = 0x0100u, kR48 = 0x0200u, kR1b = 0x0300u;
/* No index check (CKIDX): in the 390 kHz mode it flags good answers, CMD3, 7, 16 and 55 with the right data and CRC
 * [V] 12-17. One command runs at a time, so an answer with a good CRC is its answer. */
constexpr uint16_t kChk  = SDMMC_CKCRC;
constexpr uint16_t kCmdErr  = SDMMC_IF_RE_TMOUT | SDMMC_IF_RECRC_WR;
constexpr uint16_t kDataErr = SDMMC_IF_DATTMO | SDMMC_IF_TRANERR;
constexpr uint16_t kIrqs    = kCmdErr | SDMMC_IF_CMDDONE | kDataErr | SDMMC_IF_TRANDONE;
/* TRAN_MODE: bits this driver owns (direction, gap stop, auto gap stop, dual DMA); the rest keep their reset value.
 * Bits 3 and 5 must stay 0 (RM 33.3.10). */
constexpr uint32_t kTranOwn = SDMMC_DMA_DIR | SDMMC_GAP_STOP | SDMMC_AUTOGAPSTOP | SDMMC_DULEDMA_EN | 0x28u;

constexpr uint32_t kR1Err   = 0xFDF98008u;   /* R1 card status error bits (SD spec 4.10.1) */
constexpr uint32_t kOcrBusy = 1u << 31;      /* ACMD41: power-up done */
constexpr uint32_t kOcrCcs  = 1u << 30;      /* card capacity status: block addressing */
constexpr uint32_t kOcrHcs  = 1u << 30;
constexpr uint32_t kOcrVdd  = 0x00FF8000u;   /* 2.7-3.6 V */
constexpr uint16_t kBlock   = 512u;

/* SDCLK from SYSPLL_SEL (CFG_SDMMC_SRC_HZ), not HCLK: the clock choice does not move it (RM 33.3.12). */
static_assert(CFG_SDMMC_SRC_HZ / CFG_SD_DIV_INIT / 64u <= CFG_SD_INIT_MAX_HZ, "SD identification clock over 400 kHz");
static_assert(CFG_SDMMC_SRC_HZ / CFG_SD_DIV_RUN <= CFG_SD_RUN_MAX_HZ, "SD clock over default speed");
static_assert(CFG_SDMMC_SRC_HZ / CFG_SD_DIV_FAST <= CFG_SD_FAST_MAX_HZ, "SD clock over high speed");

enum class Step : uint8_t {
    Off, Reset, Power, Cmd0, Cmd8, Cmd55, Acmd41, Acmd41Gap, Cmd2, Cmd3, Cmd7, Cmd7Busy, Cmd55b, Acmd6, Cmd16, Cmd6, Cmd6Data, Ready,
    ReadCmd, ReadData, WriteCmd, WriteData, Cmd55e, Acmd23, Cmd12, Cmd12Busy, Cmd13, NoCard, Failed
};

Step              s_step = Step::Off;
volatile uint16_t s_flags;          /* INT_FG bits seen by the interrupt since the last command */
uint32_t          s_t0;             /* start of the current wait */
uint32_t          s_acmd41T0;
uint32_t          s_rca;
bool              s_v2, s_hc;
uint32_t          s_err;
bool              s_readOk, s_readEnd;
uint16_t          s_readN;
uint32_t          s_readLba;
uint8_t          *s_readDst;
bool              s_wr;             /* this transfer is a write */
bool              s_once;           /* ... that is not sent again: its RAM may have new bytes */
volatile uint16_t s_wrLeft;         /* its blocks not handed over yet */
bool              s_fast;           /* 50 MHz */
uint8_t           s_switch[64] __attribute__((aligned(16)));   /* CMD6 answer */
/* Where DMA_BEG1 points between a transfer and the next write. Never the buffer of a write: write() refuses its whole
 * 64 KB page, as in the bench run of 12-22 (26.353). A whole block: nothing behind it is hit by a stray one. */
uint8_t           s_away[kBlock] __attribute__((aligned(16), section(".sbss.sd_away")));

bool otherPage(const void *p) { return (((uintptr_t)p ^ (uintptr_t)s_away) >> 16) != 0u; }


void issue(uint8_t idx, uint32_t arg, uint16_t type)
{
    s_flags        = 0u;
    SDMMC->INT_FG  = 0xFFFFu;
    SDMMC->ARGUMENT = arg;
    const uint16_t chk = (type == kR48 || type == kR1b) ? kChk : 0u;
    SDMMC->CMD_SET = (uint16_t)(idx | type | chk);
    s_t0           = millis();
}

/* R3 (ACMD41) has no CRC and index 111111: sent without the checks. */
void issueR3(uint8_t idx, uint32_t arg)
{
    s_flags         = 0u;
    SDMMC->INT_FG   = 0xFFFFu;
    SDMMC->ARGUMENT = arg;
    SDMMC->CMD_SET  = (uint16_t)(idx | kR48);
    s_t0            = millis();
}

uint8_t s_traced;

/* The first four answers, for the 'fonts' command: a card that does not start says why. */
void trace(uint16_t f)
{
    if (s_traced < 4u) {
        g_mailbox.disp.sd_rsp[s_traced] = SDMMC->RESPONSE3;
        g_mailbox.disp.sd_fg[s_traced]  = f;
        s_traced++;
    }
}

/* 0 = still going, 1 = response in, -1 = no response or a bad one */
int cmdResult()
{
    const uint16_t f = (uint16_t)(s_flags | SDMMC->INT_FG);
    if ((f & (kCmdErr | SDMMC_IF_CMDDONE)) != 0u || millis() - s_t0 > CFG_SD_CMD_TIMEOUT_MS) {
        trace(f);
    }
    if (f & kCmdErr) {
        return -1;
    }
    if (f & SDMMC_IF_CMDDONE) {
        return 1;
    }
    return (millis() - s_t0 > CFG_SD_CMD_TIMEOUT_MS) ? -1 : 0;
}

void clock(uint8_t div, bool high)
{
    SDMMC->CLK_DIV = (uint16_t)((div & SDMMC_DIV_MASK) | SDMMC_CLKOE | (high ? SDMMC_CLKMode : 0u));
}

void fail(Step to)
{
    s_err++;
    s_step = to;
}

/* R1: response in RESPONSE3 with no error bits */
bool r1Ok() { return (SDMMC->RESPONSE3 & kR1Err) == 0u; }

/* One data read: n blocks of size bytes to dst, command idx. */
void issueData(uint8_t idx, uint32_t arg, uint16_t size, uint16_t n, uint8_t *dst)
{
    /* Direction first, always. Writing DMA_BEG1 or a block count starts a transfer in the direction set at that moment
     * (RM 33.3.9, 33.3.10); after a write that is still "controller to SD". Set last, an interrupt in between broke
     * the next write: on the bench every run with a gap there failed (FP.33). */
    SDMMC->TRAN_MODE = SDMMC->TRAN_MODE & ~kTranOwn;   /* direction 0: SD to controller, no gap stop */
    SDMMC->TIMEOUT   = CFG_SD_TOCNT;
    SDMMC->DMA_BEG1  = (uint32_t)(uintptr_t)dst;       /* 16-byte aligned (RM 33.3.9) */
    SDMMC->BLOCK_CFG = ((uint32_t)size << 16) | n;
    issue(idx, arg, kR48);
}

void issueRead()
{
    issueData(s_readN > 1u ? 18u : 17u, s_hc ? s_readLba : s_readLba * kBlock, kBlock, s_readN, s_readDst);
    s_step = Step::ReadCmd;
}

void issueWrite()
{
    /* DMA_BEG1 leaves the last buffer here, before the command, in the read direction: nothing is fetched. After the
     * command it is written once. An address the controller already holds is not loaded: 960 of 960 blocks wrong (FP.36).
     * Two address writes one load apart after the command: the first buffer goes out, the second is loaded a block later.
     * 480 of 480 blocks wrong, any two addresses (bench 12-22, 26.353). A longer pause hides it. Not in the RM. */
    SDMMC->TRAN_MODE = SDMMC->TRAN_MODE & ~kTranOwn;
    SDMMC->DMA_BEG1  = (uint32_t)(uintptr_t)s_away;
    issue(s_readN > 1u ? 25u : 24u, s_hc ? s_readLba : s_readLba * kBlock, kR48);
    s_step = Step::WriteCmd;
}

/* The bus is 4 bits wide: 25 MHz, then ask a version 2 card for high speed (SD spec 4.3.10, group 1 function 1). */
void speed()
{
    clock(CFG_SD_DIV_RUN, true);
    s_fast = false;
    if (!s_v2) {
        s_step = Step::Ready;
        return;
    }
    issueData(6u, 0x80FFFFF1u, sizeof(s_switch), 1u, s_switch);
    s_step = Step::Cmd6;
}

/* The command got no answer at all: no response bit came, not even a broken one */
bool silent()
{
    const uint16_t f = (uint16_t)(s_flags | SDMMC->INT_FG);
    return (f & SDMMC_IF_RE_TMOUT) != 0u || (f & (SDMMC_IF_RECRC_WR | SDMMC_IF_CMDDONE)) == 0u;
}

/* The host logic from its reset state, as at power-up: a transfer cut short leaves nothing behind. Then begin(). */
void setupAgain()
{
    SDMMC->INT_EN  = 0u;
    SDMMC->CONTROL = SDMMC_ALL_CLR | SDMMC_RST_LGC;
    s_wrLeft = 0u;
    s_traced = 0u;
    s_step   = Step::Reset;
}

/* End of a read. A failed one at 50 MHz is read again at 25 MHz: high-speed mode runs at any clock up to 50.
 * Failed for good: is the card still there? There is no card switch, so it is asked for its status (CMD13). */
void endRead()
{
    if (!s_readOk && s_fast) {
        s_fast = false;
        clock(CFG_SD_DIV_RUN, true);
        if (!s_once) {
            s_wr ? issueWrite() : issueRead();
            return;
        }
    }
    if (!s_readOk) {
        issue(13u, s_rca, kR48);
        s_step = Step::Cmd13;
        return;
    }
    s_readEnd = true;
    s_step    = Step::Ready;
}

}  // namespace

extern "C" void SDMMC_IRQHandler(void) __attribute__((interrupt("WCH-Interrupt-fast")));
extern "C" void SDMMC_IRQHandler(void)
{
    const uint16_t f = SDMMC->INT_FG;
    SDMMC->INT_FG    = f;   /* write 1 to clear */
    if ((f & SDMMC_IF_BKGAP) != 0u && s_wrLeft != 0u && --s_wrLeft != 0u) {
        SDMMC->WRITE_CONT = 0u;   /* the next block goes out */
    }
    s_flags          = (uint16_t)(s_flags | f);
}

namespace SdCard {

void pinsBeforeWake()
{
    RCC_HBPeriphClockCmd(RCC_HBPeriph_SDMMC, ENABLE);
    RCC_HBPeriphResetCmd(RCC_HBPeriph_SDMMC, ENABLE);
    RCC_HBPeriphResetCmd(RCC_HBPeriph_SDMMC, DISABLE);
    RCC_HB2PeriphClockCmd(RCC_HB2Periph_GPIOC | RCC_HB2Periph_GPIOD | RCC_HB2Periph_AFIO, ENABLE);
    /* AFIO_PCFR1 SDMMC_RM stays 00 (reset value): the default map. SDMMC is a remap function with no AF number in
     * the DS pin table, so the pins are AF push-pull (RM 33.2.1: SD_CLK must be push-pull) and the AF register is
     * left at reset. [HW] check: 'sd' on the console must reach Ready with a card in. */
    if (AFIO->PCFR1 & AFIO_PCFR1_SDMMC_REMAP) {   /* a write here gives USB 2.0's wires back to the programmer: SW_CFG reads 0 */
        AFIO->PCFR1 &= ~AFIO_PCFR1_SDMMC_REMAP;
    }
    static const uint8_t kPins[] = {PIN_SD_CLK, PIN_SD_CMD, PIN_SD_D0, PIN_SD_D1, PIN_SD_D2, PIN_SD_D3};
    for (uint8_t i = 0; i < sizeof(kPins); i++) {
        GPIO_InitTypeDef g = {};
        g.GPIO_Pin   = pinMask(kPins[i]);
        g.GPIO_Mode  = GPIO_Mode_AF_PP;
        g.GPIO_Speed = GPIO_Speed_Very_High;
        GPIO_Init(pinPort(kPins[i]), &g);
    }
    SDMMC->INT_EN = 0u;
    SDMMC->INT_FG = 0xFFFFu;
    NVIC_EnableIRQ(SDMMC_IRQn);   /* the line is V3F's (RM 4.7, PFIC_IALLOCR) */
}

void begin()
{
    SDMMC->CONTROL = 0u;                                /* releases ALL_CLR and RST_LGC (reset value 1), 1-bit */
    SDMMC->CONTROL = SDMMC_DMAEN;
    SDMMC->TIMEOUT = CFG_SD_TOCNT;
    SDMMC->INT_FG  = 0xFFFFu;
    SDMMC->INT_EN  = kIrqs;
    clock(CFG_SD_DIV_INIT, false);                      /* 390.6 kHz for identification (SD spec 4.2) */
    s_rca  = 0u;
    s_v2   = false;
    s_hc   = false;
    s_t0   = millis();
    s_step = Step::Power;
}

void task()
{
    int r;
    switch (s_step) {
    case Step::Reset:
        begin();
        return;
    case Step::Power:                                   /* 74 clocks before CMD0 (SD spec 6.4.1) */
        if (millis() - s_t0 >= CFG_SD_POWER_MS) {
            g_mailbox.disp.sd_lines = (uint16_t)(((GPIOC->INDR >> 8) & 0x1Fu) | (((GPIOD->INDR >> 2) & 1u) << 5));
            issue(0u, 0u, kNone);
            s_step = Step::Cmd0;
        }
        return;
    case Step::Cmd0:
        if ((r = cmdResult()) == 0) {
            return;
        }
        issue(8u, 0x1AAu, kR48);                        /* 2.7-3.6 V, check pattern AA */
        s_step = Step::Cmd8;
        return;
    case Step::Cmd8:
        if ((r = cmdResult()) == 0) {
            return;
        }
        s_v2 = r > 0 && (SDMMC->RESPONSE3 & 0xFFFu) == 0x1AAu;   /* no answer: a version 1 card, or none */
        s_acmd41T0 = millis();
        issue(55u, 0u, kR48);
        s_step = Step::Cmd55;
        return;
    case Step::Cmd55:
        if ((r = cmdResult()) == 0) {
            return;
        }
        if (r < 0) {
            fail(silent() ? Step::NoCard : Step::Failed);   /* no card answers CMD55 */
            return;
        }
        issueR3(41u, kOcrVdd | (s_v2 ? kOcrHcs : 0u));
        s_step = Step::Acmd41;
        return;
    case Step::Acmd41:
        if ((r = cmdResult()) == 0) {
            return;
        }
        if (r > 0 && (SDMMC->RESPONSE3 & kOcrBusy) != 0u) {
            s_hc = s_v2 && (SDMMC->RESPONSE3 & kOcrCcs) != 0u;
            issue(2u, 0u, kR2);                         /* CID: no CRC check, the R2 CRC is inside the 128 bits */
            s_step = Step::Cmd2;
            return;
        }
        if (millis() - s_acmd41T0 > CFG_SD_ACMD41_MS) {
            fail(Step::Failed);
            return;
        }
        s_t0   = millis();
        s_step = Step::Acmd41Gap;
        return;
    case Step::Acmd41Gap:                               /* card still powering up: ask again later */
        if (millis() - s_t0 >= CFG_SD_ACMD41_RETRY_MS) {
            issue(55u, 0u, kR48);
            s_step = Step::Cmd55;
        }
        return;
    case Step::Cmd2:
        if ((r = cmdResult()) == 0) {
            return;
        }
        if (r < 0) {
            fail(Step::Failed);
            return;
        }
        issue(3u, 0u, kR48);                            /* R6: the card's relative address */
        s_step = Step::Cmd3;
        return;
    case Step::Cmd3:
        if ((r = cmdResult()) == 0) {
            return;
        }
        if (r < 0) {
            fail(Step::Failed);
            return;
        }
        s_rca = SDMMC->RESPONSE3 & 0xFFFF0000u;
        issue(7u, s_rca, kR1b);                         /* select: transfer state */
        s_step = Step::Cmd7;
        return;
    case Step::Cmd7:
        if ((r = cmdResult()) == 0) {
            return;
        }
        if (r < 0 || !r1Ok()) {
            fail(Step::Failed);
            return;
        }
        s_step = Step::Cmd7Busy;
        return;
    case Step::Cmd7Busy:                                /* R1b: D0 low while busy */
        if ((SDMMC->STATUS & SDMMC_DAT0STA) == 0u) {
            if (millis() - s_t0 > CFG_SD_READ_TIMEOUT_MS) {
                fail(Step::Failed);
            }
            return;
        }
        issue(55u, s_rca, kR48);
        s_step = Step::Cmd55b;
        return;
    case Step::Cmd55b:
        if ((r = cmdResult()) == 0) {
            return;
        }
        if (r < 0 || !r1Ok()) {
            fail(Step::Failed);
            return;
        }
        issue(6u, 2u, kR48);                            /* ACMD6: 4-bit bus */
        s_step = Step::Acmd6;
        return;
    case Step::Acmd6:
        if ((r = cmdResult()) == 0) {
            return;
        }
        if (r < 0 || !r1Ok()) {
            fail(Step::Failed);
            return;
        }
        SDMMC->CONTROL = (uint16_t)(SDMMC_DMAEN | SDMMC_LW_MASK_0);   /* LW 01: 4-bit */
        if (s_hc) {
            speed();
            return;
        }
        issue(16u, kBlock, kR48);                       /* byte-addressed card: block length 512 */
        s_step = Step::Cmd16;
        return;
    case Step::Cmd16:
        if ((r = cmdResult()) == 0) {
            return;
        }
        if (r < 0 || !r1Ok()) {
            fail(Step::Failed);
            return;
        }
        speed();
        return;
    case Step::Cmd6:
        if ((r = cmdResult()) == 0) {
            return;
        }
        s_step = r > 0 && r1Ok() ? Step::Cmd6Data : Step::Ready;   /* refused: 25 MHz it is */
        return;
    case Step::Cmd6Data: {
        const uint16_t f = (uint16_t)(s_flags | SDMMC->INT_FG);
        if ((f & (kDataErr | SDMMC_IF_TRANDONE)) == 0u && millis() - s_t0 <= CFG_SD_READ_TIMEOUT_MS) {
            return;
        }
        if ((f & SDMMC_IF_TRANDONE) != 0u && (f & kDataErr) == 0u && (s_switch[16] & 0x0Fu) == 1u) {
            s_fast = true;                              /* status bits 379:376 = the function now in use */
            clock(CFG_SD_DIV_FAST, true);
        }
        s_step = Step::Ready;
        return;
    }
    case Step::ReadCmd:
        if ((r = cmdResult()) == 0) {
            return;
        }
        if (r < 0 || !r1Ok()) {
            s_readOk = false;
            s_err++;
            if (s_fast) {                               /* maybe only the answer was bad and data follows: stop it */
                issue(12u, 0u, kR1b);
                s_step = Step::Cmd12;
                return;
            }
            endRead();                                  /* refused: no data follows, no CMD12 needed */
            return;
        }
        s_step = Step::ReadData;
        return;
    case Step::ReadData: {
        const uint16_t f = (uint16_t)(s_flags | SDMMC->INT_FG);
        const bool     late = millis() - s_t0 > CFG_SD_READ_TIMEOUT_MS;
        if ((f & (kDataErr | SDMMC_IF_TRANDONE)) == 0u && !late) {
            return;
        }
        s_readOk = (f & SDMMC_IF_TRANDONE) != 0u && (f & kDataErr) == 0u;
        if (!s_readOk) {
            s_err++;
        }
        if (s_readN > 1u) {
            issue(12u, 0u, kR1b);                       /* stop the multi-block read */
            s_step = Step::Cmd12;
            return;
        }
        endRead();
        return;
    }
    case Step::Cmd55e:
        if ((r = cmdResult()) == 0) {
            return;
        }
        issue(23u, s_readN, kR48);                      /* SD spec 4.3.4: only a hint, a refusal changes nothing */
        s_step = Step::Acmd23;
        return;
    case Step::Acmd23:
        if ((r = cmdResult()) != 0) {
            issueWrite();
        }
        return;
    case Step::WriteCmd:
        if ((r = cmdResult()) == 0) {
            return;
        }
        if (r < 0 || !r1Ok()) {
            s_readOk = false;
            s_once = false;                             /* nothing went out: sent again */
            s_err++;
            issue(12u, 0u, kR1b);
            s_step = Step::Cmd12;
            return;
        }
        s_flags          = 0u;
        s_wrLeft         = s_readN;
        s_t0             = millis();
        SDMMC->INT_EN    = kIrqs | SDMMC_IF_BKGAP;   /* bit 7 in both registers (RM 33.3.7, 33.3.8) */
        SDMMC->TRAN_MODE = (SDMMC->TRAN_MODE & ~kTranOwn) | SDMMC_DMA_DIR;
        /* The address once (issueWrite), the count last: with the count first a pause sends the old address (FP.36). */
        SDMMC->DMA_BEG1  = (uint32_t)(uintptr_t)s_readDst;
        SDMMC->BLOCK_CFG = ((uint32_t)kBlock << 16) | s_readN;
        s_step           = Step::WriteData;
        return;
    case Step::WriteData: {
        const uint16_t f = (uint16_t)(s_flags | SDMMC->INT_FG);
        if ((f & (kDataErr | SDMMC_IF_TRANDONE)) == 0u && millis() - s_t0 <= CFG_SD_READ_TIMEOUT_MS) {
            return;
        }
        s_wrLeft      = 0u;
        SDMMC->INT_EN = kIrqs;
        s_readOk      = (f & SDMMC_IF_TRANDONE) != 0u && (f & kDataErr) == 0u;
        if (!s_readOk) {
            s_err++;
        }
        if (s_readN > 1u || !s_readOk) {
            issue(12u, 0u, kR1b);
            s_step = Step::Cmd12;
        } else {
            s_t0   = millis();
            s_step = Step::Cmd12Busy;   /* one block: the card still stores it */
        }
        return;
    }
    case Step::Cmd12:
        if ((r = cmdResult()) == 0) {
            return;
        }
        if (r < 0) {
            s_readOk = false;
            s_err++;
        }
        s_step = Step::Cmd12Busy;
        return;
    case Step::Cmd12Busy:
        if ((SDMMC->STATUS & SDMMC_DAT0STA) == 0u && millis() - s_t0 <= CFG_SD_READ_TIMEOUT_MS) {
            return;
        }
        endRead();
        return;
    case Step::Cmd13:
        if ((r = cmdResult()) == 0) {
            return;
        }
        s_readEnd = true;                               /* the transfer failed either way */
        if (r < 0 && silent()) {                        /* out, or another one is in: one setup tells */
            setupAgain();
            return;
        }
        s_step = Step::Ready;
        return;
    default:
        return;
    }
}

bool again()
{
    if (s_step != Step::NoCard && s_step != Step::Failed) {
        return false;
    }
    setupAgain();
    return true;
}

bool read(uint32_t lba, uint16_t n, uint8_t *dst)
{
    if (s_step != Step::Ready || n == 0u || n > CFG_SD_MAX_BLOCKS || ((uintptr_t)dst & 15u) != 0u) {
        return false;
    }
    s_readN   = n;
    s_readEnd = false;
    s_readOk  = false;
    s_readLba = lba;
    s_readDst = dst;
    s_wr      = false;
    s_once    = false;
    issueRead();
    return true;
}

bool write(uint32_t lba, uint16_t n, const uint8_t *src, bool once, bool erase)
{
    if (s_step != Step::Ready || n == 0u || n > CFG_SD_MAX_WRITE || ((uintptr_t)src & 15u) != 0u || !otherPage(src)) {
        return false;
    }
    s_readN   = n;
    s_readEnd = false;
    s_readOk  = false;
    s_readLba = lba;
    s_readDst = const_cast<uint8_t *>(src);
    s_wr      = true;
    s_once    = once;
    if (erase) {
        issue(55u, s_rca, kR48);
        s_step = Step::Cmd55e;
        return true;
    }
    issueWrite();
    return true;
}

/* s_wrLeft goes down in the interrupt, once a block is out. TRANDONE is the end of the last one: what follows is the card's own time */
uint16_t written() { return s_step == Step::WriteData ? (uint16_t)(s_readN - s_wrLeft) : s_readOk ? s_readN : (uint16_t)0u; }

bool readDone(bool &ok)
{
    if (!s_readEnd) {
        return false;
    }
    ok        = s_readOk;
    s_readEnd = false;
    return true;
}

uint8_t mhz() { return (uint8_t)(CFG_SDMMC_SRC_HZ / (s_fast ? CFG_SD_DIV_FAST : CFG_SD_DIV_RUN) / 1000000u); }

State state()
{
    switch (s_step) {
    case Step::Off:     return State::Off;
    case Step::Ready:   return State::Ready;
    case Step::ReadCmd:
    case Step::ReadData:
    case Step::WriteCmd:
    case Step::WriteData:
    case Step::Cmd55e:
    case Step::Acmd23:
    case Step::Cmd12:
    case Step::Cmd12Busy:
    case Step::Cmd13:   return State::Reading;
    case Step::NoCard:  return State::NoCard;
    case Step::Failed:  return State::Failed;
    default:            return State::Init;
    }
}

const char *stateName()
{
    static const char *const kName[] = {"off", "init", "ready", "reading", "no card", "failed"};
    return kName[(uint8_t)state()];
}

uint32_t errors() { return s_err; }
bool     highCapacity() { return s_hc; }

}  // namespace SdCard

#endif  /* CH32H417 && Core_V3F */
