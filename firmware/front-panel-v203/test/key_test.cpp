/*
 * key_test.cpp - include/key_logic.h against a model of the matrix wiring (no diodes: every closed key joins its row
 * and column, currents take any path) and against random POWER key bounce.
 */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "key_logic.h"

static int s_fail;
#define CHECK(c, ...) do { if (!(c)) { s_fail++; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static constexpr int R = CFG_KEY_ROWS, C = CFG_KEY_COLS;

/* Columns low in each step: ROW1 always driven low, one more row in steps 1-4. */
static void readAll(const bool key[R][C], uint8_t low[R])
{
    for (int step = 0; step < R; step++) {
        bool rl[R] = {}, cl[C] = {};
        rl[0]      = true;
        rl[step]   = true;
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
        low[step] = 0u;
        for (int c = 0; c < C; c++) {
            low[step] = (uint8_t)(low[step] | (cl[c] ? 1u << c : 0u));
        }
    }
}

struct Ev { int r, c, kind; uint32_t ms; };

struct Rig {
    KeyLogic        k{};
    bool            key[R][C] = {};
    uint32_t        ms = 1000u;
    std::vector<Ev> ev;
    void run(uint32_t dur)
    {
        for (uint32_t end = ms + dur; ms != end; ms += 2u) {
            uint8_t low[R];
            readAll(key, low);
            k.scan(low, ms, [&](uint8_t r, uint8_t c, uint8_t kind) { ev.push_back({r, c, kind, ms}); });
        }
    }
    int count(int r, int c, int kind) const
    {
        int n = 0;
        for (const Ev &e : ev) {
            n += e.r == r && e.c == c && e.kind == kind;
        }
        return n;
    }
};

static void matrix()
{
    /* every key alone: one down, one up, on the right id, nothing else */
    for (int r = 0; r < R; r++) {
        for (int c = 0; c < C; c++) {
            Rig g;
            g.key[r][c] = true;
            g.run(100);
            g.key[r][c] = false;
            g.run(100);
            CHECK(g.ev.size() == 2u && g.count(r, c, KeyLogic::Down) == 1 && g.count(r, c, KeyLogic::Up) == 1,
                  "key %d,%d: %zu events", r, c, g.ev.size());
        }
    }
    /* a held key, then every SOFT key pressed over it: no false up of the held key, no wrong key */
    for (int r = 1; r < R; r++) {
        for (int c = 0; c < C; c++) {
            for (int s = 0; s < C; s++) {
                Rig g;
                g.key[r][c] = true;
                g.run(100);
                g.key[0][s] = true;
                g.run(300);
                CHECK(g.count(r, c, KeyLogic::Up) == 0, "SOFT%d over %d,%d: false up", s + 1, r, c);
                CHECK(g.count(0, s, KeyLogic::Down) == 1, "SOFT%d over %d,%d: no down", s + 1, r, c);
                g.key[0][s] = false;
                g.run(100);
                g.key[r][c] = false;
                g.run(100);
                CHECK(g.count(r, c, KeyLogic::Down) == 1 && g.count(r, c, KeyLogic::Up) == 1 &&
                      g.count(0, s, KeyLogic::Up) == 1, "SOFT%d over %d,%d: bad end", s + 1, r, c);
                for (const Ev &e : g.ev) {
                    CHECK((e.r == r && e.c == c) || (e.r == 0 && e.c == s), "SOFT%d over %d,%d: phantom %d,%d", s + 1, r, c, e.r, e.c);
                }
            }
        }
    }
    /* any three keys together: never a Down for a key that is not pressed */
    long combos = 0;
    for (int a = 0; a < R * C; a++) {
        for (int b = a + 1; b < R * C; b++) {
            for (int d = b + 1; d < R * C; d++) {
                int       o[3] = {a, b, d};
                const int perm[6][3] = {{0, 1, 2}, {0, 2, 1}, {1, 0, 2}, {1, 2, 0}, {2, 0, 1}, {2, 1, 0}};
                for (const auto &p : perm) {
                    Rig g;
                    for (int i = 0; i < 3; i++) {
                        g.key[o[p[i]] / C][o[p[i]] % C] = true;
                        g.run(40);
                    }
                    for (const Ev &e : g.ev) {
                        const int id = e.r * C + e.c;
                        CHECK(e.kind != KeyLogic::Down || id == a || id == b || id == d, "keys %d %d %d: phantom %d", o[p[0]], o[p[1]], o[p[2]], id);
                    }
                    combos++;
                }
            }
        }
    }
    /* a shorted column: its keys silent, the others work */
    for (int bad = 0; bad < C; bad++) {
        Rig g;
        g.k.dead = (uint8_t)(1u << bad);
        for (int r = 0; r < R; r++) {
            for (int c = 0; c < C; c++) {
                g.key[r][c] = true;
                for (int i = 0; i < 20; i++) {
                    uint8_t low[R];
                    readAll(g.key, low);
                    for (auto &l : low) {
                        l = (uint8_t)(l | (1u << bad));
                    }
                    g.k.scan(low, g.ms += 2u, [&](uint8_t rr, uint8_t cc, uint8_t kind) { g.ev.push_back({rr, cc, kind, g.ms}); });
                }
                g.key[r][c] = false;
                g.run(40);
                CHECK(g.count(r, c, KeyLogic::Down) == (c == bad ? 0 : 1), "column %d shorted: key %d,%d", bad, r, c);
            }
        }
    }
    /* long press and repeat still come */
    Rig g;
    g.key[2][2] = true;
    g.run(1000);
    CHECK(g.count(2, 2, KeyLogic::Long) == 1 && g.count(2, 2, KeyLogic::Repeat) >= 10, "long %d repeat %d",
          g.count(2, 2, KeyLogic::Long), g.count(2, 2, KeyLogic::Repeat));
    printf("matrix: %ld three-key orders\n", combos);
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
    matrix();
    power();
    printf(s_fail ? "key_test: %d FAILED\n" : "key_test: ok\n", s_fail);
    return s_fail != 0;
}
