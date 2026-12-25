/* pinset_test - shared/PinSet.h = the SDK's GPIO_Init() and GPIO_PinAFConfig(), every pin, mode, speed and function,
 * from random register contents. The two SDK functions below are WCH's code for one pin (ch32h417_gpio.c). */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "shared/PinSet.h"

struct Port { uint32_t CFGLR, CFGHR, INDR, OUTDR, BSHR, BCR, LCKR, SPEED; };
struct Afio { uint32_t PCFR1, GPIOA_AFLR, r[11]; };

static void sdkInit(Port *p, uint16_t pins, uint32_t mode, uint32_t speed)
{
    uint32_t cur = mode & 0x0Fu, tmp, pos, mask;
    if (mode & 0x10u) {
        cur |= 1u;
        tmp = p->SPEED;
        for (uint32_t i = 0; i < 16u; i++) {
            if (pins & (1u << i)) { pos = i << 1; mask = 3u << pos; tmp &= ~mask; tmp |= speed << pos; }
        }
        p->SPEED = tmp;
    }
    for (uint32_t half = 0; half < 2u; half++) {
        const uint32_t base = half * 8u;
        if (((pins >> base) & 0xFFu) == 0u) continue;
        uint32_t &reg = half ? p->CFGHR : p->CFGLR;
        tmp = reg;
        for (uint32_t i = 0; i < 8u; i++) {
            if (pins & (1u << (i + base))) {
                pos = i << 2; mask = 15u << pos; tmp &= ~mask; tmp |= cur << pos;
                if (mode == 0x28u) p->BCR = 1u << (i + base);
                if (mode == 0x48u) p->BSHR = 1u << (i + base);
            }
        }
        reg = tmp;
    }
}

static uint32_t rnd() { static uint32_t s = 1u; s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }

int main()
{
    static const uint32_t kMode[8] = {0x0, 0x04, 0x28, 0x48, 0x14, 0x10, 0x1C, 0x18};
    uint32_t n = 0, bad = 0;
    for (uint32_t round = 0; round < 50u; round++)
        for (uint32_t bit = 0; bit < 16u; bit++)
            for (uint32_t m : kMode)
                for (uint32_t sp = 0; sp < 4u; sp++) {
                    Port a, b;
                    for (uint32_t *w = (uint32_t *)&a; w < (uint32_t *)(&a + 1); w++) *w = rnd();
                    b = a;
                    sdkInit(&a, (uint16_t)(1u << bit), m, sp);
                    PinSet::mode(b, bit, m, sp);
                    n++; bad += memcmp(&a, &b, sizeof(a)) != 0;
                }
    for (uint32_t port = 0; port < 6u; port++)
        for (uint32_t bit = 0; bit < 16u; bit++)
            for (uint32_t af = 0; af < 16u; af++) {
                Afio a, b;
                for (uint32_t *w = (uint32_t *)&a; w < (uint32_t *)(&a + 1); w++) *w = rnd();
                b = a;
                uint32_t &r = ((uint32_t *)&a)[1u + port * 2u + (bit >= 8u ? 1u : 0u)];
                r &= ~(0xFu << ((bit & 7u) << 2)); r |= af << ((bit & 7u) << 2);
                PinSet::alternate(b, port, bit, af);
                n++; bad += memcmp(&a, &b, sizeof(a)) != 0;
            }
    printf("pinset_test: %s, %u cases, %u wrong\n", bad ? "FAIL" : "PASS", n, bad);
    return bad ? 1 : 0;
}
