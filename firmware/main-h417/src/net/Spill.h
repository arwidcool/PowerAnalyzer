#pragma once
/*
 * net/Spill.h - the sample stream's waiting line: what does not fit the send ring waits here and goes out in order. The PC gets it later,
 * nothing is skipped. First in borrowed RAM (the display core's clip ring), then on the card. PORTABLE: test/net runs it on a made-up card.
 *
 * Records: what is written between open() and close() goes to the send ring in one piece, so a WebSocket control frame never lands inside.
 * Chunks of CFG_SPILL_CHUNK bytes, numbered, full to the last byte: a record may end in the next one. A chunk is in a buffer or on the card,
 * or both. The card's places are written one behind the other, over all uses. Short waits never touch the card.
 */
#include <stdint.h>

#include "net/Net.h"

namespace Spill {

struct Io {
    uint8_t *(*ram)(bool use);    /* CFG_SPILL_BUFS chunks others may want back; nullptr = not free, or wanted back. use as in Services::Source::loan */
    uint32_t (*slots)();          /* chunks the card holds for us; 0 = no card, or no room on it */
    bool (*start)(bool write, uint32_t slot, uint32_t n, uint8_t *buf);   /* n chunks one after the other, up to CFG_SPILL_OP; one transfer at a time */
    uint8_t (*done)();            /* 1 = ok, 2 = failed, 4 + n = not yet, n chunks of a write are on the card: free */
};
struct Stats {
    uint32_t times, most;                /* used so often; the most bytes that waited */
    uint32_t writes, reads, fails, worstUs;   /* chunks to and from the card, the longest transfer */
    uint32_t ops, pauses, pauseMs;       /* writes, those with a pause of the card in them (CFG_SPILL_PAUSE_US), and how long all of them took */
    uint32_t away;                       /* frames lost while the line could not be had */
    uint32_t broken;                     /* a chunk did not come back from the card: the connection was ended */
    struct Full {
        uint32_t n, waits, opUs;         /* frames lost with the line in use; what waited at the last one; its card transfer ran that long */
        uint8_t  free, op;               /* buffers free; 0 = no transfer, 1 = to the card, 2 = from it */
    } full;
};

void begin(const Io &io, uint32_t (*us)(), uint8_t *(*extra)());   /* extra: one more chunk of RAM for this use of the line, or nullptr. The card never gets it */
bool spareBack();                 /* the extra chunk is wanted back. false = it still holds samples, ask again */
bool on(Net::Slot s);             /* this connection's bytes go here now */
bool take(Net::Slot s);           /* from now on. false = not free */
uint32_t room(uint32_t need);     /* for one record of need bytes, need at most CFG_SPILL_RECORD: 0, or need or more */
void open();
uint32_t write(const void *d, uint32_t n);
void rewrite(uint32_t back, const void *d, uint32_t n);   /* n bytes, `back` before the end of the open record */
void close();
void cancel();                    /* the open record was never there */
void lost(bool inUse);            /* a frame did not fit: how the line stood */
void task();                      /* once a pass: to the send ring, to and from the card */
const Stats &stats();
uint32_t waiting();               /* bytes, about */
bool brief();                     /* so little waits that plain frames may, too */

}  // namespace Spill
