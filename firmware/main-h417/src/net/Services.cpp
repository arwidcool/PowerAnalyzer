/*
 * net/Services.cpp - see Services.h.
 */
#include "net/Pack.h"
#include "net/Services.h"
#include "net/Spill.h"

#include <string.h>

#include "board/Usb.h"   /* Usb::Hdr: one frame format for both cables */
#include "board/LogicTap.h"
#include "board_config.h"
#include "net/CardOps.h"
#include "net/CmdTurn.h"
#include "net/Hislip.h"
#include "net/Http.h"
#include "net/Scpi.h"
#include "net/WebGuard.h"
#include "pa_cold.h"

namespace {

constexpr uint8_t  kRaw = 3u;
constexpr Net::Slot kStream = 0u, kConsole = 1u, kRaw0 = 2u, kHislip0 = 5u, kWeb0 = 9u;
static_assert(kRaw0 + kRaw == kHislip0 && kHislip0 + 2u * Hislip::kSessions == kWeb0, "every slot has one owner");
static_assert(kWeb0 + CFG_WEB_SLOTS == Net::kSlots, "web slots");

constexpr uint32_t kN      = CFG_ACQ_RING;
constexpr uint32_t kMask   = kN - 1u;
constexpr uint32_t kF      = CFG_USB_FRAME_SAMPLES;
constexpr uint32_t kLogicB = kF / 2u;   /* the logic lines, one byte a pair of samples, only while listening */
constexpr uint32_t kFrameB = CFG_ETH_STREAM_HDR + kF * 3u;
static_assert(sizeof(Usb::Hdr) == CFG_ETH_STREAM_HDR, "header");
static_assert(kF == StreamCorr::kCount, "StreamCorr means over one frame");
static_assert(CFG_ETH_STREAM_TX >= CFG_SPILL_CHUNK, "the waiting line's spare chunk");
static_assert(CFG_ETH_STREAM_TX >= 2u * (kFrameB + kLogicB) && (CFG_ETH_STREAM_TX & (CFG_ETH_STREAM_TX - 1u)) == 0u, "stream ring");
static_assert(CFG_WEB_WS_TX >= 2u * (kFrameB + kLogicB + 4u) && (CFG_WEB_WS_TX & (CFG_WEB_WS_TX - 1u)) == 0u, "WebSocket stream ring");
static_assert(CFG_ETH_FRESH_FRAMES + kF < kN, "freshness window");
constexpr uint32_t kPackHdr  = CFG_ETH_STREAM_HDR + 4u;   /* packed frames: with the start of a move behind the ends */
constexpr uint32_t kPackWorst = kPackHdr + 4u + Pack::worst(kF, kLogicB);
static_assert(kPackWorst <= CFG_WEB_WS_TX, "a packed frame fits the ring");
static_assert(kPackWorst + 4u <= CFG_SPILL_RECORD, "and a record of the waiting line");
static_assert(kFrameB + kLogicB < 65536u, "one PAS1 frame is one WebSocket message with a 16-bit length");
static_assert((CFG_ETH_TCP_BUF & (CFG_ETH_TCP_BUF - 1u)) == 0u, "power of 2");

constexpr uint32_t kPlainB   = kPackHdr + 4u + kF * 3u;   /* the same frame not packed, as the page unpacks it: the header with the moves stays */
static_assert(CFG_ETH_BEHIND_FRAMES + CFG_ETH_FRESH_FRAMES + 2u * kF < kN, "behind comes before lost");

constexpr uint32_t kPackMore = 512u;   /* room beyond the last packed frame's size: the next is seldom longer by more [M: 45 records] */

uint8_t s_netStreamTx[CFG_ETH_STREAM_TX] __attribute__((aligned(4)));
#if defined(CH32H417)
__attribute__((section(".dtcmfirst"), aligned(4)))   /* first in DTCM, not zeroed: see the linker script */
#endif
uint8_t s_netRx[kWeb0 - 1u][CFG_ETH_TCP_BUF];
uint8_t s_netTx[kWeb0 - 1u][CFG_ETH_TCP_BUF];
uint8_t s_netStreamRx[64];

/* Port 80 rings: CPU only (no DMA), in shared SRAM (ldscripts .v5fnet, DATA/MEMORY_MAP.md): DTCM has no 40 KB left */
#if defined(CH32H417)
#define PA_V5FNET __attribute__((section(".v5fnet"), aligned(4)))
#define PA_V5FMSG __attribute__((section(".v5fmsg"), aligned(4)))
#else
#define PA_V5FNET __attribute__((aligned(4)))
#define PA_V5FMSG __attribute__((aligned(4)))
#endif
uint8_t s_webRx[CFG_WEB_SLOTS][CFG_WEB_RX] PA_V5FNET;
uint8_t s_webTx[CFG_WEB_SLOTS][CFG_WEB_TX] PA_V5FNET;
uint8_t s_webWsTx[CFG_WEB_WS_TX] PA_V5FNET;
char    s_webMsg[CFG_WEB_WS_SCPI][CFG_SCPI_LINE] PA_V5FMSG;

Services::Source s_src;
Services::Stats  s_st;

Scpi::Session s_raw[kRaw];
uint32_t      s_rawConn[kRaw];

uint32_t s_conConn;
char     s_line[CFG_CONSOLE_LINE_MAX + 1u];
uint16_t s_lineN;
uint8_t  s_conFirst, s_rawFirst[kRaw];   /* WebGuard: the first line of the connection */

Services::Stream s_str;   /* port 5026 */

inline bool before(uint32_t a, uint32_t b) { return (int32_t)(a - b) < 0; }

/* ---------------------------------------------------------------- samples */

/* Where the next record goes: into the send ring, or into the waiting line (net/Spill) while that holds anything or the ring is full */
bool s_sp;

void route(Net::Slot slot, uint32_t need)
{
    s_sp = Spill::on(slot) || (Net::space(slot) < need && Spill::take(slot));
}
uint32_t txRoom(Net::Slot slot, uint32_t need) { return s_sp ? Spill::room(need) : Net::space(slot); }
void     txOpen() { if (s_sp) { Spill::open(); } }
void     txClose() { if (s_sp) { Spill::close(); } }
uint32_t tx(Net::Slot slot, const void *d, uint32_t n) { return s_sp ? Spill::write(d, n) : Net::write(slot, d, n); }
void     txBack(Net::Slot slot, uint32_t n)   /* the open record, all of it: n bytes */
{
    if (s_sp) {
        Spill::cancel();
    } else {
        Net::unwrite(slot, n);
    }
}
void txPatch(Net::Slot slot, uint32_t back, const void *d, uint32_t n)
{
    if (s_sp) {
        Spill::rewrite(back, d, n);
    } else {
        Net::rewrite(slot, back, d, n);
    }
}

void header(Services::Stream &st, Net::Slot slot, const Services::View &v, uint32_t first, uint32_t count, const int32_t *corr = nullptr, bool move = false, uint8_t marks = 0u, const StreamCorr::Ends &ends = {}, uint8_t lines = 0u, bool plain = false)
{
    const bool     moved  = st.pack && count != 0u;   /* the start of a move behind the ends */
    const bool     packed = moved && !plain;
    const uint32_t hdrB   = moved ? kPackHdr : CFG_ETH_STREAM_HDR;
    Usb::Hdr h{};
    h.magic      = packed ? Pack::kMagic : CFG_USB_MAGIC;
    h.proto      = CFG_USB_PROTO;
    h.hdrBytes   = (uint16_t)hdrB;
    h.frameBytes = count ? hdrB + kF * 3u + (lines ? kLogicB : 0u) : CFG_ETH_STREAM_HDR;
    h.seq        = st.seq++;
    h.run        = v.run;
    h.first      = first;
    h.count      = (uint16_t)count;
    h.flags      = (uint16_t)((v.range & Usb::kRangeMask) | (v.on ? (uint32_t)Usb::kOn : 0u) | (uint32_t)lines << 8);
    h.lostGap    = st.lostGap;
    h.lostTotal  = st.lostTotal;
    h.acqDrops   = v.drops;
    h.sps        = CFG_ACQ_SPS;
    h.tUs        = s_src.us();
    h.lag        = v.lag;
    h.codesOff   = hdrB;
    h.flagsOff   = hdrB + kF * 2u;
    if (corr != nullptr) {
        Usb::setCorr(h, corr[0], corr[1], move, marks, ends);
    }
    st.lostGap   = 0u;
    if (st.ws) {   /* RFC 6455 5.2, 5.4: FIN with the last piece, binary with the first; 7-bit or 16-bit length */
        const uint32_t n = h.frameBytes;
        const bool     first1 = st.inMsg == 0u, last = count == 0u || st.inMsg + 1u >= st.group;
        st.msgUs = first1 ? h.tUs : st.msgUs;
        st.inMsg = last ? 0u : (uint8_t)(st.inMsg + 1u);
        const uint8_t  w[4] = {(uint8_t)((last ? 0x80u : 0u) | (first1 ? 2u : 0u)), n < 126u ? (uint8_t)n : (uint8_t)126u, (uint8_t)(n >> 8), (uint8_t)n};
        (void)tx(slot, w, n < 126u ? 2u : 4u);
    }
    (void)tx(slot, &h, sizeof(h));
    if (moved) {
        const uint32_t moves = s_src.moves != nullptr ? s_src.moves(first) : 0u;
        (void)tx(slot, &moves, sizeof(moves));
    }
}

void lose(Services::Stream &st, uint32_t n, Services::Why why)
{
    s_st.why[why] += n / kF;
    st.lostGap += n;
    st.lostTotal += n;
    s_st.lost += n;
    st.gapUs = 0u;
}

/* The open message ends here: the page gets what it has. false = no room yet */
bool closeMsg(Services::Stream &st, Net::Slot slot)
{
    const uint8_t end[2] = {0x80u, 0u};
    if (st.inMsg != 0u) {
        s_sp = Spill::on(slot);
        if (txRoom(slot, sizeof(end)) < sizeof(end)) {
            return false;
        }
        txOpen();
        (void)tx(slot, end, sizeof(end));
        txClose();
        st.inMsg = 0u;
    }
    return true;
}

/* The waiting line's spare chunk: port 5026's own send ring while nobody is on it */
PA_COLD uint8_t *spare() { return Net::peer(kStream) == 0u || Services::spareTest ? s_netStreamTx : nullptr; }

/* The packed frame goes straight into the send ring. ok = false: it was longer than the room */
struct PackOut {
    Net::Slot slot;
    uint32_t  n;
    bool      ok;
    void put(const uint8_t *d, uint32_t k)
    {
        const uint32_t w = tx(slot, d, k);
        n += w;
        ok = ok && w == k;
    }
};

/* Codes, marks and lines behind the header just written, then the sizes in it. false = no room */
bool packFrame(Services::Stream &st, Net::Slot slot, uint32_t i, const uint32_t *logic, uint8_t lines, uint32_t &bytes)
{
    PackOut o{slot, 0u, true};
    Pack::codes(s_src.codes + i, s_src.flags + i, kF, o);
    const uint32_t  codesB = o.n;
    const uint32_t *w      = reinterpret_cast<const uint32_t *>(s_src.flags + i);
    for (uint32_t k = 0u; k < kF / 4u; k += 32u) {
        Pack::words(w + k, k, Pack::kLagMarks, 0u, o);
    }
    uint32_t part[32], last = 0u;
    for (uint32_t k = 0u; lines != 0u && k < kLogicB / 8u; k += 16u) {
        LogicTap::bytes(logic + k, 16u, lines, part);
        Pack::words(part, k * 2u, 1u, last, o);
        last = part[31];
    }
    const uint32_t frameB = kPackHdr + o.n, wsB = st.ws ? 4u : 0u;
    bytes = o.n + kPackHdr + wsB;
    if (!o.ok) {
        st.needB = kPackWorst;
        return false;
    }
    const uint32_t flagsOff = kPackHdr + codesB;
    txPatch(slot, frameB - offsetof(Usb::Hdr, frameBytes), &frameB, 4u);
    txPatch(slot, frameB - offsetof(Usb::Hdr, flagsOff), &flagsOff, 4u);
    if (st.ws) {
        const uint8_t len[2] = {(uint8_t)(frameB >> 8), (uint8_t)frameB};
        txPatch(slot, frameB + 2u, len, 2u);
    }
    st.needB = bytes + kPackMore < kPackWorst ? bytes + kPackMore : kPackWorst;
    return true;
}

/* One frame into the send ring. false = nothing to do now. Same cut as the USB stream; a slow PC loses the oldest frames only. */
bool streamFrame(Services::Stream &st, Net::Slot slot)
{
    const uint32_t wsB = st.ws ? 4u : 0u;
    Services::View v;
    s_src.view(v);
    if (!v.on) {
        st.haveRun = false;
        if (!closeMsg(st, slot)) {
            return false;
        }
        if ((uint32_t)(s_src.ms() - st.idleMs) >= CFG_USB_IDLE_MS && (s_sp = Spill::on(slot), txRoom(slot, CFG_ETH_STREAM_HDR + wsB)) >= CFG_ETH_STREAM_HDR + wsB) {
            st.idleMs = s_src.ms();
            txOpen();
            header(st, slot, v, 0u, 0u);
            txClose();
        }
        return false;
    }
    const uint32_t from = (v.from + kF - 1u) & ~(kF - 1u);
    if (!st.haveRun || v.run != st.run) {
        st.haveRun = true;
        st.run     = v.run;
        st.cur     = from;
        if (st.fresh && (int32_t)(from + kN - v.dma) < (int32_t)CFG_ETH_FRESH_FRAMES) {
            st.cur = (v.done & ~(kF - 1u)) - kF;   /* opened in the middle of a run: from now on, nothing is lost */
        }
        st.fresh = false;
    }
    if (before(st.cur, from)) {
        lose(st, from - st.cur, Services::kOverrun);
        st.cur = from;
    }
    const uint32_t need = st.pack ? st.needB : kFrameB + st.linesB + wsB;
    /* Behind: plain frames need room for two. A ring that takes a packed one but not those would keep the slow way until frames are lost: 1 in 110
     * starts with a full PC, 15738 samples behind, 3436 B free [V] 12-29. Then the line at once */
    const uint32_t behind = v.dma - st.cur;
    const bool     late   = st.pack && behind >= CFG_ETH_BEHIND_FRAMES;
    route(slot, late ? 2u * (kPlainB + st.linesB) : need);
    const bool    room = txRoom(slot, need) >= need;
    const int32_t left = (int32_t)(st.cur + kN - v.dma) - (int32_t)CFG_ETH_FRESH_FRAMES;
    if (left < 0) {   /* about to be overwritten: the oldest frames go, the rest is still good */
        const uint32_t n = ((uint32_t)-left + kF - 1u) & ~(kF - 1u);
        const Services::Why why = st.gapUs > CFG_ETH_LATE_US || (room && !st.full) ? Services::kLate : Net::shut(slot) ? Services::kWindow : Services::kNoAck;
        if (why == Services::kLate) {
            s_st.late = {s_src.ms(), st.gapUs, v.dma - st.cur, v.done - st.cur, Net::space(slot)}; Net::sendState(slot, s_st.at);
        }
        if (why == Services::kNoAck) {
            uint32_t ack, any;
            Net::waits(slot, ack, any);
            s_st.ackMs = ack > s_st.ackMs ? ack : s_st.ackMs;
            s_st.anyMs = any > s_st.anyMs ? any : s_st.anyMs;
            Net::sendState(slot, s_st.at);
            Spill::lost(s_sp);
        }
        lose(st, n, why);
        st.cur += n;
    }
    st.full = !room;
    if (!room || before(v.done, st.cur + kF)) {
        return false;   /* no room, or not processed yet */
    }
    int32_t         corr[2];
    const int32_t   ref   = st.ref;
    uint8_t         marks = 0u;
    StreamCorr::Ends ends{};
    StreamCorr::Got got = s_src.corr ? s_src.corr(st.cur, st.seq, v.done, corr[0], corr[1], marks, ends, st.ref) : StreamCorr::Got::No;
    if (got == StreamCorr::Got::Wait) {
        return false;   /* the capacitor model's step over its end comes within 1 ms */
    }
    const uint32_t *logic = nullptr;
    const uint8_t  lines = s_src.logic ? s_src.logic(v.run, st.cur, logic) : (uint8_t)0u;
    st.linesB            = lines ? kLogicB : 0u;
    if (!st.pack && txRoom(slot, kFrameB + st.linesB + wsB) < kFrameB + st.linesB + wsB) {
        return false;
    }
    /* Behind with room for two: it is us, not the PC (its ring would be full). By what is measured, that is what overwrites: read are they at
     * the start of a pass, sent at its end 3 to 4 ms later [V] 12-28. Plain, a copy instead of the packing. Into the waiting line only while
     * little waits there: plain is 3 times as long, its RAM then holds less than the card's longest pause. Not at all lost 4 to 5 frames in
     * every start from 10 V up [V] 12-29 */
    const uint32_t plainB = kPlainB + st.linesB;
    const bool plain = late &&
                       (s_sp ? (Spill::brief() || behind >= CFG_ETH_LAST_FRAMES) && txRoom(slot, plainB) >= plainB : txRoom(slot, 0u) >= 2u * plainB);
    const uint32_t i = st.cur & kMask, seq = st.seq, gap = st.lostGap, msgUs = st.msgUs;   /* frames never wrap the ring (Usb.cpp checks it) */
    const uint8_t inMsg = st.inMsg;
    txOpen();
    header(st, slot, v, st.cur, kF, got != StreamCorr::Got::No ? corr : nullptr, got == StreamCorr::Got::Move, marks, ends, lines, plain);
    uint32_t bytes = (plain ? kPackHdr + kF * 3u : kFrameB) + st.linesB + wsB;
    if (st.pack && !plain) {
        if (!packFrame(st, slot, i, logic, lines, bytes)) {   /* as if never tried: again when there is room for the longest */
            txBack(slot, bytes);
            st.seq     = seq;
            st.lostGap = gap;
            st.inMsg   = inMsg;
            st.msgUs   = msgUs;
            st.ref     = ref;
            return false;
        }
    } else {
        (void)tx(slot, s_src.codes + i, kF * 2u);
        (void)tx(slot, s_src.flags + i, kF);
    }
    if (lines && (plain || !st.pack)) {
        uint32_t part[32];
        for (uint32_t k = 0u; k < kLogicB / 8u; k += 16u) {
            LogicTap::bytes(logic + k, 16u, lines, part);
            (void)tx(slot, part, sizeof(part));
        }
    }
    s_src.view(v);
    if ((int32_t)(st.cur + kN - v.dma) <= 0) {   /* the DMA reached it during the copy: nothing of it has left yet, nothing will */
        txBack(slot, bytes);
        st.seq     = seq;
        st.lostGap = gap;
        st.inMsg   = inMsg;
        st.msgUs   = msgUs;
        lose(st, kF, Services::kLate);
        st.cur += kF;
        return true;
    }
    txClose();
    st.cur += kF;
    st.gapUs = 0u;
    s_st.frames++;
    s_st.samples += kF;
    st.plain = plain;
    s_st.plain += plain ? 1u : 0u;
    return true;
}

/* The bigger send ring, lent while nobody else needs it: a PC that is away for 40 ms loses nothing. When it
 * is wanted back nothing new goes in until what the PC has not confirmed fits the slot's own ring. false = no frame now. */
int8_t s_loan = -1;   /* the slot that has it */

bool ringTask(Services::Stream &st, Net::Slot slot)
{
    if (s_src.loan == nullptr) {
        return true;
    }
    if (s_loan == (int8_t)slot) {
        if (s_src.loan(true) != nullptr) {
            return true;
        }
        return Services::streamRing(slot, st.tx, st.txBytes);   /* wanted back */
    }
    if (s_loan >= 0 || s_src.loan(false) == nullptr) {
        return true;
    }
    uint8_t *const p = s_src.loan(true);
    if (p != nullptr && Net::setTx(slot, p, CFG_NET_LOAN)) {
        s_loan = (int8_t)slot;
        return true;
    }
    (void)s_src.loan(false);
    return p == nullptr;
}

void streamTask()
{
    if (!Net::open(kStream)) {
        if (s_loan == (int8_t)kStream) {
            (void)Services::streamRing(kStream, s_netStreamTx, sizeof(s_netStreamTx));
        }
        return;
    }
    if (!Services::spareTest && !Spill::spareBack()) {   /* its ring still holds samples of the page */
        return;
    }
    if (s_str.conn != Net::conn(kStream)) {
        Services::streamOpen(s_str, kStream, false, s_netStreamTx, sizeof(s_netStreamTx)
#if !defined(CH32H417)
                             , 1u, Services::packRaw
#endif
        );
    }
    /* "PACK\n": packed frames from here on, as the page gets them. Plain ones are 3 MB/s, and with the page open beside them this slot has
     * no lent ring: a PC busy for 20 ms lost some each time [V] 26.1043 */
    uint8_t b[16];
    for (uint32_t n = Net::read(kStream, b, sizeof(b)); n != 0u; n = Net::read(kStream, b, sizeof(b))) {
        static const char kAsk[] = "PACK\n";
        for (uint32_t k = 0u; k < n; k++) {
            s_str.askN = b[k] == (uint8_t)kAsk[s_str.askN] ? (uint8_t)(s_str.askN + 1u) : b[k] == (uint8_t)kAsk[0] ? (uint8_t)1u : (uint8_t)0u;
            if (s_str.askN == sizeof(kAsk) - 1u) {
                s_str.pack = true;
                s_str.askN = 0u;
            }
        }
    }
    if (Net::peerDone(kStream)) {
        Net::close(kStream);
        return;
    }
    Services::streamPump(s_str, kStream);
}

/* ---------------------------------------------------------------- console */

PA_COLD void consoleIn()
{
    uint8_t b;
    while (Net::read(kConsole, &b, 1u)) {
        if (s_conFirst != WebGuard::kDone && WebGuard::request(s_conFirst, b)) {
            Net::abort(kConsole);
            return;
        }
        if (b == '\n' || b == '\r') {
            if (s_lineN) {
                s_line[s_lineN] = '\0';
                s_lineN         = 0u;
                s_src.console(s_line);
                return;   /* one command per pass */
            }
        } else if (s_lineN < CFG_CONSOLE_LINE_MAX) {
            s_line[s_lineN++] = (char)b;
        }
    }
}

void consoleTask()
{
    if (!Net::open(kConsole)) {
        return;
    }
    if (s_conConn != Net::conn(kConsole)) {
        s_conConn = Net::conn(kConsole);
        s_lineN    = 0u;
        s_conFirst = WebGuard::kNew;
    }
    if (Net::avail(kConsole)) {
        consoleIn();
    }
    if (Net::peerDone(kConsole)) {
        Net::close(kConsole);
    }
}

/* ---------------------------------------------------------------- SCPI socket */

void rawTask(uint8_t k)
{
    const Net::Slot  c = (Net::Slot)(kRaw0 + k);
    Scpi::Session   &s = s_raw[k];
    if (!Net::open(c)) {
        if (s_rawConn[k] != 0u) {   /* gone: what it waits for is given back */
            s_rawConn[k] = 0u;
            Scpi::clear(s);
        }
        return;
    }
    if (s_rawConn[k] != Net::conn(c)) {
        s_rawConn[k]  = Net::conn(c);
        s_rawFirst[k] = WebGuard::kNew;
        Scpi::reset(s);
    }
    const uint32_t n = Hislip::locked() ? 0u : Net::avail(c);
    for (uint32_t i = 0; i < n && i < CFG_SCPI_LINE && !Scpi::busy(s); i++) {   /* up to one line a pass */
        uint8_t b;
        (void)Net::read(c, &b, 1u);
        if (s_rawFirst[k] != WebGuard::kDone && WebGuard::request(s_rawFirst[k], b)) {
            Net::abort(c);
            return;
        }
        (void)Scpi::feed(s, &b, 1u, false);
    }
    char           was[sizeof Services::g_slow];
    const char    *u  = s.next;
    const uint32_t t0 = s_src.us();
    uint8_t        k2 = 0u;
    for (; u && u[k2] && u[k2] != ';' && k2 < sizeof(was) - 1u; k2++) {
        was[k2] = u[k2];
    }
    was[k2] = '\0';
    if (!Scpi::busy(s) || Services::turn((uint8_t)(Services::kTurnRaw + k))) {
        Scpi::task(s);
    }
    const uint32_t took = s_src.us() - t0;
    if (took > Services::g_part[8]) {
        Services::g_part[8] = took;
        memcpy(Services::g_slow, was, sizeof(was));
    }
    if (s.ready && Net::space(c) >= s.outN) {
        (void)Net::write(c, s.out, s.outN);
        Scpi::taken(s);
    }
    if (Net::peerDone(c) && !Scpi::busy(s)) {
        Net::close(c);
    }
}

}  // namespace

namespace Services {

PA_COLD_DATA const Net::Service kServices[] = {
    {"_hislip._tcp", (uint16_t)CFG_ETH_PORT_HISLIP},
    {"_scpi-raw._tcp", (uint16_t)CFG_ETH_PORT_SCPI},
    {"_pa-stream._tcp", (uint16_t)CFG_ETH_PORT_STREAM},
};
const uint8_t kServiceCount = (uint8_t)(sizeof(kServices) / sizeof(kServices[0]));

PA_COLD void begin(const Source &src)
{
    s_src = src;
    Spill::begin(src.spill, src.us, spare);   /* nobody on port 5026 */
    Net::bind(kStream, CFG_ETH_PORT_STREAM, s_netStreamRx, sizeof(s_netStreamRx), s_netStreamTx, sizeof(s_netStreamTx));
    for (uint8_t i = 1u; i < kWeb0; i++) {
        const uint16_t port = (uint16_t)(i == kConsole ? CFG_ETH_PORT_CONSOLE : i < kHislip0 ? CFG_ETH_PORT_SCPI : CFG_ETH_PORT_HISLIP);
        Net::bind(i, port, s_netRx[i - 1u], CFG_ETH_TCP_BUF, s_netTx[i - 1u], CFG_ETH_TCP_BUF);
    }
    for (uint8_t i = 0; i < CFG_WEB_SLOTS; i++) {
        Net::bind((Net::Slot)(kWeb0 + i), CFG_WEB_PORT, s_webRx[i], CFG_WEB_RX, s_webTx[i], CFG_WEB_TX);
    }
    Net::holdSyn(CFG_WEB_PORT);
    Hislip::begin(kHislip0, src.ms);
    Http::begin(kWeb0, s_webTx[0], s_webWsTx, s_webMsg[0], src.ms);
}

uint32_t g_part[9];
char     g_slow[24];

CmdTurn<kTurns> s_turn;
uint32_t        s_passAt;
bool            s_passOn;

void passStart(uint32_t us)
{
    s_passAt = us;
    s_passOn = true;
}

bool turn(uint8_t who) { return !s_passOn || s_turn.go(who, s_src.us() - s_passAt); }

void part(uint8_t k, uint32_t &t)
{
    const uint32_t now = s_src.us(), d = now - t;
    g_part[k]          = d > g_part[k] ? d : g_part[k];
    t                  = now;
}

void pump()
{
    if (Net::open(kStream) && s_str.conn == Net::conn(kStream)) {
        streamPump(s_str, kStream);
    }
    Http::pump();
}

void task()
{
    uint32_t t = s_src.us();
    Spill::task();
    streamTask();
    part(1u, t);
    consoleTask();
    part(2u, t);
    for (uint8_t k = 0; k < kRaw; k++) {
        rawTask(k);
    }
    part(3u, t);
    Hislip::task();
    if (CardOps::active()) {
        CardOps::run(s_src.ms());
    }
    part(4u, t);
    Http::task();
    part(5u, t);
}

PA_COLD bool textAll(const uint8_t *p, uint32_t n)
{
    return !Net::open(kConsole) || (Net::space(kConsole) >= n && Net::write(kConsole, p, n) == n);
}

void text(const char *s, size_t n)
{
    if (Net::open(kConsole)) {
        s_st.textDropped += (uint32_t)n - Net::write(kConsole, s, (uint32_t)n);
    }
}

const Stats &stats() { return s_st; }

PA_COLD uint8_t scpiClients()
{
    uint8_t n = Hislip::clients();
    for (uint8_t k = 0; k < kRaw; k++) {
        n = (uint8_t)(n + (Net::open((Net::Slot)(kRaw0 + k)) ? 1u : 0u));
    }
    return (uint8_t)(n + Http::scpiClients());
}

PA_COLD bool streaming() { return Net::open(kStream) || Http::streaming(); }

PA_COLD bool scpiPeer(uint32_t ip, bool &any)
{
    bool hit = false;
    for (Net::Slot s = kRaw0; s < kWeb0; s++) {   /* raw SCPI and HiSLIP */
        const uint32_t p = Net::open(s) ? Net::peer(s) : 0u;
        any = any || p != 0u;
        hit = hit || (p != 0u && p == ip);
    }
    return hit;
}

PA_COLD bool streamRing(Net::Slot slot, uint8_t *tx, uint32_t txBytes)
{
    if (!Net::setTx(slot, tx, txBytes)) {
        return false;
    }
    if (s_loan == (int8_t)slot) {
        s_loan = -1;
        (void)s_src.loan(false);
    }
    return true;
}

#if !defined(CH32H417)
bool packRaw, spareTest;
#endif
PA_COLD void streamOpen(Stream &st, Net::Slot slot, bool ws, uint8_t *tx, uint32_t txBytes, uint8_t group, bool pack)
{
    st         = Stream{};
    st.pack    = pack;
    st.needB   = kPackWorst;
    Net::quick(slot);
    st.conn    = Net::conn(slot);
    st.ws      = ws;
    st.group   = group;
    st.ref     = StreamCorr::kNone;
    st.tx      = tx;
    st.txBytes = txBytes;
    st.fresh   = true;
    st.idleMs  = s_src.ms() - CFG_USB_IDLE_MS;
    st.pumpUs  = s_src.us();
}

void streamPump(Stream &st, Net::Slot slot)
{
    const uint32_t now = s_src.us(), gap = now - st.pumpUs;
    st.pumpUs = now;
    st.gapUs  = gap > st.gapUs ? gap : st.gapUs;
    if (!ringTask(st, slot)) {
        return;
    }
    for (uint8_t k = 0; streamFrame(st, slot); k++) {
        if (k + 1u >= (st.plain ? CFG_ETH_STREAM_CATCH : CFG_ETH_STREAM_PASS)) {
            break;
        }
    }
    if (st.inMsg != 0u && s_src.us() - st.msgUs >= CFG_WEB_WS_GROUP_US) {
        (void)closeMsg(st, slot);
    }
}

}  // namespace Services
