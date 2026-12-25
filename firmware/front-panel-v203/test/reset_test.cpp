/* reset_test.cpp - include/reset_rule.h: every combination of the six reset flags, with other bits of the register
 * set too. The expected cause is worked out here on its own, flag by flag. */
#include <cstdio>
#include <initializer_list>

#include "reset_rule.h"

int main()
{
    using namespace ResetRule;
    int fail = 0, differ = 0;
    for (uint32_t c = 0u; c < 64u; c++) {
        const bool pin = c & 1u, por = c & 2u, soft = c & 4u, iwdg = c & 8u, wwdg = c & 16u, lpwr = c & 32u;
        Cause      want = Unknown;
        if (pin) want = Pin;
        if (soft) want = Software;
        if (iwdg || wwdg) want = Watchdog;
        if (lpwr) want = LowPower;
        if (por) want = PowerOn;
        const bool on = !por && !lpwr && (soft || iwdg || wwdg);
        for (const uint32_t other : {0u, 3u, 0x03FFFFFFu}) {   /* LSION, LSIRDY, reserved bits */
            const uint32_t f = c << 26 | other;
            if (cause(f) != want || keepsPower(f) != on) {
                fail++;
                printf("FAIL flags %08x: cause %d, want %d, keep %d, want %d\n", (unsigned)f, cause(f), want, keepsPower(f), on);
            }
        }
        /* the rule before 12-24 (loader): how many combinations came on after a power cut */
        const bool old = !lpwr && ((wwdg || iwdg) || (!por && soft));
        differ += old != on;
        if (old != on && !(por && !lpwr && (iwdg || wwdg))) {
            fail++;
            printf("FAIL combination %u changed, but it is no power cut with a watchdog flag\n", (unsigned)c);
        }
    }
    if (differ != 12) {
        fail++;
        printf("FAIL %d combinations changed, 12 expected\n", differ);
    }
    printf(fail ? "reset_test: %d FAILED\n" : "reset_test: ok, 64 combinations, 12 changed\n", fail);
    return fail != 0;
}
