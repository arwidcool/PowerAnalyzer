/*
 * net/Services.cpp - see Services.h.
 */
#include "net/Services.h"

#include <string.h>

#include "board/Usb.h"   /* Usb::Hdr: one frame format for both cables */
#include "board_config.h"
#include "net/Hislip.h"
#include "net/Scpi.h"
#include "pa_cold.h"

namespace {

constexpr uint8_t  kRaw = 3u;
constexpr Net::Slot kStream = 0u, kConsole = 1u, kRaw0 = 2u, kHislip0 = 5u;
static_assert(kRaw0 + kRaw == kHislip0 && kHislip0 + 2u * Hislip::kSessions == Net::kSlots, "every slot has one owner");

constexpr uint32_t kN      = CFG_ACQ_RING;
constexpr uint32_t kMask   = kN - 1u;
constexpr uint32_t kF      = CFG_USB_FRAME_SAMPLES;
constexpr uint32_t kFrameB = CFG_ETH_STREAM_HDR + kF * 3u;
static_assert(sizeof(Usb::Hdr) == CFG_ETH_STREAM_HDR, "header");
static_assert(CFG_ETH_STREAM_TX >= 2u * kFrameB && (CFG_ETH_STREAM_TX & (CFG_ETH_STREAM_TX - 1u)) == 0u, "stream ring");
static_assert((CFG_ETH_TCP_BUF & (CFG_ETH_TCP_BUF - 1u)) == 0u, "power of 2");

uint8_t s_netStreamTx[CFG_ETH_STREAM_TX] __attribute__((aligned(4)));
uint8_t s_netRx[Net::kSlots - 1u][CFG_ETH_TCP_BUF];
uint8_t s_netTx[Net::kSlots - 1u][CFG_ETH_TCP_BUF];
uint8_t s_netStreamRx[64];

Services::Source s_src;
Services::Stats  s_st;

Scpi::Session s_raw[kRaw];
uint32_t      s_rawConn[kRaw];

uint32_t s_conConn;
char     s_line[CFG_CONSOLE_LINE_MAX + 1u];
uint16_t s_lineN;

uint32_t s_strConn, s_seq, s_run, s_cur, s_lostGap, s_lostTotal, s_idleMs;
bool     s_haveRun, s_new;

inline bool before(uint32_t a, uint32_t b) { return (int32_t)(a - b) < 0; }

/* ---------------------------------------------------------------- samples */

void header(const Services::View &v, uint32_t first, uint32_t count)
{
    Usb::Hdr h{};
    h.magic      = CFG_USB_MAGIC;
    h.proto      = CFG_USB_PROTO;
    h.hdrBytes   = (uint16_t)CFG_ETH_STREAM_HDR;
    h.frameBytes = count ? kFrameB : CFG_ETH_STREAM_HDR;
    h.seq        = s_seq++;
    h.run        = v.run;
    h.first      = first;
    h.count      = (uint16_t)count;
    h.flags      = (uint16_t)((v.range & Usb::kRangeMask) | (v.on ? (uint32_t)Usb::kOn : 0u));
    h.lostGap    = s_lostGap;
    h.lostTotal  = s_lostTotal;
    h.acqDrops   = v.drops;
    h.sps        = CFG_ACQ_SPS;
    h.tUs        = s_src.us();
    h.lag        = v.lag;
    h.codesOff   = CFG_ETH_STREAM_HDR;
    h.flagsOff   = CFG_ETH_STREAM_HDR + kF * 2u;
    s_lostGap    = 0u;
    (void)Net::write(kStream, &h, sizeof(h));
}

void lose(uint32_t n)
{
    s_lostGap += n;
    s_lostTotal += n;
    s_st.lost += n;
}

/* One frame into the send ring. false = nothing to do now. Same cut and skip rules as the USB stream. */
bool streamFrame()
{
    Services::View v;
    s_src.view(v);
    if (!v.on) {
        s_haveRun = false;
        if ((uint32_t)(s_src.ms() - s_idleMs) >= CFG_USB_IDLE_MS && Net::space(kStream) >= CFG_ETH_STREAM_HDR) {
            s_idleMs = s_src.ms();
            header(v, 0u, 0u);
        }
        return false;
    }
    const uint32_t from = (v.from + kF - 1u) & ~(kF - 1u);
    if (!s_haveRun || v.run != s_run) {
        s_haveRun = true;
        s_run     = v.run;
        s_cur     = from;
        if (s_new && (int32_t)(from + kN - v.dma) < (int32_t)CFG_USB_FRESH_FRAMES) {
            s_cur = (v.done & ~(kF - 1u)) - kF;   /* opened in the middle of a run: from now on, nothing is lost */
        }
        s_new = false;
    }
    if (before(s_cur, from)) {
        lose(from - s_cur);
        s_cur = from;
    }
    if (before(v.done, s_cur + kF)) {
        return false;   /* not processed yet */
    }
    if ((int32_t)(s_cur + kN - v.dma) < (int32_t)CFG_USB_FRESH_FRAMES) {   /* the PC was slow: newest whole frame */
        const uint32_t newest = (v.done & ~(kF - 1u)) - kF;
        if (before(s_cur, newest)) {
            lose(newest - s_cur);
            s_cur = newest;
        }
        if ((int32_t)(s_cur + kN - v.dma) < (int32_t)CFG_USB_FRESH_FRAMES) {
            return false;   /* the reader itself is behind: Acq counts that */
        }
    }
    if (Net::space(kStream) < kFrameB) {
        return false;
    }
    const uint32_t i = s_cur & kMask;   /* frames never wrap the ring (Usb.cpp checks it) */
    header(v, s_cur, kF);
    (void)Net::write(kStream, s_src.codes + i, kF * 2u);
    (void)Net::write(kStream, s_src.flags + i, kF);
    s_cur += kF;
    s_st.frames++;
    s_st.samples += kF;
    return true;
}

void streamTask()
{
    if (!Net::open(kStream)) {
        return;
    }
    if (s_strConn != Net::conn(kStream)) {
        s_strConn = Net::conn(kStream);
        s_seq = s_lostGap = s_lostTotal = 0u;
        s_haveRun = false;
        s_new     = true;
        s_idleMs  = s_src.ms() - CFG_USB_IDLE_MS;
    }
    uint8_t b[16];
    while (Net::read(kStream, b, sizeof(b))) {   /* nothing is expected from the PC here */
    }
    if (Net::peerDone(kStream)) {
        Net::close(kStream);
        return;
    }
    for (uint8_t k = 0; k < CFG_ETH_STREAM_PASS && streamFrame(); k++) {
    }
}

/* ---------------------------------------------------------------- console */

PA_COLD void consoleIn()
{
    uint8_t b;
    while (Net::read(kConsole, &b, 1u)) {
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
        s_lineN   = 0u;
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
        return;
    }
    if (s_rawConn[k] != Net::conn(c)) {
        s_rawConn[k] = Net::conn(c);
        Scpi::reset(s);
    }
    const uint32_t n = Hislip::locked() ? 0u : Net::avail(c);
    for (uint32_t i = 0; i < n && i < CFG_SCPI_LINE && !Scpi::busy(s); i++) {   /* up to one line a pass */
        uint8_t b;
        (void)Net::read(c, &b, 1u);
        (void)Scpi::feed(s, &b, 1u, false);
    }
    Scpi::task(s);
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
    Net::bind(kStream, CFG_ETH_PORT_STREAM, s_netStreamRx, sizeof(s_netStreamRx), s_netStreamTx, sizeof(s_netStreamTx));
    for (uint8_t i = 1u; i < Net::kSlots; i++) {
        const uint16_t port = (uint16_t)(i == kConsole ? CFG_ETH_PORT_CONSOLE : i < kHislip0 ? CFG_ETH_PORT_SCPI : CFG_ETH_PORT_HISLIP);
        Net::bind(i, port, s_netRx[i - 1u], CFG_ETH_TCP_BUF, s_netTx[i - 1u], CFG_ETH_TCP_BUF);
    }
    Hislip::begin(kHislip0, src.ms);
}

void task()
{
    streamTask();
    consoleTask();
    for (uint8_t k = 0; k < kRaw; k++) {
        rawTask(k);
    }
    Hislip::task();
}

void text(const char *s, size_t n)
{
    if (Net::open(kConsole)) {
        s_st.textDropped += (uint32_t)n - Net::write(kConsole, s, (uint32_t)n);
    }
}

const Stats &stats() { return s_st; }

uint8_t scpiClients()
{
    uint8_t n = Hislip::clients();
    for (uint8_t k = 0; k < kRaw; k++) {
        n = (uint8_t)(n + (Net::open((Net::Slot)(kRaw0 + k)) ? 1u : 0u));
    }
    return n;
}

bool streaming() { return Net::open(kStream); }

}  // namespace Services
