/* volttrim_test: the fast ADC's drift learned from the slow ADC (board/VoltTrim.h), fed every 1 ms as CapModel does. */
#include <stdio.h>
#include <stdlib.h>
#include <algorithm>
#include "board/VoltTrim.h"

static int fails;
#define CK(c, ...) do { if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main()
{
    static const int32_t at[] = {1000000, 3400000, 5000000, 15000000};
    static const int32_t dr[] = {-400, -120, 0, 90, 170, 400};
    int32_t worst = 0;
    for (int32_t goal : at) for (int32_t ppm : dr) {
        VoltTrim t;
        const int32_t real = goal + 150, fast = real - (int32_t)((int64_t)real * ppm / 1000000);
        uint32_t m = 0u;
        srand(1);
        for (int k = 0; k < 6000; k++) {
            if (k % 1200 == 1199) { m++; }
            t.step(fast + rand() % 401 - 200, goal, true, real, m, 1u);
        }
        const int32_t e = abs(t.on(fast) - real), tol = 15 + real / 1000000 * 2;
        if (e > worst) { worst = e; }
        CK(e <= tol, "%d uV, drift %d ppm: %d uV off", goal, ppm, e);
    }
    VoltTrim t;
    for (int k = 0; k < 3000; k++) { t.step(5000000 - 500, 5000000, true, 5000000, (uint32_t)k / 1000u, 1u); }
    const int32_t was = t.fit.uv(5000u);
    CK(was >= 480 && was <= 520, "learned %d uV", was);
    for (int k = 0; k < 900; k++) { t.step(5000000 + k * 5000, 9500000, true, 5000000, 2u, 2u); }   /* a move: nothing learned */
    CK(t.fit.uv(5000u) == was, "a move changed it to %d", t.fit.uv(5000u));
    for (int k = 0; k < 900; k++) { t.step(80000, 0, false, 0, 9u, 3u); }                            /* output off */
    CK(t.fit.uv(5000u) == was, "output off changed it to %d", t.fit.uv(5000u));
    CK(t.on(0) == 0, "0 V reads %d uV", t.on(0));
    int32_t jump = 0;
    for (int32_t v = 1000; v < 15200000; v += 1000) { jump = std::max(jump, abs(t.on(v) - t.on(v - 1000) - 1000)); }
    CK(jump <= 12, "a step of %d uV in the reading", jump);
    VoltTrim x;
    for (int k = 0; k < 100000; k++) { x.step(15099999, 15000000, true, 15000000, k == 99999 ? 1u : 0u, 0u); }
    CK(abs(x.fit.uv(15000u)) <= CFG_DFIT_OFF_MAX_UV + CFG_DFIT_LEFT_MAX_UV + 15 * CFG_VTRIM_KEEP_PPM, "limit: %d", x.fit.uv(15000u));   /* the sum fits however late the slow mean comes */

    /* the bench list of 26.487: the fast ADC off by an offset, a slope and a rest of its own at each voltage */
    static const int32_t mv[] = {15000, 5000, 15000, 12000, 3300, 15000, 8000, 5000, 12000, 1800, 13000, 3300, 15000, 5000, 8000, 12000, 1800};
    VoltTrim y;
    uint32_t e = 0u, m = 0u;
    int32_t  first = 0, again = 0, seen[16] = {};
    for (int32_t g : mv) {
        const int32_t need = -1500 + g / 1000 * 300 + (g == 12000 ? -900 : g == 3300 ? 500 : 0);
        const int32_t off  = abs(y.on(g * 1000 - need) - g * 1000);
        int32_t      &w    = seen[g / 1000] ? again : first;
        if (e) { w = std::max(w, off); }
        seen[g / 1000] = 1;
        e++;
        for (int k = 0; k < 2500; k++) { y.step(g * 1000 - need, g * 1000, true, g * 1000, m + (uint32_t)k / 1200u, e); }
        m += 3u;
    }
    printf("  bench list: worst %d uV at a new voltage, %d at one seen before\n", first, again);
    CK(again <= 600, "a voltage seen before is %d uV off", again);
    /* an overload inside one slow mean: the output falls from 8 V to 0 and comes back; the ramp crosses the window slowly */
    for (int32_t fall : {1000, 20000, 1600000}) {   /* uV per step */
        VoltTrim o;
        uint32_t k = 0u;
        for (; k < 3000u; k++) { o.step(8001000, 8000000, true, 8000000, k / 1000u, 1u); }
        const int32_t good = o.fit.uv(8000u);
        CK(abs(good + 1000) <= 20, "8 V learned %d uV", good);
        for (int32_t v = 8001000; v > 15000; v -= fall) { o.step(v, 8000000, true, 8000000, 3u, 1u); }
        for (int j = 0; j < 500; j++) { o.step(15000, 8000000, true, 8000000, 3u, 1u); }
        for (int j = 0; j < 500; j++) { o.step(8001000, 8000000, true, 8000000, 3u, 1u); }
        for (int j = 0; j < 400; j++) { o.step(8001000, 8000000, true, 3048000, 4u, 1u); }   /* the mean of that window */
        CK(o.fit.uv(8000u) == good, "overload, %d uV a step: taught %d uV", fall, o.fit.uv(8000u));
        for (int j = 0; j < 400; j++) { o.step(8001300, 8000000, true, 8000000, 5u, 1u); }
        o.step(8001300, 8000000, true, 8000000, 6u, 1u);
        CK(abs(o.fit.uv(8000u) + 1300) <= 60, "learns again after it: %d uV", o.fit.uv(8000u));
    }
    {   /* the first mean at a voltage nudges the output: it comes with the next epoch, and teaches */
        VoltTrim f;
        uint32_t m2 = 0u;
        for (int k = 0; k < 1500; k++) { f.step(14997600, 15000000, k > 1000, 0, m2, 7u); }
        CK(f.step(14997600, 15000000, false, 15000000, ++m2, 8u), "the first mean was thrown away");
        CK(abs(f.fit.uv(15000u) - 2400) <= 30, "15 V learned %d uV, 2400 asked", f.fit.uv(15000u));
        const int32_t had = f.fit.uv(15000u);   /* a set voltage changed inside a sum: the sum starts again */
        for (int k = 0; k < 500; k++) { f.step(14997600, 15000000, true, 15000000, m2, 8u); }
        f.step(12000000, 12000000, true, 15000000, m2, 8u);
        CK(!f.step(12000000, 12000000, false, 15000000, ++m2, 9u) && f.fit.uv(15000u) == had, "one reading taught");
    }
    for (int off : {1000, 12000}) {   /* a table that no longer fits is said, not hidden: the reading stays off by what is over the limits */
        VoltTrim t2;
        for (int j = 0; j < 40000; j++) { t2.step(5000000 - off, 5000000, true, 5000000, (uint32_t)j / 1000u, 1u); }
        const int32_t left = 5000000 - t2.on(5000000 - off);
        CK(off < 5000 ? abs(t2.miss) <= 5 : t2.miss > 5000 && abs(left - t2.miss) <= 60, "%d uV: miss %d, left %d", off, t2.miss, left);
    }
    {   /* remote sense: a drop between two whole mV reads steady, every reading; another load counts with the next mean */
        VoltTrim l;
        srand(3);
        uint32_t mm = 0u;
        int32_t  lo = 9999999, hi = 0;
        const int32_t sense = 4000250;
        for (int k = 0; k < 60000; k++) {
            const bool    big  = k >= 40000;
            const int32_t drop = big ? 41300 : 20500;
            if (k % 160 == 159) { mm++; }
            const int32_t v = sense + drop + rand() % 301 - 150;
            l.step(v, 4000000, true, sense + rand() % 201 - 100, mm, 1u, true);
            const int32_t shown = l.on(v) - l.drop - sense;
            if ((k > 2000 && !big) || k > 42000) { lo = std::min(lo, shown); hi = std::max(hi, shown); }
            if (k == 40400) { CK(abs(l.drop - drop) < 300, "new load: drop %d uV", l.drop); }
        }
        printf("  remote: every reading %d to %d uV around the sense leads\n", lo, hi);
        CK(lo > -250 && hi < 250, "remote reads %d to %d uV", lo, hi);
        CK(l.fit.uv(4000u) == 0, "remote taught the fast reading %d uV", l.fit.uv(4000u));
        l.step(4000250, 4000000, true, 4000250, mm, 2u);
        CK(l.drop == 0, "drop kept without sense leads");
    }
    printf("volttrim_test: %s, worst %d uV\n", fails ? "FAIL" : "PASS", worst);
    return fails != 0;
}
