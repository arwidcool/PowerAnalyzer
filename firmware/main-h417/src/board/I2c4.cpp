#include "pa_irq.h"
#include "board/I2c4.h"
#include "system/Fmt.h"

#include <string.h>

#include "system/Arduino_h417.h"
#include "system/Debug.h"
#include "system/Dma_h417.h"

#include "board_config.h"
#include "board_pins.h"
#include "pa_cold.h"
#include "pa_age.h"

namespace {

constexpr uint8_t kTx = CFG_DMA_I2C4_TX_CH;
constexpr uint8_t kRx = CFG_DMA_I2C4_RX_CH;

constexpr uint16_t kErr = I2C_STAR1_BERR | I2C_STAR1_ARLO | I2C_STAR1_AF | I2C_STAR1_OVR | I2C_STAR1_PECERR |
                          I2C_STAR1_TIMEOUT | I2C_STAR1_SMBALERT;
constexpr uint16_t kCkcfgr = I2C_CKCFGR_FS | (uint16_t)CFG_I2C_CCR;   /* fast mode, DUTY 0 = Tlow/Thigh 2 */
static_assert(CFG_I2C_CCR >= 1u && CFG_I2C_CCR <= 0x0FFFu, "I2C CCR out of range");
static_assert(CFG_I2C_TRISE <= 0x3Fu, "I2C TRISE out of range");
static_assert(CFG_I2C_FREQ_MHZ >= 4u && CFG_I2C_FREQ_MHZ <= 60u, "I2C FREQ field 4..60 (RM 21.12.2)");
static_assert(CFG_HCLK_HZ / (3u * CFG_I2C_CCR) <= CFG_I2C_HZ, "SCL over 400 kHz fast mode");

enum class Phase : uint8_t { Idle, AddrW, Write, AddrR, Read };

uint8_t           s_txb[CFG_I2C_MAX_BYTES];
uint8_t           s_rxb[CFG_I2C_MAX_BYTES];
volatile Phase    s_phase;
volatile bool     s_busy;
uint8_t           s_addr;
uint8_t           s_nw;
uint8_t           s_nr;
uint32_t          s_t0;
I2c4::DoneFn      s_done;
void             *s_ctx;
volatile uint32_t s_transfers;
volatile uint32_t s_errors;
volatile uint32_t s_nacks;
volatile uint32_t s_timeouts;
bool              s_up;

/* console probe: ADS1115 then EEPROM */
const uint8_t     kProbe[2] = {CFG_ADS_ADDR, CFG_EEPROM_ADDR};
const char *const kProbeName[2] = {"ADS1115", "EEPROM"};
uint8_t           s_probe;          /* 0 = none, else 1 + index of the address to probe next */
volatile uint8_t  s_probeAck;       /* 0 = waiting, 1 = ACK, 2 = NACK */
bool              s_probeOpen;

uint32_t irqSave()
{
    uint32_t gie;
    __asm volatile("csrr %0, 0x800" : "=r"(gie));
    __disable_irq();
    return gie;
}
void irqRestore(uint32_t gie) { __asm volatile("csrw 0x800, %0" : : "r"(gie)); }

/* Registers from reset state (RM 21.12): clock, rise time, then PE. */
void regs()
{
    I2C4->CTLR1  = I2C_CTLR1_SWRST;
    I2C4->CTLR1  = 0u;
    I2C4->CTLR2  = (uint16_t)CFG_I2C_FREQ_MHZ | I2C_CTLR2_DMAEN;
    I2C4->CKCFGR = kCkcfgr;
    I2C4->RTR    = (uint16_t)CFG_I2C_TRISE;
    I2C4->CTLR1  = I2C_CTLR1_PE;
}

void busPins()
{
    pinAlternate(PIN_SCL, CFG_I2C4_AF, GPIO_Mode_AF_OD, GPIO_Speed_High);   /* 2.2 k pull-ups on the board */
    pinAlternate(PIN_SDA, CFG_I2C4_AF, GPIO_Mode_AF_OD, GPIO_Speed_High);
}

/* A chip cut off in the middle of its answer (a reset, a flash) holds SDA low, over every restart, until it gets its
 * clocks. TIM4 gives them on SCL, 100 kHz, open drain: with SDA high at the ninth the chip ends its answer. Only at the
 * start: TIM4 is Acq's from its own rung on, which gets it as after a reset (TIM5 can do it too, but runs the current limit). */
enum class Free : uint8_t { No, Clock, Done };
Free     s_free = Free::No;
uint32_t s_freeUs, s_freed;
bool     s_cut;

PA_COLD void freeStart()
{
    s_up = false;   /* start() refuses */
    s_freed++;
    RCC_HB1PeriphClockCmd(RCC_HB1Periph_TIM4, ENABLE);
    TIM4->CTLR1     = 0u;
    TIM4->PSC       = (uint16_t)(CFG_HCLK_HZ / 1000000u - 1u);
    TIM4->ATRLR     = 9u;
    TIM4->CH1CVR    = 5u;
    TIM4->CHCTLR1   = TIM_OC1M_2 | TIM_OC1M_1;   /* PWM mode 1: high for 5 us, low for 5 */
    TIM4->CCER      = TIM_CC1E;
    TIM4->SWEVGR    = TIM_UG;
    pinAlternate(PIN_SCL, CFG_I2C4_FREE_AF, GPIO_Mode_AF_OD, GPIO_Speed_High);
    TIM4->CTLR1     = TIM_CEN;
    s_freeUs        = micros();
    s_free          = Free::Clock;
}

PA_COLD void freeStep()
{
    const uint32_t us = micros() - s_freeUs;
    if (us < CFG_I2C_FREE_US) {
        return;
    }
    busPins();             /* SCL high again by its pull-up */
    RCC_HB1PeriphResetCmd(RCC_HB1Periph_TIM4, ENABLE);
    RCC_HB1PeriphResetCmd(RCC_HB1Periph_TIM4, DISABLE);
    regs();
    s_free = Free::Done;
    s_up   = true;         /* still low: verify() or the next look says so */
}

void finish(bool ok)
{
    I2C4->CTLR2 &= (uint16_t)~(I2C_CTLR2_ITEVTEN | I2C_CTLR2_ITERREN | I2C_CTLR2_LAST);
    Dma::stop(kTx);
    Dma::stop(kRx);
    s_phase = Phase::Idle;
    s_transfers++;
    if (!ok) {
        s_errors++;
    }
    s_busy = false;
    if (s_done) {
        s_done(ok, s_rxb, s_nr, s_ctx);
    }
}

void probeDone(bool ok, const uint8_t *, uint8_t, void *) { s_probeAck = ok ? 1u : 2u; }

PA_COLD void cmdI2c(uint8_t argc, char **argv)
{
    if (argc > 1 && strcmp(argv[1], "cut") == 0) {   /* bench: the EEPROM's next answer is cut off by a reset */
        s_cut = true;
        return;
    }
    Debug::printf("  I2C4  held low and set free %lu times\r\n", (unsigned long)s_freed);
    Debug::printf("  I2C4  %s  transfers %lu  errors %lu  NACK %lu  timeouts %lu\r\n",
                  s_busy ? "busy" : "idle", (unsigned long)s_transfers, (unsigned long)s_errors,
                  (unsigned long)s_nacks, (unsigned long)s_timeouts);
    if (s_up && s_probe == 0u) {
        s_probe     = 1u;
        s_probeOpen = false;
    }
}

}  // namespace

extern "C" void I2C4_EV_IRQHandler(void) PA_IRQ;
extern "C" void I2C4_EV_IRQHandler(void)
{
    const uint16_t s1 = I2C4->STAR1;
    if (s1 & I2C_STAR1_SB) {                                   /* EVT5: address byte clears SB */
        I2C4->DATAR = (uint16_t)((s_addr << 1) | (s_phase == Phase::AddrR ? 1u : 0u));
        return;
    }
    if (s1 & I2C_STAR1_ADDR) {                                 /* EVT6: SCL held low until STAR2 is read */
        if (s_phase == Phase::AddrW) {
            if (s_nw != 0u) {
                Dma::go(kTx, s_txb, s_nw);                     /* TxE after ADDR clears feeds the DMA */
                s_phase = Phase::Write;
                (void)I2C4->STAR2;
            } else {
                (void)I2C4->STAR2;
                I2C4->CTLR1 |= I2C_CTLR1_STOP;                 /* address probe: ACK seen */
                finish(true);
            }
        } else if (s_phase == Phase::AddrR) {
            I2C4->CTLR1 |= I2C_CTLR1_ACK;
            I2C4->CTLR2 |= I2C_CTLR2_LAST;                     /* NACK on the last DMA byte (RM 21.12.2) */
            Dma::go(kRx, s_rxb, s_nr);
            s_phase = Phase::Read;
            if (s_cut && s_addr == CFG_EEPROM_ADDR) { (void)I2C4->STAR2; NVIC_SystemReset(); }   /* the ADS1115 lets go by itself after 25 ms */
            (void)I2C4->STAR2;
        } else {
            (void)I2C4->STAR2;
        }
        return;
    }
    if ((s1 & I2C_STAR1_BTF) && s_phase == Phase::Write) {    /* EVT8_2: last byte out and ACKed */
        Dma::stop(kTx);
        if (s_nr != 0u) {
            s_phase = Phase::AddrR;
            I2C4->CTLR1 |= I2C_CTLR1_START;                    /* repeated start */
        } else {
            I2C4->CTLR1 |= I2C_CTLR1_STOP;
            finish(true);
        }
    }
}

extern "C" void I2C4_ER_IRQHandler(void) PA_IRQ;
extern "C" void I2C4_ER_IRQHandler(void)
{
    const uint16_t err = I2C4->STAR1 & kErr;
    if (err == 0u) {
        return;
    }
    I2C4->STAR1 = (uint16_t)~err;                              /* RW0 bits: write 0 clears */
    if (s_phase == Phase::Idle) {
        return;
    }
    if (err & I2C_STAR1_AF) {
        s_nacks++;
    }
    if ((err & I2C_STAR1_ARLO) == 0u) {
        I2C4->CTLR1 |= I2C_CTLR1_STOP;                         /* master after AF/BERR: software sends STOP */
    }
    finish(false);
}

extern "C" void DMA1_Channel6_IRQHandler(void) PA_IRQ;
extern "C" void DMA1_Channel6_IRQHandler(void)
{
    static_assert(CFG_DMA_I2C4_RX_CH == 6u, "handler name follows the RX channel");
    const uint32_t f = DMA1->INTFR;
    if (f & (Dma::tcif(kRx) | Dma::teif(kRx))) {
        DMA1->INTFCR = Dma::all(kRx);
        Dma::stop(kRx);
        if (s_phase == Phase::Read) {
            I2C4->CTLR1 |= I2C_CTLR1_STOP;                     /* last byte NACKed by LAST, now STOP */
            finish((f & Dma::teif(kRx)) == 0u);
        }
    }
}

namespace I2c4 {

PA_COLD Ladder::Status begin()
{
    RCC_HB2PeriphClockCmd(RCC_HB2Periph_I2C4, ENABLE);
    busPins();
    regs();

    Dma::setup(kTx, CFG_DMAREQ_I2C4_TX, &I2C4->DATAR, true, false, DMA_Priority_Medium, false);
    Dma::setup(kRx, CFG_DMAREQ_I2C4_RX, &I2C4->DATAR, false, false, DMA_Priority_High, true);
    Dma::ch(kRx)->CFGR |= DMA_CFGR1_TEIE;
    NVIC_EnableIRQ(I2C4_EV_IRQn);
    NVIC_EnableIRQ(I2C4_ER_IRQn);
    s_phase = Phase::Idle;
    s_up = true;
    return Ladder::WAIT;   /* verify() may have to set the bus free first */
}

PA_COLD Ladder::Status verify(char *detail, size_t n)
{
    if (s_free == Free::Clock) {
        freeStep();
        return Ladder::WAIT;
    }
    const bool clk  = (RCC->HB2PCENR & RCC_HB2Periph_I2C4) != 0u;
    const bool pe   = (I2C4->CTLR1 & I2C_CTLR1_PE) != 0u;
    const bool ck   = I2C4->CKCFGR == kCkcfgr && (I2C4->CTLR2 & I2C_CTLR2_FREQ) == CFG_I2C_FREQ_MHZ;
    const bool pins = pinModeRead(PIN_SCL) == ALTERNATE && pinModeRead(PIN_SDA) == ALTERNATE;
    if (!clk || !pe || !ck || !pins) {
        Fmt::format(detail, n, "I2C4 clk %u PE %u clock regs %u pins %s", clk, pe, ck, pins ? "AF" : "NOT AF");
        return Ladder::FAIL;
    }
    if (!s_busy && (I2C4->STAR2 & I2C_STAR2_BUSY)) {
        if (s_free == Free::No && ((TIM4->CTLR1 & TIM_CEN) | TIM4->DMAINTENR) == 0u) {
            freeStart();
            return Ladder::WAIT;
        }
        Fmt::format(detail, n, "bus held low: SCL or SDA stuck");
        return Ladder::FAIL;
    }
    Fmt::format(detail, n, "%lu kHz, DMA1 ch%u/ch%u, %lu transfers %lu errors",
             (unsigned long)(CFG_HCLK_HZ / (3u * CFG_I2C_CCR) / 1000u), kTx, kRx, (unsigned long)s_transfers,
             (unsigned long)s_errors);
    return s_errors ? Ladder::WARN : Ladder::OK;
}

bool busy() { return s_busy; }

bool start(uint8_t addr, const uint8_t *tx, uint8_t nw, uint8_t nr, DoneFn done, void *ctx)
{
    if (!s_up || nw > CFG_I2C_MAX_BYTES || nr > CFG_I2C_MAX_BYTES || nr == 1u) {
        return false;
    }
    const uint32_t gie = irqSave();
    if (s_busy || (I2C4->CTLR1 & (I2C_CTLR1_START | I2C_CTLR1_STOP)) || (I2C4->STAR2 & I2C_STAR2_BUSY)) {
        irqRestore(gie);
        return false;   /* previous STOP not on the bus yet: next pass */
    }
    s_busy = true;
    irqRestore(gie);

    if (nw != 0u) {
        memcpy(s_txb, tx, nw);
    }
    s_addr  = addr;
    s_nw    = nw;
    s_nr    = nr;
    s_done  = done;
    s_ctx   = ctx;
    s_t0    = millis();
    s_phase = (nw == 0u && nr != 0u) ? Phase::AddrR : Phase::AddrW;
    I2C4->STAR1 = (uint16_t)~kErr;
    I2C4->CTLR2 |= I2C_CTLR2_ITEVTEN | I2C_CTLR2_ITERREN | I2C_CTLR2_DMAEN;
    I2C4->CTLR1 |= I2C_CTLR1_ACK | I2C_CTLR1_START;
    return true;
}

/* console 'i2c' */
PA_COLD static void probeStep()
{
    const uint8_t i = (uint8_t)(s_probe - 1u);
    if (!s_probeOpen) {
        s_probeAck = 0u;
        if (start(kProbe[i], nullptr, 0u, 0u, probeDone, nullptr)) {
            s_probeOpen = true;
        }
        return;
    }
    if (s_probeAck == 0u) {
        return;
    }
    Debug::printf("  0x%02X %-8s %s\r\n", kProbe[i], kProbeName[i], s_probeAck == 1u ? "ACK" : "no ACK");
    s_probeOpen = false;
    s_probe     = (i + 1u < sizeof(kProbe)) ? (uint8_t)(s_probe + 1u) : 0u;
}

void task()
{
    if (!s_up) {
        return;
    }
    if (s_busy && msSince(s_t0) > CFG_I2C_TIMEOUT_MS) {
        const uint32_t gie = irqSave();
        const bool     open = s_phase != Phase::Idle;
        if (open) {
            Dma::stop(kTx);
            Dma::stop(kRx);
            regs();   /* SWRST: drops the transfer and releases the lines (RM 21.12.1) */
            s_timeouts++;
        }
        irqRestore(gie);
        if (open) {
            finish(false);
        }
    }

    if (s_probe == 0u) {
        return;
    }
    probeStep();
}

uint32_t transfers() { return s_transfers; }
uint32_t errors() { return s_errors; }

PA_COLD_DATA const Console::Cmd cmds[] = {
    {"i2c", "I2C4 bus: state, then ACK from 0x48 and 0x50", cmdI2c},
};
const uint8_t kCmdCount = (uint8_t)(sizeof(cmds) / sizeof(cmds[0]));

}  // namespace I2c4
