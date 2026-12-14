/*
 * clock_v3f.cpp - clock stability test, env test_clock. V3F only, V5F is never woken.
 *
 * Sweeps the PLL so V3F and the system bus (HCLK = PLL / 2) run 150 -> 200 MHz. V5F's clock would be the PLL
 * itself (300 -> 400 MHz, never past its rated 400). Each step runs for kStepMs:
 *   - RAM: fill and verify 64 KB with two patterns, then copy 32 KB and compare (bus bursts)
 *   - integer: CRC32 of a fixed 4 KB block against the answer computed at the safe boot clock
 *   - FPU: a float series against the answer computed at the safe boot clock, bit for bit
 * The sweep runs twice: core voltage rated (LDO_VDDK 011), then performance mode (101, RM 2.4.3:
 * TA <= 70 C and good cooling only). Flash runs at HCLK/4 throughout; code and data are in RAM.
 *
 * Each step prints a line before it switches, so a hang shows which step it was.
 * Send 'r' to run the sweep again.
 */
#include <ch32h417.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

namespace {

constexpr uint32_t kBaud   = 115200u;
constexpr uint32_t kStepMs = 4000u;
constexpr uint32_t kWords  = 16384u;                       /* 64 KB test buffer */
constexpr uint32_t kCrcLen = 4096u;

volatile uint32_t *const kSysCfgr0 = reinterpret_cast<volatile uint32_t *>(0x5003C000u);   /* RM 2.4.3 */
constexpr uint32_t kVddkRated = 3u;
constexpr uint32_t kVddkPerf  = 5u;

struct Step {
    uint32_t mulBits;      /* RCC_PLLMUL code */
    uint32_t pllKhz;       /* 25 MHz x multiplier */
};
const Step kSteps[] = {
    {RCC_PLLMUL12, 300000u}, {RCC_PLLMUL12_5, 312500u}, {RCC_PLLMUL13, 325000u},
    {RCC_PLLMUL14, 350000u}, {RCC_PLLMUL15, 375000u},   {RCC_PLLMUL16, 400000u},
};
constexpr uint32_t kStepCount = sizeof(kSteps) / sizeof(kSteps[0]);

uint32_t s_buf[kWords];
uint8_t  s_crcBlock[kCrcLen];
uint32_t s_crcRef;
uint32_t s_fpuRef;
volatile uint32_t s_seed = 0x1234567u;   /* volatile: keeps the compiler from folding the FPU series */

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
    char    b[160];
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
    USART_Init(USART7, &u);                                     /* BRR from the current clocks */
    USART_Cmd(USART7, ENABLE);
}

/* SysTick0 free-running on HCLK: elapsed ms from its counter. */
void tickStart()
{
    SysTick0->CTLR = 0u;
    SysTick0->CNT  = 0u;
    SysTick0->CMP  = 0xFFFFFFFFu;
    SysTick0->CTLR = (1u << 0) | (1u << 2);                     /* EN, HCLK */
}
uint32_t ticks() { return SysTick0->CNT; }

void waitMs(uint32_t ms)
{
    const uint32_t per = SystemCoreClock / 1000u, t0 = ticks();
    while ((ticks() - t0) < ms * per) {}
}

void setVddk(uint32_t code)
{
    *kSysCfgr0 = (*kSysCfgr0 & ~(7u << 4)) | (code << 4);
    waitMs(2u);
}

/* PLL from HSE x mul, V5F = PLL, V3F = HCLK = PLL / 2. Runs on HSI while the PLL relocks: WCH's own
 * SystemInit order (switch to HSI, close the SYSPLL gate, then PLL off). */
void setPll(uint32_t mulBits)
{
    FLASH->ACTLR = (FLASH->ACTLR & ~3u) | FLASH_ACTLR_LATENCY_HCLK_DIV4;
    RCC->CFGR0 = (RCC->CFGR0 & ~RCC_SW) | RCC_SW_HSI;
    while ((RCC->CFGR0 & RCC_SWS) != RCC_SWS_HSI) {}
    RCC->PLLCFGR &= ~RCC_SYSPLL_GATE;
    RCC->CTLR &= ~RCC_PLLON;
    while (RCC->CTLR & RCC_PLLRDY) {}
    RCC->PLLCFGR = (RCC->PLLCFGR & ~(RCC_PLLMUL | RCC_PLL_SRC_DIV | RCC_PLLSRC)) | mulBits | RCC_PLL_SRC_DIV1 |
                   RCC_PLLSRC_HSE;
    RCC->CTLR |= RCC_PLLON;
    while ((RCC->CTLR & RCC_PLLRDY) == 0u) {}
    RCC->PLLCFGR &= ~(RCC_SYSPLL_GATE | RCC_SYSPLL_SEL);        /* SYSPLL = PLL */
    RCC->CFGR0 = (RCC->CFGR0 & ~(RCC_HPRE | RCC_FPRE)) | RCC_HPRE_DIV1 | RCC_FPRE_DIV2;
    RCC->PLLCFGR |= RCC_SYSPLL_GATE;
    RCC->CFGR0 = (RCC->CFGR0 & ~RCC_SW) | RCC_SW_PLL;
    while ((RCC->CFGR0 & RCC_SWS) != RCC_SWS_PLL) {}
    SystemAndCoreClockUpdate();
}

__attribute__((noinline)) uint32_t crc32(const uint8_t *p, uint32_t n)
{
    uint32_t c = 0xFFFFFFFFu;
    for (uint32_t i = 0; i < n; i++) {
        c ^= p[i];
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}

__attribute__((noinline)) uint32_t fpuSeries(uint32_t seed)
{
    float x = (float)(seed & 0xFFu) * 0.001f + 1.0f;
    for (uint32_t i = 1; i <= 3000u; i++) x = x * 0.99991f + sqrtf((float)i) / (x + 1.5f);
    uint32_t bits;
    memcpy(&bits, &x, sizeof(bits));
    return bits;
}

void makeCrcBlock()
{
    uint32_t r = 0xC0FFEEu;
    for (uint32_t i = 0; i < kCrcLen; i++) {
        r = r * 1664525u + 1013904223u;
        s_crcBlock[i] = (uint8_t)(r >> 24);
    }
}

/* One pass of every check. Returns the number of errors found. */
uint32_t onePass(uint32_t pass)
{
    uint32_t err = 0;
    const uint32_t k = 0x9E3779B9u * (pass + 1u);
    for (uint32_t i = 0; i < kWords; i++) s_buf[i] = i * k ^ 0xA5A5A5A5u;
    for (uint32_t i = 0; i < kWords; i++) err += (s_buf[i] != (i * k ^ 0xA5A5A5A5u));
    for (uint32_t i = 0; i < kWords; i++) s_buf[i] = ~(i * k);
    for (uint32_t i = 0; i < kWords; i++) err += (s_buf[i] != ~(i * k));
    memcpy(&s_buf[kWords / 2u], &s_buf[0], (kWords / 2u) * 4u);
    err += (memcmp(&s_buf[kWords / 2u], &s_buf[0], (kWords / 2u) * 4u) != 0);

    makeCrcBlock();
    err += (crc32(s_crcBlock, kCrcLen) != s_crcRef);
    err += (fpuSeries(s_seed) != s_fpuRef);
    return err;
}

struct Result {
    uint32_t passes;
    uint32_t errors;
    uint32_t usPerPass;
};

Result runStep()
{
    const uint32_t per = SystemCoreClock / 1000u, t0 = ticks();
    Result   r   = {0u, 0u, 0u};
    uint32_t pass = 0;
    while ((ticks() - t0) < kStepMs * per) {
        r.errors += onePass(pass++);
        r.passes++;
    }
    r.usPerPass = (uint32_t)(((uint64_t)(ticks() - t0) * 1000u / per) / (r.passes ? r.passes : 1u));
    return r;
}

void sweep()
{
    out("\r\nVDDK    PLL MHz  V3F MHz  passes  us/pass  errors\r\n");
    const uint32_t vddk[2] = {kVddkRated, kVddkPerf};
    for (uint32_t v = 0; v < 2u; v++) {
        for (uint32_t s = 0; s < kStepCount; s++) {
            outf("%-7s %7lu.%lu  %7lu.%02lu  ", v ? "perf" : "rated", (unsigned long)(kSteps[s].pllKhz / 1000u),
                 (unsigned long)((kSteps[s].pllKhz % 1000u) / 100u), (unsigned long)(kSteps[s].pllKhz / 2000u),
                 (unsigned long)((kSteps[s].pllKhz % 2000u) / 20u));
            if (vddk[v] == kVddkPerf) setVddk(kVddkPerf);
            setPll(kSteps[s].mulBits);
            uartInit();
            tickStart();
            const Result r = runStep();
            outf("%6lu  %7lu  %6lu %s\r\n", (unsigned long)r.passes, (unsigned long)r.usPerPass,
                 (unsigned long)r.errors, r.errors ? "FAIL" : "ok");
        }
        setPll(RCC_PLLMUL12);                                     /* back to 300 / 150 before the voltage drops */
        setVddk(kVddkRated);
        uartInit();
        tickStart();
    }
    out("sweep done. V3F back at 150 MHz, rated voltage. Send r to run again.\r\n");
}

}  // namespace

int main(void)
{
    SystemInit();                     /* HSE + PLL, the SDK preset: V3F 100 MHz */
    SystemAndCoreClockUpdate();
    pinsAndVio();
    uartInit();
    tickStart();

    makeCrcBlock();
    s_crcRef = crc32(s_crcBlock, kCrcLen);
    s_fpuRef = fpuSeries(s_seed);

    outf("\r\n===== PowerAnalyzer clock stability test (V3F only) =====\r\n");
    outf("reference at V3F %lu MHz: crc %08lX  fpu %08lX  SYS_CFGR0 %08lX\r\n",
         (unsigned long)(SystemCoreClock / 1000000u), (unsigned long)s_crcRef, (unsigned long)s_fpuRef,
         (unsigned long)*kSysCfgr0);
    sweep();

    for (;;) {
        if (USART_GetFlagStatus(USART7, USART_FLAG_RXNE) != RESET && (USART_ReceiveData(USART7) & 0xFFu) == 'r') sweep();
    }
}
