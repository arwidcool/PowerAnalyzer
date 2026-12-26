/* resume_test.cpp - include/resume_rule.h: when the instrument may switch itself on again, and when not. The whole thing with the
 * charger and the main board is in main-h417/test/pd_test.cpp, the real Power.cpp and Link.cpp in leds_test. */
#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "resume_rule.h"

using namespace ResumeRule;

static int g_fail;
static void check(bool ok, const char *what) { printf("  %-4s %s\n", ok ? "PASS" : "FAIL", what); if (!ok) g_fail++; }
static uint32_t rnd() { static uint32_t x = 88172645u; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return x; }
static Nv marks(uint32_t t, uint8_t op = Ours) { Nv v = {}; (void)arm(v, op, true, true, t); return v; }

int main()
{
    const uint32_t T = 1766730000u;
    {
        bool in = true, out = true, gone = true;
        for (uint32_t t : {T, 0u, 5u, 0xFFFFu, 0x10000u, 0xFFFFFFFEu}) {
            for (uint32_t age = 0; age < 200000u; age++) {
                Nv v = marks(t);
                const Decision d = decide(v, true, Running, t + age, true);
                (age <= kMarkS ? in : out) &= d == (age <= kMarkS ? SwitchOn : StayOff);
                gone &= v.r[0] == 0u && !marked(v);
                Nv w = v;
                gone &= decide(w, true, Running, t + age, true) == StayOff;   /* once */
            }
        }
        check(in, "mark 0 to 4 s old: on");
        check(out, "older, up to two days: off");
        check(gone, "the mark is gone after it, a second start stays off");
        Nv v = marks(T);
        check(decide(v, true, Running, T - 1u, true) == StayOff, "clock set back: off");
    }
    {
        Nv v = {};
        check(decide(v, true, Running, T, true) == StayOff, "no mark: off");
        v = marks(T);
        check(decide(v, false, Running, T, true) == StayOff && !marked(v), "watchdog, software, pin or low-power reset: not on by the mark, mark gone");
        v = marks(T);
        check(decide(v, true, Dead, T, true) == StayOff && !marked(v), "clock not running: off, mark gone");
        v = marks(T);
        check(decide(v, true, Starting, T, true) == Wait && marked(v) && decide(v, true, Running, T, false) == Wait && marked(v), "clock or input not known yet: waits, mark stays");
        check(decide(v, true, Running, T + 5u, false) == StayOff && !marked(v), "input never came: off after 4 s, mark gone");
        v = marks(T);
        check(expire(v, true, T + 4u) == false && expire(v, true, T + 5u) && !marked(v), "no cut came: mark gone after 4 s");
    }
    {
        uint32_t on = 0;
        for (uint32_t i = 0; i < 50000000u; i++) {   /* garbage, half of it with the right magic */
            Nv v;
            for (uint16_t &x : v.r) x = (uint16_t)rnd();
            if (i & 1u) v.r[0] = kMagic;
            on += decide(v, true, Running, T, true) == SwitchOn;
        }
        check(on == 0u, "50 million times garbage in the registers: off");
        bool flip = true;
        for (int b = 0; b < 64; b++) {
            Nv v = marks(T);
            v.r[b / 16] ^= (uint16_t)(1u << (b % 16));
            flip &= decide(v, true, Running, T, true) == StayOff;
        }
        check(flip, "any one bit of the mark wrong: off");
    }
    {
        Nv v = {};
        check(arm(v, Ours, false, true, T) == IsOff && !marked(v), "off: no mark");
        check(arm(v, Ours, true, false, T) == NoClock && !marked(v), "clock not running: no mark");
        check(arm(v, 7u, true, true, T) == Forgotten && !marked(v), "unknown order: no mark");
        v = marks(T);
        check(arm(v, Forget, true, true, T) == Forgotten && !marked(v), "forget: mark gone");
        v = marks(T);
        (void)decide(v, true, Running, T + 2u, true);
        bool no = true, yes = true;
        for (uint32_t t = 2u; t < 400u; t++) {
            Nv w = v;
            const Answer a = arm(w, Ours, true, true, T + t);
            (t < 2u + kQuietS ? no : yes) &= a == (t < 2u + kQuietS ? TooSoon : Armed) && marked(w) == (a == Armed);
        }
        check(no, "our own reset within 60 s of the last start by a mark: refused, no mark");
        check(yes, "after that: allowed");
        int back = 0;
        uint32_t t = T;
        v = {};
        for (int i = 0; i < 50; i++, t += 7u) {   /* a charger that resets itself for ever */
            if (arm(v, Chargers, true, true, t) == Armed && decide(v, true, Running, t + 1u, true) == SwitchOn) back++;
            else break;
        }
        check(back == kMax, "the charger's own resets in a row: 3 starts, then off");
        check(arm(v, Chargers, true, true, t + 100u) == Armed, "a minute later: again");
    }
    {   /* the supply goes while the registers are being written, in the order of Power.cpp */
        bool ok = true;
        const int order[7] = {4, 5, 6, 1, 2, 3, 0};
        for (int k = 0; k <= 7; k++) {
            Nv old = {}, now = marks(T), mix = old;
            for (int i = 0; i < k; i++) mix.r[order[i]] = now.r[order[i]];
            ok &= decide(mix, true, Running, T + 1u, true) == (k == 7 ? SwitchOn : StayOff);
        }
        check(ok, "half written mark: off");
    }
    printf(g_fail ? "resume_test: %d FAILED\n" : "resume_test: ok\n", g_fail);
    return g_fail != 0;
}
