#if defined(CH32H417) && defined(Core_V5F)

#include "board/FlashTry.h"

#include <string.h>

#include "pa_cold.h"
#include "system/Arduino_h417.h"
#include "system/Debug.h"
#include "system/Hal.h"

extern "C" uint32_t pa_cache_readback;
extern "C" void     pa_cache_set(uint32_t on);

namespace {

constexpr uint32_t kEh = 1u << 7, kEhOn = 1u << 6, kLock = 1u << 7, kExit = 1u << 22;

/* In RAM and interrupts off: nothing reads the flash from this core while the mode changes. */
PA_HOT __attribute__((noinline)) void enhanced(bool on)
{
    const uint32_t s = Hal::irqDisable();
    if (FLASH->CTLR & kLock) {
        FLASH->KEYR = 0x45670123u;
        FLASH->KEYR = 0xCDEF89ABu;
    }
    if (on) {
        FLASH->ACTLR |= kEh;
    } else {
        FLASH->ACTLR &= ~kEh;
        FLASH->CTLR |= kExit;
    }
    FLASH->CTLR |= kLock;
    Hal::irqRestore(s);
}

PA_COLD_DATA const uint16_t kTab[256] = {1u, 5u, 9u, 13u};   /* its place counts, not its values */

PA_COLD uint32_t walkB(uint32_t x) { return (x & 1u) != 0u ? x * 5u + 1u : x >> 1; }

/* Code from flash: about 20 instructions a round, with a call and a branch */
PA_COLD uint32_t walkCode(uint32_t n)
{
    uint32_t x = n;
    for (uint32_t i = 0u; i < n; i++) {
        x = walkB(x) ^ i;
        x = x == 0u ? 77u : x;
    }
    return x;
}

/* Tables from flash, read by code in RAM, never the next word */
PA_HOT __attribute__((noinline)) uint32_t walkData(uint32_t n)
{
    const volatile uint16_t *const t = kTab;
    uint32_t x = 0u;
    for (uint32_t i = 0u; i < n; i++) {
        x += t[(i * 37u) & 255u];
    }
    return x;
}

PA_COLD void show()
{
    uint32_t       lo[2] = {~0u, ~0u}, all[2] = {0u, 0u};
    uint32_t       sum = 0u;
    constexpr uint32_t kRounds = 20u, kRuns = 8u;
    for (uint32_t r = 0u; r < kRuns; r++) {
        for (uint32_t k = 0u; k < 2u; k++) {
            const uint32_t t0 = micros();
            sum += k == 0u ? walkCode(kRounds) : walkData(kRounds);
            const uint32_t us = micros() - t0;
            lo[k] = us < lo[k] ? us : lo[k];
            all[k] += us;
        }
    }
    const uint32_t a = FLASH->ACTLR;
    Debug::printf("  enhanced read %s (ACTLR %08lX), cache register %08lX\r\n", (a & kEhOn) != 0u ? "on" : (a & kEh) != 0u ? "asked, not on" : "off",
                  (unsigned long)a, (unsigned long)pa_cache_readback);
    Debug::printf("  %lu rounds of code %lu us (mean %lu), %lu table reads %lu us (mean %lu), sum %lu\r\n", (unsigned long)kRounds, (unsigned long)lo[0],
                  (unsigned long)(all[0] / kRuns), (unsigned long)kRounds, (unsigned long)lo[1], (unsigned long)(all[1] / kRuns), (unsigned long)sum);
}

PA_COLD void cmdFlash(uint8_t argc, char **argv)
{
    if (argc >= 3 && strcmp(argv[1], "eh") == 0) {
        enhanced(argv[2][0] != '0');
    } else if (argc >= 3 && strcmp(argv[1], "cache") == 0) {
        pa_cache_set(argv[2][0] != '0' ? 1u : 0u);
    } else if (argc >= 2) {
        Debug::print("  flash | flash eh <0|1> | flash cache <0|1>\r\n");
        return;
    }
    show();
}

}  // namespace

PA_COLD_DATA const Console::Cmd FlashTry::cmds[] = {
    {"flash", "flash [eh|cache <0|1>]: speed of code in flash, bench trial", cmdFlash},
};
const uint8_t FlashTry::kCmdCount = (uint8_t)(sizeof(FlashTry::cmds) / sizeof(FlashTry::cmds[0]));

#endif
