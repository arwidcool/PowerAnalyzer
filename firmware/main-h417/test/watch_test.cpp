// Host test for board/WatchLogic.h (when the watchdog acts), the hardware watchdog's time, and include/reset_rule.h.
#include <stdio.h>
#include <initializer_list>
#include "board/WatchLogic.h"
#include "reset_rule.h"
using namespace WatchLogic;
static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL line %d: %s ", __LINE__, #c); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

// The board in 0.1 ms steps: main loop, tick interrupt, LDO, IWDG on an LSI of lsiKhz.
struct Rig {
    Logic  l{};
    double lsi;             // kHz
    double dog = CFG_WDG_RELOAD, t = 0, offAt = -1, resetAt = -1;
    bool   ldo = true, irq = true, loop = true, power = true, feed = true;
    double pass = 1.0, next = 0;
    What   taken = None, seen = None;
    int    tick = 0;
    explicit Rig(double khz) : lsi(khz) {}
    void run(double ms)
    {
        for (int n = (int)(ms * 10 + .5); n-- > 0 && resetAt < 0;) {
            t += .1;
            dog -= lsi / 4 * .1;
            if (dog <= 0) { resetAt = t; ldo = false; if (offAt < 0) offAt = t; return; }
            if (++tick % 10 == 0 && irq) {
                const What w = l.tick(ldo);
                if (w != None) { seen = w; if (ldo) { ldo = false; offAt = t; } }
            }
            if (loop && t >= next) {
                next = t + pass;
                if (const What w = l.take()) { taken = w; ldo = false; }
                if (power && ldo) l.powerOk();
                if (l.passEnd() && feed) dog = CFG_WDG_RELOAD;
            }
        }
    }
};

int main()
{
    static_assert(CFG_WDG_IWDG_MIN_MS == 35 && CFG_WDG_IWDG_MAX_MS == 84, "DS Table 3-14");
    for (double lsi : {25., 40., 60.}) {
        const double lo = CFG_WDG_RELOAD * 4 / lsi;
        for (double pass : {.1, 1., 4.4, 14., 23.}) {   // healthy, also with the longest passes ever kept
            Rig r(lsi); r.pass = pass; r.run(20000);
            CHECK(r.offAt < 0 && r.resetAt < 0 && r.seen == None, "lsi %.0f pass %.1f off %.1f reset %.1f", lsi, pass, r.offAt, r.resetAt);
            CHECK(r.l.loopPeak <= pass + 2 && r.l.powerPeak <= pass + 2, "peaks %u %u", r.l.loopPeak, r.l.powerPeak);
        }
        {   // held loop, interrupts on: the interrupt first, then the reset
            Rig r(lsi); r.run(500); const double t0 = r.t; r.loop = false; r.run(200);
            printf("lsi %.0f kHz: loop held, off after %.1f ms, reset after %.1f ms\n", lsi, r.offAt - t0, r.resetAt - t0);
            CHECK(r.seen == Loop && r.offAt - t0 <= CFG_WDG_STALE_MS + 1 && r.resetAt > r.offAt && r.resetAt - t0 <= lo + .2, "%.1f %.1f", r.offAt - t0, r.resetAt - t0);
        }
        {   // held loop, interrupts off: only the reset
            Rig r(lsi); r.run(500); const double t0 = r.t; r.loop = r.irq = false; r.run(200);
            CHECK(r.seen == None && r.offAt == r.resetAt && r.resetAt - t0 >= lo - 1.2 && r.resetAt - t0 <= lo + .2, "%.1f", r.resetAt - t0);
        }
        {   // tick interrupt dead, loop alive: starves the watchdog
            Rig r(lsi); r.run(500); const double t0 = r.t; r.irq = false; r.run(200);
            CHECK(r.resetAt > 0 && r.resetAt - t0 <= lo + 1.2, "%.1f", r.resetAt - t0);
        }
        {   // no feed: 'wdt kick'
            Rig r(lsi); r.run(500); const double t0 = r.t; r.feed = false; r.run(200);
            CHECK(r.seen == None && r.resetAt > 0 && r.resetAt - t0 <= lo + .2, "%.1f", r.resetAt - t0);
        }
        {   // readings stop, loop alive: off, taken once by the loop, no reset; on again works and trips again
            Rig r(lsi); r.run(500); double t0 = r.t; r.power = false; r.run(1000);
            CHECK(r.seen == Power && r.taken == Power && r.resetAt < 0 && r.offAt - t0 <= CFG_WDG_STALE_MS + 1, "%.1f %.1f", r.offAt - t0, r.resetAt);
            r.power = true; r.taken = r.seen = None; r.offAt = -1; r.l.powerOk(); r.ldo = true; r.run(1000);
            CHECK(r.seen == None && r.offAt < 0, "second start");
            t0 = r.t; r.power = false; r.run(100);
            CHECK(r.taken == Power && r.offAt - t0 <= CFG_WDG_STALE_MS + 1, "second trip %.1f", r.offAt - t0);
        }
        {   // LDO off: no readings are fine, for ever. A held loop is noted, nothing to switch off
            Rig r(lsi); r.ldo = false; r.power = false; r.run(5000);
            CHECK(r.seen == None && r.resetAt < 0, "LDO off");
            r.loop = false; r.run(200);
            CHECK(r.seen == Loop && r.l.fired == None && r.resetAt > 0, "LDO off, held");
        }
        {   // one pass of 32 ms, then on: output off, told, no reset
            Rig r(lsi); r.run(500); r.loop = false; r.run(32); r.loop = true; r.run(500);
            CHECK(r.taken == Loop && r.offAt > 0 && r.resetAt < 0, "32 ms pass: %u %.1f", r.taken, r.resetAt);
        }
    }
    {   // a trip nobody takes starves the watchdog
        Logic l{}; for (int i = 0; i < 40; i++) l.tick(true);
        CHECK(l.fired == Loop && !l.passEnd() && !l.passEnd(), "not taken");
        CHECK(l.take() == Loop && l.take() == None && l.passEnd() && !l.passEnd(), "taken once, one feed a tick");
        for (int i = 0; i < 70000; i++) l.tick(false);
        CHECK(l.loopMs == 0xFFFF, "no wrap");
    }
    using namespace ResetRule;
    for (uint32_t k = 0; k < 64; k++) {   // every flag combination
        const uint32_t f = k << 26;
        const Cause    c = cause(f);
        CHECK((c == PowerOn) == ((f & kPor) != 0), "%02x", k);
        CHECK((c == ResetRule::Watchdog) == (!(f & (kPor | kLockUp)) && (f & (kIwdg | kWwdg)) != 0), "%02x", k);
        CHECK((c == Unknown) == (k == 0), "%02x", k);
    }
    CHECK(cause(kIwdg | kPin) == ResetRule::Watchdog && cause(kSoft | kPin) == Software && cause(kPor | kIwdg | kPin) == PowerOn, "rule");
    printf(fails ? "watch_test: %d FAIL\n" : "watch_test: PASS\n", fails);
    return fails ? 1 : 0;
}
