/*
 * soak_v3f.cpp - dual-core soak at V5F 400 MHz / V3F and bus 200 MHz (env test_soak).
 *
 * Boots at the SDK's 400/100, wakes V5F (its code copies out of flash at a safe flash clock), then
 * switches V3F and the bus to 200 MHz with V5F running. For kRunS seconds both cores load the chip:
 *   V3F:  CRC32, 64 KB walking patterns, a float series, 500 atomic adds and 50 spinlock takes per pass
 *         shared with V5F, checks every ring block V5F produces, and checks every DMA copy.
 *   DMA1: back-to-back 32 KB memory-to-memory copies in shared SRAM, interrupt on completion.
 *   TIM6: 50 kHz update interrupt that pre-empts the DMA interrupt (nesting, hardware stacking).
 *   V5F:  see soak_v5f.cpp.
 * A report line every 30 s; at the end the cross-core totals must add up exactly. Any hang shows as a
 * missing line. Send 'r' after it ends to print the summary again.
 */
#include <ch32h417.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "soak_mailbox.hpp"

namespace {

constexpr uint32_t kBaud      = 115200u;
#ifndef SOAK_BUS200
#define SOAK_BUS200 1            /* 1: V3F + bus 200 MHz. 0: stays at the SDK's safe 100 MHz */
#endif
#ifndef SOAK_RUN_S
#define SOAK_RUN_S 600
#endif
constexpr uint32_t kRunS      = SOAK_RUN_S;
constexpr uint32_t kReportS   = 30u;
constexpr uint32_t kTimHz     = 50000u;
constexpr uint32_t kWords     = 16384u;   /* 64 KB V3F RAM test */
constexpr uint32_t kDmaWords  = 8192u;    /* 32 KB per DMA copy */
constexpr uint32_t kCrcLen    = 4096u;

uint32_t s_ram[kWords];
uint32_t s_dmaSrc[kDmaWords];
uint32_t s_dmaDst[kDmaWords];
uint32_t s_ring[kRingSlots * kSlotWords];
uint32_t s_v5fArea[kV5fShWords];
uint8_t  s_crcBlock[kCrcLen];
uint32_t s_crcRef, s_fpuRef;
volatile uint32_t s_seed = 0x1234567u;

/* interrupt state */
volatile uint32_t s_tim, s_timAcc, s_nest, s_dmaIrqs;
volatile uint8_t  s_inDma, s_dmaDone;

/* V3F results */
uint32_t s_pass, s_errCrc, s_errRam, s_errFpu, s_errLock, s_lockTakes, s_atomicAdds;
uint32_t s_dmaCopies, s_errDma, s_dmaK;
uint32_t s_ringOk, s_errRing, s_errRate, s_errStall;
uint32_t s_rateRef;

uint64_t s_ticks;   /* SysTick0 accumulated, HCLK */
uint32_t s_last;

void out(const char *s)
{
    while (*s) {
        while (USART_GetFlagStatus(USART7, USART_FLAG_TXE) == RESET) {}
        USART_SendData(USART7, (uint16_t)*s++);
    }
    while (USART_GetFlagStatus(USART7, USART_FLAG_TC) == RESET) {}
}

void outf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void outf(const char *fmt, ...)
{
    char    b[200];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof(b), fmt, ap);
    va_end(ap);
    out(b);
}

void pinsAndVio()
{
    RCC_HB2PeriphClockCmd(RCC_HB2Periph_GPIOA | RCC_HB2Periph_GPIOB | RCC_HB2Periph_AFIO, ENABLE);
    GPIO_ResetBits(GPIOA, GPIO_Pin_10 | GPIO_Pin_12);          /* MOS_CTR1/2: no pull resistor, hold low */
    GPIO_InitTypeDef g = {};
    g.GPIO_Pin   = GPIO_Pin_10 | GPIO_Pin_12;
    g.GPIO_Mode  = GPIO_Mode_Out_PP;
    g.GPIO_Speed = GPIO_Speed_Low;
    GPIO_Init(GPIOA, &g);
    GPIO_ResetBits(GPIOA, GPIO_Pin_10 | GPIO_Pin_12);

    RCC_HB1PeriphClockCmd(RCC_HB1Periph_PWR, ENABLE);         /* VIO18 tied to +3.3V: LDO off */
    PWR->CTLR = (PWR->CTLR & ~(uint32_t)(PWR_CTLR_VIO_SWCR | PWR_CTLR_VSEL_VIO18)) | PWR_CTLR_VIO_SWCR |
                PWR_CTLR_VSEL_VIO18_MODE7;
}

void uartInit()
{
    RCC_HB1PeriphClockCmd(RCC_HB1Periph_USART7, ENABLE);
    GPIO_PinAFConfig(GPIOB, GPIO_PinSource6, GPIO_AF14);
    GPIO_PinAFConfig(GPIOB, GPIO_PinSource5, GPIO_AF14);
    GPIO_InitTypeDef g = {};
    g.GPIO_Pin   = GPIO_Pin_6;
    g.GPIO_Mode  = GPIO_Mode_AF_PP;
    g.GPIO_Speed = GPIO_Speed_Medium;
    GPIO_Init(GPIOB, &g);
    g.GPIO_Pin  = GPIO_Pin_5;
    g.GPIO_Mode = GPIO_Mode_IPU;
    GPIO_Init(GPIOB, &g);

    USART_InitTypeDef u = {};
    u.USART_BaudRate            = kBaud;
    u.USART_WordLength          = USART_WordLength_8b;
    u.USART_StopBits            = USART_StopBits_1;
    u.USART_Parity              = USART_Parity_No;
    u.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
    u.USART_Mode                = USART_Mode_Tx | USART_Mode_Rx;
    USART_Init(USART7, &u);
    USART_Cmd(USART7, ENABLE);
}

void tickStart()
{
    SysTick0->CTLR = 0u;
    SysTick0->CNT  = 0u;
    SysTick0->CMP  = 0xFFFFFFFFu;
    SysTick0->CTLR = (1u << 0) | (1u << 2);                     /* EN, HCLK, no interrupt */
    s_last  = 0u;
    s_ticks = 0u;
}

uint32_t elapsedMs()
{
    const uint32_t now = (uint32_t)SysTick0->CNT;
    s_ticks += (uint32_t)(now - s_last);
    s_last = now;
    return (uint32_t)(s_ticks / (SystemCoreClock / 1000u));
}

#if SOAK_BUS200
/* V3F and the bus to SYSCLK / 2, with V5F already running from its RAM. */
void bus200()
{
    FLASH->ACTLR = (FLASH->ACTLR & ~3u) | FLASH_ACTLR_LATENCY_HCLK_DIV4;
    RCC->CFGR0   = (RCC->CFGR0 & ~RCC_FPRE) | RCC_FPRE_DIV2;
    SystemAndCoreClockUpdate();
}
#endif

__attribute__((noinline)) uint32_t fpuSeries(uint32_t seed)
{
    float x = (float)(seed & 0xFFu) * 0.001f + 1.0f;
    for (uint32_t i = 1; i <= 1500u; i++) x = x * 0.99991f + sqrtf((float)i) / (x + 1.5f);
    uint32_t bits;
    memcpy(&bits, &x, sizeof(bits));
    return bits;
}

void fillCrcBlock()
{
    uint32_t r = 0xC0FFEEu;
    for (uint32_t i = 0; i < kCrcLen; i++) {
        r = r * 1664525u + 1013904223u;
        s_crcBlock[i] = (uint8_t)(r >> 24);
    }
}

/* ---- faults: print and stop, so a crash never turns into a lock-up reset loop ---- */

extern "C" void HardFault_Handler(void) __attribute__((interrupt));
extern "C" void HardFault_Handler(void)
{
    uint32_t c, e, t;
    __asm volatile("csrr %0, mcause" : "=r"(c));
    __asm volatile("csrr %0, mepc" : "=r"(e));
    __asm volatile("csrr %0, mtval" : "=r"(t));
    outf("\r\n!! V3F FAULT mcause %08lX mepc %08lX mtval %08lX\r\n", (unsigned long)c, (unsigned long)e,
         (unsigned long)t);
    for (;;) {}
}

void stage(const char *s) { outf("[stage] %s\r\n", s); }

void checkV5fFault()
{
    if (g_soak.v5f_fault == kSoakMagic) {
        outf("\r\n!! V5F FAULT mcause %08lX mepc %08lX mtval %08lX\r\n", (unsigned long)g_soak.v5f_mcause,
             (unsigned long)g_soak.v5f_mepc, (unsigned long)g_soak.v5f_mtval);
        for (;;) {}
    }
}

/* ---- interrupts ---- */

extern "C" void TIM6_IRQHandler(void) __attribute__((interrupt("WCH-Interrupt-fast")));
extern "C" void TIM6_IRQHandler(void)
{
    TIM_ClearITPendingBit(TIM6, TIM_IT_Update);
    const uint32_t t = s_tim + 1u;
    s_tim = t;
    if (s_inDma) s_nest = s_nest + 1u;
    uint32_t a = t;                                              /* uses registers the main loop also uses */
    for (int i = 0; i < 8; i++) a = (a << 5 | a >> 27) * 0x01000193u + (uint32_t)i;
    s_timAcc = s_timAcc ^ a;
}

extern "C" void DMA1_Channel1_IRQHandler(void) __attribute__((interrupt("WCH-Interrupt-fast")));
extern "C" void DMA1_Channel1_IRQHandler(void)
{
    DMA_ClearITPendingBit(DMA1, DMA1_IT_GL1);
    s_inDma = 1u;
    for (volatile uint32_t i = 0; i < 400u; i++) {}            /* stays long enough for TIM6 to pre-empt it */
    s_inDma   = 0u;
    s_dmaIrqs = s_dmaIrqs + 1u;
    s_dmaDone = 1u;
}

void timInit()
{
    RCC_HB1PeriphClockCmd(RCC_HB1Periph_TIM6, ENABLE);
    TIM_TimeBaseInitTypeDef t = {};
    t.TIM_Prescaler     = 0u;
    t.TIM_Period        = (uint16_t)(SystemCoreClock / kTimHz - 1u);
    t.TIM_ClockDivision = TIM_CKD_DIV1;
    t.TIM_CounterMode   = TIM_CounterMode_Up;
    TIM_TimeBaseInit(TIM6, &t);
    TIM_ClearITPendingBit(TIM6, TIM_IT_Update);
    TIM_ITConfig(TIM6, TIM_IT_Update, ENABLE);
    NVIC_SetPriority(TIM6_IRQn, 0x00u);                         /* pre-empts DMA */
    NVIC_EnableIRQ(TIM6_IRQn);
    TIM_Cmd(TIM6, ENABLE);
}

void dmaStart()
{
    s_dmaK = 0x9E3779B9u * (s_dmaCopies + 3u);
    for (uint32_t i = 0; i < kDmaWords; i++) s_dmaSrc[i] = (i * s_dmaK) ^ 0xA5A5A5A5u;
    memset(s_dmaDst, 0, sizeof(s_dmaDst));
    s_dmaDone = 0u;
    DMA_Cmd(DMA1_Channel1, DISABLE);
    DMA_InitTypeDef d = {};
    d.DMA_PeripheralBaseAddr = (uint32_t)s_dmaSrc;
    d.DMA_Memory0BaseAddr    = (uint32_t)s_dmaDst;
    d.DMA_DIR                = DMA_DIR_PeripheralSRC;
    d.DMA_BufferSize         = kDmaWords;
    d.DMA_PeripheralInc      = DMA_PeripheralInc_Enable;
    d.DMA_MemoryInc          = DMA_MemoryInc_Enable;
    d.DMA_PeripheralDataSize = DMA_PeripheralDataSize_Word;
    d.DMA_MemoryDataSize     = DMA_MemoryDataSize_Word;
    d.DMA_Mode               = DMA_Mode_Normal;
    d.DMA_Priority           = DMA_Priority_VeryHigh;
    d.DMA_M2M                = DMA_M2M_Enable;
    d.DMA_BufferMode         = DMA_SingleBufferMode;
    DMA_Init(DMA1_Channel1, &d);
    DMA_ClearITPendingBit(DMA1, DMA1_IT_GL1);
    DMA_ITConfig(DMA1_Channel1, DMA_IT_TC, ENABLE);
    DMA_Cmd(DMA1_Channel1, ENABLE);
}

void dmaInit()
{
    RCC_HBPeriphClockCmd(RCC_HBPeriph_DMA1, ENABLE);
    NVIC_SetPriority(DMA1_Channel1_IRQn, 0x80u);
    NVIC_EnableIRQ(DMA1_Channel1_IRQn);
    dmaStart();
}

void dmaCheck()
{
    if (!s_dmaDone) return;
    uint32_t bad = 0;
    for (uint32_t i = 0; i < kDmaWords; i++) bad += (s_dmaDst[i] != ((i * s_dmaK) ^ 0xA5A5A5A5u));
    if (bad) s_errDma++;
    s_dmaCopies++;
    dmaStart();
}

void consumeRing()
{
    while (g_soak.ring_tail != g_soak.ring_head) {
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        const uint32_t seq  = g_soak.ring_tail;
        const uint32_t *slot = &s_ring[(seq % kRingSlots) * kSlotWords];
        uint32_t bad = 0;
        for (uint32_t i = 0; i < kSlotWords; i++) bad += (((volatile const uint32_t *)slot)[i] != soakSlotWord(seq, i));
        if (bad) s_errRing++; else s_ringOk++;
        __atomic_thread_fence(__ATOMIC_RELEASE);
        g_soak.ring_tail = seq + 1u;
    }
}

void onePass()
{
    const uint32_t k = 0x9E3779B9u * (s_pass + 1u);
    fillCrcBlock();
    if (soakCrc32(s_crcBlock, kCrcLen) != s_crcRef) s_errCrc++;
    dmaCheck();
    consumeRing();

    uint32_t bad = 0;
    for (uint32_t i = 0; i < kWords; i++) s_ram[i] = (i * k) ^ 0x5A5A5A5Au;
    for (uint32_t i = 0; i < kWords; i++) bad += (s_ram[i] != ((i * k) ^ 0x5A5A5A5Au));
    for (uint32_t i = 0; i < kWords; i++) s_ram[i] = ~(i * k);
    for (uint32_t i = 0; i < kWords; i++) bad += (s_ram[i] != ~(i * k));
    s_errRam += bad;
    dmaCheck();
    consumeRing();

    if (fpuSeries(s_seed) != s_fpuRef) s_errFpu++;

    for (uint32_t i = 0; i < 500u; i++) __atomic_fetch_add(&g_soak.atomic_total, 1u, __ATOMIC_RELAXED);
    s_atomicAdds += 500u;
    for (uint32_t i = 0; i < 50u; i++) {
        soakLock(&g_soak.lock);
        const uint32_t a = g_soak.pair_a;
        if (a != g_soak.pair_b) s_errLock++;
        g_soak.pair_a = a + 1u;
        g_soak.pair_b = a + 1u;
        soakUnlock(&g_soak.lock);
    }
    s_lockTakes += 50u;
    dmaCheck();
    consumeRing();
    s_pass++;
}

uint32_t v5fErrors()
{
    return g_soak.v5f_err_crc + g_soak.v5f_err_ram + g_soak.v5f_err_shram + g_soak.v5f_err_math + g_soak.v5f_err_lock;
}

uint32_t v3fErrors()
{
    return s_errCrc + s_errRam + s_errFpu + s_errLock + s_errDma + s_errRing + s_errRate + s_errStall;
}

void report(uint32_t sec, uint32_t timHz)
{
    outf("%4lu s | V3F %lu pass, err %lu | DMA %lu copies | ISR %lu Hz, nested %lu | ring %lu | V5F %lu pass, err %lu\r\n",
         (unsigned long)sec, (unsigned long)s_pass, (unsigned long)v3fErrors(), (unsigned long)s_dmaCopies,
         (unsigned long)timHz, (unsigned long)s_nest, (unsigned long)s_ringOk, (unsigned long)g_soak.v5f_passes,
         (unsigned long)v5fErrors());
}

void summary(uint32_t stopped)
{
    const uint32_t total = g_soak.atomic_total, want = s_atomicAdds + g_soak.v5f_atomic_adds;
    const uint32_t pairs = g_soak.pair_a, takes = s_lockTakes + g_soak.v5f_lock_takes;
    outf("\r\n----- soak summary: V5F %lu MHz, V3F + bus %lu MHz, rated core voltage -----\r\n",
         (unsigned long)(g_soak.v5f_hz / 1000000u), (unsigned long)(SystemCoreClock / 1000000u));
    outf("V3F  passes %lu  crc %lu  ram %lu  float %lu  lock %lu\r\n", (unsigned long)s_pass,
         (unsigned long)s_errCrc, (unsigned long)s_errRam, (unsigned long)s_errFpu, (unsigned long)s_errLock);
    outf("DMA  copies %lu (32 KB)  errors %lu  irqs %lu\r\n", (unsigned long)s_dmaCopies, (unsigned long)s_errDma,
         (unsigned long)s_dmaIrqs);
    outf("ISR  TIM6 %lu  nested in DMA isr %lu  rate errors %lu\r\n", (unsigned long)s_tim, (unsigned long)s_nest,
         (unsigned long)s_errRate);
    outf("V5F  passes %lu  crc %lu  ram %lu  shared ram %lu  math %lu  lock %lu  stalls %lu  stopped %s\r\n",
         (unsigned long)g_soak.v5f_passes, (unsigned long)g_soak.v5f_err_crc, (unsigned long)g_soak.v5f_err_ram,
         (unsigned long)g_soak.v5f_err_shram, (unsigned long)g_soak.v5f_err_math, (unsigned long)g_soak.v5f_err_lock,
         (unsigned long)s_errStall, stopped ? "yes" : "NO");
    outf("ring blocks V5F->V3F %lu  errors %lu\r\n", (unsigned long)s_ringOk, (unsigned long)s_errRing);
    outf("atomics %lu, expected %lu  %s\r\n", (unsigned long)total, (unsigned long)want, total == want ? "ok" : "FAIL");
    outf("lock pair %lu/%lu, expected %lu  %s\r\n", (unsigned long)pairs, (unsigned long)g_soak.pair_b,
         (unsigned long)takes, (pairs == takes && g_soak.pair_b == takes) ? "ok" : "FAIL");
    const bool pass = stopped && v3fErrors() == 0u && v5fErrors() == 0u && total == want && pairs == takes &&
                      g_soak.pair_b == takes && s_dmaCopies > 0u && s_ringOk > 0u;
    outf("RESULT: %s\r\n", pass ? "PASS" : "FAIL");
}

}  // namespace

#ifdef SOAK_PLLMUL
/* Margin sweep: SYSCLK = 25 MHz x SOAK_PLLMUL, V5F = SYSCLK, V3F + bus = SYSCLK/2. WCH order (HSI, gate, PLL). */
void setPllMargin()
{
    FLASH->ACTLR = (FLASH->ACTLR & ~3u) | FLASH_ACTLR_LATENCY_HCLK_DIV4;
    RCC->CFGR0 = (RCC->CFGR0 & ~RCC_SW) | RCC_SW_HSI;
    while ((RCC->CFGR0 & RCC_SWS) != RCC_SWS_HSI) {}
    RCC->PLLCFGR &= ~RCC_SYSPLL_GATE;
    RCC->CTLR &= ~RCC_PLLON;
    while (RCC->CTLR & RCC_PLLRDY) {}
    RCC->PLLCFGR = (RCC->PLLCFGR & ~(RCC_PLLMUL | RCC_PLL_SRC_DIV | RCC_PLLSRC)) | SOAK_PLLMUL | RCC_PLL_SRC_DIV1 |
                   RCC_PLLSRC_HSE;
    RCC->CTLR |= RCC_PLLON;
    while ((RCC->CTLR & RCC_PLLRDY) == 0u) {}
    RCC->PLLCFGR &= ~(RCC_SYSPLL_GATE | RCC_SYSPLL_SEL);
    RCC->CFGR0 = (RCC->CFGR0 & ~(RCC_HPRE | RCC_FPRE)) | RCC_HPRE_DIV1 | RCC_FPRE_DIV2;
    RCC->PLLCFGR |= RCC_SYSPLL_GATE;
    RCC->CFGR0 = (RCC->CFGR0 & ~RCC_SW) | RCC_SW_PLL;
    while ((RCC->CFGR0 & RCC_SWS) != RCC_SWS_PLL) {}
    SystemAndCoreClockUpdate();
}
#endif

int main(void)
{
    SystemInit();                     /* SDK preset: SYSCLK 400, V5F 400, V3F 100 */
    SystemAndCoreClockUpdate();
#ifdef SOAK_PLLMUL
    setPllMargin();
#endif
    pinsAndVio();
    uartInit();
    tickStart();

    const uint32_t rst = RCC->RSTSCKR;
    RCC->RSTSCKR |= RCC_RMVF;
#ifndef SOAK_LOCKUP_GUARD
#define SOAK_LOCKUP_GUARD 1
#endif
    if (SOAK_LOCKUP_GUARD && (rst & RCC_LOCKUPRSTF)) {
        outf("\r\nLast reset was a LOCK-UP (RSTSCKR %08lX). Soak not started. Reset to run it again.\r\n",
             (unsigned long)rst);
        for (;;) {}
    }

    fillCrcBlock();
    s_crcRef = soakCrc32(s_crcBlock, kCrcLen);
    s_fpuRef = fpuSeries(s_seed);

    /* RAM survives a pin reset: show where V5F was when the last run stopped */
    outf("\r\nlast run: V5F stage %lu  x %08lX%08lX  ready %08lX  fault %08lX mcause %08lX mepc %08lX\r\n",
         (unsigned long)g_soak.v5f_stage, (unsigned long)g_soak.v5f_x_hi, (unsigned long)g_soak.v5f_x_lo,
         (unsigned long)g_soak.v5f_ready, (unsigned long)g_soak.v5f_fault, (unsigned long)g_soak.v5f_mcause,
         (unsigned long)g_soak.v5f_mepc);
    volatile uint32_t *mb = reinterpret_cast<volatile uint32_t *>(&g_soak);
    for (uint32_t i = 0; i < sizeof(g_soak) / 4u; i++) mb[i] = 0u;
    g_soak.ring_addr   = (uint32_t)s_ring;
    g_soak.v5f_sh_addr = (uint32_t)s_v5fArea;
    g_soak.magic       = kSoakMagic;

    outf("\r\n===== PowerAnalyzer dual-core soak (reset %08lX) =====\r\n", (unsigned long)rst);
    /* 2 s before the wake: a debugger can attach after reset even if the wake hangs the chip. */
#ifdef SOAK_V5F_200
    /* V5F at SYSCLK/2 = 200 MHz, V3F stays 100 MHz (HCLK/2) */
    RCC->CFGR0 = (RCC->CFGR0 & ~(RCC_HPRE | RCC_FPRE)) | RCC_HPRE_DIV2 | RCC_FPRE_DIV2;
    SystemAndCoreClockUpdate();
    outf("CFGR0 %08lX  V3F %lu Hz\r\n", (unsigned long)RCC->CFGR0, (unsigned long)SystemCoreClock);
#endif
    stage("2 s before V5F wake");
    { const uint32_t tw = elapsedMs(); while (elapsedMs() - tw < 2000u) {} }
    stage("wake V5F");
    NVIC_WakeUp_V5F(Core_V5F_StartAddr);
    const uint32_t t0 = elapsedMs();
    uint32_t seen = 0u;
    while (g_soak.v5f_ready != kSoakMagic) {
        const uint32_t st = g_soak.v5f_stage;
        if (st != seen) { seen = st; outf("  V5F stage %lu at %lu ms\r\n", (unsigned long)st, (unsigned long)(elapsedMs() - t0)); }
        if (elapsedMs() - t0 > 1000u) {
            outf("V5F did not start (stage %lu). Stop.\r\n", (unsigned long)g_soak.v5f_stage);
            for (;;) {}
        }
    }

    stage("V5F ready");
#if SOAK_BUS200
    bus200();
    uartInit();
    tickStart();
    stage("bus at 200 MHz");
#endif
    outf("V5F %lu MHz, V3F + bus %lu MHz. Running %lu s, a line every %lu s.\r\n",
         (unsigned long)(g_soak.v5f_hz / 1000000u), (unsigned long)(SystemCoreClock / 1000000u),
         (unsigned long)kRunS, (unsigned long)kReportS);

    stage("DMA on");
    dmaInit();
    stage("TIM6 on");
    timInit();
    __enable_irq();
    stage("interrupts on, first pass");
    onePass();
    stage("first pass ok, V5F load on");
    g_soak.cmd = kCmdRun;

    uint32_t nextReport = kReportS * 1000u, lastTim = 0u, lastBeat = 0u, lastMs = 0u;
    for (;;) {
        onePass();
        checkV5fFault();
        const uint32_t ms = elapsedMs();
        if (ms >= nextReport) {
            const uint32_t tim = s_tim, beat = g_soak.v5f_beat;
            const uint32_t hz  = (uint32_t)((uint64_t)(tim - lastTim) * 1000u / (ms - lastMs));
            if (s_rateRef == 0u) s_rateRef = hz;
            else if (hz + hz / 500u < s_rateRef || hz > s_rateRef + s_rateRef / 500u) s_errRate++;
            if (beat == lastBeat) s_errStall++;
            lastTim = tim; lastBeat = beat; lastMs = ms;
            report(ms / 1000u, hz);
            nextReport += kReportS * 1000u;
            if (ms >= kRunS * 1000u) break;
        }
    }

    g_soak.cmd = kCmdStop;
    const uint32_t ts = elapsedMs();
    while (g_soak.v5f_stopped != kSoakMagic && elapsedMs() - ts < 1000u) {}
    const uint32_t stopped = (g_soak.v5f_stopped == kSoakMagic);
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    TIM_Cmd(TIM6, DISABLE);
    while (!s_dmaDone) {}
    dmaCheck();
    DMA_Cmd(DMA1_Channel1, DISABLE);
    consumeRing();
    summary(stopped);

    for (;;) {
        if (USART_GetFlagStatus(USART7, USART_FLAG_RXNE) != RESET && (USART_ReceiveData(USART7) & 0xFFu) == 'r')
            summary(stopped);
    }
}
