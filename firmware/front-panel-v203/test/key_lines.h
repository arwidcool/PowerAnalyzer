/*
 * key_lines.h - the key matrix as a circuit, for key_test.cpp: 5 rows and 5 columns with their capacitance, 40 k pull-ups, open-drain rows,
 * contacts of any resistance, a finger that couples charge into a line, Schmitt inputs, the edge flags and the interrupts of the panel.
 * Values that are not in a document are marked [I]. Times in us, volts, pF, uS (1 / MOhm); current in uA.
 */
#pragma once

#include <math.h>
#include <stdint.h>
#include <string.h>
#include <random>
#include <vector>

#include "board_config.h"

constexpr int R = CFG_KEY_ROWS, C = CFG_KEY_COLS, N = R + C;
constexpr double kVdd = 3.3, kDt = 2.0;
constexpr double kFall = 1.20, kRise = 1.35;   /* DS Table 4-19, FT pin at 3.3 V: VIL up to 1.03 V, VIH from 1.63 V, hysteresis 90 mV; the middle */

struct Lines {
    double  pf[N], v[N], pull[N];      /* node = row 0-4, column 5-9; pull in uS, 0 = none */
    bool    on[R] = {};                /* the row is driven low */
    double  key[R][C] = {};            /* contact, uS */
    double  finger[N] = {}, vf = 0.0, vfWas = 0.0;   /* coupling in pF, the finger's voltage */
    double  cross = 1.5;               /* pF between a row and a column at a key, and between columns next to each other [I] */
    bool    high[C];
    uint8_t flags = 0u;                /* EXTI INTFR, columns */
    bool    moved = true;              /* something changed: solve; else the lines stand */

    Lines()
    {
        for (int i = 0; i < N; i++) {
            pf[i] = 45.0;              /* about 10 cm of track, 5 pads and the pin's 5 pF [I] */
            v[i] = kVdd;
            pull[i] = 25.0;            /* 40 k, DS Table 4-19 */
        }
        for (bool &h : high) h = true;
    }
    void step()
    {
        const bool shake = vf != vfWas;
        if (!moved && !shake) return;
        double was[N];
        memcpy(was, v, sizeof v);
        for (int pass = 0; pass < 12; pass++) {
            double most = 0.0;
            for (int i = 0; i < N; i++) {
                double c = pf[i] + finger[i], num = c * was[i] + finger[i] * (vf - vfWas), den = c;
                num += kDt * pull[i] * kVdd;
                den += kDt * pull[i];
                if (i < R && on[i]) den += kDt * 2e4;   /* 50 Ohm */
                for (int j = i < R ? R : 0; j < (i < R ? N : R); j++) {
                    const double g = i < R ? key[i][j - R] : key[j][i - R];
                    num += (kDt * g + cross) * v[j] + cross * (was[i] - was[j]);
                    den += kDt * g + cross;
                }
                for (int j = i - 1; j <= i + 1; j += 2) {
                    if (i >= R && j >= R && j < N) {
                        num += cross * (v[j] + was[i] - was[j]);
                        den += cross;
                    }
                }
                double x = num / den;
                x = x < -0.3 ? -0.3 : x > kVdd + 0.3 ? kVdd + 0.3 : x;   /* protection diodes, RM figure 10-1 */
                most = fmax(most, fabs(x - v[i]));
                v[i] = x;
            }
            if (most < 1e-4) break;
        }
        vfWas = vf;
        double most = 0.0;
        for (int i = 0; i < N; i++) most = fmax(most, fabs(v[i] - was[i]));
        moved = most > 1e-4;
        for (int c = 0; c < C; c++) {
            if (high[c] && v[R + c] < kFall) { high[c] = false; flags = (uint8_t)(flags | (1u << c)); }
            else if (!high[c] && v[R + c] > kRise) high[c] = true;
        }
    }
    /* a charge at once: volts on a line that floats alone */
    void hit(int node, double dv)
    {
        v[node] = fmax(-0.3, fmin(kVdd + 0.3, v[node] + dv));
        moved = true;
    }
    uint8_t low() const { uint8_t m = 0u; for (int c = 0; c < C; c++) if (!high[c]) m = (uint8_t)(m | (1u << c)); return m; }
};

struct Ev { int r, c, kind; uint32_t ms, us; };

/* The chip around the key code: pins, one ADC group as a clock, one interrupt level with 2 to 8 us to the handler. Fw has begin(), tick(),
 * done(), edge() and calls the rest. */
template <typename Fw>
struct Chip {
    Lines           l;
    Fw              fw;
    std::mt19937    rnd;
    uint32_t        us = 0u, adcAt = 0u, lateTo = 0u;
    bool            adc = false, open = false, tickDue = false;
    std::vector<Ev> ev;

    explicit Chip(uint32_t seed) : rnd(seed) { memset(&fw, 0, sizeof fw); fw.begin(*this); run(5000u + rnd() % 5000u); ev.clear(); }
    uint32_t ms() const { return 1000u + us / 1000u; }
    void     push(int r, int c, int kind) { ev.push_back({r, c, kind, ms(), us}); }

    /* the pins */
    void rowPull(int r) { l.on[r] = false; l.pull[r] = 25.0; l.moved = true; }
    void rowOn(int r) { l.on[r] = true; l.pull[r] = 0.0; l.moved = true; }
    void rowOff(int r) { l.on[r] = false; l.pull[r] = 0.0; l.moved = true; }
    void pull(bool on) { for (int c = 0; c < C; c++) l.pull[R + c] = on ? 25.0 : 0.0; l.moved = true; }
    uint8_t low() { return l.low(); }
    void     group(uint8_t n, bool = false) { adc = true; adcAt = us + 20u * n; }
    uint32_t edge() { return l.flags; }

    void step()
    {
        l.step();
        us += (uint32_t)kDt;
        if (us % 1000u < (uint32_t)kDt) tickDue = true;
        const bool adcDue = adc && us >= adcAt, edgeDue = open && l.flags != 0u;
        if (!tickDue && !adcDue && !edgeDue) { lateTo = 0u; return; }
        if (lateTo == 0u) lateTo = us + 2u + rnd() % 6u;
        if (us < lateTo) return;
        lateTo = 0u;
        if (tickDue) { tickDue = false; fw.tick(*this); }
        else if (adcDue) { adc = false; fw.done(*this); }
        else fw.edge(*this);
    }
    template <typename Each>
    void run(uint32_t dur, Each each) { for (const uint32_t end = us + dur; us < end;) { each(us); step(); } }
    void run(uint32_t dur) { run(dur, [](uint32_t) {}); }
    void contact(int r, int c, double kohm) { const double g = kohm > 0.0 ? 1000.0 / kohm : 0.0; if (l.key[r][c] != g) { l.key[r][c] = g; l.moved = true; } }
    int  count(int r, int c, int kind) const { int n = 0; for (const Ev &e : ev) n += e.r == r && e.c == c && e.kind == kind; return n; }
    int  downs() const { int n = 0; for (const Ev &e : ev) n += e.kind == 1; return n; }
};

struct Score { long n = 0, fail = 0, twice = 0, wrong = 0; double late = 0.0, lateMax = 0.0; };

/* One contact as pieces, us. */
struct Piece { uint32_t from, to; };
inline bool isOn(const std::vector<Piece> &p, uint32_t t) { for (const Piece &q : p) if (t >= q.from && t < q.to) return true; return false; }

/* A press of dur us: bounce of 3 ms at both ends, in between contact for duty % in pieces of 0.05 to 3 ms. */
inline std::vector<Piece> press(std::mt19937 &g, uint32_t dur, uint32_t duty)
{
    std::vector<Piece> p;
    for (uint32_t at = 0u; at < dur;) {
        const bool     end = at < 3000u || at + 3000u > dur;
        const uint32_t len = 50u + g() % (end ? 500u : 2950u);
        if (g() % 100u < (end ? (duty + 1u) / 2u : duty)) p.push_back({at, at + len});
        at += len;
    }
    return p;
}

/* Single presses on every key, a finger with charge: a jump of +-dv V on the key's own two lines as it lands and as it leaves. */
template <typename Fw>
Score presses(int from, int to, int each, double kohm, uint32_t duty, double dv, uint32_t seed)
{
    Score s;
    for (int k = from; k < to; k++) {   /* keys 0-4 are SOFT1 to 5 */
        for (int t = 0; t < each; t++) {
            Chip<Fw>  g(seed + (uint32_t)(k * 1000 + t));
            const int r = k / C, c = k % C;
            const uint32_t dur = 60000u + g.rnd() % 90000u, t0 = g.us;
            const std::vector<Piece> p = press(g.rnd, dur, duty);
            uint32_t hits[4] = {g.rnd() % 2000u, g.rnd() % 3000u, dur + g.rnd() % 2000u, dur + 200000u + g.rnd() % 60000u};
            g.run(dur + 300000u, [&](uint32_t us) {
                g.contact(r, c, isOn(p, us - t0) ? kohm : 0.0);
                for (uint32_t &h : hits) if (dv != 0.0 && h != 0u && us - t0 >= h) { const double x = g.rnd() % 2u ? dv : -dv; g.l.hit(R + c, x); g.l.hit(r, x); h = 0u; }
            });
            s.n++;
            const int d = g.count(r, c, 1);
            s.fail += d == 0 && !p.empty();
            s.twice += d > 1;
            s.wrong += g.downs() - d;
            if (d != 0) for (const Ev &e : g.ev) if (e.kind == 1 && e.r == r && e.c == c && e.us >= t0 + p[0].from) { const double x = (e.us - (t0 + p[0].from)) / 1000.0; s.late += x; s.lateMax = fmax(s.lateMax, x); break; }
        }
    }
    return s;
}

/* Nobody presses. what 0: jumps of -dv V, `rate` a second, on one column each; 1: a finger lies on SOFT key c, 3 pF, 50 Hz of dv V peak;
 * 2: the same finger with a charger's noise of rate kHz, dv V peak on the line. Key downs in `sec` seconds. */
template <typename Fw>
long nobody(int what, double dv, double rate, int sec, uint32_t seed)
{
    long n = 0;
    for (int s = 0; s < sec; s++) {
        Chip<Fw>  g(seed + (uint32_t)s);
        const int c = (int)(g.rnd() % (uint32_t)C);
        std::exponential_distribution<double> gap(rate / 1e6);
        double next = g.us + gap(g.rnd);
        const double ph = g.rnd() % 1000u;
        if (what != 0) { g.l.finger[R + c] = 3.0; g.l.finger[0] = 3.0; }
        g.run(1000000u, [&](uint32_t us) {
            if (what == 0) { if (us >= next) { g.l.hit(R + (int)(g.rnd() % (uint32_t)C), -dv); next = us + gap(g.rnd); } }
            else if (what == 1) g.l.vf = dv * sin(6.2831853 * 50e-6 * us + ph);
            else g.l.vf = dv * 51.0 / 3.0 * sin(6.2831853 * rate * 1e-3 * us + ph);
        });
        n += g.downs();
    }
    return n;
}

/* Every pair of keys, the second 40 ms after the first, both let go. */
template <typename Fw>
Score pairs(double ka, double kb, uint32_t duty, uint32_t seed)
{
    Score s;
    for (int a = 0; a < R * C; a++) {
        for (int b = 0; b < R * C; b++) {
            if (a == b) continue;
            Chip<Fw>       g(seed + (uint32_t)(a * 25 + b));
            const uint32_t t0 = g.us;
            const std::vector<Piece> p = press(g.rnd, 120000u, duty), q = press(g.rnd, 120000u, duty);
            g.run(400000u, [&](uint32_t us) {
                g.contact(a / C, a % C, isOn(p, us - t0) ? ka : 0.0);
                g.contact(b / C, b % C, us - t0 >= 40000u && isOn(q, us - t0 - 40000u) ? kb : 0.0);
            });
            const int da = g.count(a / C, a % C, 1), db = g.count(b / C, b % C, 1);
            s.n += 2;
            s.fail += (da == 0) + (db == 0);
            s.twice += (da > 1) + (db > 1);
            s.wrong += g.downs() - da - db;
        }
    }
    return s;
}

/* Different SOFT keys one after another, 60 ms contact, 40 ms apart. */
template <typename Fw>
Score quick(int n, double kohm, uint32_t seed)
{
    Score s;
    for (int t = 0; t < n; t++) {
        Chip<Fw>       g(seed + (uint32_t)t);
        const uint32_t t0 = g.us;
        const int      a = (int)(g.rnd() % 5u);
        g.run(700000u, [&](uint32_t us) { for (int i = 0; i < 5; i++) g.contact(0, (a + i) % C, us - t0 >= i * 100000u && us - t0 < i * 100000u + 60000u ? kohm : 0.0); });
        for (int c = 0; c < C; c++) { s.n++; s.fail += g.count(0, c, 1) == 0; s.twice += g.count(0, c, 1) > 1; }
    }
    return s;
}

/* A very light touch of 100 ms: the contact flashes for 10 to 200 us, every 0.3 to 3 ms. */
template <typename Fw>
Score flashes(int from, int to, int each, double kohm, uint32_t seed)
{
    Score s;
    for (int k = from; k < to; k++) {
        for (int t = 0; t < each; t++) {
            Chip<Fw>           g(seed + (uint32_t)(k * 1000 + t));
            std::vector<Piece> p;
            for (uint32_t at = 0u; at < 100000u; at += 300u + g.rnd() % 2700u) p.push_back({at, at + 10u + g.rnd() % 190u});
            const uint32_t t0 = g.us;
            g.run(400000u, [&](uint32_t us) { g.contact(k / C, k % C, isOn(p, us - t0) ? kohm : 0.0); });
            const int d = g.count(k / C, k % C, 1);
            s.n++;
            s.fail += d == 0;
            s.twice += d > 1;
            s.wrong += g.downs() - d;
        }
    }
    return s;
}
