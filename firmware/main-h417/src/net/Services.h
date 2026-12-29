/*
 * net/Services.h - what the unit offers on the network, on top of net/Net. PORTABLE.
 *
 *   4880 HiSLIP         2 VISA sessions   TCPIP::<ip>::hislip0::INSTR
 *   5025 SCPI socket    3 connections     TCPIP::<ip>::5025::SOCKET
 *   5026 sample stream  1 connection      the USB stream frame: header, codes, flags, with a 64 B header
 *   5024 console        1 connection      the USB command channel: lines in, everything the console prints out
 *     80 HTTP            4 connections     the web app from the SD card, /ws/scpi, /ws/stream, update (net/Http)
 * Never slows the acquisition: a PC that does not keep up makes the stream skip ahead, and the header says how much.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "board/StreamCorr.h"
#include "net/Hislip.h"
#include "net/Net.h"
#include "net/Spill.h"

namespace Services {

/* Where the samples come from: board/Acq on the unit, a generator in the network test. */
struct View {
    uint32_t run, from, done, dma, drops;
    uint8_t  range, lag;
    bool     on;
};
struct Source {
    void (*view)(View &v);
    const uint16_t *codes;     /* CFG_ACQ_RING entries, index = frame number */
    const uint8_t  *flags;
    uint32_t (*ms)();
    uint32_t (*us)();
    void (*console)(char *line);
    StreamCorr::Got (*corr)(uint32_t first, uint32_t seq, uint32_t done, int32_t &corrNa, int32_t &g24, uint8_t &marks, StreamCorr::Ends &ends, int32_t &ref);   /* or null. ref: the stream's own, CapModel.h */
    /* CFG_NET_LOAN bytes of send ring that others may want back; nullptr = not free, or wanted back. use: in use from now
     * on, false = no longer. No function: no such ring. */
    uint8_t *(*loan)(bool use);
    uint8_t (*logic)(uint32_t run, uint32_t first, const uint32_t *&d);   /* the lines that are real, 0 = none, packed: LogicTap::bytes(); or null */
    uint32_t (*moves)(uint32_t first);   /* bits 15:0 StreamCorr::Starts, 31:16 RelayLog, for the frame from first on; or null */
    Spill::Io spill;           /* where the stream waits; all null = nowhere */
};

/* Why a stream frame was lost: the PC closed its window; no ACK: a segment lost, or a PC
   that drops in silence with its buffer full; there was room, the main loop came late;
   the acquisition reader itself skipped */
enum Why : uint8_t { kWindow, kNoAck, kLate, kOverrun };

struct Stats {
    uint32_t frames, samples, lost, textDropped;
    uint32_t plain;          /* frames sent plain to catch up */
    struct Late {
        uint32_t ms, gapUs, measured, read, room;   /* when; the longest pass since a frame went; samples not sent yet, of those read; free in the ring */
    } late;                  /* the last frame lost as kLate */
    uint32_t why[4];   /* frames lost, by reason: enum Why */
    uint32_t ackMs, anyMs;   /* longest wait for an ACK, and for any packet, at a frame lost as kNoAck */
    Net::SendState at;       /* the last of them */
};

void begin(const Source &src);              /* binds the ports: call once, before Net::link(true) */
void task();
/** The streams once more, right after the samples are read. Sent at the end of a pass only, a sample waited for nearly two:
 *  17.3 ms with passes of 8.7 ms, and it is overwritten after 16.4 [V] 26.1475 */
void pump();
void passStart(uint32_t us);                /* a main loop pass begins. Never called: commands do not wait */
/** May this one run a command now? raw SCPI 0 to 2, HiSLIP sessions, then the web slots. false = asked again next pass */
enum : uint8_t { kTurnRaw = 0u, kTurnHislip = 3u, kTurnWeb = kTurnHislip + Hislip::kSessions, kTurns = kTurnWeb + CFG_WEB_SLOTS };
bool turn(uint8_t who);
extern uint32_t g_part[9];   /* longest time of each part of the network task, us: 'loop' prints and clears them */
extern char     g_slow[24];   /* the command of the longest one, up to its values */
void part(uint8_t k, uint32_t &t);
void text(const char *s, size_t n);         /* everything the console prints */
bool textAll(const uint8_t *p, uint32_t n); /* bytes as they are to the console connection, all or none. true without one: they are gone */
const Stats &stats();
uint8_t scpiClients();
bool    streaming();

/* One sample stream connection (5026 or /ws/stream): where it is in the acquisition ring. net/Http uses it too. */
struct Stream {
    uint32_t conn, seq, run, cur, lostGap, lostTotal, idleMs, linesB;   /* linesB: the logic lines of its last frame */
    uint32_t pumpUs, gapUs;   /* the last look, and the longest time between two since a frame went out */
    bool     haveRun, fresh, ws;   /* ws: binary WebSocket messages of up to group frames */
    bool     full;                 /* no room at the last look */
    bool     pack;                 /* frames made smaller (net/Pack.h) */
    bool     plain;                /* the last one was not: we were behind */
    uint8_t  askN;                 /* port 5026: letters of "PACK\n" read so far */
    uint32_t needB;                /* room wanted before the next packed frame is tried: the last one's size and a bit */
    uint8_t  group, inMsg;         /* frames a message holds at most, and how many the open one has: 0 = none open */
    uint32_t msgUs;                /* its first frame */
    int32_t  ref;                  /* the reference in its corrNa */
    uint8_t *tx;                   /* the slot's own send ring */
    uint32_t txBytes;
};
/** tx: the slot's own send ring, back in place when the lent one is wanted (Source::loan) */
void streamOpen(Stream &st, Net::Slot slot, bool ws, uint8_t *tx, uint32_t txBytes, uint8_t group = 1u, bool pack = false);
/** The connection is gone: its slot gets tx again. false = not yet, call again */
bool streamRing(Net::Slot slot, uint8_t *tx, uint32_t txBytes);
/** true: ip holds a port 5025 or HiSLIP connection. any: set when anyone does (net/Http update rule) */
bool scpiPeer(uint32_t ip, bool &any);
void streamPump(Stream &st, Net::Slot slot);   /* up to CFG_ETH_STREAM_PASS frames into the slot's send ring */

#if !defined(CH32H417)
extern bool packRaw;   /* test/net/net_sim.h: port 5026 packed too */
extern bool spareTest; /* ... and its own ring as the waiting line's spare chunk, as with the page alone */
#else
constexpr bool spareTest = false;
#endif
extern const Net::Service kServices[];      /* for mDNS */
extern const uint8_t      kServiceCount;

}  // namespace Services
