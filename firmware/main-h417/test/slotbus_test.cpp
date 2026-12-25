/* slotbus_test.cpp - what a DAC write in the slot does when DMA1 is held up at its RAM (board/DacSlot). A model: one transfer at a time,
 * one waiting request a channel (a second one is lost), the RAM shut for 'len' counts from 'at' on. SPI: a word is received
 * when a frame ends in the ADC's mode. The timings are the config's and those seen on the unit (request to clock 18 counts);
 * how the SPI takes a mode change in the middle of a byte is an assumption. */
#include <stdint.h>
#include <stdio.h>

#include "board_config.h"

struct Out { int extra; bool stuck; };

/* A transfer holds DMA1 for kBus counts, and what it does shows kLate counts after that [I]. A finished channel (ch3 after 3 bytes) asks for nothing. */
constexpr int kBus = 6, kLate = 12, kEnd = 1000;

static Out write(int at, int len)
{
    enum { CTL, RX, BYTE, WORD, N };   /* in order of priority: ch4, ch8, ch3, ch7 */
    bool wait[N] = {}, adc = true;
    int  ctl = CFG_SLOT_ROUNDS, bytes = 3, words = 0, got = 0, busy = 0, spiEnd = -1, queued = 0;
    static int8_t todo[kEnd + 64];   /* what shows at this count: 1 DAC mode, 2 ADC mode, 3 a word for the SPI */
    for (int8_t &x : todo) { x = 0; }
    for (int t = 0; t < kEnd; t++) {
        for (int r = 0; r < (int)CFG_SLOT_ROUNDS; r++) {
            const int b = CFG_SLOT_START_CNT + r * CFG_SLOT_ROUND_CNT;
            wait[CTL]  = wait[CTL] || t == b + (int)CFG_SLOT_CTL_CNT;
            wait[BYTE] = wait[BYTE] || (bytes != 0 && t == b + (int)CFG_SLOT_BYTE_CNT);
        }
        wait[WORD] = wait[WORD] || (t % (int)CFG_ACQ_PERIOD_CNT == (int)CFG_ACQ_REQ_CNT && t < kEnd - 200);
        adc = todo[t] == 1 ? false : todo[t] == 2 ? true : adc;
        queued += todo[t] == 3;
        if (t == spiEnd) {
            spiEnd   = -1;
            got += adc;
            wait[RX] = wait[RX] || adc;
        }
        if (spiEnd < 0 && queued != 0) {
            queued--;
            spiEnd = t + (adc ? 48 : 24);
        }
        for (int k = 0; k < N && t >= busy && !(t >= at && t < at + len); k++) {   /* the RAM is open */
            if (!wait[k]) {
                continue;
            }
            wait[k] = false;
            busy    = t + kBus;
            if (k == CTL && ctl != 0) {
                todo[busy + kLate] = --ctl == 0 ? 2 : 1;
            } else if (k == BYTE || k == WORD) {
                bytes -= k == BYTE;
                words += k == WORD;
                todo[busy + kLate] = 3;
            }
        }
    }
    return Out{got - words, ctl != 0};
}

int main()
{
    int  fail = 0, minExtra = 9999, minStuck = 9999;
    const Out ok = write(0, 0);
    fail += ok.extra != 0 || ok.stuck;
    for (int len = 2; len <= 120; len += 2) {
        int extra = 0, two = 0, stuck = 0, less = 0;
        for (int at = 100; at < 400; at++) {
            const Out o = write(at, len);
            stuck += o.stuck;
            extra += !o.stuck && o.extra == 1;
            two += !o.stuck && o.extra > 1;
            less += !o.stuck && o.extra < 0;
        }
        minExtra = extra + two != 0 && len < minExtra ? len : minExtra;
        minStuck = stuck != 0 && len < minStuck ? len : minStuck;
        if (len % 10 == 0) {
            printf("  RAM shut %3d ns: of 300 places %3d one word too many, %3d two, %3d never finished, %3d a word short\n", len * 5, extra, two, stuck, less);
        }
    }
    printf("  shortest that slips: %d ns, that never finishes: %d ns\n", minExtra * 5, minStuck * 5);
    fail += minExtra < 8 || minStuck < 8 || minExtra == 9999 || minStuck == 9999;   /* room for a transfer of another channel */
    printf(fail ? "SLOTBUS FAIL\n" : "SLOTBUS PASS\n");
    return fail != 0;
}
