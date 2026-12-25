/* cal_test.cpp - host test of board/CalMath.h: identity, fit, inverse, ISET segments, zero-load table, against floats. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "board/CalMath.h"
#include "board/CapLogic.h"

using namespace CalMath;

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main()
{
    CapLogic::g_lowUv = 0;   /* the references here are the fitted model without the low-voltage part (bench: zon-5, 26.222) */
    CapLogic::g_creep = 0u;   /* these references are the branches' own curves; the creep model, the default, has creep_test.cpp */
    /* identity: all-zero map returns x exactly, over the whole range */
    const Lin id = {0, 0};
    for (int32_t x = -3000000; x <= 70000000; x += 12347) {
        CHECK(lin(id, x) == x, "identity %d", x);
    }

    /* fit through two measured points, then the line hits both ends and a middle point within 1 unit */
    struct { int32_t x0, y0, x1, y1; } cases[] = {
        {1000000, 1000812, 14000000, 14009350},    /* VSET-like: +812 uV at 1 V, +9.35 mV at 14 V */
        {1000000, 999100, 14000000, 13990000},
        {0, 5200, 610000, 612000},                  /* current with an offset */
        {2000, 2410, 2500000, 2460000},
    };
    for (auto &c : cases) {
        Lin l;
        CHECK(fit(c.x0, c.y0, c.x1, c.y1, l), "fit failed");
        CHECK(llabs(lin(l, c.x0) - c.y0) <= 1, "end 0 %d vs %d", lin(l, c.x0), c.y0);
        CHECK(llabs(lin(l, c.x1) - c.y1) <= 1, "end 1 %d vs %d", lin(l, c.x1), c.y1);
        const double g = (double)(c.y1 - c.y0) / (c.x1 - c.x0);
        const int32_t xm = (c.x0 + c.x1) / 2;
        const double  ym = c.y0 + g * (xm - c.x0);
        CHECK(fabs(lin(l, xm) - ym) <= 1.0, "mid %d vs %f", lin(l, xm), ym);
        /* inverse of the line: round trip within 1 unit over the span */
        const Lin inv = inverse(l);
        for (int32_t x = c.x0; x <= c.x1; x += (c.x1 - c.x0) / 50) {
            CHECK(llabs(lin(inv, lin(l, x)) - x) <= 1, "inverse %d -> %d", x, lin(inv, lin(l, x)));
        }
    }
    Lin bad;
    CHECK(!fit(5, 5, 5, 9, bad), "same x accepted");
    CHECK(!fit(0, 0, 100, 10000, bad), "gain 100 accepted");
    CHECK(!fit(0, 0, 100, -100, bad), "negative gain accepted");

    /* divQ24 against the 64-bit expression */
    for (uint32_t d = 1; d < 40000000; d += 777777) {
        for (uint32_t m = 1000; m < 40000000; m += 1234567) {
            if (d / m >= 128u) continue;
            CHECK(divQ24(d, m) == (uint32_t)(((uint64_t)d << 24) / m), "divQ24 %u %u", d, m);
        }
    }

    /* ISET: five points, an offset of +2.3 mA like the S9 data, 0.4 % gain */
    const uint32_t nom[5] = {1000, 10000, 100000, 1000000, 3000000};
    int32_t        dev[5], seg[4];
    for (int k = 0; k < 5; k++) dev[k] = 2300 + (int32_t)(nom[k] * 0.004);
    isetSegments(nom, dev, seg);
    for (uint32_t want = 3500; want <= (uint32_t)(3000000 + dev[4]); want += 997) {
        const uint32_t req = isetReq(nom, dev, seg, want);
        const double   meas = req + 2300 + req * 0.004;   /* what the hardware does */
        CHECK(fabs(meas - want) <= 3.0 + want * 1e-5, "iset want %u req %u meas %f", want, req, meas);
    }
    const int32_t zero[5] = {0, 0, 0, 0, 0};
    int32_t       sz[4];
    isetSegments(nom, zero, sz);
    for (uint32_t want = 0; want <= 3300000; want += 4999) {
        CHECK(isetReq(nom, zero, sz, want) == want, "iset identity %u -> %u", want, isetReq(nom, zero, sz, want));
    }
    CHECK(isetReq(nom, dev, seg, 500) == 0u, "below the offset asks for zero");

    /* zero-load table */
    const uint16_t ax[5] = {0, 1000, 3000, 4500, 15400};
    const int16_t  v[5]  = {0, 10, 20, 400, 410};
    CHECK(zeroLoad(ax, v, 5, 0) == 0, "zl 0");
    CHECK(zeroLoad(ax, v, 5, 500) == 5, "zl 0.5 V");
    CHECK(zeroLoad(ax, v, 5, 1000) == 10, "zl 1 V");
    CHECK(zeroLoad(ax, v, 5, 3750) == 210, "zl 3.75 V = %d", zeroLoad(ax, v, 5, 3750));
    CHECK(zeroLoad(ax, v, 5, 4500) == 400, "zl 4.5 V");
    CHECK(zeroLoad(ax, v, 5, 20000) == 410, "zl past the end");
    CHECK(zeroLoad(ax, v, 0, 5000) == 0, "zl empty");

    /* LOW's zero in uV and nA: exact at the points, within 0.6 nA of the line between them, no 16 nA steps, no line
     * across the jump segment (26.199) */
    {
        const uint16_t za[6] = {0, 500, 4500, 4800, 4805, 15200};
        const int16_t  zv[6] = {-177, -186, 4216, 4409, 7252, 4863};   /* x 16 nA */
        const int16_t  zf[6] = {0, -81, -69, -57, 12, -267};
        for (int k = 0; k < 6; k++) {
            CHECK(zeroLoadNaUv(za, zv, zf, 16, 6, 0xFFFFu, za[k] * 1000u) == zv[k] * 16 + zf[k], "zl uV point %d", k);
            CHECK(zeroLoadNaUv(za, zv, nullptr, 16, 6, 0xFFFFu, za[k] * 1000u) == zv[k] * 16, "zl uV point %d, no fine table", k);
        }
        int32_t last = zeroLoadNaUv(za, zv, zf, 16, 6, 0xFFFFu, 4500000u);
        for (uint32_t uv = 0; uv <= 15300000u; uv += 37u) {
            int k = 0;
            while (k + 1 < 6 && uv / 1000u >= za[k + 1]) {
                k++;
            }
            const double z0 = zv[k] * 16.0 + zf[k], z1 = k + 1 < 6 ? zv[k + 1] * 16.0 + zf[k + 1] : z0;
            const double a0 = za[k] * 1000.0, a1 = k + 1 < 6 ? za[k + 1] * 1000.0 : a0 + 1.0;
            const double want = uv <= a0 || k + 1 >= 6 ? z0 : z0 + (z1 - z0) * (uv - a0) / (a1 - a0);
            const int32_t got = zeroLoadNaUv(za, zv, zf, 16, 6, 0xFFFFu, uv);
            CHECK(fabs(got - want) <= 0.6, "zl uV %u: %d, line %.2f", uv, got, want);
            if (uv > 4500000u && uv < 4800000u) {
                CHECK(got - last >= 0 && got - last <= 1, "zl uV %u: step %d nA in 37 uV", uv, got - last);   /* 10.4 nA per mV */
                last = got;
            }
        }
        CHECK(zeroLoadNaUv(za, zv, zf, 16, 6, 3u, 4802500u) == zv[3] * 16 + zf[3], "zl uV: the jump segment holds its lower point");
        CHECK(zeroLoadNaUv(za, zv, zf, 16, 6, 3u, 4805000u) == zv[4] * 16 + zf[4], "zl uV: upper point of the jump");
        CHECK(zeroLoadNaUv(za, zv, zf, 16, 0, 0xFFFFu, 5000000u) == 0, "zl uV empty");
        /* the side the INA is still on follows its own line: the board's points of 12-22 */
        CHECK(lineNa(3285, 62375, 3300, 62435, 3285000u) == 62375 && lineNa(3285, 62375, 3300, 62435, 3300000u) == 62435, "line on its points");
        CHECK(lineNa(3285, 62375, 3300, 62435, 3275000u) == 62335, "high side 10 mV under its point: %d", lineNa(3285, 62375, 3300, 62435, 3275000u));
        CHECK(lineNa(3250, 16486, 3280, 16844, 3292000u) == 16987, "low side 12 mV over its point: %d", lineNa(3250, 16486, 3280, 16844, 3292000u));
        CHECK(lineNa(3280, 16844, 3280, 16844, 3290000u) == 16844, "line with one point");
        CHECK(archNa(-300, 0, 0u, 500000u) == 0 && archNa(-300, 0, 500000u, 500000u) == 0 && archNa(-300, 0, 250000u, 500000u) == -300, "arch: 0 on the points, sag at the middle");
        CHECK(archNa(-300, 0, 125000u, 500000u) == -225 && archNa(0, 100, 250000u, 500000u) == 0, "arch: parabola, skew 0 at the middle");
        CHECK(archNa(0, 100, 125000u, 500000u) > 30 && archNa(0, 100, 375000u, 500000u) + archNa(0, 100, 125000u, 500000u) <= 1 && archNa(0, 100, 375000u, 500000u) < -30, "arch: skew leans");
        {
            const int8_t ar[12] = {0, 0, 10, 0, 0, 0, 0, 0, 0, 0, 0, 0};
            const uint32_t mid = ((uint32_t)za[1] + za[2]) * 500u;
            CHECK(zeroLoadNaUv(za, zv, zf, 16, 6, 0xFFFFu, mid, ar, 4) == zeroLoadNaUv(za, zv, zf, 16, 6, 0xFFFFu, mid) + 40, "zl uV with an arch");
            CHECK(zeroLoadNaUv(za, zv, zf, 16, 6, 0xFFFFu, za[2] * 1000u, ar, 4) == zv[2] * 16 + zf[2], "zl uV arch: the point itself");
        }
        CHECK(lerpRound(-45488, 2500u, 5000u) == -22744 && lerpRound(1000000, 32500000u, 65000000u) == 500000, "lerp halves");
        CHECK(lerpRound(7, 1u, 2u) == 4 && lerpRound(-7, 1u, 2u) == -4 && lerpRound(5, 0u, 9u) == 0, "lerp rounding");
    }

    /* output voltage table: every mV from 0.1 to 15.2 V gets the lowest code that is not under it */
    static int16_t vt[251];
    for (int k = 0; k < 251; k++) {
        vt[k] = (int16_t)(4000.0 * sin(k / 60.0) - 7000.0 + (k * 7919 % 300));
    }
    auto out = [&](uint32_t c) -> int32_t {
        return (int32_t)((c * 2500000.0 / 65536.0 - 8501.0) / 0.159824) + 12000 + codeTab(vt, 251, 8, c);
    };
    for (uint32_t mv = 100; mv <= 15200; mv++) {
        const int32_t  want = (int32_t)mv * 1000;
        const uint32_t near = (uint32_t)((want * 0.159824 + 8501.0) * 65536.0 / 2500000.0);
        const uint32_t c    = codeUp(out, want, near, 239, 65535);
        CHECK(out(c) >= want && out(c - 1) < want, "codeUp %u mV: code %u gives %d, one less %d", mv, c, out(c), out(c - 1));
    }
    CHECK(codeTab(vt, 251, 8, 65535) == vt[250], "table past the end");

    /* readback table: 2^18 uV apart, largest steps do not overflow */
    int16_t at[64];
    for (int k = 0; k < 64; k++) at[k] = (int16_t)(k & 1 ? 3900 : -3900);
    for (uint32_t uv = 0; uv < 16384000; uv += 997) {
        const double f = (uv % 262144) / 262144.0, w = (uv >> 18) & 1 ? 3900 - 7800 * f : -3900 + 7800 * f;
        CHECK(fabs(codeTab(at, 64, 18, uv) - w) <= 1.0, "at %u: %d want %f", uv, codeTab(at, 64, 18, uv), w);
    }

    /* output correction: from any start it ends inside 0.1 to 0.4 mV in two steps and stays */
    for (int32_t start = -60000; start <= 60000; start += 37) {
        double e = start;
        for (int i = 0; i < 6; i++) {
            const int32_t d = trimCodes((int32_t)e, 250, 110, 390, 238);
            CHECK(i < 3 || d == 0, "trim hunts from %d", start);
            e += d * 238.68;
        }
        CHECK(e >= 110 && e < 391, "trim from %d ends at %f", start, e);
    }

    /* the plain branches (board default since 26.299): each a low-pass on OUT+, its weight in nA per V behind */
    {
        static const int16_t none[CapLogic::kNf] = {0};
        const uint8_t was = CapLogic::g_lin;
        CapLogic::g_lin = 1u;
        CapLogic::Model m{};
        for (int i = 1; i <= 2000; i++) {
            m.step(none, 5000000, 1000, true, false, 20000, 1u, 0);
            double q = 0;
            for (int k = 0; k < CapLogic::kLin; k++) q += CapLogic::g_linW[k] * 5.0 * exp(-i * 1e-3 / (CapLogic::kLinTauUs[k] * 1e-6));
            CHECK(fabs(m.na - q) < 30 + fabs(q) * 0.02, "plain branches at %d ms: %d want %f", i, m.na, q);
        }
        CHECK(m.na > -5 && m.na < 5, "plain branches at rest: %d", m.na);
        CapLogic::g_lin = was;
    }

    CapLogic::g_lin = 0u;   /* from here the old fast branches' own curves are checked: they are still the model from 0.2 s on */
    /* output capacitor: steps against the exact curve, 1 ms steps and one long gap */
    {
        CapLogic::g_emptyX = 0u;   /* the plain branches: the faster loss under 0.2 V is the board's default, not this curve */
        static const int16_t nf[CapLogic::kNf] = {538, 538, 533, 533, 802, 802, 694, 694, 761, 761, 471, 471, 0, 0, 0, 0, 4700};   /* up = down */
        for (int gap = 0; gap < 2; gap++) {
            CapLogic::Model m{};
            double q = 0;
            m.step(nf, 5000000, 1000, true, false, 20000, 1u, 0);   /* jump: 5 V x 47 uF */
            CHECK(fabs(m.na - 5e6 * 47000 / 1000.0) < 5e6 * 47000 / 1000.0 * 0.01, "charging %d", m.na);
            const double t0 = 1e-3;
            for (int i = 1; i <= 30000; i++) {
                if (gap && i == 1000) { m.step(nf, 5000000, 3000000, true, false, 20000, 1u, 0); i += 3000; continue; }
                m.step(nf, 5000000, 1000, true, false, 20000, 1u, 0);
                const double t = t0 + i * 1e-3 - 0.5e-3;
                q = 0;
                for (int k = 0; k < 6; k++) q += nf[2 * k] * 1e-9 * (5 + 25e12 / 33554432 * 1e-6) / (CapLogic::kTauUs[k] * 1e-6) * exp(-t / (CapLogic::kTauUs[k] * 1e-6));
                CHECK(fabs(m.na - q * 1e9) < 6 + q * 1e9 * 0.02, "soak gap %d at %d ms: %d want %f", gap, i, m.na, q * 1e9);
            }
        }
        /* the tail row: 30 s and four more, each 3 x slower, against the exact curve to 10 minutes; up and down weights apart */
        {
            static const int16_t tail[CapLogic::kNf] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 330, 200, 0};
            CapLogic::Model m{};
            const double u = 5 + 25e12 / 33554432 * 1e-6;
            for (int dir = 0; dir < 2; dir++) {
                for (int i = 0; i < 12000; i++) {
                    m.step(tail, dir ? 0 : 5000000, 50000, true, false, 20000, 1u, 0);
                    const double t = (i + 0.5) * 50e-3;
                    double       want = tail[14 + dir] * u / 30 * exp(-t / 30);
                    for (int j = 0; j < CapLogic::kTail; j++) {
                        const double tau = CapLogic::kTailUs[j] * 1e-6;
                        want += (tail[14 + dir] * CapLogic::kTailQ8[j] / 256) * u / tau * exp(-t / tau);
                    }
                    if (dir) {   /* falling from where 10 minutes of rising left the branches */
                        want = -tail[15] * u * (1 - exp(-600.0 / 30)) / 30 * exp(-t / 30);
                        for (int j = 0; j < CapLogic::kTail; j++) {
                            const double tau = CapLogic::kTailUs[j] * 1e-6;
                            want -= (tail[15] * CapLogic::kTailQ8[j] / 256) * u * (1 - exp(-600.0 / tau)) / tau * exp(-t / tau);
                        }
                    }
                    CHECK(fabs(m.na - want) < 1.5 + fabs(want) * 0.02, "tail dir %d at %d: %d want %f", dir, i, m.na, want);
                }
            }
        }
        CapLogic::Model d{};
        for (int i = 0; i < 100; i++) d.step(nf, 5000000, 1000, false, false, 20000, 1u, 0);
        CHECK(d.q == 0 && d.na == 0, "LDO off: nothing through the shunt");
        CHECK(d.back > 0, "LDO off: the branches still move, %d", d.back);
        CapLogic::Model r{};
        r.rest(5000000);
        for (int i = 0; i < 100; i++) r.step(nf, 5000000, 1000, true, false, 20000, 1u, 0);
        CHECK(r.na == 0 && r.back == 0 && r.q == 0, "started at rest at 5 V: nothing flows, %d %d", r.na, r.back);
        CHECK(CapLogic::clean(-10600, -30000, true) == 0 && CapLogic::clean(2000, 1500, false) == 500, "floor");

        /* 6 to 12 V at up to 1 V/ms and back, a DUT of 150 uA, the capacitor behind 1.3 R: the DUT's current stays */
        static const CapLogic::Band band = {0, 100, 300, {20000, 8000, 500}, 60000, -100000, 30, 6u};
        for (int off = 0; off < 3; off++) {
            CapLogic::Model m2{};
            CapLogic::Clean c{};
            const double C = 46e-6, tau = 60e-6, h = 1e-5;
            double vo = 0, vc = 0, dut = 150e-6, worst = 0;
            static const int16_t only[CapLogic::kNf] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 4600};
            for (int ms = 0; ms < 3000; ms++) {
                double sv = 0, si = 0; bool mov = false; double sd = 0;
                for (int k = 0; k < 100; k++) {
                    const double goal = ms < 1000 ? 6 : ms < 2000 ? 12 : off == 2 ? 3 : 9, dv = goal - vo, lim = ms < 1000 ? 1 : 0.8;
                    vo += fmin(fmax(dv * 0.004, -lim * 0.01), lim * 0.01); mov = mov || fabs(dv) > 0.02; if (off == 2 && ms >= 2000) dut = 150e-6 * vo / 12; sd += dut;
                    const double i = (vo - vc) / tau * C;
                    vc += i / C * h;
                    const double all = i + dut, fl = -100e-6;   /* 2: from 12 to 3 V in LOW, which reads no lower */
                    sv += vo; si += off == 2 && ms >= 2000 && all < fl ? fl : all;
                }
                if (off == 1 && ms == 1005) dut = 8e-3;   /* a load that comes in the middle of the ramp is seen */
                const double want = sd / 100 * 1e9;   /* the DUT's mean over the step */
                m2.step(only, (int32_t)(sv * 1e4), 1000, true, mov, 1000, 200000u, 60);
                c.step((int32_t)(si * 1e7), true, off == 2 && ms >= 2000, false, mov, m2, band, 1000u);
                if (ms > 800 && !(off && ms > 1003 && ms < 1030)) worst = fmax(worst, fabs(c.na - want));
            }
            CHECK(worst < (off == 1 ? 900000 : 5000), "ramp %d: worst %.0f nA", off, worst);
            printf("  ramp %d: worst %.0f nA\n", off, worst);
        }
        CapLogic::Model z{};
        CapLogic::Clean f{};
        for (int i = 0; i < 100; i++) f.step(5000, true, true, false, false, z, band, 1000u);
        z.tailUs = 1000; z.na = -7000000; z.moveUv = -100000;
        f.step(-100000, true, true, false, false, z, band, 1000u);
        CHECK(abs(f.na - 5000) < 20, "falling: the last reading stays, %d", f.na);

        /* Soak band. The real capacitor soaks more than the model says: a quarter more where it rises, 60 % more where it
         * falls (the board's table, [V] capraw on raw-9 to raw-12). Nothing is on the posts, the reading before the step is
         * 7 nA. Passes:
         *   0  2 to 7 V                 1  the band off: the miss shows, so the test would see it
         *   2  2 to 7 V, 2 uA from 20 s after the step: shows at once      3  four steps of 1 V, 5 s apart
         *   4  7 to 2 V                 5  2 to 7 V with the noise of 15 V (700 nA rms per ms)
         *   6  2 to 7 V, 2 uA from the step on: shows within 2 s           7  2 to 2.2 V: the band shuts again
         *   8  15 V standing, OUT+ read with ten times its own noise (0.65 mV rms per ms): the band stays shut. Only
         *      that is checked: the table's up and down weights differ, so the model itself turns that noise into +20 nA
         *      (2 nA at the real 0.075 mV, inside the zero table) */
        static const int16_t tabNf[CapLogic::kNf] = {417, 1551, 414, -677, 554, 620, 453, 405, 850, 667, 60, 25, 680, 474, 330, 330, 0};
        int16_t moreNf[CapLogic::kNf];
        for (int i = 0; i < CapLogic::kNf; i++) moreNf[i] = (int16_t)(i % 2 ? tabNf[i] * 8 / 5 : tabNf[i] * 5 / 4);
        const int32_t savedStill = CapLogic::g_stillNf;
        /* LOW reads all of it here: at its floor the held value follows OUT+ down (a load takes less), not this test's point */
        static const CapLogic::Band soakBand = {0, 100, 300, {20000, 8000, 500}, 60000, -100000000, 30, 6u};
        for (int pass = 0; pass < 9; pass++) {
            CapLogic::g_soakPm[0] = pass == 1 ? 0 : CapLogic::kSoakUpPm;
            CapLogic::g_soakPm[1] = pass == 1 ? 0 : CapLogic::kSoakDownPm;
            CapLogic::g_stillNf   = 0;   /* the test's capacitor has no 47 uF */
            const int32_t v0 = pass == 4 ? 7000000 : pass == 8 ? 15000000 : 2000000;
            CapLogic::Model mm{}, real{};
            CapLogic::Clean c{};
            c.calmQ = (int64_t)7 * 4096;   /* it has stood at 7 nA for long */
            mm.rest(v0);
            real.rest(v0);
            unsigned rng = 12345u;
            double   worst = 0, worst01 = 0, sum = 0, sum01 = 0, at6 = 0, load = 0, load2 = 0, before = 0;
            int32_t  bandAt20 = 0, open = 0, shutAt = -1;
            int32_t  uv = v0;
            for (int ms = 0; ms < 90000; ms++) {
                int32_t goal = pass == 4 ? (ms < 5000 ? 7000000 : 2000000) : pass == 7 ? (ms < 5000 ? 2000000 : 2200000) : pass == 8 ? 15000000 : (ms < 5000 ? 2000000 : 7000000);
                if (pass == 3) goal = 2000000 + 1000000 * (ms < 5000 ? 0 : ms < 10000 ? 1 : ms < 15000 ? 2 : ms < 20000 ? 3 : 4);
                const bool mov = uv != goal;   /* the setpoint walks 1 V per ms */
                uv += goal > uv ? (goal - uv > 1000000 ? 1000000 : goal - uv) : (uv - goal > 1000000 ? -1000000 : goal - uv);
                rng = rng * 1664525u + 1013904223u;
                const int32_t u1 = (int32_t)((rng >> 16) % 121u) - 60;   /* 35 nA rms per ms */
                rng = rng * 1664525u + 1013904223u;
                const int32_t u2 = (int32_t)((rng >> 16) % 2251u) - 1125;   /* 650 uV rms per ms */
                const int32_t seen = uv + (pass == 8 ? u2 : 0);   /* what the ADC reads of OUT+ */
                mm.step(tabNf, seen, 1000, true, mov, mov ? 1000 : 3000, 200000u, 0);
                real.step(moreNf, uv, 1000, true, mov, mov ? 1000 : 3000, 200000u, 0);
                const int32_t noise = pass == 5 ? u1 * 20 : u1;
                const int32_t dut   = (pass == 2 && ms >= 25000) || (pass == 6 && ms >= 5000) ? 2000 : 0;
                c.step(real.na + 7 + noise + dut, true, true, false, mov, mm, soakBand, 1000u);
                sum += c.na;
                sum01 += c.na;
                if (ms == 25000 - 1) bandAt20 = c.soak;
                if (ms > 6000 && c.soak != 0) open++;
                if (ms > 5300 && c.soak == 0 && shutAt < 0) shutAt = ms - 5000;
                if (ms % 100 == 99) {
                    const double m01 = sum01 / 100;
                    sum01 = 0;
                    if (ms > 5300 && dut == 0) worst01 = fmax(worst01, fabs(m01 - 7));
                    if (ms == 25099) load = m01;
                }
                if (ms % 1000 == 999) {   /* means of 1 s */
                    const double m1 = sum / 1000;
                    sum = 0;
                    if (ms < 5000 && ms > 3000) before = m1;
                    if (ms == 10999) at6 = m1;
                    if (ms == 6999) load2 = m1;
                    if (ms > 3000 && dut == 0) worst = fmax(worst, fabs(m1 - 7));
                }
            }
            printf("  soak band %d: worst 1 s mean %.1f nA off, worst 0.1 s %.1f, 6 s after the step %+.1f, band at 20 s %d nA, shut after %d ms, open %d ms\n", pass,
                   worst, worst01, at6 - 7, bandAt20, shutAt, open);
            if (pass != 8) CHECK(fabs(before - 7) < (pass == 5 ? 60 : 3), "soak band %d: at rest the reading is its own, %.1f", pass, before);
            if (pass == 8) {
                CHECK(open < 100, "soak band: OUT+ noise alone opens it for %d ms of 84 s", open);
            } else if (pass == 1) {
                CHECK(at6 - 7 > 60, "soak band off: the model's miss shows, %.1f", at6 - 7);
            } else if (pass == 5) {
                CHECK(worst < 70, "soak band %d: nothing on the posts, worst 1 s mean %.1f nA off in 700 nA of noise", pass, worst);
            } else if (pass != 6) {
                CHECK(worst < 5, "soak band %d: nothing on the posts, worst 1 s mean %.1f nA off", pass, worst);
                CHECK(worst01 < 15, "soak band %d: nothing on the posts, worst 0.1 s mean %.1f nA off", pass, worst01);
            }
            if (pass == 2) {
                CHECK(fabs(load - 2007) < 60, "soak band: a 2 uA load shows whole in its first 0.1 s, %.0f", load);
            }
            if (pass == 6) {
                CHECK(fabs(load2 - 2007) < 200, "soak band: 2 uA from the step on shows within 2 s, %.0f", load2);
            }
            if (pass == 7) {
                CHECK(shutAt > 0 && shutAt < 40000, "soak band: shut again %d ms after a 0.2 V step", shutAt);
            }
        }
        CapLogic::g_soakPm[0] = CapLogic::kSoakUpPm;
        CapLogic::g_soakPm[1] = CapLogic::kSoakDownPm;
        CapLogic::g_stillNf   = savedStill;
    }

    printf(fails ? "cal_test FAILED %d\n" : "cal_test PASS\n", fails);
    return fails ? 1 : 0;
}
