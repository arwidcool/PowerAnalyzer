/* lowlift_test.cpp - host test of board/LowLift.h: the wave on top of the set voltage. Ends on 0, no jump in it, inside the DAC. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "board/LowLift.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main()
{
    const double kMv = 1000. / (65536. * .159824 / 2.5);   /* mV at OUT+ a code */
    double top = 0., low = 0., step = 0., end = 0., row = 0.; int none = 0, runs = 0;
    for (uint32_t v = 0; v <= 65535u; v += 97u) {
        for (uint32_t ua = 0; ua <= 700u; ua += 7u) {
            LowLift l;
            if (!l.start(v, ua)) { none++; CHECK(l.next() == 0 && !l.on(), "refused, but it runs"); CHECK(ua < CFG_LIFT_MIN_UA || ua > CFG_LIFT_MAX_UA || v > 62600u, "refused at %u, %u uA", v, ua); continue; }
            runs++;
            int32_t was = 0; uint32_t n = 0;
            while (l.on() && n < 1000u) {
                const int32_t x = l.next(); n++;
                CHECK((int32_t)v + x <= 65535, "over the DAC: %u + %d", v, x);
                top = fmax(top, x * kMv); low = fmin(low, x * kMv); step = fmax(step, (fabs((x - was) * kMv) - 8.) / (ua * 1e-3));   /* 8 mV: the fixed part's own */ if (n == kLiftN) end = fmax(end, fabs(x * kMv) / (ua * 1e-3)); was = x;
            }
            CHECK(n == kLiftN + 1u && was == 0 && l.next() == 0, "%u values, the last %d", n, was);
        }
    }
    for (uint32_t r = 0; r + 1u < kLiftRows; r++) {   /* no step from one row to the next */
        LowLift a, b; a.start(kLiftAt[r + 1u] - 1u, 400u); b.start(kLiftAt[r + 1u], 400u);
        while (a.on() && b.on()) row = fmax(row, abs(a.next() - b.next()));
    }
    CHECK(row <= 8., "%g codes between two rows", row); CHECK(step < 260., "a step of %.0f mV per mA", step);
    LowLift s; s.start(17000u, 300u); s.next(); s.next(); s.stop(); CHECK(!s.on() && s.next() == 0, "stopped, but not over");
    printf("  %d waves, %d refused: %.0f to %.0f mV, steps up to %.0f mV per mA, the last value %.1f mV per mA, %g codes from row to row\n", runs, none, low, top, step, end, row);
    printf(fails ? "LOWLIFT FAIL: %d\n" : "LOWLIFT PASS\n", fails);
    return fails != 0;
}
