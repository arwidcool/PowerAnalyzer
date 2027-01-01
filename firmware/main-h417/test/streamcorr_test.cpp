/* streamcorr_test: the header's correction is the mean of the model steps over its own frame, or none, or not yet. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <initializer_list>
#include "board/StreamCorr.h"
using namespace StreamCorr;
static int fails = 0;
#define CK(c, ...) do { if (!(c)) { fails++; printf("FAIL "); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main()
{
    /* steps of any length, also over the 32-bit wrap of the place in the stream: against a plain sum over samples */
    static int32_t per[1u << 17];
    for (uint32_t start : {0u, 4096u, 0xFFFFC000u}) {
        srand(start + 1u);
        Ring     r{};
        uint32_t at = 0u, sent = 0u, waits = 0u, got = 0u;
        double   worst = 0;
        while (at < (1u << 17) - 2048u) {
            const uint32_t len = 780u + (uint32_t)rand() % 60u + (rand() % 40 == 0 ? 900u : 0u);
            const int32_t  na  = -70000 + (rand() % 4001 - 2000) + (rand() % 9 == 0 ? 900000 : 0);
            for (uint32_t k = 0; k < len && at + k < (1u << 17); k++) {
                per[at + k] = na;
            }
            /* before the step is put: samples are already read, the frame has to wait */
            int32_t v = 0;
            if (at + len >= sent + kCount && at < sent + kCount && len < kWait) {
                CK(r.mean(start + sent, start + at + len, v) == Got::Wait, "frame %u did not wait", sent);
                waits++;
            }
            at += len;
            r.put(start + at, na);
            while (at >= sent + kCount) {
                const Got g = r.mean(start + sent, start + at, v);
                if (sent >= 2048u) {
                    CK(g == Got::Yes, "frame %u: %d", sent, (int)g);
                    double s = 0;
                    for (uint32_t k = 0; k < kCount; k++) {
                        s += per[sent + k];
                    }
                    const double e = fabs(v - s / kCount);
                    worst = e > worst ? e : worst;
                    got++;
                }
                sent += kCount;
            }
        }
        CK(worst <= 0.51, "start %u: %.2f nA off", start, worst);
        CK(got > 50u && waits > 20u, "too few cases");
        printf("start %08X: %u frames, %u waited, worst %.2f nA off the plain mean\n", start, got, waits, worst);
    }
    /* one step without a reading takes the frames it touches, and only those */
    {
        Ring r{};
        for (uint32_t k = 1; k <= 12; k++) {
            r.put(k * 800u, k == 6 ? kNone : 100);   /* samples 4000 to 4799 */
        }
        int32_t v = 0;
        CK(r.mean(1000u, 9600u, v) == Got::Yes && v == 100, "before: %d", v);
        CK(r.mean(1952u, 9600u, v) == Got::Yes && v == 100, "ends where it starts: %d", v);
        CK(r.mean(1953u, 9600u, v) == Got::Yes && v == kNone, "one sample in it: %d", v);
        CK(r.mean(4799u, 9600u, v) == Got::Yes && v == kNone, "its last sample: %d", v);
        CK(r.mean(4800u, 9600u, v) == Got::Yes && v == 100, "after: %d", v);
    }
    /* the model stands still: the frame goes without a correction, it is not held for ever */
    {
        Ring r{};
        int32_t v = 0;
        CK(r.mean(0u, 2048u, v) == Got::Wait && r.mean(0u, 2048u + kWait, v) == Got::No, "empty ring");
        r.put(800u, 5); r.put(1600u, 5);
        CK(r.mean(8192u, 8192u + 2048u + kWait, v) == Got::No, "steps too old");
        r.put(100u, 7);   /* a new run counts from 0 */
        CK(r.n == 1u, "new run keeps old steps");
        for (uint32_t k = 1; k < 100; k++) r.put(100u + k * 800u, 7);
        CK(r.mean(2048u, 79300u, v) == Got::No, "older than the ring");
        CK(r.mean(77000u, 79300u, v) == Got::Yes && v == 7, "newest: %d", v);
    }
    /* a move and the source being on are marked on the frames they touch */
    {
        Ring r{}; int32_t v = 0; uint8_t sl = 255u;
        for (int k = 1; k <= 40; k++) r.put((uint32_t)k * 800u, 7, k == 20, k > 20);
        CK(r.mean(8000u, 32000u, v, &sl) == Got::Yes && !sl, "before");
        CK(r.mean(14400u, 32000u, v, &sl) == Got::Move && sl && v == 7, "a move is marked");
        CK(r.mean(22400u, 32000u, v, &sl) == Got::Yes && sl, "after it");
        Ring q{};   /* the zero sweep behind the open relay: steps 21 to 30 */
        for (int k = 1; k <= 40; k++) q.put((uint32_t)k * 800u, 7, false, k > 20 && k <= 30 ? (uint8_t)(kSloped | kAway) : (uint8_t)0u);
        CK(q.mean(13952u, 32000u, v, &sl) == Got::Yes && sl == 0u, "before the sweep: %u", sl);
        CK(q.mean(13953u, 32000u, v, &sl) == Got::Yes && sl == (kSloped | kAway) && v == 7, "one sample in it: %u", sl);
        CK(q.mean(23999u, 32000u, v, &sl) == Got::Yes && sl == (kSloped | kAway), "its last sample: %u", sl);
        CK(q.mean(24000u, 32000u, v, &sl) == Got::Yes && sl == 0u, "after it: %u", sl);
        CK(capNf(7000000u) == 44000 && capNf(0u) == 43874 && capNf(15000000u) == 44144 && fits24(capNf(15000000u)), "capNf");
    }
    /* the ends of a frame: the steps it touches, also without a current; standing still is one value */
    {
        Ring r{}; int32_t v = 0; Ends e{};
        for (int k = 1; k <= 20; k++) r.put((uint32_t)k * 800u, k == 12 ? kNone : 7, false, true, 5000000 - k * 100000);
        CK(r.mean(8000u, 16000u, v, nullptr, &e) == Got::Yes && v == kNone, "none");
        CK(e.loUv == 3700000 && e.hiUv == 3900000, "ends %d %d", e.loUv, e.hiUv);
        for (int k = 21; k <= 40; k++) r.put((uint32_t)k * 800u, 7, false, true, 3000000 + (k & 1) * 4000);
        CK(r.mean(24000u, 32000u, v, nullptr, &e) == Got::Yes && v == 7 && e.loUv == 3002000 && e.hiUv == e.loUv, "still %d %d", e.loUv, e.hiUv);
    }
    /* 32 frames bring every turn, volts every other one */
    {
        unsigned seen = 0, volts = 0;
        for (uint32_t s = 0; s < 32; s++) { const Turn t = turnOf(s); if (t == Volts) volts++; else seen |= 1u << t; }
        CK(volts == 16u && seen == 0xFFu, "turns %X", seen);
        CK(fits24(8388607) && fits24(-8388608) && !fits24(8388608) && !fits24(-8388609), "fits24");
    }
    /* the start of a move: in its frame only, the first one when there are two, over the wrap too */
    {
        Starts s{};
        CK(s.in(0u, 0u) == 0u, "none yet");
        s.put(2048u, 0u); s.put(4095u, 0u); s.put(6000u, 0u);
        CK(s.in(0u, 0u) == 0u && s.in(2048u, 0u) == 1u && s.in(4096u, 0u) == 1905u && s.in(6144u, 0u) == 0u, "%u %u", s.in(2048u, 0u), s.in(4096u, 0u));
        s.put(0xFFFFFFF0u, 0u); s.put(5u, 0u);
        CK(s.in(0xFFFFF800u, 0u) == 2033u && s.in(0u, 0u) == 6u && s.in(2048u, 0u) == 2048u, "wrap %u %u", s.in(0xFFFFF800u, 0u), s.in(0u, 0u));
    }
    /* a switch-off is told apart; the relays: the state at the end of each frame, and where the last change is */
    {
        Starts s{};
        s.put(3000u, 0u, true); s.put(5000u, 0u);
        CK(s.in(2048u, 0u) == (Starts::kOff | 953u) && s.in(4096u, 0u) == 905u, "off %X", s.in(2048u, 0u));
        RelayLog r{};
        constexpr uint16_t K = RelayLog::kKnown, C = RelayLog::kChange, O = RelayLog::kOut, D = RelayLog::kDis;
        CK(r.word(0u, 0u) == K, "at the start both off");
        r.put(5000u, 0u, O, true); r.put(5100u, 0u, O, true); r.put(9000u, 0u, O, false); r.put(9500u, 0u, D, true); r.put(20000u, 0u, D, false);
        CK(r.n == 4u, "no change, no entry");
        CK(r.word(2048u, 0u) == K && r.word(4096u, 0u) == (K | C | O | 904u) && r.word(6144u, 0u) == (K | O), "%X %X %X", r.word(2048u, 0u), r.word(4096u, 0u), r.word(6144u, 0u));
        CK(r.word(8192u, 0u) == (K | C | D | 1308u) && r.word(10240u, 0u) == (K | D) && r.word(18432u, 0u) == (K | C | 1568u) && r.word(20480u, 0u) == K, "%X %X %X", r.word(8192u, 0u), r.word(10240u, 0u), r.word(18432u, 0u));
    }
    /* hours with the output on: a note goes out of reach by its place after 2^31 samples, and comes back after 2^32 */
    {
        constexpr uint16_t K = RelayLog::kKnown, O = RelayLog::kOut;
        RelayLog r{};
        Starts   s{};
        r.put(700000u, 700u, O, true);
        s.put(700000u, 700u);
        uint32_t wrong = 0u, starts = 0u;
        for (uint64_t at = 900000u; at < 4ull << 32; at += 2048u) {   /* 1 MSPS: 4.8 hours */
            const uint32_t ms = (uint32_t)(at / 1000u);
            wrong += r.word((uint32_t)at, ms + 5u) != (K | O);
            starts += s.in((uint32_t)at, ms + 5u) != 0u;
        }
        CK(wrong == 0u && starts == 0u, "output on for hours: %u frames say something else, %u say a start", wrong, starts);
        r.put(5000u, 0xFFFFFFFCu, O, false);   /* the time wraps as well */
        CK(r.word(4096u, 3u) == (K | RelayLog::kChange | 904u) && r.word(4096u, 0xFFFFFFF9u) == (K | RelayLog::kChange | 904u), "%X", r.word(4096u, 3u));
    }
    printf(fails ? "streamcorr_test: %d FAILED\n" : "streamcorr_test: PASS\n", fails);
    return fails != 0;
}
