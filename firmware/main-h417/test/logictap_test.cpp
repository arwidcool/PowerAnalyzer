/* logictap_test: the logic lines beside the samples (board/LogicTap.h). A model of the DMA writes port words frame by frame,
 * the interrupt comes late by a random time, the sender asks for frames of 2048: every byte is its own frame's, also over the
 * 32-bit wrap, or there is no answer. A missed half, a late one and a start in the middle never give wrong bytes. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <initializer_list>
#include "board/LogicTap.h"
using namespace LogicTap;
static int fails = 0;
#define CK(c, ...) do { if (!(c) && fails++ < 20) { printf("FAIL "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint32_t hash(uint32_t f, uint32_t salt) { f = (f ^ salt) * 2654435761u; f ^= f >> 15; return f * 2246822519u >> 7; }
/* the pins at frame f, and the words of the ports they sit on, with other pins at random */
static uint8_t  lines(uint32_t f) { return (uint8_t)hash(f, 1u); }
static uint16_t portE(uint32_t f) { return (uint16_t)((hash(f, 2u) & ~0x7800u) | (lines(f) & 15u) << 11); }
static uint16_t portC(uint32_t f) { return (uint16_t)((hash(f, 3u) & ~2u) | (lines(f) >> 4 & 1u) << 1); }
static uint16_t portB(uint32_t f) { return (uint16_t)((hash(f, 4u) & ~0x400u) | (lines(f) >> 5 & 1u) << 10); }
static uint16_t portA(uint32_t f) { return (uint16_t)((hash(f, 5u) & ~3u) | lines(f) >> 6); }

static uint16_t a[kRaw], b[kRaw];
static uint32_t ring[kWords];

struct Rig {
    Tap      t{a, b, ring, 0u, 0u, 0u, 0u, Bus::Off, false, false};
    uint32_t now = 0u;            /* next frame to sample */
    bool     ht = false, tc = false;
    void begin(Bus bus, uint32_t f)
    {
        memset(ring, 0xEE, sizeof(ring));
        t.bus = bus;
        now   = f;
        ht = tc = false;
        start(t, f, 1u);
        t.proven = true;
    }
    uint32_t cntr() const { return kRaw - ((now - t.base) & (kRaw - 1u)); }
    void sample()
    {
        const uint32_t i = (now - t.base) & (kRaw - 1u);
        a[i] = t.bus == Bus::Spi ? portE(now) : t.bus == Bus::I2c ? portC(now) : portA(now);
        b[i] = portB(now);
        now++;
        ht = ht || i + 1u == kHalf;
        tc = tc || i + 1u == kRaw;
    }
    bool irq()
    {
        const bool h = ht, c = tc;
        ht = tc = false;
        return !(h || c) || land(t, h, c);
    }
    /* -1 none, 0 right, else wrong bytes */
    int ask(uint32_t first, uint32_t n)
    {
        const uint32_t *w = block(t, first, n, t.to, sampled(t, cntr()));
        if (!w) {
            return -1;
        }
        static uint8_t d[CFG_USB_FRAME_SAMPLES / 2u];
        bytes(w, n / 16u, mask(t.bus), (uint32_t *)d);
        int bad = 0;
        for (uint32_t k = 0; k < n / 2u; k++) {
            bad += d[k] != (lines(first + 2u * k) & mask(t.bus));
        }
        return bad;
    }
};

int main()
{
    constexpr uint32_t kN = CFG_USB_FRAME_SAMPLES;
    Rig r;
    CK(mask(Bus::Off) == 0u && mask(Bus::Spi) == 0x0Fu && mask(Bus::I2c) == 0x30u && mask(Bus::Uart) == 0xC0u, "masks");
    for (Bus bus : {Bus::Spi, Bus::I2c, Bus::Uart}) {
        for (uint32_t from : {0u, 48u, 0x7FFFF010u, 0xFFFF8030u}) {
            srand(from + (uint32_t)bus);
            r.begin(bus, from);
            uint32_t next = (from + kN - 1u) & ~(kN - 1u), sent = 0u, tails = 0u, late = 0u;
            for (uint32_t k = 0; k < 200000u; k++) {
                r.sample();
                /* up to 120 frames late (150 us). Later it is a missed half, below */
                if ((r.ht || r.tc) && (rand() % 20 == 0 || ((r.now - r.t.base) & (kHalf - 1u)) > 120u)) {
                    CK(r.irq(), "bus %d: a half refused", (int)bus);
                }
                CK(sampled(r.t, r.cntr()) == r.now, "count %u, not %u", sampled(r.t, r.cntr()), r.now);
                /* the sender: at once, or up to 12000 frames behind, only when no interrupt waits (it runs first on the unit) */
                if (r.now - next >= kN && r.now - next < 0x80000000u && !r.ht && !r.tc && (rand() % 60 == 0 || r.now - next > 12000u)) {
                    tails += r.t.to - next < kN;
                    late += r.now - next > 8000u;
                    CK(r.ask(next, kN) == 0, "bus %d frame %08X", (int)bus, next);
                    next += kN;
                    sent++;
                }
            }
            /* a start on a half ends every frame on one: the interrupt has packed it all */
            CK(sent > 90u && (tails > 0u) == (from % kHalf != 0u), "sent %u, %u with a tail", sent, tails);
            printf("bus %d from %08X: %u frames right, %u with a tail packed on demand\n", (int)bus, from, sent, tails);
        }
    }
    /* what is not there gets no answer */
    r.begin(Bus::Uart, 4096u);
    for (uint32_t k = 0; k < 3000u; k++) { r.sample(); CK(r.irq(), "half"); }
    CK(r.ask(2048u, kN) == -1, "before the start");
    CK(r.ask(6144u, kN) == -1, "not sampled yet");
    CK(r.ask(4096u, kN) == 0, "the first one");
    r.t.proven = false;
    CK(r.ask(4096u, kN) == -1, "not checked against the acquisition");
    r.t.proven = true;
    for (uint32_t k = 0; k < kFrames; k++) { r.sample(); CK(r.irq(), "half"); }
    CK(r.ask(4096u, kN) == -1, "written over");
    r.t.on = false;
    CK(r.ask(r.now / kN * kN - kN, kN) == -1, "stopped");
    /* a run of samples that began in a frame: only the next whole one */
    r.begin(Bus::Spi, 2064u);
    for (uint32_t k = 0; k < 5000u; k++) { r.sample(); CK(r.irq(), "half"); }
    CK(r.ask(2048u, kN) == -1 && r.ask(4096u, kN) == 0, "start in a frame");
    /* a missed half, and the wrong one, are refused */
    r.begin(Bus::Spi, 0u);
    for (uint32_t k = 0; k < kRaw; k++) { r.sample(); }
    CK(!r.irq() && r.t.to == 0u, "both halves at once");
    r.begin(Bus::Spi, 0u);
    CK(!land(r.t, false, true) && r.t.to == 0u, "the upper half first");
    CK(!land(r.t, false, false), "no half");
    printf(fails ? "logictap_test FAIL (%d)\n" : "logictap_test PASS\n", fails);
    return fails ? 1 : 0;
}
