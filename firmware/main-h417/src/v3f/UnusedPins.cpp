/*
 * UnusedPins.cpp - the SDK's GPIO_IPD_Unused(), which SystemInit() calls, without its pin lists: they are for the smaller
 * packages. The board's CH32H417QEU6 (id 0x417005xD) has all its pins out and none of the lists is for it, so nothing in
 * them ever ran here. The rest is as in the SDK. Linked in its place: -Wl,--wrap (tools/extra_flags.py).
 */
#include "ch32h417.h"
#include "pa_cold.h"

extern "C" PA_COLD void __wrap_GPIO_IPD_Unused(void)
{
    RCC_HB2PeriphClockCmd(RCC_HB2Periph_GPIOA | RCC_HB2Periph_GPIOB | RCC_HB2Periph_GPIOC | RCC_HB2Periph_GPIOD | RCC_HB2Periph_GPIOE |
                              RCC_HB2Periph_GPIOF, ENABLE);
    (void)FLASH_BOOT_GetMode();
    if ((*(volatile const uint32_t *)0x1FFFF704 & 0xF0u) == 0u) {   /* the first silicon */
        RCC_HB1PeriphClockCmd(RCC_HB1Periph_SWPMI, ENABLE);
        SWPMI->OR |= 0x1;
        RCC_HB1PeriphClockCmd(RCC_HB1Periph_SWPMI, DISABLE);
    }
}
