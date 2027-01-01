/*
 * board/Logic.h - S18: the 8-channel logic port (TXS0108 level translator) and the trigger port (SN74LVC1T45).
 *
 * Logic: OE_LL (PC0) switches the translator on; the eight IO pins are plain MCU inputs (IO0..IO7 on PE11-14, PC1,
 * PB10, PA0, PA1). read() takes one snapshot of the four ports. OE_BUF (PF12) is the display buffer enable: V3F owns it, this
 * module only reads it.
 *
 * Listening: the lines of one bus go into the sample stream, one byte a pair of samples (board/LogicTap.h). TIM4, the
 * acquisition's frame clock, asks for each word: DMA2 ch7, for I2C (two ports) ch8 too. Two free channels, four ports: one
 * bus at a time. A frame whose lines are not all there, or not in step, goes without them, counted in 'logic'.
 *
 * Trigger: PF7 is TIM10 CH4 (AF9). TIM10 counts the acquisition periods (board/Acq, read only), so every timestamp is
 * an acquisition frame number since 'acq start'. In: input capture, each edge written to a DMA2 ch4 ring. Out: output
 * compare toggles at start and end of the pulse, DMA2 ch4 rewrites the compare value between the two. TRIG_DIR (PC2)
 * high = connector to MCU, low = MCU to connector. Both need the acquisition running (the timebase).
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "board/LogicTap.h"
#include "system/Console.h"
#include "system/Ladder.h"

namespace Logic {

Ladder::Status begin();
Ladder::Status verify(char *detail, size_t n);
void           task();

uint8_t read();             /* IO7..IO0, one snapshot */
void    enable(bool on);    /* OE_LL. off: listening off too */
bool    enabled();

void    listen(LogicTap::Bus b);     /* the port has to be on */
LogicTap::Bus listening();
/** For a stream frame of CFG_USB_FRAME_SAMPLES: its words for LogicTap::bytes() and the lines that are real, 0 = none. */
uint8_t stream(uint32_t run, uint32_t first, const uint32_t *&d);

/* For board/DigIo. The listening buffers: 1 KB the DMA reaches, 4 KB for the CPU in words. Free while nothing listens. */
uint8_t    *buffer();
uint32_t   *queue();
/** Writes `now` to a port's BSHR, and `after` us later by hardware. nullptr = done, else why not. */
const char *pinPulse(volatile uint32_t *bshr, uint32_t now, uint32_t after, uint32_t us);
/** A pulse that runs on this pin ends now, at this level. */
void        pinStop(volatile uint32_t *bshr, uint32_t pin, bool high);

/* The panel's trigger on one IO pin: one shot. Its EXTI line catches an edge of any length, without an interrupt; the
 * range trip owns the line of IO0 (PE11), so IO0 is only looked at once a main-loop pass and needs a longer pulse. */
void    arm(uint8_t io, bool rise);
void    disarm();
bool    armed();
bool    fired();   /* true once */

/* The trigger port, as the 'trig' command. nullptr = done, else why not */
const char *trigIn(bool rise);
const char *trigOut(uint32_t delayUs, uint32_t widthUs);   /* one pulse; the port goes back to off after it */
void        trigOff();
/* Pulses in since the start: how many. at(i): the i-th newest as a sample number (Usb::Hdr::first) of run() */
uint32_t    pulses();
uint8_t     pulsesKept();
uint32_t    pulseAt(uint8_t i);
uint32_t    pulseRun();
uint8_t     trigMode();     /* 0 off, 1 in, 2 out: the pulse is not over yet */

extern const Console::Cmd cmds[];
extern const uint8_t      kCmdCount;

}  // namespace Logic
