/*
 * movewait_test.cpp - when a move that starts in LOW takes MID, and the way down before a rise (board/MoveWait.h).
 */
#include <initializer_list>
#include <stdio.h>

#include "../src/board/MoveWait.h"

static int g_bad;
static void check(bool ok, const char *what)
{
    printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
    g_bad += !ok;
}

/* LOW's current with the setpoint going down at r mV/ms, uA after ms: from the circuit simulation, 21 and 86 mV/ms */
static double drop(double mvPerMs, double ms) { return mvPerMs * ms * ms * 1.34; }

int main()
{
    using Go = MoveWait::Go;
    auto code = [](double ua) { return (uint16_t)((50080.0 + ua * 4000.0) * 65536.0 / 2.5e6); };
    const uint16_t lim = code(CFG_MOVE_LOW_NA / 1000.0);
    MoveWait m;
    check(m.sample(1, 1, lim, true) == Go::Stay, "off: nothing");
    m.start(false);
    check(m.sample(0, code(5), lim, true) == Go::Stay && m.sample(code(5), 0, lim, true) == Go::Stay, "a sample not there yet decides nothing");
    check(m.sample(code(100), code(5), lim, true) == Go::Stay, "one sample alone decides nothing");
    check(m.sample(code(5), code(5), lim, true) == Go::Mid, "LOW already near zero: MID at the first two samples");
    check(m.sample(code(100), code(100), lim, false) == Go::Over, "a fall that ended with LOW still carrying it: over");
    m.start(true);
    check(m.sample(code(100), code(100), lim, false) == Go::Stay, "a rise waits for the way down, not for the ramp");

    for (double load : {60.0, 117.0, 300.0, 480.0}) {
        /* fall, 21 mV/ms */
        m.start(false);
        double t = 0;
        while (m.sample(code(load - drop(21, t)), code(load - drop(21, t)), lim, true) == Go::Stay && t < 10) { t += 0.005; }
        /* rise: the way down in ticks of 0.1 ms */
        Dip      d;
        uint16_t want = 20000, low = 20000;
        d.start(want);
        MoveWait u;
        u.start(true);
        int    ticks = 0;
        bool   waits = true;
        while (d.step(want, waits)) {
            ticks++;
            low = want < low ? want : low;
            const double i = load - drop(86, ticks * 0.1);
            waits = u.sample(code(i), code(i), lim, true) == Go::Stay;
        }
        char s[160];
        snprintf(s, sizeof(s), "%3.0f uA in LOW: fall takes MID after %.2f ms, rise after %.1f ms, setpoint down %d codes and back", load, t, ticks * 0.1, 20000 - low);
        check(t < 5.0 && ticks <= (int)CFG_DIP_TICKS_MAX && want == 20000 && !d.on, s);
    }
    Dip d;
    uint16_t want = 30000;
    d.start(want);
    int n = 0;
    while (d.step(want, true)) { n++; }
    check(n == (int)CFG_DIP_TICKS_MAX && want == 30000 && !d.on, "no samples at all: the rise goes on after the longest wait");
    want = 20;
    d.start(want);
    (void)d.step(want, true);
    check(want == 1u, "never to 0: that means off");
    check(!d.step(want, false) && want == 20u, "back to where it was");
    printf(g_bad ? "FAIL %d\n" : "movewait_test PASS\n", g_bad);
    return g_bad != 0;
}
