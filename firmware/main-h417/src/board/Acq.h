/*
 * board/Acq.h - S12 / F14: continuous TPC51701 acquisition, 800 kSPS aggregate, 400 kSPS per channel.
 *
 * Hardware-timed, no CPU per sample:
 *   TIM9_CH3 drives CNV (ADC_CONVERSION, PB12 AF8): high at count 0 (conversion N starts), low at
 *   CFG_ACQ_CNV_HIGH_CNT. TIM4 CC1, in step with that fall, is the DMA request: DMA1 ch7 writes the next 16-bit CFG word
 *   from the TX ring to SPI2 DATAR, which clocks one 16-bit frame (mode 0, 25 MHz): data of N-1 out, CFG for N+1 in
 *   (read during conversion). DMA1 ch8 moves each received word into the RX ring. Both rings are CFG_ACQ_RING
 *   frames, circular, in DTCM, index = frame number. TIM10 counts TIM9 periods (TRGO = update, ITR3).
 * Channels: the TX ring is the plan. Odd frames IN3 (LDO_VOLT, OUT+), even frames the current channel of the range
 *   now in force: low IN0, mid IN1, high IN2. task() writes the plan CFG_ACQ_FILL_GUARD..CFG_ACQ_FILL_AHEAD frames
 *   ahead of the DMA. A range change (ChargePump pin change or a comparator edge, rangeChanged()) rewrites the
 *   unsent even frames at once and queues the frame it took effect at.
 * Lag: the data in frame i belongs to the CFG word sent in frame i - lag (lag 2: write applies to N+1, data read
 *   during N+2). The reader tags every sample with the channel read back from the TX ring at i - lag, so a channel
 *   change never shifts the data. The lag is measured at start: one IN4 (PSU_VMON, 2.0 V) word among IN5 (GND).
 * SPI2 sharing (VSET DAC8551, mode 1): the bus is lent to Acq (Spi2::lend). A DAC write parks in Spi2 and calls
 *   onPark(): TIM9's DMA request is turned off and CNV is forced high (TPC51701 deselected), the next TIM9 update
 *   interrupt (the last frame is done by then) parks the RX DMA's request and sends the DAC frame on Spi2's own
 *   DMA; its completion interrupt restores the 16-bit mode and turns the frames back on. About 4 us, 2-3 samples
 *   per channel, counted as pauses. The first CFG_ACQ_RESUME_DROP frames after it are dropped.
 * Single reads (Adc51701::read) are served from the stream while it runs: IN3 and the active current channel
 *   with the next sample, any other channel by one CFG word put in an odd (IN3) frame. OVP, the supply watch, the
 *   range holds and 'adc' keep working. OutCurrent feeds the F21 fold guard with the stream's current
 *   (takeCurrent), in every range.
 * Checks: TX and RX DMA in step (slip), SPI2 overrun, DMA error, reader too far behind (overrun), TIM10 periods
 *   vs frames (gap), a DAC pause too long. FAULT_ACQ with the kind; slip, overrun of SPI2, DMA error and a long
 *   pause stop the acquisition, and every user falls back to single reads.
 * Never waits: start and stop are state machines run from task().
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "board/Adc51701.h"
#include "system/Console.h"
#include "system/Ladder.h"

namespace Acq {

Ladder::Status begin();
Ladder::Status verify(char *detail, size_t n);
void           task();

bool start();      /* false = already on or the converter is down */
void stop();
bool rest(bool on);     /* a firmware update: no samples while the flash is written, start() waits. true = nothing runs */
void dead();       /* the stream runs but no sample comes: give the bus back at once (board/Watchdog) */
bool running();    /* the stream runs: Adc51701 reads are served from it */
bool owns();       /* starting, running or stopping: Adc51701 routes reads here */

/** Adc51701::read while owned. Runs done() from task(). false = busy, or not accepting (starting or stopping). */
bool read(uint8_t ch, Adc51701::DoneFn done, void *ctx);
bool readBusy();
void     auxInCurrentSlot(bool on);   /* extra reads take the current's slot, not the voltage's: same pump phase (auto-zero) */

/** Mean output current of every valid current sample since the last call, uA. false = none. */
struct Sum {
    uint32_t n;
    uint64_t sum;   /* codes, under 2^33: 100 ms */
} __attribute__((packed, aligned(4)));
struct Ends {
    uint16_t lo, hi;   /* codes, lo > hi: no sample */
};
void takeStep(Sum (&s)[4], Ends (&e)[4]);   /* IN0..IN3: every good sample since the last call, the lowest and the highest of them. For CapModel, under 60 ms apart */
/** Good samples of a channel so far: count, sum and sum of squares of code less a fixed code. Start again at 0 with 'acq stats'. */
void totals(uint8_t ch, uint32_t &n, int64_t &sum, uint64_t &sum2);
void takeCharge(Sum (&s)[4]);   /* the same samples again, for board/SourceMode: under 60 ms apart */
bool takeCurrent(int32_t &ua, int32_t &na);   /* na: held at +-2.1 A */
/** Short guard trip: keep the last 18 ms of samples, printed by 'log trip'. */
void keepTrip();
/** OUT+ since the last call, every sample counted: high = the highest code two neighbouring samples both reached. */
bool takeOut(uint16_t &high, uint16_t &last);

/** ISR-safe: the range pins or the comparators may have changed. */
void rangeChanged();
void readAs(uint8_t r);             /* at least this range is read, whatever the pins say: 0 the pins, 1 MID, 2 HIGH */
bool watching();              /* watch() is on */
bool settling();              /* the pins ask for a finer range whose bypass FET is not off yet: the coarser one is read */
bool gateOff();               /* ... and now it is off */
bool rangeRead(uint8_t &r);   /* the range being read, 0 LOW 1 MID 2 HIGH; false = no stream */

/** F20: from now on every current sample is compared with limit in hardware (RangeTrip): one over it takes
 * MCU_OVERWRITE_MOS low with no code in between, then its interrupt runs over(). So does the stream stopping.
 * MCU_OVERWRITE_MOS is high and the range set before the call. false = stream not running, or the trip is not usable. */
/* pair: runs in the DMA interrupt each time 2 more current samples are in w[4] (half 1: the upper half), and for
 * the first samples after a DAC pause (kAfterPause: w[0] older or 0, w[1] newest). due: this sample asks for a range down. */
constexpr uint8_t kAfterPause = 2u;
constexpr uint16_t kNoTrip = 0xFFFFu;   /* watch() limit of the top range: the pin stays forced */
bool watch(uint16_t limit, void (*over)(), void (*pair)(const uint16_t *w, uint8_t half), bool (*due)(uint16_t code));
void watchLimit(uint16_t limit);
void unwatch();
void pumpPhase(uint32_t ns);   /* where in the pump period the current is sampled */
void tripped();   /* the EXTI handler: MCU_OVERWRITE_MOS fell */

/** 'range time': now as a place in the stream. frame's conversion started cnt TIM9 counts ago. */
struct Mark { uint32_t frame, cnt, resume, pause; };   /* resume: the first frame after the last DAC write; pause: its periods without a frame */
void     markPins();   /* the range pins switched: now */
Mark     mark();       /* when they last did */
uint16_t codeAt(uint32_t frame);      /* frames up to doneTo(), at most a ring back */
uint8_t  channelAt(uint32_t frame);
bool     ampsNewest(uint32_t &codes16, bool &mid);   /* interrupt: mean of the newest 4 current samples x 16, MID or HIGH; false in LOW */
bool     outNewest(uint32_t &codes16);   /* interrupt: mean of the newest CFG_CC_VOLTS OUT+ samples, x 16 */
uint32_t doneTo();
uint32_t place();   /* the sample the DMA is at now */

extern const Console::Cmd cmds[];
extern const uint8_t      kCmdCount;

/* S16: zero-copy view for the USB stream (board/Usb). Frames [from, done) of run 'run' sit in both rings, index
 * frame % CFG_ACQ_RING, until the RX DMA (dma) passes frame + CFG_ACQ_RING. Flags: channel bits 2:0, state 5:4
 * (0 valid, 1 drop, 2 blank). */
struct View {
    uint32_t run, from, done, dma, drops;
    uint8_t  range, lag;
    bool     on;
};
void            view(View &v);
/* board/Logic keeps in step with it. Interrupts off. f = the next frame, run its run; true only early in a period: that
 * frame's requests (TIM4 CC1 to CC3) are still to come, those of the one before are done. */
bool            nextFrame(uint32_t &f, uint32_t &run);
uint32_t        runId();
const uint16_t *codeRing();
const uint8_t  *flagRing();

}  // namespace Acq
