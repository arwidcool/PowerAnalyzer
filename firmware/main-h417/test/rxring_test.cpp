/* rxring_test.cpp - net/RxRing.h on a model of the receive ring: frames of every length, damaged ones and frames cut short by a
 * full ring. Every good frame comes out once, whole and in order, over the ring's end too, and every buffer goes back. Then
 * net/CmdTurn.h. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "net/CmdTurn.h"
#include "net/RxRing.h"

static int g_fail;
#define CHECK(c, ...) do { if (!(c)) { if (g_fail++ < 12) { printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static uint32_t s_rnd = 1u;
static uint32_t rnd(uint32_t n) { s_rnd = s_rnd * 1664525u + 1013904223u; return (uint32_t)(((uint64_t)s_rnd * n) >> 32); }

constexpr uint32_t kBufs = CFG_ETH_RX_BUFS, kSpare = CFG_ETH_RX_SPARE, kSize = CFG_ETH_RX_BYTES, kSpan = 1u + kSpare;
static uint32_t st[kBufs];
static uint8_t  buf[kBufs + kSpare][kSize];

int main()
{
    for (uint32_t &s : st) s = RxRing::kOwn;
    uint32_t wr = 0u, rd = 0u, sent = 0u, got = 0u, bad = 0u, wrapped = 0u, cut = 0u;
    uint16_t len[64] = {};
    uint8_t  tag[64] = {};
    for (uint32_t round = 0u; round < 400000u; round++) {
        for (uint32_t k = rnd(4u); k != 0u; k--) {   /* the MAC: a frame, whole or not */
            const uint32_t n = 64u + rnd(1455u), kind = rnd(40u), need = (n + kSize - 1u) / kSize;
            uint32_t       free = 0u;
            while (free < kBufs && (st[(wr + free) % kBufs] & RxRing::kOwn)) free++;
            if (free < need) break;   /* no room: dropped whole */
            const uint32_t use = kind == 1u && need > 1u ? need - 1u : need;   /* 1: cut short, no last buffer */
            for (uint32_t i = 0u; i < use; i++) {
                const uint32_t b = (wr + i) % kBufs;
                memset(buf[b], (int)(sent & 255u), kSize);
                st[b] = (i == 0u ? RxRing::kFirst : 0u) | (i + 1u == need ? RxRing::kLast | n << 16 | (kind == 0u ? RxRing::kErr : 0u) : 0u);
            }
            wr = (wr + use) % kBufs;
            if (kind == 1u && need > 1u) cut++;
            else if (kind != 0u) { len[sent & 63u] = (uint16_t)n; tag[sent & 63u] = (uint8_t)sent; sent++; }
        }
        for (uint32_t k = rnd(12u); k != 0u; k--) {
            const RxRing::Next f = RxRing::next([&](uint32_t i) { return st[(rd + i) % kBufs]; }, kSpan, kSize);
            if (f.bufs == 0u) break;
            CHECK(f.bufs <= kSpan, "%u buffers", f.bufs);
            if (f.n != 0u) {
                if (rd + f.bufs > kBufs) { memcpy(buf[kBufs], buf[0], (rd + f.bufs - kBufs) * kSize); wrapped++; }
                CHECK(got < sent && f.n == len[got & 63u], "frame %u: %u bytes, sent %u", got, f.n, len[got & 63u]);
                bool same = true;
                for (uint32_t i = 0u; i < f.n; i++) same = same && buf[rd][i] == tag[got & 63u];
                CHECK(same, "frame %u: bytes of another one", got);
                got++;
            } else bad++;
            for (uint32_t i = 0u; i < f.bufs; i++) st[(rd + i) % kBufs] = RxRing::kOwn;
            rd = (rd + f.bufs) % kBufs;
        }
    }
    CHECK(sent - got <= kBufs, "%u frames never came out", sent - got);
    CHECK(wrapped > 1000u && bad > 1000u && cut > 1000u, "cases not met");
    printf("  %u frames, %u over the ring's end, %u damaged or cut short\n", got, wrapped, bad);

    CmdTurn<2> t{};
    CHECK(t.go(0u, 0u) && t.go(1u, CFG_PASS_CMD_US - 1u), "a young pass runs all");
    for (uint32_t k = 0u; k < CFG_PASS_HOLD; k++) CHECK(!t.go(0u, 5000u), "held");
    CHECK(t.go(0u, 5000u), "never held for longer");
    CHECK(!t.go(0u, 5000u) && t.go(0u, 10u) && !t.go(0u, 5000u), "counted anew after its turn");
    printf(g_fail ? "RXRING FAIL: %d\n" : "RXRING PASS\n", g_fail);
    return g_fail != 0;
}
