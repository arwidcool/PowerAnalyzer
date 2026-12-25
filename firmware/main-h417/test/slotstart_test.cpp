/*
 * slotstart_test.cpp - a DAC write and a range change of our own never meet, at any count; the start by TIM4 comes at one
 * count or not at all (board/SlotLogic.h, board/MoveWait.h). Counts of 5 ns, 200 a period.
 */
#include <stdio.h>

#include "../src/board/MoveWait.h"
#include "../src/board/SlotLogic.h"

static int g_bad;
static void check(bool ok, const char *what)
{
    printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
    g_bad += !ok;
}

struct Run {
    int overlaps, changes, writes, worstChange, worstWrite, writeLost;
};

/* One ramp tick at 'tick' and pairs of samples every 400 counts from 'pair' on, the first with LOW under the limit is the one
 * at or after 'due'. gated false = as m4 was. trip: a load over the limit instead, at 'due' itself. */
static void one(int tick, int pair, int due, bool gated, bool trip, Run &r)
{
    bool     inSlot = false, slotWait = false, watch = true, blank = false;
    int      slotFrom = -1, slotTo = -1, changeFrom = -1, blankTo = -1;
    MoveWait m;
    m.start(false);
    for (int t = 0; t < 6000; t++) {
        if (inSlot && slotTo == t) {
            inSlot = false;
        }
        if (blank && blankTo == t) {
            blank = false;
        }
        const int c = t % 200;
        /* the ramp's interrupt, and TIM9's at each period while the write waits */
        if (t == tick || (slotWait && c == 20)) {
            slotWait = true;
            inSlot   = true;
            if ((!gated || SlotLogic::writeMayStart(watch, blank)) && c >= (int)CFG_SLOT_FROM_CNT && c <= (int)CFG_SLOT_TO_CNT) {
                slotWait = false;
                slotFrom = t;
                slotTo   = t - c + 200 + 143;   /* ch4's last transfer and its interrupt */
            }
        }
        const bool pairNow = t >= pair && (t - pair) % 400 == 0;
        if (m.on && (trip ? t == due : pairNow && t >= due && (!gated || SlotLogic::changeMayGo(inSlot)) && m.sample(1u, 1u, 2u, true) == MoveWait::Go::Mid)) {
            m.on       = false;
            changeFrom = t;
            blank      = true;
            blankTo    = t - c + 6 * 200;
        }
    }
    if (trip) {
        r.worstChange = changeFrom - due > r.worstChange ? changeFrom - due : r.worstChange;
        r.changes += changeFrom == due;
        r.writeLost += slotFrom < 0;
        return;
    }
    r.changes += changeFrom >= 0;
    r.writes += slotFrom >= 0;
    r.writeLost += slotFrom < 0;
    r.overlaps += slotFrom >= 0 && changeFrom >= 0 && slotFrom < blankTo && changeFrom < slotTo;
    const int first = due <= pair ? pair : pair + (due - pair + 399) / 400 * 400;
    r.worstChange = changeFrom - first > r.worstChange ? changeFrom - first : r.worstChange;
    r.worstWrite  = slotFrom - tick > r.worstWrite ? slotFrom - tick : r.worstWrite;
}

int main()
{
    Run now = {}, old = {}, trip = {};
    int n = 0;
    for (int tick = 1000; tick < 1200; tick++) {          /* every count of a period */
        for (int due = tick - 1600; due < tick + 1000; due += 1) {
            const int pair = due < 0 ? 0 : due;
            one(tick, pair, pair, true, false, now);
            one(tick, pair, pair, false, false, old);
            n++;
            if (due % 7 == 0 && due > 0) {
                one(tick, pair, due, true, true, trip);
            }
        }
    }
    char s[200];
    snprintf(s, sizeof(s), "%d pairs of a write and a change, every count: %d meet (m4: %d), each happened once: %d, %d", n, now.overlaps, old.overlaps, now.changes, now.writes);
    check(now.overlaps == 0 && old.overlaps > 0 && now.changes == n && now.writes == n, s);
    snprintf(s, sizeof(s), "a change waits %.1f us at most, a write %.1f us", now.worstChange / 200.0, now.worstWrite / 200.0);
    check(now.worstChange <= 3 * 400 && now.worstWrite <= 9 * 200, s);
    snprintf(s, sizeof(s), "a load over the limit: %d of %d not one count later, no write lost: %d", trip.changes, trip.changes, trip.writeLost);
    check(trip.worstChange == 0 && trip.writeLost == 0 && trip.changes > 0, s);

    /* Start by TIM4: any count it is tried at, any time the bus takes for each access. One start at the count wanted, or taken back. */
    int wrong = 0, started = 0, back = 0;
    for (uint32_t start = 186; start <= 206; start++) {
        for (uint32_t c = CFG_SLOT_FROM_CNT; c <= CFG_SLOT_TO_CNT; c++) {
            for (uint32_t d1 = 1; d1 < 90; d1++) {
                for (uint32_t d2 = 1; d2 < 40; d2 += 3) {
                    const uint32_t go = c + d1, look = go + d2, now4 = look % 200u;   /* CC4 let go at 'go', TIM4 read at 'look' */
                    const bool fires = go < CFG_SLOT_FIRE_CNT;                    /* the match comes after it was let go */
                    const bool sure  = SlotLogic::fireSure(c, now4, fires && look >= CFG_SLOT_FIRE_CNT + 3u);
                    const uint32_t zero = CFG_SLOT_FIRE_CNT + (uint16_t)(0u - SlotLogic::fireFrom(start));
                    if (sure) {
                        started++;
                        wrong += !fires || zero != start;
                    } else {
                        back++;
                        wrong += fires && look >= zero;   /* taken back after TIM8 asked for something */
                    }
                }
            }
        }
    }
    snprintf(s, sizeof(s), "start by TIM4: %d starts, all at the count wanted, %d taken back before anything was asked for", started, back);
    check(wrong == 0 && started > 0 && back > 0, s);
    printf(g_bad ? "FAIL %d\n" : "slotstart_test PASS\n", g_bad);
    return g_bad != 0;
}
