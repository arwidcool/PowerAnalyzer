/* slot_test.cpp - board/SlotLogic.h: the reader of a stream whose DAC writes now and then lose or add a word, on a model of
 * TIM9 and both DMA positions. No sample taken after a slip may reach the reader, none before it is lost, and the reader
 * keeps up. Then the restart limit, the start's phase. */
#include <stdint.h>
#include <stdio.h>

#include "board/SlotLogic.h"

using SlotLogic::Look;

static int g_fail;
#define CHECK(c, ...) do { if (!(c)) { if (g_fail++ < 12) { printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static uint32_t s_rnd = 1u;
static uint32_t rnd(uint32_t n) { s_rnd = s_rnd * 1664525u + 1013904223u; return (uint32_t)(((uint64_t)s_rnd * n) >> 32); }

constexpr uint32_t kP = 200u, kAsk = 126u, kLand = 200u - 2u;   /* counts of a period: TX DMA moves, the word is in */

struct Stream {   /* time in counts. slip: from frame slipAt on the RX position is off by 'by' */
    uint64_t t;
    uint32_t slipAt;
    int32_t  by;
    uint32_t tx() const { return (uint32_t)(t / kP) + (t % kP >= kAsk + 12u ? 1u : 0u); }
    /* one word in 1024 lands up to 115 counts late: the core held the RAM. Not right after a slip: one word too many and one
     * late at the same look read as right, on the unit about 1 in 10^10 writes. Not covered, before 12-24 neither. */
    static uint32_t late(uint32_t n) { const uint32_t h = (n * 2654435761u) >> 16; return h % 1024u == 0u ? 1u + h / 1024u : 0u; }
    uint32_t landed() const
    {
        const uint32_t n = (uint32_t)(t / kP) + (t % kP >= kLand ? 1u : 0u);   /* word n lands at kP * (n - 1) + kLand */
        return n <= slipAt && t < (uint64_t)kP * (n - 1u) + kLand + late(n) * 115u / 64u ? n - 1u : n;
    }
    uint32_t rx() const { return landed() + (landed() > slipAt ? (uint32_t)by : 0u); }
};

static void run(uint32_t passCnt, int32_t by, bool slips)
{
    Stream s{(uint64_t)kP * 1000u, 0xFFFFFFFFu, by};
    SlotLogic::Sure sure{};
    SlotLogic::Late lateLook{};
    uint32_t writes = 0u, rd = s.landed(), longest = 0u;
    sure.begin(rd, 0u);
    uint64_t next = s.t + 20000u, doneAt = 0u;
    bool     open = false, moved = false;
    uint32_t bad = slips ? 20u + rnd(60u) : 0xFFFFFFFFu;
    for (uint32_t pass = 0u; pass < 4000u && !moved; pass++) {
        const uint64_t to = s.t + passCnt / 2u + rnd(passCnt);
        while (s.t < to) {   /* interrupts: a write each 100 us, its end about 330 counts after its period began */
            if (!open && next <= to) {
                s.t    = next;
                open   = true;
                writes++;
                doneAt = (s.t / kP + 1u) * kP + 123u + 10u + rnd(400u);   /* the interrupt comes up to 2 us late */
                if (writes == bad) {
                    s.slipAt = (uint32_t)(s.t / kP) + 1u;   /* the frame right after the write */
                }
                next += 20000u;
            } else if (open && doneAt <= to) {
                s.t  = doneAt;
                open = false;
            } else {
                s.t = to;
            }
        }
        for (uint32_t k = 0u; k < 4u; k++) {   /* four looks a pass at most, as Acq consume() does */
            const uint32_t c = (uint32_t)(s.t % kP), behind = (s.tx() - s.rx()) & 0x3FFFu;
            const Look     l = lateLook.see(SlotLogic::look(c, c + 6u, c + 6u < kP, behind), behind, (uint32_t)(s.t / kP));
            CHECK(l != Look::Moved || s.landed() > s.slipAt, "right samples called moved at count %u, behind %u", c, behind);
            moved = moved || l == Look::Moved;
            if (!moved) {
                sure.see(l, s.landed(), writes, open);
            }
            s.t += 150u + rnd(300u);
        }
        if (moved) {
            break;
        }
        if ((int32_t)(sure.to - rd) > 0) {
            CHECK(sure.to <= s.slipAt, "sample %u read, all from %u on are moved", sure.to - 1u, s.slipAt);
            rd = sure.to;
        }
        longest = s.landed() - rd > longest ? s.landed() - rd : longest;
    }
    CHECK(moved == slips, "slip %d of %d not seen", (int)by, (int)slips);
    CHECK(longest < 10000u, "the reader fell %u frames behind", longest);
}

int main()
{
    for (uint32_t c = 0u; c < 200u; c++) {
        const Look eq = SlotLogic::look(c, c, true, 0u), one = SlotLogic::look(c, c, true, 1u);
        CHECK(eq != Look::Moved && (one != Look::Moved || (c >= 25u && c <= 118u)), "count %u", c);
        CHECK(SlotLogic::look(c, c, false, 5u) == Look::Unsure, "over a period's end");
    }
    uint32_t n = 0u;
    for (uint32_t k = 0u; k < 3000u; k++) {
        const uint32_t pass = 20000u + rnd(180000u);   /* 0.1 to 1 ms */
        run(pass, 0, false);
        run(pass, 1, true);
        run(pass, -1, true);
        run(pass, 3, true);
        n += 4u;
    }
    printf("  %u streams: no moved sample read, none called moved that was right\n", n);

    SlotLogic::Late x{};
    CHECK(x.see(Look::Moved, 1u, 7u) == Look::Unsure && x.see(Look::Moved, 1u, 7u) == Look::Unsure && x.see(Look::Moved, 1u, 8u) == Look::Unsure &&
          x.see(Look::Moved, 1u, 12u) == Look::Moved, "one behind in three periods");
    x = {};
    CHECK(x.see(Look::Moved, 1u, 7u) == Look::Unsure && x.see(Look::Right, 0u, 8u) == Look::Right && x.see(Look::Moved, 1u, 9u) == Look::Unsure, "a late word");
    CHECK(x.see(Look::Moved, 0x3FFFu, 9u) == Look::Moved && x.see(Look::Moved, 2u, 9u) == Look::Moved, "one too many, two lost: at once");

    SlotLogic::Slips s{};
    CHECK(!s.tooMany(5u) && !s.tooMany(1000u) && s.tooMany(2000u), "three in a minute");
    s = {};
    CHECK(!s.tooMany(5u) && !s.tooMany(50000u) && !s.tooMany(70000u) && !s.tooMany(120000u), "apart");
    CHECK(SlotLogic::startRight(-3) && SlotLogic::startRight(-1) && SlotLogic::startRight(-8) && SlotLogic::startRight(6) && !SlotLogic::startRight(7) && !SlotLogic::startRight(-9), "phase");

    printf(g_fail ? "SLOT FAIL: %d\n" : "SLOT PASS\n", g_fail);
    return g_fail != 0;
}
