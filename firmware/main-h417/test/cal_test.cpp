/* cal_test.cpp - host test of board/CalMath.h: identity, fit, inverse, ISET segments, zero-load table, against floats. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "board/CalMath.h"

using namespace CalMath;

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main()
{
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
    const uint16_t ax[5] = {0, 100, 300, 450, 1540};
    const int16_t  v[5]  = {0, 10, 20, 400, 410};
    CHECK(zeroLoad(ax, v, 5, 0) == 0, "zl 0");
    CHECK(zeroLoad(ax, v, 5, 500) == 5, "zl 0.5 V");
    CHECK(zeroLoad(ax, v, 5, 1000) == 10, "zl 1 V");
    CHECK(zeroLoad(ax, v, 5, 3750) == 210, "zl 3.75 V = %d", zeroLoad(ax, v, 5, 3750));
    CHECK(zeroLoad(ax, v, 5, 4500) == 400, "zl 4.5 V");
    CHECK(zeroLoad(ax, v, 5, 20000) == 410, "zl past the end");
    CHECK(zeroLoad(ax, v, 0, 5000) == 0, "zl empty");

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

    printf(fails ? "cal_test FAILED %d\n" : "cal_test PASS\n", fails);
    return fails ? 1 : 0;
}
