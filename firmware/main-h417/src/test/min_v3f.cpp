/*
 * min_v3f.cpp - first-contact test for the main board. V3F only, nothing else runs.
 *
 * What it does, in order:
 *   1. No SystemInit(): the clock the boot ROM leaves (70 MHz on the first board). A dead crystal cannot stop it.
 *   2. MOS_CTR1 (PA12) and MOS_CTR2 (PA10) driven low: they have no pull resistor.
 *   3. VIO18 LDO off (VIO18 is tied to +3.3V on the board), as in the main firmware.
 *   4. UART7 on H1: TX pin 5 (PB6), RX pin 7 (PB5), 115200 8N1.
 *   5. Prints reset cause, UID, clock, VIO18 register, a crystal test, then every GPIO with its net,
 *      mode, level and expected level (include/board_pinmap.h, generated from the netlist).
 *   6. A heartbeat line every second. Send 'p' to print the pin table again.
 *
 * Every other pin is left at its reset state. V5F is never woken.
 */
#include <ch32h417.h>
#include <debug.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "board_pinmap.h"

namespace {

constexpr uint32_t kBaud = 115200u;

GPIO_TypeDef *const kPort[6] = {GPIOA, GPIOB, GPIOC, GPIOD, GPIOE, GPIOF};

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

void gpioClocks()
{
    RCC_HB2PeriphClockCmd(RCC_HB2Periph_GPIOA | RCC_HB2Periph_GPIOB | RCC_HB2Periph_GPIOC | RCC_HB2Periph_GPIOD |
                              RCC_HB2Periph_GPIOE | RCC_HB2Periph_GPIOF | RCC_HB2Periph_AFIO,
                          ENABLE);
}

void holdUnpulledLow()
{
    GPIO_ResetBits(GPIOA, GPIO_Pin_10 | GPIO_Pin_12);   /* output register low first: no high glitch */
    GPIO_InitTypeDef g = {};
    g.GPIO_Pin   = GPIO_Pin_10 | GPIO_Pin_12;
    g.GPIO_Mode  = GPIO_Mode_Out_PP;
    g.GPIO_Speed = GPIO_Speed_Low;
    GPIO_Init(GPIOA, &g);
    GPIO_ResetBits(GPIOA, GPIO_Pin_10 | GPIO_Pin_12);
}

uint32_t vioOff()
{
    RCC_HB1PeriphClockCmd(RCC_HB1Periph_PWR, ENABLE);
    const uint32_t before = PWR->CTLR;
    PWR->CTLR = (before & ~(uint32_t)(PWR_CTLR_VIO_SWCR | PWR_CTLR_VSEL_VIO18)) | PWR_CTLR_VIO_SWCR |
                PWR_CTLR_VSEL_VIO18_MODE7;
    return before;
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
    g.GPIO_Mode = GPIO_Mode_IN_FLOATING;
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

const char *resetCause(uint32_t f)
{
    if (f & RCC_LOCKUPRSTF) return "LOCK-UP";
    if (f & RCC_WWDGRSTF) return "WINDOW WATCHDOG";
    if (f & RCC_IWDGRSTF) return "WATCHDOG";
    if (f & RCC_SFTRSTF) return "SOFTWARE";
    if (f & RCC_PINRSTF) return "PIN (reset or debugger)";
    if (f & RCC_PORRSTF) return "POWER-ON";
    return "UNKNOWN";
}

/* Crystal test: HSE on, wait, report, HSE off again. The clock stays on the internal oscillator. */
void hseTest()
{
    RCC->CTLR |= RCC_HSEON;
    uint32_t t = 0;
    while ((RCC->CTLR & RCC_HSERDY) == 0u && t < 100u) {
        Delay_Ms(1);
        t++;
    }
    const bool ok = (RCC->CTLR & RCC_HSERDY) != 0u;
    RCC->CTLR &= ~RCC_HSEON;
    if (ok) outf("HSE    25 MHz crystal [X1] starts in %lu ms       OK\r\n", (unsigned long)t);
    else    out("HSE    25 MHz crystal [X1] did not start in 100 ms  FAIL\r\n");
}

/* One letter per pin: i input, u pull-up, d pull-down, a analog, O output, o open drain, F peripheral. */
char modeChar(GPIO_TypeDef *p, uint8_t bit)
{
    const uint32_t cfg = (bit < 8u) ? p->CFGLR : p->CFGHR;
    const uint32_t nib = (cfg >> ((bit & 7u) * 4u)) & 0xFu;
    if ((nib & 3u) != 0u) {
        if (nib & 8u) return 'F';
        return (nib & 4u) ? 'o' : 'O';
    }
    switch (nib >> 2) {
        case 0u:  return 'a';
        case 1u:  return 'i';
        default:  return (p->OUTDR & (1u << bit)) ? 'u' : 'd';
    }
}

void pinTable()
{
    out("\r\nPINS  mode: i input  u pull-up  d pull-down  a analog  O output  o open drain  F peripheral\r\n");
    out("      level read at the pin. want: H or L from DATA/pin_expect.json, - = no expectation\r\n\r\n");
    out("PIN   QFN  NET                  MODE LVL WANT\r\n");
    uint8_t ok = 0, bad = 0;
    for (uint8_t i = 0; i < kPinMapCount; i++) {
        const PinMapRow &r = kPinMap[i];
        GPIO_TypeDef    *p = kPort[r.port];
        const char       m = modeChar(p, r.bit);
        const char       l = (p->INDR & (1u << r.bit)) ? '1' : '0';
        const char      *v = "";
        if (r.expect != '-') {
            const bool match = (r.expect == 'H') == (l == '1');
            v = match ? "OK" : "CHECK";
            match ? ok++ : bad++;
        }
        outf("P%c%-2u  %3u  %-20s %c    %c   %c    %-5s %s\r\n", 'A' + r.port, r.bit, r.qfn,
             r.net[0] ? r.net : "(no net)", m, l, r.expect, v, r.why);
    }
    outf("\r\nSUMMARY  %u as expected, %u to check  (%s)\r\n\r\n", ok, bad, bad ? "see CHECK lines" : "all OK");
}

}  // namespace

int main(void)
{
    /* No SystemInit(): the clock the boot ROM leaves. A dead crystal cannot stop it. */
    SystemAndCoreClockUpdate();
    Delay_Init();
    gpioClocks();
    holdUnpulledLow();
    const uint32_t pwrBefore = vioOff();
    uartInit();

    const uint32_t rst = RCC->RSTSCKR;
    RCC->RSTSCKR |= RCC_RMVF;

    RCC_ClocksTypeDef c;
    RCC_GetClocksFreq(&c);
    const volatile uint32_t *uid = reinterpret_cast<const volatile uint32_t *>(0x1FFFF7E8u);

    out("\r\n\r\n==== PowerAnalyzer main board - minimal test (V3F only) ====\r\n");
    outf("RESET  %s  (RSTSCKR %08lX)\r\n", resetCause(rst), (unsigned long)rst);
    outf("UID    %08lX-%08lX-%08lX\r\n", (unsigned long)uid[0], (unsigned long)uid[1], (unsigned long)uid[2]);
    outf("CLOCK  as left by the boot ROM, no SystemInit  SYS %lu Hz  HCLK %lu Hz  core %lu Hz\r\n", (unsigned long)c.SYSCLK_Frequency,
         (unsigned long)c.HCLK_Frequency, (unsigned long)SystemCoreClock);
    outf("UART   USART7 PB6/PB5 %lu baud  BRR %lu\r\n", (unsigned long)kBaud, (unsigned long)USART7->BRR);
    const uint32_t pwr = PWR->CTLR;
    outf("VIO18  PWR_CTLR %08lX -> %08lX  sw %lu vsel %lu  %s\r\n", (unsigned long)pwrBefore, (unsigned long)pwr,
         (unsigned long)((pwr >> 9) & 1u), (unsigned long)((pwr >> 10) & 7u),
         ((pwr & (PWR_CTLR_VIO_SWCR | PWR_CTLR_VSEL_VIO18)) == (PWR_CTLR_VIO_SWCR | PWR_CTLR_VSEL_VIO18_MODE7))
             ? "LDO off  OK"
             : "FAIL");
    hseTest();
    pinTable();

    uint32_t s = 0;
    for (;;) {
        for (uint32_t i = 0; i < 100u; i++) {
            Delay_Ms(10);
            if (USART_GetFlagStatus(USART7, USART_FLAG_RXNE) != RESET) {
                const char ch = (char)USART_ReceiveData(USART7);
                if (ch == 'p' || ch == 'P') pinTable();
                else outf("got '%c' - send p for the pin table\r\n", ch >= ' ' && ch < 127 ? ch : '?');
            }
        }
        s++;
        outf("alive %lu s  MOS_CTR1 %c MOS_CTR2 %c\r\n", (unsigned long)s, (GPIOA->INDR & (1u << 12)) ? '1' : '0',
             (GPIOA->INDR & (1u << 10)) ? '1' : '0');
    }
}
