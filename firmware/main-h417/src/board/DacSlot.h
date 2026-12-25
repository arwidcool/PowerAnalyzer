/*
 * board/DacSlot.h - a DAC8551 write between two ADC frames, no sample lost.
 *
 * While the TPC51701 converts (CNV high, 670 ns) it ignores SCK and DIN (its datasheet, General Timing), so the bus is
 * free from the end of one frame to the start of the next: about 760 ns. A DAC write is 24 clocks, 480 ns at 50 MHz.
 * All by timers and DMA, in step with TIM9 (counts of 5 ns, 0 = CNV rise, the write sits over the period's end):
 *   178  TIM8 starts its rounds. CC2 of each round: DMA1 ch4 writes SPI2 CTLR1: DAC mode (8 bits, mode 1, 50 MHz, send
 *        only, so nothing is received) four times, the ADC's mode the fifth time.
 *   204  TIM9 CH4 on DAC_SYNCH: low at its match, the last ADC clock was at 192.
 *   197+ CC1 of each round: DMA1 ch3 writes the three bytes.
 * Then ch4's transfer-complete interrupt lifts DAC_SYNCH; clocks after the 24th do not count (DAC8551 ds 7.5.2).
 * The one thing done by code is the start, a whole step before: too late in a period, and it waits for the next one.
 */
#pragma once

#include <stdint.h>

namespace DacSlot {

void begin();                      /* the acquisition runs, the bus is lent: channels, TIM8 and the pin set up */
void halt();                       /* a write under way is dropped, DAC_SYNCH high. Interrupts off, short. Then end() */
void end();                        /* channels and pin back for Spi2 */
bool on();
bool arm(const uint8_t *three);    /* load the write; false = not on. Interrupts off */
bool tryStart();                   /* true = started. false: again in the next period. Interrupts off */
void finish();
uint32_t eth();   /* Ethernet DMA state at the start (TPS, RPS) and the end of the last write, for the slip line */                     /* ch4 complete */
bool framesApart();                /* writes and Ethernet frames take turns (board/FrameTurn.h). false = bench, option 16 */
bool besideFrames();               /* option 32: a write may run while a frame is being sent */
struct Turns { uint32_t held, us, forced; uint16_t most; };   /* writes that waited for a frame, how long all together, sent all the same, the longest. Since 'acq slot 0 9 <v>' */
const Turns &turns();
void tune(uint8_t i, uint32_t v);  /* bench: 0 start 1 ctl 2 byte 3 round 4 rounds 5 sync 6 hardware start (0 = by code), 9 clears the counters, 0 a write waits for the frame's end, 32 it may run beside it, 16 they do not mind each other, 10.. = CTLR1 words (0 = as built) */
struct Snap { uint16_t statr, ctlr1, cnt, c3, c4, tx, rx; };
extern Snap g_snap[4];
extern uint32_t g_snapN;
struct Stats { uint32_t writes, retries, offPhase; int16_t phMin, phMax; uint16_t waitMax; int16_t phase; uint16_t at; uint32_t us; };   /* waitMax: periods the longest one waited. phase, at, us: of the last start. */
const Stats &stats();

}  // namespace DacSlot
