/* fan_test.cpp - the real board/Fan.cpp on pretend tach edges: the speed is there for as long as the fan turns. */
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include "ch32v20x.h"
static TIM_TypeDef r_t4;
#define TIM4 (&r_t4)
#define TIM_CC2E ((uint16_t)0x0010)
#define RCC_APB2Periph_AFIO 0
enum { EXTI9_5_IRQn = 99 };
#include "board/Fan.cpp"

GPIO_TypeDef r_ga, r_gb; DMA_TypeDef r_dma; DMA_Channel_TypeDef r_ch[9]; TIM_TypeDef r_t1; USART_TypeDef r_u1;
AFIO_TypeDef r_af; EXTI_TypeDef r_ex; BKP_TypeDef r_bk;
void SimIntfcr::operator=(uint32_t) {}
void SimSwev::operator=(int) {}
static uint32_t g_us = 1000u;
uint32_t millis() { return g_us / 1000u; }
uint32_t micros() { return g_us; }
void pinAlternate(uint8_t, bool) {}
bool Power::on() { return true; }
bool Sense::running() { return true; }
static uint32_t g_ntc = 30000u;
uint32_t Sense::ntcQ16() { return g_ntc; }
void Backlight::timerStart() { r_t4.ATRLR = 3999u; }
static char g_said[256];
namespace Debug { void printf(const char *f, ...) { va_list a; va_start(a, f); vsnprintf(g_said, sizeof g_said, f, a); va_end(a); } }
namespace Fmt { int format(char *, size_t, const char *, ...) { return 0; } }

static int g_fail;
static void check(bool ok, const char *what, uint32_t v) { printf("  %s %s: %u\n", ok ? "PASS" : "FAIL", what, v); g_fail += ok ? 0 : 1; }

int main()
{
    Fan::begin();
    Fan::mode(50u);
    Fan::task();
    uint32_t none = 0u, wrong = 0u;
    for (uint32_t i = 0u; i < 2000u; i++) {   /* 3000 rpm, 4 edges a turn: one every 5 ms */
        g_us += 5000u;
        EXTI9_5_IRQHandler();
        Fan::task();
        if (i >= 8u) {
            none += Fan::rpm() == 0u ? 1u : 0u;
            wrong += Fan::rpm() != 3000u ? 1u : 0u;
        }
    }
    check(none == 0u, "looks at a turning fan that say 0 rpm", none);
    check(wrong == 0u, "looks that do not say 3000 rpm", wrong);
    g_us += 600000u;
    check(Fan::rpm() == 0u, "no edge for 0.6 s", Fan::rpm());
    g_us += 1000000u;
    Fan::task();
    check(Fan::stalled(), "and for 1.6 s: stalled", Fan::stalled());
    uint32_t sign = 0u;   /* the console line, every temperature the table has */
    for (g_ntc = 1024u; g_ntc < 63u * 1024u; g_ntc++) {
        int16_t t;
        char    want[24];
        if (!Fan::tempC10(t)) continue;
        snprintf(want, sizeof want, "NTC %s%d.%d C", t < 0 ? "-" : "", abs(t) / 10, abs(t) % 10);
        cmdFan(1u, nullptr);
        sign += strstr(g_said, want) == nullptr ? 1u : 0u;
    }
    check(sign == 0u, "temperatures the console says wrong", sign);
    printf(g_fail ? "FAN FAIL %d\n" : "FAN PASS\n", g_fail);
    return g_fail ? 1 : 0;
}
