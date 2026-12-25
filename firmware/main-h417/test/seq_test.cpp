// Host test: the sequence (board/SeqLogic.h), tick by tick against the exact value.
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <initializer_list>
#include "board/SeqLogic.h"
using namespace SeqLogic;
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
static Item item(uint8_t shape, uint16_t code, uint32_t ramp, uint32_t hold) 
{
    Item it = {};
    it.shape = shape; it.code = code; it.iset = 100; it.ua = 500000; it.ramp = ramp; it.hold = hold;
    return it;
}

int main()
{
    // the packed step gives back what was put in, at the largest values too, and no field touches another
    for (uint32_t mv : {0u, 1u, 1023u, 1024u, 3300u, CFG_VOUT_MAX_MV}) for (uint32_t ua : {1u, CFG_ISET_MAX_MA * 1000u}) for (uint32_t stop : {0u, CFG_ISET_MAX_MA * 1000u})
        for (uint32_t t : {0u, CFG_SEQ_MAX_TICKS}) for (uint8_t shape = 0; shape < kShapes; shape++) {
            Item it = item(shape, 65535, t, CFG_SEQ_MAX_TICKS - t);
            it.ua = ua; it.stopUa = stop; it.setMv(mv);
            CHECK(it.mv() == mv && it.ua == ua && it.stopUa == stop && it.ramp == t && it.hold == CFG_SEQ_MAX_TICKS - t && it.shape == shape && it.code == 65535 && it.iset == 100);
        }
    // every shape, up and down, short and long, against the formula
    int worst = 0; long ticks = 0;
    for (uint8_t shape = 0; shape < kShapes; shape++) for (int from : {0, 1000, 30000, 65535}) for (int to : {0, 1003, 29000, 65535})
        for (uint32_t ramp : {0u, 1u, 3u, 10u, 77u, 9999u, 360000u}) for (uint32_t hold : {0u, 1u, 50u, 20011u}) {
            if ((shape == Sin || shape == Squ) && ramp < CFG_SEQ_PERIOD_MIN) continue;
            const Item it = item(shape, (uint16_t)to, ramp, hold);
            Run r; r.start(&it, 1, 1, (uint16_t)from);
            uint16_t c = 0; bool fresh; uint32_t t = 0;
            for (; r.tick(c, fresh); t++) {
                CHECK(fresh == (t == 0));
                double want = to;
                if (shape == Ramp && t < ramp) want = from + ((double)to - from) * (t + 1) / ramp;
                if (shape == Sin) want = from + ((double)to - from) * (1 - cos(6.283185307179586 * (t % ramp) / ramp)) / 2;
                if (shape == Squ) want = (double)(t % ramp) < ramp / 2.0 ? to : from;
                const int d = (int)fabs(c - want), lim = shape == Sin ? 1 + abs(to - from) / 800 : 1;
                if (d > lim) { printf("shape %d %d to %d ramp %u hold %u t %u: %u, want %.1f\n", shape, from, to, ramp, hold, t, c, want); fails++; break; }
                worst = shape == Sin && d > worst ? d : worst;
            }
            const uint32_t len = shape == Ramp ? ramp + hold : hold;
            CHECK(t == (len ? len : 1u));
            if (shape == Ramp && ramp) CHECK(c == to);
            ticks += t;
        }
    printf("%ld ticks, sine at most %d codes off (%.2f mV)\n", ticks, worst, worst * 0.239);
    // 1 h ramp and 10 h hold: exact end, exact time
    { const Item it = item(Ramp, 12345, 36000000u, 0u); Run r; r.start(&it, 1, 1, 60000); uint16_t c; bool f; uint32_t t = 0;
      while (r.tick(c, f)) { t++; if (t == 18000000u) CHECK(abs((int)c - (60000 + 12345) / 2) <= 1); }
      CHECK(t == 36000000u && c == 12345 && r.sec == 3600u && r.sub == 0u); }
    // steps in order, repeats, step numbers, the start of each step seen once
    const Item s[3] = {item(Step, 100, 0, 5), item(Ramp, 200, 10, 5), item(Hold, 200, 0, 0)};
    Run r; r.start(s, 3, 4, 0); uint16_t c; bool f; int n = 0, starts = 0; uint16_t lastIdx = 9; uint32_t lastRep = 9;
    while (r.tick(c, f)) { n++; starts += f; if (f) { CHECK(r.idx != lastIdx || r.rep != lastRep); lastIdx = r.idx; lastRep = r.rep; } }
    CHECK(n == 4 * (5 + 15 + 1) && starts == 12 && r.idx == 2 && r.rep == 3 && c == 200);
    CHECK(!r.tick(c, f) && c == 200);                     // stays at the end
    // square ends on its last half, the next step starts from there
    const Item q[2] = {item(Squ, 1000, 10, 15), item(Ramp, 2000, 10, 0)};
    r.start(q, 2, 1, 0); int k = 0; while (r.tick(c, f)) { if (k == 14) CHECK(c == 1000); if (k == 15) CHECK(c == 1100); k++; }
    printf(fails ? "FAILED %d\n" : "SEQ TEST PASS\n", fails);
    return fails != 0;
}
