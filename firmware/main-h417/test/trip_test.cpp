/* trip_test.cpp - host test of board/SampleStep.h (F20) against a frame-by-frame model of the stream.
 * Model: TIM9 counts 0..P-1. The TX DMA starts frame n at 'start' of period n, its data is in the ring at 'land' of the
 * same period. Every count of both frame parities and several landing times is tried. The planned copy must find its frame
 * landed, the copy after it must too (2 periods on), and no newer current sample may be more than one period old. */
#include <stdio.h>
#include <stdint.h>
#include "board/SampleStep.h"
#include "board_config.h"

static int fails;
static const uint32_t kPeriods[] = {125u, 200u, 250u};   /* counts of a sample: 1600, 1000 and 800 kSPS */
#define CHECK(c, ...) do { if (!(c)) { if (fails++ < 10) { printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

int main()
{
    const uint32_t kMin = CFG_TRIP_ARM_NS / 5u;   /* counts at 200 MHz */
    uint32_t tried = 0u, worst = 0u;
    for (uint32_t P : kPeriods)
        for (uint32_t start0 = 20u; start0 <= 60u; start0 += 20u)
            for (uint32_t land = start0 + 10u; land < P; land += 7u)
                for (uint32_t n = 1000u; n < 1002u; n++)
                    for (uint32_t c = 0u; c < P; c++) {
                        const bool sent = c >= start0, landed = c >= land;
                        const uint32_t rx = landed ? n + 1u : n;             /* next ring index to be written */
                        const bool inFlight = sent && !landed;
                        const SampleStep::Plan p = SampleStep::plan(c, rx, inFlight, P, start0, kMin);
                        const uint32_t at = n * P + c + p.wait;              /* absolute time of the copy */
                        const uint32_t there = p.frame * P + land;           /* the frame landed */
                        CHECK((p.frame & 1u) == 0u, "odd frame");
                        CHECK(p.wait >= kMin, "too soon: %u", p.wait);
                        CHECK(p.wait <= 2u * P, "over one TIM12 round: %u", p.wait);
                        CHECK(at >= there, "P %u start %u land %u n %u c %u: copy before the data", P, start0, land, n, c);
                        CHECK(at % P == 0u, "not at a period start");
                        CHECK(at - there <= P, "stale by %u", at - there);
                        worst = at - there > worst ? at - there : worst;
                        tried++;
                    }
    printf("  %u cases, data waits at most %u counts of 250\n", tried, worst);
    printf(fails ? "TRIP FAIL: %d\n" : "TRIP PASS\n", fails);
    return fails != 0;
}
