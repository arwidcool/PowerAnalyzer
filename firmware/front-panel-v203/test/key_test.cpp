/*
 * key_test.cpp - include/key_scan.h and key_logic.h on the key matrix as a circuit (key_lines.h: capacitance, pull-ups, contacts of any
 * resistance, charge from a finger; no diodes) and the POWER key against random bounce.
 */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <vector>

#include "key_fw.h"

static int s_fail;
#define CHECK(c, ...) do { if (!(c)) { s_fail++; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* Columns low with the rows of `on` driven low, no diodes: everything joined to a low row is low. */
static uint8_t columns(const bool key[R][C], int on)
{
    bool rl[R] = {}, cl[C] = {};
    rl[on] = true;
    for (bool more = true; more;) {
        more = false;
        for (int r = 0; r < R; r++) {
            for (int c = 0; c < C; c++) {
                if (key[r][c] && rl[r] != cl[c]) {
                    rl[r] = cl[c] = more = true;
                }
            }
        }
    }
    uint8_t low = 0u;
    for (int c = 0; c < C; c++) {
        low = (uint8_t)(low | (cl[c] ? 1u << c : 0u));
    }
    return low;
}

/* Three keys together, all orders, on ideal contacts: never a down of a key that is not pressed. */
static void three()
{
    long orders = 0;
    for (int a = 0; a < R * C; a++) {
        for (int b = a + 1; b < R * C; b++) {
            for (int d = b + 1; d < R * C; d++) {
                int o[3] = {a, b, d};
                do {
                    KeyLogic k{};
                    bool     key[R][C] = {};
                    uint32_t ms = 1000u;
                    auto     push = [&](uint8_t r, uint8_t c, uint8_t kind) { CHECK(kind != KeyLogic::Down || key[r][c], "keys %d %d %d: phantom %d,%d", o[0], o[1], o[2], r, c); };
                    for (int i = 0; i < 3; i++) {
                        key[o[i] / C][o[i] % C] = true;
                        for (int t = 0; t < 40; t++, ms++) {
                            k.tick(ms, push);
                            for (const int r : {1 + 2 * (t % 2), 2 + 2 * (t % 2), 0}) {
                                if (k.look((uint8_t)r, columns(key, r), 0u, 0u, ms, push)) (void)k.look((uint8_t)r, columns(key, r), 0u, 0u, ms, push);
                            }
                        }
                    }
                    orders++;
                } while (std::next_permutation(o, o + 3));
            }
        }
    }
    printf("three keys: %ld orders\n", orders);
}

static void show(const char *what, const Score &s)
{
    printf("%-52s missed %ld, twice %ld, wrong key %ld of %ld, down after %.2f ms, %.2f at most\n", what, s.fail, s.twice, s.wrong, s.n,
           s.late / (double)std::max(1l, s.n - s.fail), s.lateMax);
}

static void circuit()
{
    /* every key held 1 s: one down, one long, repeats, one up; let go: nothing more */
    for (int k = 0; k < R * C; k++) {
        const int r = k / C, c = k % C;
        Chip<Fw>  g((uint32_t)k);
        g.contact(r, c, 100.0);
        g.run(1000000u);
        g.contact(r, c, 0.0);
        g.run(400000u);
        const int rep = g.count(r, c, 4);
        CHECK(g.count(r, c, 1) == 1 && g.count(r, c, 2) == 1 && g.count(r, c, 3) == 1 && rep >= 12 && rep <= 14 && (int)g.ev.size() == 3 + rep,
              "key %d,%d: down %d up %d long %d repeat %d of %zu", r, c, g.count(r, c, 1), g.count(r, c, 2), g.count(r, c, 3), rep, g.ev.size());
    }
    /* a held key and every SOFT key over it, 1 k and 100 k */
    for (int k = C; k < R * C; k++) {
        for (int s = 0; s < C; s++) {
            Chip<Fw>  g((uint32_t)(k * 5 + s));
            const int r = k / C, c = k % C;
            g.contact(r, c, s % 2 ? 1.0 : 100.0);
            g.run(150000u);
            g.contact(0, s, 1.0);
            g.run(300000u);
            CHECK(g.count(r, c, 2) == 0 && g.count(0, s, 1) == 1, "SOFT%d over %d,%d", s + 1, r, c);
            CHECK(g.downs() == 2, "SOFT%d over %d,%d: %d keys", s + 1, r, c, g.downs());
        }
    }
    /* a shorted column: its keys silent, the others work */
    for (int bad = 0; bad < C; bad++) {
        Chip<Fw> g((uint32_t)bad);
        g.fw.scan(g).keys.dead = (uint8_t)(1u << bad);
        for (int k = 0; k < R * C; k++) {
            g.contact(k / C, k % C, 1.0);
            g.run(50000u);
            g.contact(k / C, k % C, 0.0);
            g.run(200000u);
            CHECK(g.count(k / C, k % C, 1) == (k % C == bad ? 0 : 1), "column %d shorted: key %d", bad, k);
        }
    }
    /* `keytest`: a good contact is clean, a high-ohmic and a broken one are not */
    for (int way = 0; way < 3; way++) {
        for (int k = 0; k < R * C; k++) {
            Chip<Fw> g((uint32_t)(k + 50 * way));
            g.fw.scan(g).testing = true;
            const uint32_t t0 = g.us;
            g.run(300000u, [&](uint32_t us) { g.contact(k / C, k % C, way == 2 && (us - t0) % 50000u > 35000u ? 0.0 : way == 1 ? 100.0 : 1.0); });
            const KeyQuality &q = g.fw.scan(g).q[k];
            CHECK(q.clean() == (way == 0) && (way != 1 || (q.firmPct() < 10u && q.contactPct() > 95u)) && (way != 2 || (q.breaks >= 5u && q.gapMs >= 14u && q.gapMs <= 18u)),
                  "keytest way %d key %d: contact %u firm %u breaks %u gap %u", way, k, q.contactPct(), q.firmPct(), q.breaks, q.gapMs);
        }
    }

    /* nobody presses */
    const long a = nobody<Fw>(0, 3.0, 5.0, 60, 1), b = nobody<Fw>(1, 120.0, 1.0, 20, 2), d = nobody<Fw>(1, 325.0, 1.0, 20, 3), e = nobody<Fw>(2, 1.0, 50.0, 10, 4) + nobody<Fw>(2, 2.0, 110.0, 10, 5) + nobody<Fw>(2, 3.0, 20.0, 10, 6);
    printf("nobody presses: charge of 3 V 5 times a second %ld, a finger on a SOFT key with 50 Hz %ld and %ld, with charger noise %ld keys\n", a, b, d, e);
    CHECK(a + b + d + e == 0, "false keys");

    /* presses with the finger's charge as it lands and leaves */
    for (const double kohm : {1.0, 25.0, 200.0, 500.0}) {
        for (const uint32_t duty : {100u, 60u}) {
            for (int o = 0; o < 2; o++) {
                char      t[64];
                const Score s = presses<Fw>(o ? C : 0, o ? R * C : C, o ? 4 : 16, kohm, duty, 2.5, 7);
                snprintf(t, sizeof t, "%s %4.0f k, contact %3u %%:", o ? "others" : "SOFT  ", kohm, duty);
                show(t, s);
                CHECK(s.fail == 0 && s.twice == 0 && s.wrong == 0, "%s", t);
            }
        }
    }
    const Score f = flashes<Fw>(0, C, 20, 10.0, 5);
    show("SOFT, contact in flashes of 10 to 200 us:", f);
    CHECK(f.fail == 0 && f.twice == 0 && f.wrong == 0, "flashes");
    const Score p = pairs<Fw>(1.0, 100.0, 100u, 9);
    show("all pairs, 1 k and 100 k:", p);
    CHECK(p.twice == 0 && p.wrong == 0 && p.fail == 0, "pairs");
    const Score q = quick<Fw>(40, 1.0, 11);
    show("5 SOFT keys in 0.5 s:", q);
    CHECK(q.fail == 0 && q.twice == 0, "quick");
    int again = 0;
    for (uint32_t t = 0; t < 40u; t++) {   /* the owner's SOFT2 12-27: contact gone for 130 to 170 ms in one press */
        Chip<Fw>       g(t);
        const uint32_t x = 130000u + g.rnd() % 41u * 1000u, y = x + 130000u + g.rnd() % 41u * 1000u, t0 = g.us;
        g.run(700000u, [&](uint32_t us) { g.contact(0, 1, isOn({{100u, 1500u}, {x, x + 1500u}, {y, y + 1500u}}, us - t0) ? 10.0 : 0.0); });
        again += g.count(0, 1, 1) != 1 || g.count(0, 1, 2) != 1;
    }
    CHECK(again == 0, "%d presses with gaps of 130 to 170 ms counted wrong", again);
}

/* Bounce in us steps. The interrupt runs up to `lat` us after an edge and edges inside that time are one interrupt; the
 * level it could read is not used. The task runs every 50-900 us. */
static void power()
{
    srand(1);
    int presses = 0;
    for (int trial = 0; trial < 20000; trial++) {
        PwrKeyLogic p{};
        bool        line = false;
        int         downs = 0, ups = 0;
        uint32_t    us = 5000000u, isrAt = 0u, taskAt = 0u;
        bool        pend = false;
        auto        ms   = [&] { return us / 1000u; };
        auto        edge = [&](bool l) {
            if (l != line) {
                line = l;
                if (!pend) {
                    pend  = true;
                    isrAt = us + (uint32_t)(rand() % 100);
                }
            }
        };
        auto step = [&](uint32_t n) {
            for (uint32_t i = 0; i < n; i++, us++) {
                if (pend && us >= isrAt) {
                    pend = false;
                    p.onEdge(ms());
                }
                if (us >= taskAt) {
                    taskAt = us + 50u + (uint32_t)(rand() % 850);
                    p.task(ms, [&] { return line; }, [&](uint8_t k) { downs += k == KeyLogic::Down; ups += k == KeyLogic::Up; });
                }
            }
        };
        const int n = 1 + rand() % 3;
        for (int i = 0; i < n; i++) {
            for (int dir = 1; dir >= 0; dir--) {
                for (int b = rand() % 8; b > 0; b--) {
                    edge(true);
                    step(1u + (uint32_t)(rand() % 300));
                    edge(false);
                    step(1u + (uint32_t)(rand() % 300));
                }
                edge(dir != 0);
                step(25000u);
                CHECK(p.down == (dir != 0) && downs == i + 1 && ups == i + (dir ? 0 : 1),
                      "trial %d press %d dir %d: down %d downs %d ups %d", trial, i, dir, p.down, downs, ups);
            }
            presses++;
        }
        if (s_fail > 20) {
            return;
        }
    }
    printf("power: %d presses with bounce\n", presses);
}

int main()
{
    three();
    circuit();
    power();
    printf(s_fail ? "key_test: %d FAILED\n" : "key_test: ok\n", s_fail);
    return s_fail != 0;
}
