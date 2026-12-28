/*
 * board/Usb.h - S16 / F19 part 1: USB 3.0 SuperSpeed vendor device on the V5F (USBSS, RM chapter 27).
 *
 * SuperSpeed first; with the cable in and no SuperSpeed link after CFG_USB_SS_WAIT_MS it goes to USB 2.0 (USBHS, 480 Mbit/s,
 * RM chapter 25) with the same interfaces. Its wires are the programmer's (PB8, PB9): only one of the two at a time.
 * A SuperSpeed link that does not train is restarted every CFG_USB_RETRY_MS (FAULT_USB_LINK after CFG_USB_LINK_FAILS in a row).
 * Windows binds WinUSB by itself: BOS platform capability + MS OS 2.0 descriptor set (compatible ID WINUSB,
 * DeviceInterfaceGUIDs {AB3690B1-0C69-47DB-BB59-E79C17B6E569}).
 *
 * Interface 0, vendor class, three bulk endpoints (1024 B packets):
 *   0x81 IN  stream: frames straight from the Acq rings (zero copy, the USBSS DMA reads DTCM). Each frame is a
 *            1024 B header (Usb::Hdr), CFG_USB_FRAME_SAMPLES codes (u16) and as many flags (u8: channel bits 2:0,
 *            state bits 5:4). Acq off: a 64 B header alone every CFG_USB_IDLE_MS.
 *   0x02 OUT commands: console lines, '\n' separated, run by Console::exec as if typed.
 *   0x82 IN  replies: everything the console prints while configured (two 1024 B buffers, full = dropped, counted).
 * Never blocks the acquisition: a frame is armed only while it has CFG_USB_FRESH_FRAMES of ring left; a slow host
 * makes the stream skip ahead (header lostGap, lostTotal). A frame the host took after its data was overwritten is
 * flagged in the NEXT header (kPrevBad): the PC drops it, its samples count as lost.
 *
 * Placement (MEMORY_MAP rule 2): ISRs, the link handler and the stream path in ITCM; init, enumeration,
 * descriptors, the command channel and the 'usb' command in flash (PA_COLD).
 *
 * Later: a CDC-NCM function (settings web page) goes in as interfaces 1-2 behind an IAD, endpoints 3 and 4,
 * and the MS OS 2.0 set then needs a configuration and function subset for interface 0. See kNcm in Usb.cpp.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "system/Console.h"
#include "system/Ladder.h"
#include "StreamCorr.h"

namespace Usb {

/* Stream frame header, little-endian, first 88 B of the 1024 B header packet (the rest is zero). */
struct Hdr {
    uint32_t magic;        /* CFG_USB_MAGIC "PAS1" */
    uint16_t proto;        /* CFG_USB_PROTO */
    uint16_t hdrBytes;     /* 1024, or 64 for an idle header. Port 5026: 88. The ends are there from 88 on */
    uint32_t frameBytes;   /* header + codes + flags + logic */
    uint32_t seq;          /* +1 every frame, idle ones too */
    uint32_t run;          /* Acq run: +1 every 'acq start' */
    uint32_t first;        /* acquisition frame number of the first sample in this run */
    uint16_t count;        /* samples: CFG_USB_FRAME_SAMPLES, 0 when idle */
    uint16_t flags;        /* kRange*, kAway, kOn, kSlope, kPrevBad, kCorr, kMove; high byte: the logic lines that are real, 0 = no logic.
                              Logic follows the flags at once: count / 2 bytes, one a pair of samples, D0 = bit 0 */
    uint32_t lostGap;      /* samples not sent between the previous data frame and this one */
    uint32_t lostTotal;    /* since the host configured the device */
    uint32_t acqDrops;     /* Acq's own drops (pauses, overruns) */
    uint32_t sps;          /* aggregate rate, two channels interleaved */
    uint32_t tUs;          /* board micros() when armed */
    uint8_t  lag;          /* frames from a CFG word to its sample; CFG_ACQ_LAG_FIXED: the user fixed the range */
    uint8_t  g24[3];       /* signed, little-endian, in turns (board/StreamCorr.h) */
    uint32_t codesOff;     /* from the frame start */
    uint32_t flagsOff;
    int32_t  corrNa;       /* nA to add to the codes' reading (board/StreamCorr.h) */
    StreamCorr::Ends ends; /* valid with kCorr */
};
static_assert(sizeof(Hdr) == 88u, "header layout is the PC tool's");

enum : uint16_t { kRangeMask = 0x3u, kAway = StreamCorr::kAwayFlag, kOn = 0x10u, kPrevBad = 0x20u, kSlope = 0x08u, kCorr = 0x40u, kMove = 0x80u };

/* The correction's fields. Without one they stay 0. */
inline void setCorr(Hdr &h, int32_t corrNa, int32_t g24, bool move, uint8_t marks, const StreamCorr::Ends &e)
{
    h.flags  = (uint16_t)(h.flags | kCorr | (move ? (uint32_t)kMove : 0u) | (marks & StreamCorr::kSloped ? (uint32_t)kSlope : 0u) |
                          (marks & StreamCorr::kAway ? (uint32_t)kAway : 0u));
    h.lag    = (uint8_t)(h.lag | (marks & StreamCorr::kStart ? StreamCorr::kLagStart : 0u) | (marks & StreamCorr::kOpen ? StreamCorr::kLagOpen : 0u));
    h.corrNa = corrNa;
    h.ends   = e;
    h.g24[0] = (uint8_t)g24;
    h.g24[1] = (uint8_t)((uint32_t)g24 >> 8);
    h.g24[2] = (uint8_t)((uint32_t)g24 >> 16);
}

Ladder::Status begin();
Ladder::Status verify(char *detail, size_t n);
void           task();
bool           writeMayStart();   /* a DAC write and USB packets take turns: board/DacSlot asks. Interrupts off, as writeOver() */
void           writeOver();

extern const Console::Cmd cmds[];
extern const uint8_t      kCmdCount;

}  // namespace Usb
