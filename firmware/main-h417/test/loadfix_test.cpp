/* loadfix_test.cpp - host test of board/LoadFix.h against the measured points (26.541) */
#include <math.h>
#include <stdio.h>
#include "board/LoadFix.h"

int main()
{
    static const double v[] = CFG_LOADFIX_TEST_V, a[] = {.25, .5, 1., 1.5}, e[][4] = CFG_LOADFIX_TEST_MV;
    int fails = 0; double worst = 0, before = 0;
    for (unsigned k = 0; k < sizeof(v) / sizeof(v[0]); k++) for (unsigned i = 0; i < 4; i++) {
        if (e[k][i] > 900) continue;   /* not measured */
        const double left = e[k][i] + LoadFix::uv((uint32_t)lround(v[k] * 1e6), (uint32_t)lround(a[i] * 1e3)) / 1e3;
        worst = fmax(worst, fabs(left)); before = fmax(before, fabs(e[k][i]));
        if (fabs(left) > .5) { fails++; printf("FAIL %.3f V %.2f A: %.2f mV left\n", v[k], a[i], left); }
    }
    const int32_t top = LoadFix::uv(16000000u, 0xFFFFFFFFu), none = LoadFix::uv(0u, 0u);
    if (top < -40000 || top > 40000 || none < -1000 || none > 1000) { fails++; printf("FAIL ends %d %d\n", (int)top, (int)none); }
    printf("loadfix: worst %.2f mV, %.2f without it, %s\n", worst, before, fails ? "FAILED" : "all pass");
    return fails != 0;
}
