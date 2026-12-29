/* leadfix_test: remote sense with a wire, a capacitor and a load at the far end. board/LeadFix.h is the real one; the output,
 * the slow ADC (a reading every 1163 us, 128 a mean, 46 ms to settle) and the wire are modelled in 20 us steps. */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <initializer_list>
#include "board/LeadFix.h"

static int fails;
#define CK(c, ...) do { if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
static const int kCode = 239;

struct Run { double worst, back, end, top, lo, hi; int moves; long r; };

/* load A after 3 s, B at 6 s; pulse: B for 2 ms of every 100 from 6 s on. err: offset between the two taps, uV */
static bool contact;   /* the wire gains 5 mohm at 8 s */
static bool surge, toggle, agreeOn = true;   /* toggle: remote sense goes on at 6 s, the load was there */   /* 0.5 V down for 100 ms at 6 s: the limit holds the output while the device charges */
static Run run(double rw, double cap, double ia, double ib, bool pulse, bool lead, int err)
{
    Agree ag;
    LeadFix f;
    double vc = 4.0, isum = 0, tap = 4.0, ssum = 0;
    int    trim = 0, sn = 0, rest = 0, in = 0;
    long   settle = 0, window = 0;
    int    need = 128; bool quick = false;
    double lsum = 0; long ln = 0;
    Run    o = {0, 0, 250, 0, 0, 0, 0, 0};
    double lo = 1e9, hi = -1e9;
    double lastOut = 6.0;
    srand(5);
    const double rw0 = rw;
    bool   locked = false, farOut = false;
    int    farSum = 0, farN = 0;
    double lowT = 0, vLo = 9, vHi = 0;
    for (long k = 0; k < 600000; k++) {   /* 12 s */
        const double t = k * 20e-6;
        rw = rw0 + (contact && t > 8 ? .005 : 0);
        const double il = surge && t > 6 && t < 6.1 ? 0.08 : t < 3 ? 0.0004 : t < 6 ? ia : pulse ? (fmod(t, 0.1) < 0.002 ? ib : ia) : ib;
        const double vo = 4.0 + trim * kCode * 1e-6 - (surge && t > 6 && t < 6.1 ? 0.5 : 0);
        if (sn == 0) { vLo = 9; vHi = 0; }
        vLo = fmin(vLo, vo); vHi = fmax(vHi, vo);
        double io;
        if (rw * cap < 40e-6) { io = il; vc = vo - il * rw; }
        else { io = (vo - vc) / rw; vc += (io - il) * 20e-6 / cap; }
        tap += (vc - tap) * 20e-6 / 0.0041;
        isum += io * (1 + (rand() % 201 - 100) * 1e-5) + (rand() % 201 - 100) * 2e-6;
        in++;
        if (k % 50 == 49) {
            const int32_t ik = (int32_t)(isum / in * 1e9 / 1024);
            isum = 0; in = 0;
            if (lead) { f.feed(ik); }
            const bool rem = !toggle || t >= 6;
            if (toggle && lead && !quick && need == 128 && k == 300049) { quick = true; need = CFG_SENSE_QUICK_N; settle = k + CFG_SENSE_QUICK_ON_MS * 50; sn = 0; ssum = 0; lsum = 0; ln = 0; f.ref = f.i; f.span = false; }
            if (toggle && !lead && k == 300049) { settle = k + 2300; sn = 0; ssum = 0; }
            lsum += vo * 1e6 - (lead ? f.now : 0); ln++;
            if (lead && f.fresh && rem && f.stepped()) { f.fresh = false; quick = true; need = CFG_SENSE_QUICK_N; settle = k + CFG_SENSE_QUICK_LOAD_MS * 50; sn = 0; ssum = 0; lsum = 0; ln = 0; f.span = false; }
            if (lead && f.fresh && rem) {
                const int d = f.codes(kCode);
                if (d) {
                    trim += d; f.set += d * kCode; o.moves += t > 9;
                    if (abs(d) >= CFG_LEAD_BIG_CODES) { quick = true; need = CFG_SENSE_QUICK_N; f.span = false; settle = k + CFG_SENSE_QUICK_LOAD_MS * 50; sn = 0; ssum = 0; lsum = 0; ln = 0; }
                }
            }
        }
        if (k % 58 == 57 && k > settle && (!toggle || t >= 6)) {
            ssum += floor((tap * 1e6 + err + (rand() % 501 - 250)) / 500 + 0.5) * 500; sn++;
            if (sn == need) {
                const int e = (int)(ssum / need - 4e6);
                const int d = (int)(lsum / (ln ? ln : 1) - ssum / need);
                if (lead) {
                    f.look();
                    const int m = f.learn(rest);
                    rest = m ? rest - m : d;
                }
                int e2 = e;
                bool act = true;
                if (lead) {   /* as Sense.cpp: locked, the long mean, or twice clearly outside */
                    if (abs(e) >= 1000 && !(vHi - vLo > CFG_SENSE_SAG_MV * 1e-3)) { locked = false; }
                    if (locked) {
                        const bool out = e < -CFG_VTRIM_REMOTE_OUT_UV || e > 500 + CFG_VTRIM_REMOTE_OUT_UV;
                        farSum += e;
                        const bool twice = out && farOut;
                        farOut = out;
                        act = ++farN >= (int)CFG_VTRIM_REMOTE_MEANS || twice;
                        if (act) { e2 = twice ? e : farSum / farN; farSum = 0; farN = 0; }
                    }
                }
                int step = act && (e2 < 0 || e2 > 500) ? (250 - e2) / kCode : 0;
                if (lead) { locked = locked || abs(step) <= 2; }
                const bool sag = vHi - vLo > CFG_SENSE_SAG_MV * 1e-3 || vo < 4.0 + trim * kCode * 1e-6 - CFG_SENSE_SAG_MV * 1e-3;
                if (lead && agreeOn && !sag && !ag.ok(e) && !f.steady && abs(e) >= 1000) { step = 0; }
                if (lead && agreeOn && sag) { step = 0; }
                if (!lead && abs(step) > 20) { step /= 2; }
                quick = false; need = lead && !locked ? CFG_VTRIM_REMOTE_FAST_N : 128;
                if (step) { farSum = 0; farN = 0; farOut = false; }
                if (step) { ag.last += step * kCode; trim += step; f.span = false; settle = k + 2300; }
                sn = 0; ssum = 0; lsum = 0; ln = 0;
                window++;
            }
        }
        const double ev = vc * 1e6 - 4e6 + err;
        if (t > 6 && fabs(ev) > fabs(o.worst)) { o.worst = ev; }
        if (t > 6 && !pulse && (ev < -1000 || ev > 1500)) { lastOut = t; }
        if (t > 10 && fabs(ev - 250) > fabs(o.end - 250)) { o.end = ev; }
        if (t > 10) { lo = fmin(lo, ev); hi = fmax(hi, ev); }
        if (contact && t > 8 && ev < 0) { lowT = t - 8; }
        if (t > 0.5 && ev > o.top) { o.top = ev; }
    }
    o.lo = lo; o.hi = hi;
    o.back = (contact ? lowT : lastOut - 6) * 1e3;
    o.r = (long)(((int64_t)f.r * 1000000000) >> 30);
    return o;
}

int main()
{
    static const double rw[] = {0.02, 0.11, 0.5, 1.5}, cap[] = {0, 1e-5, 1e-4, 1e-3, 1e-2, 4.7e-2};
    printf("  load 60 to 180 mA at 6 s: ms until within 1 mV of the band, without and with the wire part\n");
    for (double r : rw) for (double c : cap) for (int err : {-500, 500}) {
        if (r * 0.18 > 0.4) { continue; }
        const Run a = run(r, c, 0.06, 0.18, false, false, err), b = run(r, c, 0.06, 0.18, false, true, err);
        if (err > 0) { printf("  %4.2f ohm %6.0f uF: %5.0f -> %4.0f ms, last 2 s %4.0f to %4.0f uV (without %4.0f to %4.0f), %d moves in the last 3 s, resistance %ld uohm\n", r, c * 1e6, a.back, b.back, b.lo, b.hi, a.lo, a.hi, b.moves, b.r); }
        CK(b.end > -150 && b.end < 650, "%g ohm %g F: ends at %.0f uV", r, c, b.end);
        CK(b.back <= a.back + 1, "%g ohm %g F: slower, %.0f against %.0f ms", r, c, b.back, a.back);
        CK(r < 0.05 || fabs(b.r * 1e-6 / r - 1) < 0.08, "%g ohm %g F: resistance %ld uohm", r, c, b.r);
        CK(b.moves <= 6, "%g ohm %g F: keeps moving, %d", r, c, b.moves);
    }
    const Run p = run(0.11, 1e-4, 0.05, 0.5, true, true, 0);
    printf("  0.5 A for 2 ms of every 100: highest %.0f uV over\n", p.top);
    CK(p.top < 11000, "pulses lift the output %.0f uV", p.top);
    surge = true;
    agreeOn = false; const Run s0 = run(0.11, 1e-4, 0.01, 0.18, false, true, 0);
    agreeOn = true;  const Run s1 = run(0.11, 1e-4, 0.01, 0.18, false, true, 0);
    printf("  surge at the start of a load: highest %.1f mV over, one mean alone %.1f\n", s1.top / 1e3, s0.top / 1e3);
    CK(s1.top < 3000, "surge lifts the output %.0f uV", s1.top);
    CK(s1.end > -150 && s1.end < 650, "after the surge %.0f uV", s1.end);
    surge = false; toggle = true;
    for (double r : rw) for (double c : cap) {
        if (r * 0.18 > 0.4) { continue; }
        const Run a = run(r, c, 0.18, 0.18, false, false, 0), b = run(r, c, 0.18, 0.18, false, true, 0);
        printf("  switched on at %4.2f ohm %6.0f uF, 180 mA: %5.0f -> %4.0f ms, last 2 s %4.0f to %4.0f uV\n", r, c * 1e6, a.back, b.back, b.lo, b.hi);
        CK(b.back <= 60 || r * c > 0.002, "switched on, %g ohm %g F: %.0f ms", r, c, b.back);
        CK(b.end > -150 && b.end < 650, "switched on, %g ohm %g F: ends at %.0f uV", r, c, b.end);
        CK(b.top < 1500 || r * c > 0.002, "switched on, %g ohm %g F: %.0f uV over", r, c, b.top);
    }
    toggle = false; contact = true;
    const Run k = run(0.09, 1e-4, 0.01, 0.18, false, true, 0);
    printf("  a contact gains 5 mohm at 180 mA: under the set voltage for %.0f ms, ends %.0f to %.0f uV\n", k.back, k.lo, k.hi);
    CK(k.back < 450 && k.lo > -150 && k.hi < 650, "contact: %.0f ms, %.0f to %.0f uV", k.back, k.lo, k.hi);
    printf("leadfix_test: %s\n", fails ? "FAIL" : "PASS");
    return fails != 0;
}
