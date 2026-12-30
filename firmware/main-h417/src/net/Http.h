/*
 * net/Http.h - port 80: the web app from the SD card, its WebSockets and its update (app/docs/DEVICE-WEB.md).
 * PORTABLE: the card is a WebStore::Port, the rest is net/Net and net/Services. Host test: test/web_test.cpp (parser,
 * WebSocket frames, read-only check), test/net (real sockets).
 *
 *   GET/HEAD /<8.3 name>   an app file from the card root; "/" = INDEX.HTM; "?..." ignored; names in any case.
 *                          Content type from the extension; anything that is not an app file: 404.
 *                          Cache-Control: no-cache, except a request with "?v=" (its address changes with its content).
 *   GET /ws/scpi           WebSocket, text: one SCPI line per message, one answer message per query (net/Scpi).
 *                          After the message NOTIFY the unit sends "!" by itself when a setting changed.
 *                          The first page that opens it drives the unit; a later one runs queries only (-203 for the
 *                          rest) until the driver lets go. A HiSLIP lock holds every page, as it holds port 5025.
 *   GET /ws/stream         WebSocket, binary: PAS1 frames exactly as on port 5026, one frame a message.
 *   GET /ws/stream5        the same, up to 5 frames a message, 12 ms at most (word WSGROUP in SYST:CAP?).
 *   GET /ws/stream6        the same, frames made about 3 times smaller, net/Pack.h (word PACK in SYST:CAP?).
 *                          One at a time (it lends a 16 KB send ring); a second one gets 503.
 *   POST /api/update/begin, PUT /api/update/file/<NAME>, POST /api/update/commit, POST /api/update/abort
 *   PUT /api/file/<NAME>.PAV   one clip onto the card (tools/send_file.py), same rules as an update.
 *                          net/WebUpdate. Only the driver's PC (its address), or any PC while no page drives, and
 *                          only the PC that began the update until it ends: others get 409.
 * HTTP/1.1 keep-alive. When every port 80 slot is busy a new connection waits (Net::holdSyn) and the
 * keep-alive connection idle longest is closed to make room, a new one without a request only after CFG_WEB_NEW_MS.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "board_config.h"
#include "net/Net.h"

namespace Scpi {
struct Session;
}

namespace Http {

void begin(Net::Slot first, uint8_t *tx0, uint8_t *wsTx, char *wsMsg /* CFG_WEB_WS_SCPI lines */, uint32_t (*ms)());   /* CFG_WEB_SLOTS from first */
void task();
void pump();   /* the page's stream only: Services::pump() */
bool    streaming();
uint8_t scpiClients();
uint8_t drives(const Scpi::Session &s);   /* a page drives the unit: 0 none, 1 this one, 2 another */

struct Stats {
    uint32_t requests, files, bytes, notFound, ws, refused, updates;
    uint32_t queued;     /* page files answered 503 while a clip or the panel update had the card */
    uint32_t released;   /* card buffer given back by a slow peer */
    uint32_t stalled;    /* connections dropped: they took nothing for CFG_WEB_STALL_MS */
};
const Stats &stats();
bool         busy();   /* a port 80 connection is open (App times the main loop pass while it is) */

/* ---- pure parts, also for the host test ---- */
enum class Method : uint8_t { None, Get, Head, Post, Put, Other };
struct Req {
    Method   method;
    bool     http10, bad, longPath, upgrade, connUpgrade, connClose, connKeep, wsV13, hasLen, chunked, expect100, cacheQ;
    char     path[48];    /* without the query */
    uint8_t  pathN;
    char     key[28];     /* Sec-WebSocket-Key */
    uint8_t  keyN;
    char     site[32];    /* Host or Origin, the first to come, lower case, without :80; longer = not this unit */
    uint8_t  siteN;
    bool     host, origin, same;
    uint8_t  lines;
    uint32_t clen;
};
void reqReset(Req &r);
/** One line without its CR LF. truncated: the line was longer than kept. true = the empty line: headers complete. */
bool reqLine(Req &r, const char *l, uint16_t n, bool truncated);
/** WebSockets and everything under /api/ ask this: no Origin (a program), or the page came from the host the request
 *  names, and that is an IPv4 address or this unit's own name (host, with or without ".local"). */
bool sameSite(const Req &r, const char *host);
/** true when every command of the line is a query (ends in '?') */
bool queryOnly(const char *s, uint16_t n);
/** Sec-WebSocket-Accept for a key: 28 characters and a NUL */
void wsAccept(const char *key, uint8_t n, char out[29]);

/* WebSocket frames from the client (RFC 6455 5.2), one byte at a time */
struct WsRx {
    uint8_t  hdr[14];
    uint8_t  hn, need, op, mi;
    bool     fin, masked, inMsg;
    uint32_t left;
    uint8_t  mask[4];
    uint8_t  ctl[125];
    uint8_t  ctlN, ctlOp;
};
enum WsEv : uint8_t { kWsData = 1u, kWsEnd = 2u, kWsCtl = 4u, kWsErr = 8u };
void    wsReset(WsRx &w);
uint8_t wsIn(WsRx &w, uint8_t b, uint8_t &data);   /* WsEv bits; kWsData: data holds the payload byte */

}  // namespace Http
