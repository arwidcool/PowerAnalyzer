/* fastgate_test.cpp - the range rules of both sets of gate parts, on the unit's own RangeCmp.cpp (test/rangeunit.h) and a model of the
 * output: 44 uF, the three shunts, each bypass off only once its gate is empty (R108 470 k 4.3 ms, 4.7 k 44 us), the charge that
 * R108 4.7 k sends back through the 2 R, and the swing of the voltage loop as the 200 R comes in: 40 %, with the wave of LowLift 4 %.
 * The full circuit is not in here: simulations/low-gate-smooth-2026-12-27 has the same code on the full simulation.
 *   fastgate_test             all checks. Both old: the firmware of today, 0.3 mA changes range again and again in this model as in the full one
 *   fastgate_test log <n>     every change of n random loads with the old parts, to compare with the firmware before (OLD_FW) */
#include "rangeunit.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

struct Out {
    bool   fast = false;                 /* the parts really fitted */
    double c = 44e-6, load = 0., def = 0., x = 0., vx = 0., t17 = 1e18, t18 = 1e18, worst = 0.;
    bool   on17 = true, on18 = true, was18 = true;
    int    p = 2;
    double kick = 0.;
    void step()                          /* 2 us */
    {
        const double dt = 2e-6; const int q = Unit::pins();
        if (q != p) {
            if (q == 0 && p == 1 && fast) kick = Unit::now;
            if (q == 2) { on17 = true; t17 = 1e18; } else if (p == 2) { t17 = Unit::now + (fast ? 3. : 2100.); }
            if (q != 0) { on18 = true; t18 = 1e18; } else { t18 = Unit::now + (fast ? 44. : 4300.); }
            p = q;
        }
        if (Unit::now >= t17) on17 = false;
        if (Unit::now >= t18) on18 = false;
        double i;
        if (!on18) {                     /* the loop brings the current back: 330 Hz, damped 0.28; with the wave in 0.15 ms */
            if (was18) { x = 0.; vx = 0.; }
            const bool help = Unit::lifts > 0 && Unit::liftUa > 0;
            const double w0 = help ? 9000. : 2100., z = help ? .72 : .28;
            vx += (w0 * w0 * (load - x) - 2. * z * w0 * vx) * dt; x += vx * dt; i = x; def += (load - i) / c * dt;
        } else {
            const double r = on17 ? .022 : 2.02;
            const double e = exp(-dt / (r * c)); const double d = load * r; def = d + (def - d) * e; i = def / r;
        }
        was18 = on18;
        if (kick > 0. && Unit::now - kick < 38.) i += 1.2e-3;
        if (q == 1 && Unit::lift != 0) i += Unit::liftUa * 4e-9 * (double)Unit::lift * .25;   /* the wave leads: the 44 uF take up to 1 mA through the 2 R */
        worst = def > worst ? def : worst;
        const double a[3] = {(on18 ? 0. : i) + Unit::zero[0], (on17 ? 0. : i) + Unit::zero[1], i + Unit::zero[2]};
        Unit::sample(a);
    }
    void run(double amps, double us)
    {
        load = amps;
        for (double e = 0.; e < us; e += 2.) { step(); if ((long long)(Unit::now / 2.) % 500 == 0) Unit::pass(); }
    }
};

static void fresh(Out &o, bool set, bool fitted, double load, uint32_t seed)
{
    Unit::on = false; Unit::pass(); Unit::hold = ChargePump::Hold::None; Unit::seed = seed; Unit::now += 1e5; Unit::lifts = Unit::liftUa = 0; Unit::liftAt = -1.; Unit::lift = 0;
#ifndef OLD_FW
    if (RangeCmp::parts(set) != nullptr) printf("refused\n");
    Unit::wave = 1;
#else
    (void)set;
#endif
    s_soft = SoftRange(); s_softUs = 0u; s_midNew = false; s_parts = PartsGuard();
    o = Out(); o.fast = fitted; o.load = load; o.def = load * .022; Unit::on = true; Unit::rd = Unit::aim = 2; Unit::ev.clear(); Unit::pass();
}
static double lo(double a, double b, double u) { return a * pow(b / a, u); }
struct Rnd { uint32_t s; double u() { s = s * 1664525u + 1013904223u; return (s >> 8) / 16777216.; } };
static int want(double i) { return i < 400e-6 * .8 ? 0 : i > 400e-6 * 1.1 && i < 20e-3 * .75 ? 1 : i > 20e-3 * 1.1 ? 2 : -1; }

/* n random loads: 3 to 20 steps of 50 us to 10 ms, 1 uA to 1 A, then one that stays */
static void random_(bool set, bool fitted, int n, const char *name, bool log)
{
    int wrong = 0, most = 0, late = 0; double sum = 0., worst = 0.;
    for (int k = 0; k < n; k++) {
        Rnd r{(uint32_t)k * 7919u + 17u}; Out o; fresh(o, set, fitted, lo(1e-6, 1., r.u()), (uint32_t)k + 1u);
        const int m = 3 + (int)(r.u() * 17.);
        for (int j = 0; j < m; j++) { const double i = lo(1e-6, 1., r.u()); o.run(i, lo(50., 1e4, r.u())); }
        double end; do end = lo(2e-6, .5, r.u()); while (want(end) < 0);
        o.run(end, 60000.); const size_t a = Unit::ev.size(); int q = 0;
        o.run(end, 60000.); for (size_t j = a; j < Unit::ev.size(); j++) q += Unit::ev[j].r < 3;
        if (log) { for (const auto &e : Unit::ev) if (e.r < 3) printf("%d %.0f %d\n", k, fmod(e.t, 1e7), e.r); continue; }
        if (Unit::pins() != want(end)) o.run(end, 7e6);   /* near a limit after a trip there: the wait of SoftRange, 5 s */
        if (Unit::pins() != want(end)) { wrong++; if (wrong < 6) printf("    %s, load %d: %.4g mA ends in %d\n", name, k, end * 1e3, Unit::pins()); }
        most = q > most ? q : most; late += q > 0; sum += (double)a; worst = fmax(worst, o.worst);
    }
    if (!log) { printf("  %s: %d of %d end in the wrong range, %d still change after 60 ms (at most %d times in 60 ms), %.1f changes a load, waves %s\n", name, wrong, n, late, most, sum / n, Unit::lifts ? "used" : "none"); if (set || fitted) CHECK(most <= (set == fitted ? 0 : 2), "%s hunts", name);   /* wrong parts: near the limit one try in 5 s, eight times */ if (set && fitted) CHECK(wrong == 0, "%s: wrong range", name); }
}

/* a steady load for 0.4 s: changes in the second half, and where it ends */
static int steady(bool set, bool fitted, double i, int &end)
{
    Out o; fresh(o, set, fitted, .05, 5u); o.run(.05, 5000.); o.run(i, 2e5); const size_t a = Unit::ev.size(); o.run(i, 2e5); int q = 0; for (size_t j = a; j < Unit::ev.size(); j++) q += Unit::ev[j].r < 3; end = Unit::pins(); return q;
}

/* every switchover point that can be set (owner 12-27): the right range each side of it, quiet, and how fast */
static void points()
{
    for (int lo_ : {200, 300, 400, 450}) for (int mid : {20, 30, 40, 50}) {
        s_unitSet.limLow = (uint8_t)(lo_ / 10); s_unitSet.limMid = (uint8_t)mid;
        const double L = lo_ * 1e-6, M = mid * 1e-3; int bad = 0, hunt = 0, late = 0; double worst = 0.; double dn[2] = {0., 0.};
        for (int k = 0; k < 60; k++) {
            Rnd r{(uint32_t)(k * 7919 + lo_ * 31 + mid)}; Out o; fresh(o, true, true, 20e-6, (uint32_t)k + 40u);
            const double a = lo(20e-6, L * .8, r.u()), b = lo(L * 1.25, M * .7, r.u()), c = lo(M * 1.25, 1., r.u());
            const double seq[6] = {a, b, a, c, b, a}; const int w[6] = {0, 1, 0, 2, 1, 0};
            for (int j = 0; j < 6; j++) {
                const double t0 = Unit::now; double t = -1.; for (int q = 0; q < 30000 && t < 0.; q++) { if (Unit::pins() == w[j]) t = Unit::now - t0; else o.run(seq[j], 2.); }
                o.run(seq[j], 40000.); const size_t e = Unit::ev.size(); o.run(seq[j], 30000.); int n = 0; for (size_t x = e; x < Unit::ev.size(); x++) n += Unit::ev[x].r < 3;
                if (Unit::pins() != w[j]) { o.run(seq[j], 7e6); late++; }   /* near a limit after a trip there: the wait of SoftRange, 5 s, */
                if (Unit::pins() != w[j]) { o.run(seq[j], 6e7); }   /* and after several of them 60 s; shorter hunts (26.1204) */
                if (Unit::pins() != w[j]) { if (++bad < 3) printf("    LOW %d uA, MID %d mA: %.4g mA ends in %d\n", lo_, mid, seq[j] * 1e3, Unit::pins()); } hunt += n > 0;
                if (j == 4) dn[1] = fmax(dn[1], t); if (j == 2 || j == 5) dn[0] = fmax(dn[0], t);
            }
            worst = fmax(worst, o.worst);
        }
        printf("  points LOW %d uA, MID %d mA: %d of 360 wrong, %d change at rest, %d after the 5 s wait; up %.1f us after the current passes; down to MID %.0f us, to LOW %.0f us at most\n", lo_, mid, bad, hunt, late, worst, dn[1], dn[0]);
        CHECK(bad == 0 && hunt == 0, "LOW %d uA, MID %d mA: %d wrong, %d hunt", lo_, mid, bad, hunt); CHECK(worst <= 15., "LOW %d uA, MID %d mA: up %.1f us", lo_, mid, worst);
    }
    s_unitSet = {};
}

int main(int argc, char **argv)
{
    if (argc > 1 && strcmp(argv[1], "points") == 0) { points(); printf(fails ? "POINTS FAIL: %d\n" : "POINTS PASS\n", fails); return fails != 0; }
    if (argc > 2 && strcmp(argv[1], "log") == 0) {   /* and pulse trains of every length */
        random_(false, false, atoi(argv[2]), "", true); Rnd r{99u};
        for (int k = 0; k < 400; k++) { Out o; fresh(o, false, false, 1e-3, 5000u + (uint32_t)k); const double a = lo(2e-5, 3.5e-4, r.u()), b = lo(5e-4, .1, r.u()), t1 = lo(10., 400., r.u()), t2 = lo(20., 9000., r.u()); for (double t = 0.; t < 6e4; t += t1 + t2) { o.run(b, t1); o.run(a, t2); } for (const auto &e : Unit::ev) if (e.r < 3) printf("p%d %.0f %d\n", k, fmod(e.t, 1e7), e.r); }
        return 0; }
#ifndef OLD_FW
    for (int n = 0; n < 4; n++) {
        const bool set = (n & 2) != 0, fitted = (n & 1) != 0; char nm[64]; snprintf(nm, sizeof(nm), "set %s, fitted %s", set ? "new" : "old", fitted ? "new" : "old");
        random_(set, fitted, 1000, nm, false);
        for (double i : {20e-6, 100e-6, 200e-6, 300e-6, 340e-6, 380e-6, 1e-3, 5e-3, 12e-3, 17e-3, 30e-3, .2}) {
            int end; const int q = steady(set, fitted, i, end); printf("    %s, %.3g mA: %d changes in 0.2 s, range %s\n", nm, i * 1e3, q, end == 0 ? "LOW" : end == 1 ? "MID" : "HIGH");
            if (set || fitted) CHECK(q == 0, "%s, %.3g mA hunts: %d", nm, i * 1e3, q); if (set && fitted && want(i) >= 0) CHECK(end == want(i), "%s, %.3g mA: range %d", nm, i * 1e3, end);
        }
    }
    {   /* the wave: once per change, over at a trip, the DAC where it was */
        Out o; fresh(o, true, true, 5e-3, 3u); o.run(5e-3, 5000.); o.run(.2e-3, 20000.);
        CHECK(Unit::pins() == 0 && Unit::lifts == 1 && Unit::lift == 0, "0.2 mA: range %d, %d waves, %d codes left", Unit::pins(), Unit::lifts, Unit::lift);
        double pinsAt = 0., waveAt = 0.; for (auto &e : Unit::ev) { if (e.r == 10) waveAt = e.t; if (e.r == 0) pinsAt = e.t; }
        printf("  the wave starts %.0f us before the pins, for %d uA (0.2 mA and 73 uA of its own)\n", pinsAt - waveAt, Unit::liftUa); CHECK(pinsAt - waveAt >= 45. && pinsAt - waveAt < 53. && abs(Unit::liftUa - 273) < 12, "lead %.0f us, %d uA", pinsAt - waveAt, Unit::liftUa);
        int bad = 0, stops = 0, held = 0;
        for (int k = 0; k < 600; k++) {   /* a load step at every moment around the change */
            Out p; fresh(p, true, true, 5e-3, 100u + (uint32_t)k); p.run(5e-3, 3000.); p.run(.2e-3, 300. + 2. * k); const double i = k % 3 == 0 ? 3e-3 : k % 3 == 1 ? .1 : 1.; p.run(i, 60.); const int l = Unit::lift; p.run(i, 3000.);
            bad += Unit::pins() != (k % 3 == 0 ? 1 : 2) || Unit::lift != 0; held += k % 3 != 0 && l != 0; for (auto &e : Unit::ev) stops += e.r == 11;
        }
        printf("  600 load steps around the change: %d end wrong, %d waves stopped, %d still on 60 us after a step to 0.1 or 1 A\n", bad, stops, held); CHECK(bad == 0 && stops > 50, "%d bad, %d stops", bad, stops);
        {   /* the set voltage moves while the wave leads: no LOW behind it */
            Out m; fresh(m, true, true, 5e-3, 3u); m.run(5e-3, 5000.); m.load = .2e-3; while (Unit::lifts == 0) m.step();
            Setpoints::liftStop(); RangeCmp::moveStart(true, false); m.run(.2e-3, 100.); CHECK(Unit::pins() != 0, "LOW 100 us after the start of a move"); m.run(.2e-3, 20000.); CHECK(Unit::pins() == 0, "after the move: range %d", Unit::pins());
        }
        /* a load that never stands still gets no wave, but the range */
        Out s; fresh(s, true, true, 5e-3, 9u); s.run(5e-3, 3000.); const int n0 = Unit::lifts; for (int k = 0; k < 60; k++) { s.run(.25e-3, 80.); s.run(.33e-3, 80.); } CHECK(Unit::pins() == 0 && Unit::lifts - n0 <= 1, "0.25 to 0.33 mA: range %d, %d waves", Unit::pins(), Unit::lifts);
    }
    {   /* a sleeping device [V] 26.1154: pulse, then 335 uA, too much for LOW, then 170: LOW with the wave, made for the 170 */
        int none = 0, wrong = 0, late = 0; double worst = 0.;
        for (int k = 0; k < 200; k++) {
            Out f; fresh(f, true, true, 1.7e-4, 700u + (uint32_t)k); f.run(1.7e-4, 20000.); f.run(5e-3, 200.); f.run(3.7e-4, 7000. + 13. * k);
            if (Unit::pins() == 0) continue;
            const int n0 = Unit::lifts; const double t0 = Unit::now; double low = 0.; for (int q = 0; q < 1500 && low == 0.; q++) { f.run(1.7e-4, 2.); if (Unit::pins() == 0) low = Unit::now - t0; }
            none += Unit::lifts == n0; wrong += Unit::lifts > n0 && abs(Unit::liftUa - 243) > 30; late += low == 0. || low > 600.;   /* up to 5 means of 0.1 ms until the 44 uF are recharged */ worst = low > worst ? low : worst;
        }
        printf("  0.37 to 0.17 mA: LOW after %.0f us at most; of 200: %d without the wave, %d for the wrong current\n", worst, none, wrong);
        CHECK(none == 0 && wrong == 0 && late == 0, "%d without the wave, %d wrong, %d late", none, wrong, late);
    }
    for (double T : {200., 392., 1000., 3000., 8000.}) {   /* pulses of 100 us */
        for (double hi : {5e-3, .18}) { Out o; fresh(o, true, true, 5e-5, 77u); for (double t = 0; t < 1e5; t += T) { o.run(5e-5, T - 100.); o.run(hi, 100.); } int q = 0; for (auto &e : Unit::ev) q += e.r < 3 && e.t > Unit::now - 5e4; printf("  0.05 mA with %.3g mA for 0.1 ms each %.3g ms: %.2f changes a pulse\n", hi * 1e3, T / 1e3, q * T / 5e4); CHECK(q * T / 5e4 <= 4.2, "%.3g changes a pulse", q * T / 5e4); }
    }
    /* current that comes back, as our own capacitor gives it when OUT+ falls (owner 12-27: always the right range, up or down, fast) */
    for (int set = 0; set < 2; set++) {
        Out o; fresh(o, set != 0, set != 0, 1e-4, 31u); o.run(1e-4, 40000.); CHECK(Unit::pins() == 0, "0.1 mA before the fall: range %d", Unit::pins());
        s_falling = true; const double t0 = Unit::now; double up = 0.; for (int k = 0; k < 500 && up == 0.; k++) { o.run(-5.5e-3, 2.); if (Unit::pins() == 2) up = Unit::now - t0; } o.run(-5.5e-3, 60000.); const int a1 = Unit::pins(); size_t e = Unit::ev.size();
        o.run(-5.5e-3, 20000.); int q1 = (int)(Unit::ev.size() - e);
        const double t1 = Unit::now; double dn = 0.; for (int k = 0; k < 20000 && dn == 0.; k++) { o.run(-3e-4, 2.); if (Unit::pins() == 1) dn = Unit::now - t1; } o.run(-3e-4, 20000.); const int a2 = Unit::pins();
        const double t2 = Unit::now; const size_t e2 = Unit::ev.size(); double lw = 0.; for (int k = 0; k < 20000 && lw == 0.; k++) { o.run(1e-5, 2.); if (Unit::pins() == 0) lw = Unit::now - t2; } o.run(1e-5, 60000.); const int a3 = Unit::pins();
        printf("  current back, %s parts: 5.5 mA HIGH after %.0f us, %d changes then; 0.3 mA back MID after %.0f us; 0.01 mA out LOW after %.0f us\n", set ? "new" : "old", up, q1, dn, lw);
        CHECK(a1 == 2 && q1 == 0 && up > 0. && up < 400., "5.5 mA back: range %d, %d changes, %.0f us", a1, q1, up); CHECK(a2 == 1 && dn < 1500., "0.3 mA back: range %d after %.0f us", a2, dn); /* LOW after a fall: the change's own pulse left out, then a whole mean of 4 ms; the load may change in the middle of one. Sooner
           LOW came in and was thrown out, up to 40 times [V] 26.1282, 26.1283 */
        const double lwMax = (CFG_BACK_KICK_HALVES + 2. * CFG_BACK_LONG * CFG_SOFT_SLOW_HALVES) * (2. * 2e6 / CFG_ACQ_SPS); int back = 0; for (size_t x = e2; x < Unit::ev.size(); x++) back += Unit::ev[x].r == 1;
        CHECK(a3 == 0 && lw < lwMax && back == 0, "0.01 mA: range %d after %.0f us, at most %.0f, back in MID %d times", a3, lw, lwMax, back);
        s_falling = false;
    }
    /* the same while the set voltage falls with the output on, and nothing of it at rest or in a rise */
    for (int set = 0; set < 2; set++) for (int fix = 0; fix < 2; fix++) {
        Out o; fresh(o, set != 0, set != 0, 1e-4, 57u + (uint32_t)fix); o.run(1e-4, 40000.); CHECK(Unit::pins() == 0, "0.1 mA before the fall: range %d", Unit::pins());
        s_moving = true; RangeCmp::moveStart(false, fix != 0); const double t0 = Unit::now; double up = 0.;
        for (int k = 0; k < 1000 && up == 0.; k++) { o.run(-4.2e-3, 2.); if (Unit::pins() == 2) up = Unit::now - t0; }
        const size_t e = Unit::ev.size(); o.run(-4.2e-3, 80000.); const int a1 = Unit::pins(), q1 = (int)(Unit::ev.size() - e); s_moving = false;
        const double t1 = Unit::now; double lw = 0.; size_t e2 = Unit::ev.size(); for (int k = 0; k < 20000 && lw == 0.; k++) { o.run(1e-4 - 4.3e-3 * exp(-(Unit::now - t1) / 3300.), 2.); if (Unit::pins() == 0) lw = Unit::now - t1; }
        o.run(1e-4, 60000.); int q2 = 0; for (size_t x = e2; x < Unit::ev.size(); x++) q2 += Unit::ev[x].r < 3; const int a3 = Unit::pins();
        printf("  fall of the set voltage, %s parts%s: HIGH after %.0f us, %d changes in it, LOW %.1f ms after its end, %d changes\n", set ? "new" : "old", fix ? ", slow" : "", up, q1, lw / 1000., q2);
        CHECK(a1 == 2 && q1 == 0 && up > 0. && up < 500., "4.2 mA back: range %d, %d changes, %.0f us", a1, q1, up); CHECK(a3 == 0 && lw > 0. && lw < 30000. && q2 <= 4, "after the fall: range %d, %.0f us, %d changes", a3, lw, q2);
        {   /* the capacitor goes on giving 30 uA back after the voltage stands: MID, not LOW at its end */
            Out c; fresh(c, set != 0, set != 0, 1e-4, 91u); c.run(1e-4, 40000.); s_moving = true; RangeCmp::moveStart(false, false); c.run(-4.2e-3, 60000.); s_moving = false; c.run(-1.2e-4, 100000.); const int m = Unit::pins(); c.run(1e-5, 700000.); const int l = Unit::pins();
            printf("    0.12 mA back for 0.1 s after it: range %d, then 0.01 mA out: range %d\n", m, l); CHECK(m == 1 && l == 0, "0.12 mA back: range %d, after it %d", m, l);
        }
        fresh(o, set != 0, set != 0, 1e-4, 57u); o.run(1e-4, 60000.);
        size_t e3 = Unit::ev.size(); o.run(-2e-5, 30000.); o.run(1e-4, 5000.); int q3 = 0; for (size_t x = e3; x < Unit::ev.size(); x++) q3 += Unit::ev[x].r < 3; CHECK(q3 == 0, "at rest, -0.02 mA: %d changes", q3);
    }
    {   /* the old parts under the new setting are still found, with a load that stands */
        Out g; fresh(g, true, false, 5e-3, 43u); int k = 0; for (; k < 40 && Gates::fast(); k++) { g.run(5e-3, 20000.); g.run(.2e-3, 40000.); }
        printf("  old parts, set new: found after %d changes to LOW\n", k); CHECK(!Gates::fast(), "old parts not found in %d", k);
    }
    {   /* the current ends as LOW comes in, again and again: an output capacitor, or a load that stops. The right parts must stay [V] 26.1253 */
        Out g; fresh(g, true, true, 5e-3, 41u); int n = 0;
        for (int k = 0; k < 40; k++) {
            g.run(5e-3, 3000.); const int w0 = Unit::lifts; g.load = .3e-3; for (int q = 0; q < 400000 && Unit::lifts == w0; q++) g.step(); g.load = -3e-5; for (int q = 0; q < 4000 && Unit::pins() != 0; q++) g.step();
            n += Unit::pins() == 0; g.run(-3e-5, 2000. + 700. * k);
        }
        printf("  current gone as LOW comes in, %d times: %s parts\n", n, Gates::fast() ? "new" : "old"); CHECK(n > 30 && Gates::fast(), "%d times, the guard named the old parts", n);
        g.run(5e-3, 3000.); g.run(.2e-3, 20000.); CHECK(Unit::pins() == 0, "0.2 mA after it: range %d", Unit::pins());
        /* the old rules on the new parts: found out by the kicks, back to the new ones by itself */
        Gates::g_fast = false; g.run(5e-3, 3000.); g.run(1e-5, 3e6);
        printf("  old rules on new parts: %s rules after 3 s, range %d\n", Gates::fast() ? "new" : "old", Unit::pins()); CHECK(Gates::fast() && Unit::pins() == 0, "stuck: %s rules, range %d", Gates::fast() ? "new" : "old", Unit::pins());
    }
    /* the setting is refused with the output on, and kept */
    Out o; fresh(o, true, true, 1e-3, 1u); CHECK(RangeCmp::parts(false) != nullptr && Settings::newParts() && Gates::fast(), "changed with the output on");
    printf(fails ? "FASTGATE FAIL: %d\n" : "FASTGATE PASS\n", fails);
#endif
    return fails != 0;
}
