/*
 * test/net/net_tap.cpp - the firmware's network stack (src/net) on a Linux TAP device, so the real Linux TCP stack and
 * PyVISA can talk to it. The instrument is a model: samples at 800 kSPS, an output that takes 50 ms to come on.
 *   net_tap <tap name> [static ip] [loss %] [seconds]
 *   net_tap sim   the clock and the PC modelled, no TAP device: net_sim.h
 * The web server's card is v3f/FatW on a blank FAT32 image in RAM (8 MB, 4 KB clusters, MBR), one block transfer per
 * poll, as slow per step as the card on the unit.
 * Run by test/net/run.sh. Nothing of this is in the firmware.
 */
#include <errno.h>
#include <fcntl.h>
#include <linux/if.h>
#include <linux/if_tun.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#include <deque>
#include <map>
#include <string>
#include <vector>

#include <algorithm>
#include "boot_map.h"
#include "fw_state.h"
#include "net/FwUpdate.h"
#include "board/LogicTap.h"
#include "board_config.h"
#include "net/Net.h"
#include "net/Scpi.h"
#include "net/Services.h"
#include "net/WebStore.h"
#include "v3f/FatW.h"

namespace {

int      s_fd;
unsigned s_loss;      /* 1/10 % */
uint8_t  s_tx[1600];
uint32_t s_dropped;

bool     s_simOn;
bool     s_rises;
bool     s_rough;   /* samples with noise like the real ones, 8 bits: the packed stream's size is right */
uint16_t code(uint32_t i)
{
    const uint32_t x = (i ^ i >> 7) * 2654435761u;
    if (s_rises && i % 1000000u < 160000u) {   /* 0.2 s of every 1.25: 2 MB/s packed, as in a rise of the output */
        return (uint16_t)(30000u + (x >> 16));
    }
    return s_rough ? (uint16_t)(30000u + (x >> 24) * 3u / 4u) : (uint16_t)(i * 7u);
}
uint64_t s_simUs;   /* net_sim.h: us since the start */
uint64_t kBase0();
uint64_t us64()
{
    if (s_simOn) {
        return kBase0() + s_simUs;
    }
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000u + (uint64_t)t.tv_nsec / 1000u;
}
/* start near the wrap of every counter the firmware has */
const uint64_t kBase = us64();
uint64_t kBase0() { return kBase; }
uint32_t us() { return (uint32_t)(us64() - kBase + 0xFFFFFFFFull - 20000000ull); }
uint32_t ms() { return (uint32_t)((us64() - kBase) / 1000u + 0xFFFFFFFFull - 15000ull); }
uint32_t rnd()
{
    static bool s_one;
    if (!s_one) {
        s_one = true;
        return 0xFFFFF000u;   /* the first connection wraps its sequence numbers at once */
    }
    return ((uint32_t)rand() << 16) ^ (uint32_t)rand() ^ us();
}
bool lost() { return s_loss && (unsigned)(rand() % 1000) < s_loss; }

/* ---- losses on demand, console line "drop <kind> <n>" (test t_drop). Only stream data segments, ports 80 and 5026:
 *   mid n    the next new segment that is not the last one queued, n sends of it
 *   tail n   the next new segment that is the last one queued, n sends of it
 *   pair n   as mid 1, and the first new segment n ms later
 *   burst n  the next n new segments              bre n    as burst, and the first resend of the first one
 *   out n    everything we send for n ms          in n   everything the PC sends for n ms
 *   loop n   the main loop stands still for n ms, the samples go on */
enum class Dk : uint8_t { None, Mid, Tail, Pair, Later, Burst, Bre, Sieve };
Dk       s_dk;
unsigned s_dkN;
uint32_t s_dkAt, s_dkSeq, s_hiSeq;
unsigned s_dkLeft;
bool     s_dkFirst;
uint32_t s_outTo, s_inTo, s_loopMs;
bool     s_outOff, s_inOff;

uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

bool scripted(const uint8_t *f, uint16_t n)
{
    if (s_outOff) {
        if ((int32_t)(s_outTo - ::ms()) > 0) {
            return true;
        }
        s_outOff = false;
    }
    const uint16_t port = (uint16_t)(f[34] << 8 | f[35]);
    if (f[12] != 8u || f[13] != 0u || f[23] != 6u || (port != 80u && port != 5026u) || n < 54u + 100u) {
        return false;
    }
    const uint32_t seq = be32(f + 38), len = n - 54u;
    if (s_dkLeft != 0u && (int32_t)(s_dkSeq - seq) >= 0 && (int32_t)(s_dkSeq - seq - len) < 0) {   /* sent again */
        s_dkLeft--;
        return true;
    }
    const bool fresh = (int32_t)(seq + len - s_hiSeq) > 0, last = (f[47] & 8u) != 0u;
    if (fresh) {
        s_hiSeq = seq + len;
    }
    if (!fresh || s_dk == Dk::None || (s_dk == Dk::Tail && !last) || ((s_dk == Dk::Mid || s_dk == Dk::Pair) && last) ||
        (s_dk == Dk::Later && (int32_t)(::ms() - s_dkAt) < 0)) {
        return false;
    }
    if (s_dk == Dk::Sieve) {   /* every second one: damaged packets on a bad line */
        s_dkFirst = !s_dkFirst;
        if (s_dkFirst) {
            return false;
        }
        s_dkLeft = 0u;
        s_dk = --s_dkN == 0u ? Dk::None : s_dk;
        return true;
    }
    if (s_dk == Dk::Burst || s_dk == Dk::Bre) {
        if (s_dkFirst) {
            s_dkSeq   = seq;
            s_dkLeft  = s_dk == Dk::Bre ? 1u : 0u;
            s_dkFirst = false;
        }
        s_dk = --s_dkN == 0u ? Dk::None : s_dk;
        return true;
    }
    s_dkSeq  = seq;
    s_dkLeft = s_dk == Dk::Mid || s_dk == Dk::Tail ? s_dkN - 1u : 0u;
    s_dkAt   = ::ms() + s_dkN;
    s_dk     = s_dk == Dk::Pair ? Dk::Later : Dk::None;
    return true;
}

void dropCmd(const char *kind, unsigned n)
{
    const std::string k = kind;
    s_dkN = n;
    s_dk  = k == "mid" ? Dk::Mid : k == "tail" ? Dk::Tail : k == "pair" ? Dk::Pair : k == "burst" ? Dk::Burst : k == "bre" ? Dk::Bre : k == "sieve" ? Dk::Sieve : Dk::None;
    s_dkFirst = true;
    if (k == "out") {
        s_outTo  = ::ms() + n;
        s_outOff = true;
    } else if (k == "in") {
        s_inTo  = ::ms() + n;
        s_inOff = true;
    } else if (k == "loop") {
        s_loopMs = n;
    }
}

/* ---- the wire: 100 Mbit/s, CFG_ETH_TX_BUFS descriptors, each free again once its frame is out */
uint64_t s_wire[CFG_ETH_TX_BUFS], s_wireEnd;
unsigned s_wireI;

/* PA_TRACE=1: the last frames of the stream connection, printed when samples are lost */
struct Tr { uint32_t us, seq, len, ack, wnd; char k; };
Tr       s_tr[256];
unsigned s_trN;
bool     s_trace = getenv("PA_TRACE") != nullptr;
/* The PC's silence: over two full segments on their way to it (TCP: every second one gets an ACK at once) and nothing comes
 * back. What the test drops on purpose does not count, neither do the 40 ms a PC may hold the ACK of a single segment. */
struct Wait { uint32_t bytes; uint64_t since; };
std::map<uint32_t, Wait> s_wait;
uint32_t s_silent;   /* the longest, us */
void silence(const Wait &w)
{
    const uint32_t t = w.bytes > 2920u ? (uint32_t)(us64() - w.since) : 0u;
    s_silent         = t > s_silent ? t : s_silent;
}
uint32_t silent()   /* and from now on */
{
    for (auto &w : s_wait) {
        silence(w.second);
    }
    const uint32_t t = s_silent;
    s_silent         = 0u;
    return t;
}

void trace(const uint8_t *f, uint32_t n, bool out, bool gone)
{
    const uint16_t port = (uint16_t)(f[out ? 34 : 36] << 8 | f[out ? 35 : 37]);
    if (n >= 54u && f[12] == 8u && f[13] == 0u && f[23] == 6u && (port == 80u || port == 5026u)) {
        Wait          &w   = s_wait[(uint32_t)port << 16 | (uint32_t)(f[out ? 36 : 34] << 8 | f[out ? 37 : 35])];
        const uint32_t len = (uint32_t)(f[16] << 8 | f[17]) - 40u;
        if (!out || (f[47] & 5u) != 0u) {
            silence(w);
            w.bytes = 0u;
        } else if (!gone && len != 0u) {
            const bool was = w.bytes > 2920u;
            w.bytes += len;
            w.since = was || w.bytes <= 2920u ? w.since : us64();
        }
    }
    if (s_trace && n >= 54u && f[23] == 6u && port == 80u) {
        s_tr[s_trN++ % 256u] = {us(), be32(f + 38), n - 54u, be32(f + 42), (uint32_t)(f[48] << 8 | f[49]), out ? (gone ? 'X' : '>') : (gone ? 'x' : '<')};
    }
}
void traceDump()
{
    static uint32_t s_lostWas;
    const uint32_t  l = Services::stats().lost;
    if (!s_trace || l == s_lostWas) {
        return;
    }
    static uint32_t s_last;
    if (us() - s_last > 100000u) {
        fprintf(stderr, "TRACE lost %u at %u\n", l - s_lostWas, us());
        for (unsigned i = s_trN > 256u ? s_trN - 256u : 0u; i < s_trN; i++) {
            const Tr &t = s_tr[i % 256u];
            fprintf(stderr, "T %7d %c seq %u +%u ack %u wnd %u\n", (int)(t.us - us()), t.k, t.seq & 0xFFFFFFu, t.len, t.ack & 0xFFFFFFu, t.wnd);
        }
    }
    s_last    = us();
    s_lostWas = l;
}

namespace Sim { void out(const uint8_t *f, uint16_t n, bool gone); uint32_t copyUs(); }
uint8_t *txBuf() { return s_wire[s_wireI] <= us64() ? s_tx : nullptr; }
void txSend(uint16_t n)
{
    const uint64_t now = us64();
    s_wireEnd       = (s_wireEnd > now ? s_wireEnd : now) + (n + 24u) * 8u / 100u;
    s_wire[s_wireI] = s_wireEnd;
    s_wireI         = (s_wireI + 1u) % CFG_ETH_TX_BUFS;
    const bool gone = lost() || scripted(s_tx, n);
    trace(s_tx, n, true, gone);
    if (s_simOn) {
        Sim::out(s_tx, n, gone);
        return;
    }
    if (gone) {
        s_dropped++;
        return;
    }
    (void)!write(s_fd, s_tx, n);
}

/* ---- the USB cable: a second TAP device, frames given as board/Usb does. "usb-off" in /tmp/pa-net pulls it */
int      s_fdU = -1;
uint8_t  s_txU[1600];
uint8_t *txBufU() { return s_txU; }
void     txSendU(uint16_t n) { (void)!write(s_fdU, s_txU, n); }
void     usbTask()
{
    if (s_fdU < 0) {
        return;
    }
    const bool on = access("/tmp/pa-net/usb-off", F_OK) != 0;
    if (on != Net::usbUp()) {
        Net::usb(on);
    }
    uint8_t f[1600];
    for (int k = 0; k < 4; k++) {
        const ssize_t n = read(s_fdU, f, sizeof(f));
        if (n <= 0) {
            return;
        }
        if (on) {
            uint8_t *x = (uint8_t *)malloc((size_t)n);
            memcpy(x, f, (size_t)n);
            Net::input(x, (uint16_t)n, 1u);
            free(x);
        }
    }
}

/* ---- samples: code = low 16 bits of the frame number * 7, flag = channel */
uint16_t s_codes[CFG_ACQ_RING];
uint8_t  s_flags[CFG_ACQ_RING];
bool     s_acq;
uint32_t s_run, s_done;
uint64_t s_t0;

/* ---- the logic lines: the port word of frame f is made from f, through the firmware's LogicTap as its interrupt does it */
LogicTap::Bus    s_bus;
uint16_t         s_rawA[LogicTap::kRaw], s_rawB[LogicTap::kRaw];
uint32_t         s_lines[LogicTap::kWords];
LogicTap::Tap    s_tap = {s_rawA, s_rawB, s_lines, 0u, 0u, 0u, 0u, LogicTap::Bus::Off, false, false};
void tapStop() { s_tap.on = false; }
void tapFrame(uint32_t f)   /* frame f is sampled */
{
    if (!s_tap.on) {
        if (s_bus == LogicTap::Bus::Off || f % LogicTap::kStep) {
            return;
        }
        s_tap.bus = s_bus;
        LogicTap::start(s_tap, f, s_run);
        s_tap.proven = true;
    }
    const uint32_t i = (f - s_tap.base) % LogicTap::kRaw;
    s_rawA[i] = (uint16_t)(f * 40503u >> 3);
    s_rawB[i] = (uint16_t)(f * 30011u >> 2);
    if ((i + 1u) % LogicTap::kHalf == 0u && !LogicTap::land(s_tap, i + 1u == LogicTap::kHalf, i + 1u == LogicTap::kRaw)) {
        abort();
    }
}
uint8_t logicOf(uint32_t run, uint32_t first, const uint32_t *&d)
{
    if (s_bus == LogicTap::Bus::Off || !s_tap.on || run != s_tap.run) {
        return 0u;
    }
    d = LogicTap::block(s_tap, first, CFG_USB_FRAME_SAMPLES, s_tap.to, s_done);
    return d ? LogicTap::mask(s_bus) : (uint8_t)0u;
}

void sampleTask()
{
    if (!s_acq) {
        return;
    }
    const uint32_t now = (uint32_t)((us64() - s_t0) * 8u / 10u);
    for (; s_done != now; s_done++) {
        s_codes[s_done % CFG_ACQ_RING] = code(s_done);
        s_flags[s_done % CFG_ACQ_RING] = (uint8_t)((s_done & 1u) ? 3u : 0u);
        tapFrame(s_done);
    }
}
/* The lent send ring: offered and wanted back 3 times a second, as a clip would. Not in use, it is overwritten. */
uint8_t  s_lent[CFG_NET_LOAN];
bool     s_lentUsed, s_lentOn;
uint32_t s_lentMs = 160u;   /* 0 = s_lentOn */
uint32_t s_lentN;
uint8_t *loan(bool use)
{
    s_lentN += use && !s_lentUsed ? 1u : 0u;
    s_lentUsed = use;
    const bool offered = s_lentMs == 0u ? s_lentOn : ((ms() / s_lentMs) & 1u) != 0u;
    if (!use && !offered) {
        memset(s_lent, 0xEE, sizeof(s_lent));
    }
    return offered ? s_lent : nullptr;
}

/* The stream's waiting line: RAM offered or not, a card of s_spSlots places that takes s_spWrUs a chunk and pauses now and then */
alignas(16) uint8_t s_spRam[CFG_SPILL_BUFS * CFG_SPILL_CHUNK];
std::vector<uint8_t> s_spCard;
bool     s_spOn, s_spUsed;
uint32_t s_spRow = 1u, s_spSlots, s_spPauseUs, s_spN = getenv("PA_PH") ? (uint32_t)atoi(getenv("PA_PH")) : 0u, s_spFail;   /* s_spFail: bit 0 writes, bit 1 reads fail, bit 2 what is read is something else */
uint64_t s_spEnd;
uint8_t  s_spOk;
uint8_t *spRam(bool use)
{
    if (s_spUsed && !use) {
        memset(s_spRam, 0xEE, sizeof(s_spRam));   /* another user's */
    }
    s_spUsed = use;
    return s_spOn ? s_spRam : nullptr;
}
uint32_t spSlots() { return s_spSlots; }
/* The card as measured on the unit in the night to 12-29 (console `eth`): 261 of the write commands for 976 chunks had a pause over 8 ms in
 * them, 35 ms on average with the transfer, 82.6 ms at most. How the pauses lie between is not measured: two models, both with these numbers.
 *   Chance  every command may pause, wherever it writes
 *   Place   a command that does not start where the last one ended pauses often, the others once in 50: 46 to 48 ms, as in 26.1416 */
enum class Card : uint8_t { Old, Chance, Place };
Card     s_card2;
uint32_t s_cardRnd = 1u, s_cardPct = 30u, s_cardEnd, s_cardOps, s_cardPauses, s_cardJumps;
uint32_t cardRnd(uint32_t n)   /* its own numbers: the same seed, the same pauses */
{
    s_cardRnd ^= s_cardRnd << 13;
    s_cardRnd ^= s_cardRnd >> 17;
    s_cardRnd ^= s_cardRnd << 5;
    return s_cardRnd % n;
}
uint32_t cardPause(uint32_t slot, uint32_t n)
{
    const bool jump = slot != s_cardEnd;
    s_cardEnd = slot + n;
    s_cardOps++;
    s_cardJumps += jump ? 1u : 0u;
    if (s_card2 == Card::Place && !jump) {
        return cardRnd(50u) == 0u ? 46000u + cardRnd(2000u) : 0u;
    }
    if (cardRnd(100u) >= s_cardPct) {
        return 0u;
    }
    s_cardPauses++;
    const uint32_t k = cardRnd(100u);
    return k < 60u ? 5000u + cardRnd(20000u) : k < 88u ? 44000u + cardRnd(6000u) : 70000u + cardRnd(9000u);
}
uint64_t s_spAt;
bool     s_spWr;
uint32_t s_spChunks, s_spPause, s_spPos, s_cardPos = getenv("PA_POS") ? (uint32_t)atoi(getenv("PA_POS")) : 1u;   /* where the pause lies: 0 before the data, 1 anywhere in it, 2 behind it */
bool spStart(bool write, uint32_t slot, uint32_t n, uint8_t *buf)
{
    if (n < 1u || n > CFG_SPILL_OP || slot + n > s_spSlots || buf < s_spRam || buf + n * CFG_SPILL_CHUNK > s_spRam + sizeof(s_spRam)) {
        printf("FAIL  spill: slot %u\n", slot);
        exit(1);
    }
    s_spCard.resize((size_t)s_spSlots * CFG_SPILL_CHUNK);
    s_spOk = s_spFail & (write ? 1u : 2u) ? 2u : 1u;
    if (write && s_spOk == 1u) {
        memcpy(&s_spCard[(size_t)slot * CFG_SPILL_CHUNK], buf, n * CFG_SPILL_CHUNK);
    } else if (!write) {
        memcpy(buf, &s_spCard[(size_t)slot * CFG_SPILL_CHUNK], n * CFG_SPILL_CHUNK);
        buf[4] ^= s_spFail & 4u ? 1u : 0u;
    }
    /* s_spRow: that many commands in a row pause, as the real card does now and then [V] 12-29 */
    s_spAt = us64();
    s_spWr = write;
    s_spChunks = n;
    const uint32_t pause = s_card2 != Card::Old ? (write ? cardPause(slot, n) : 0u) : write && ++s_spN % 60u >= 3u && s_spN % 60u < 3u + s_spRow ? s_spPauseUs : 0u;
    s_spPause = pause;
    s_spPos = s_cardPos == 0u || s_card2 == Card::Old ? 0u : s_cardPos == 2u ? n * (CFG_SPILL_CHUNK * 100u / 577u) : pause % (n * (CFG_SPILL_CHUNK * 100u / 577u));
    s_spEnd = us64() + (write ? (CFG_SPILL_CHUNK * 100u / 577u) : CFG_SPILL_CHUNK / 13u) * n   /* 5.8 and 13 MB/s [V] 12-28 */ + pause;
    return true;
}
uint8_t spDone()
{
    const uint64_t t = us64() - s_spAt;
    if (us64() >= s_spEnd) {
        return s_spOk;
    }
#if 1
    if (s_spWr) {
        const uint64_t d = t <= s_spPos ? t : t <= s_spPos + s_spPause ? s_spPos : t - s_spPause;   /* data moved */
        const uint32_t c = (uint32_t)(d / (CFG_SPILL_CHUNK * 100u / 577u));
        return s_spOk == 1u ? (uint8_t)(4u + (c < s_spChunks ? c : s_spChunks)) : (uint8_t)0u;
    }
#endif
    return 0u;
}

void view(Services::View &v)
{
    v = {};
    v.run  = s_run;
    v.done = v.dma = s_done;
    if (s_acq) {
        v.dma = (uint32_t)((us64() - s_t0) * 8u / 10u);   /* the DMA goes on while the main loop does something else */
    }
    v.from = 0u;   /* the real Acq gives the start of the run, not the oldest sample still there */
    v.on   = s_acq;
    v.lag  = 2u;
}
uint32_t s_longest;     /* us between two loop passes: the PC held this program. 'pass' prints and clears it */
uint32_t s_busyUntil;   /* 'cardbusy N': the card is someone else's (a clip) for N ms */
void console(char *line)
{
    unsigned ms0 = 0u;
    if (sscanf(line, "cardbusy %u", &ms0) == 1) {
        s_busyUntil = ::ms() + ms0;
    }
    char kind[8];
    if (sscanf(line, "drop %7s %u", kind, &ms0) == 2) {
        dropCmd(kind, ms0);
    }
    char b[200];
    int  n = snprintf(b, sizeof(b), "ran: %s\r\n", line);
    if (strcmp(line, "pass") == 0) {
        n         = snprintf(b, sizeof(b), "%u\r\n", s_longest);
        s_longest = 0u;
    } else if (strcmp(line, "held") == 0) {   /* both ways the PC holds a test up: this program, its own answers */
        n         = snprintf(b, sizeof(b), "%u %u\r\n", s_longest, silent());
        s_longest = 0u;
    }
    Services::text(b, (size_t)n);
}

/* ---- the instrument */
uint32_t     s_mv, s_ma, s_ovp = 16000000u;
uint8_t      s_range;
bool         s_sense, s_dis;
uint32_t     s_sets;   /* settings changed */
ScpiDev::Out s_out;
const char  *s_why;
uint32_t     s_outAt, s_setAt, s_measAt, s_hide;
bool         s_meas;

}  // namespace

namespace ScpiDev {
const char *curCal() { return nullptr; }
void        curCalStop() {}
void        curCalNow(CurCalNow &c) { c = {}; }
uint8_t     rangeState() { return 0u; }
void idn(char *d, size_t n) { snprintf(d, n, "PowerAnalyzer,SMU,TEST,0.0"); }
const char *setVolt(uint32_t v) { if (get(Par::BattState)) return "battery on"; s_mv = v; s_setAt = ::ms(); return nullptr; }
uint32_t    s_limN;       /* CURR 0.777: one more limit event of 1.5 ms */
uint64_t    s_limUs;
const char *setCurr(uint32_t v)
{
    if (v == 777000u) {
        s_limN++;
        s_limUs += 1500u;
    }
    s_ma = v;
    return nullptr;
}
void        limits(uint32_t &n, uint64_t &us) { n = s_limN; us = s_limUs; }
bool        faultLog(uint8_t i, LogLine &l)
{
    static const LogLine k[3] = {{33u, "OVP", 12u, false, 15200u}, {34u, "fonts", 4000u, false, 1u}, {33u, "OVP", 0u, true, 65535u}};
    if (i < 3u) {
        l = k[i];
    }
    return i < 3u;
}
void        supply(bool &usb, uint32_t &mv) { usb = s_ma == 555000u; mv = usb ? 20980u : 23970u; }
const char *restart()
{
    (void)output(false);
    printf("restart\n");
    fflush(stdout);
    return nullptr;
}
uint32_t    s_factMs;
const char *factory() { (void)output(false); s_factMs = ::ms(); return nullptr; }   /* saves for 60 ms; CURR 0.666: it fails */
bool        factoryDone(const char *&why)
{
    if (::ms() - s_factMs < 60u) {
        return false;
    }
    why = s_ma == 666000u ? "settings not saved" : nullptr;
    if (why == nullptr) {
        (void)restart();
    }
    return true;
}
const char *setOvp(uint32_t v) { s_ovp = v; return nullptr; }
const char *setSense(bool on) { s_sets += on != s_sense ? 1u : 0u; s_sense = on; return nullptr; }
const char *setRange(uint8_t r) { s_range = r; return nullptr; }
const char *setHide(uint32_t us) { s_hide = us; return nullptr; }
uint32_t    hideUs() { return s_hide; }
const char *discharge(bool on)
{
    if (on && s_out != Out::Off) {
        return "output on";
    }
    s_dis = on;
    return nullptr;
}
const char *acq(bool on)
{
    if (on && !s_acq) {
        s_run++;
        s_done = 0u;
        s_t0   = us64();
        tapStop();
    }
    s_acq = on;
    return nullptr;
}
const char *output(bool on)
{
    s_why = nullptr;
    if (!on) {
        s_why = s_out == Out::Starting ? "turned off" : nullptr;
        s_out = Out::Off;
        return nullptr;
    }
    if (s_ma == 0u) {
        return "set CURR first";
    }
    if (s_out == Out::Off) {
        s_out   = Out::Starting;
        s_outAt = ::ms();
    }
    return nullptr;
}
void        reset() { s_out = Out::Off; s_mv = s_ma = 0u; s_range = 0u; s_sense = false; }
uint32_t    volt() { return s_mv; }
uint32_t    curr() { return s_ma; }
uint32_t    ovp() { return s_ovp; }
bool        sense() { return s_sense; }
bool        discharging() { return s_dis; }
uint8_t     rangeSet() { return s_range; }
uint8_t     rangeNow() { return s_range ? s_range : 3u; }
bool        acqOn() { return s_acq; }
const char *outWhy() { return s_why; }
Out         out()
{
    if (s_out == Out::Starting && ::ms() - s_outAt > 50u) {
        s_out = s_mv > 15000000u ? Out::Off : Out::On;   /* over 15 V: the model's way to fail */
        s_why = s_out == Out::Off ? "self-test not passed" : nullptr;
    }
    return s_out;
}
bool settled() { return out() != Out::Starting && ::ms() - s_setAt > 20u; }
bool measStart(uint32_t)
{
    if (s_meas && ::ms() - s_measAt < 1000u) {
        return false;
    }
    s_meas   = true;
    s_measAt = ::ms();
    return true;
}
bool measDone(bool &ok, Meas &m)
{
    if (!s_meas || ::ms() - s_measAt < 10u) {
        return false;
    }
    s_meas = false;
    ok     = true;
    m      = {s_out == Out::On ? (int32_t)s_mv : -1234, s_out == Out::On ? (int64_t)s_ma * 1000 - 1 : -5, false, false};
    return true;
}
uint8_t fault(uint8_t i, const char *&name)
{
    static const char *const kN[2] = {"OVP", "fonts"};
    name = i < 2u ? kN[i] : nullptr;
    return i < 2u ? (uint8_t)(33u + i) : (uint8_t)0u;
}
void     clearFaults() {}
const char *zero(bool) { return nullptr; }
bool     zeroing(const char *&why) { why = nullptr; return false; }
void     zeroOff() {}
bool     zeroed() { return false; }
uint8_t  zeroSweep() { return 0u; }
void     panel(int32_t v[7])
{
    const int32_t k[7] = {2, 23639, 55, 1200, 40, 253, 129};
    for (int i = 0; i < 7; i++) {
        v[i] = k[i];
    }
}
static bool s_rec;
void     record(bool on) { s_rec = on; }
bool     recording() { return s_rec; }
uint32_t settingsCount() { return 7u + s_sets; }
void     sequence(uint32_t (&v)[4])   /* a set current of 1.234 A stands for a sweep */
{
    const bool on = s_ma == 1234000u;
    v[0] = on ? 1u : 0u;
    v[1] = on ? 2u : 0u;
    v[2] = on ? 1u : 0u;
    v[3] = on ? 3050u : 0u;
}
uint32_t hardware(uint32_t &vin, uint32_t &pump)
{
    vin  = 24000u;
    pump = 8400u;
    return 5u;
}
uint8_t     checksFailed() { return 0u; }
uint8_t     digLevels() { return 0xC1u; }
uint8_t     digListen() { return (uint8_t)s_bus; }
void        setDigListen(uint8_t b) { tapStop(); s_bus = (LogicTap::Bus)b; }
uint16_t questionable() { return 0u; }

const char kBusy[] = "busy";
uint32_t   s_par[(size_t)Par::RangeParts + 1u] = {1000000u, 100000000u, 0u, 0u, 1u, 0u, 0u, 1u, 0u, 0u, 0u, 10000000u, 0u /* ChargeFirst */, 3300000u, 5000u, 1u,
                                             5000000u, 15200000u, 3300000u, 0u, 400u, 40000u, 100u, 0u, 1u, 0xFFFFFF00u, 0u, 0u, 0u, 0u /* TrigAct */, 0u, 0u, 1u, 0u, 100000u};
uint32_t   s_curve[21], s_clock, s_pd, s_pw = 10u, s_nSteps, s_parAt;
Step       s_steps[256];
bool       s_calGot;
uint8_t    s_calItem, s_calPt;
uint32_t   s_calV;
const char *set(Par p, uint32_t v)
{
    if (p == Par::Logic && v == 0u) {
        s_bus = LogicTap::Bus::Off;
    }
    if (p == Par::StartScreen && v) {
        return "no graph screen yet";
    }
    if (p == Par::BattState && v && !s_curve[20]) {
        return "set the curve first";
    }
    if (p == Par::RangeLow || p == Par::RangeMid || p == Par::Hide) {   /* the memory: 30 ms a write */
        if (::ms() - s_parAt < 30u) {
            return kBusy;
        }
        s_parAt = ::ms();
    }
    if (p == Par::Hide) {
        return setHide(v);
    }
    s_par[(size_t)p] = v;
    return nullptr;
}
uint32_t    get(Par p) { return s_par[(size_t)p]; }
const char *limitState() { return "NONE"; }
const char *mode() { return s_out == Out::On ? "CV" : "OFF"; }
const char *battCurve(const uint32_t (&uv)[21]) { memcpy(s_curve, uv, sizeof(s_curve)); return nullptr; }
void        battCurveNow(uint32_t (&uv)[21]) { memcpy(uv, s_curve, sizeof(s_curve)); }
void        batt(uint32_t v[6])
{
    const uint32_t k[6] = {1u, 79998000u, 40u, 3970000u, 3966500u, 3500u};
    memcpy(v, k, sizeof(k));
}
const char *seqClear() { s_nSteps = 0u; return nullptr; }
const char *seqAdd(const Step &s)
{
    if (s_nSteps >= 256u) {
        return "256 steps at most";
    }
    s_steps[s_nSteps++] = s;
    return nullptr;
}
bool seqStep(uint32_t n, Step &s)
{
    if (n >= s_nSteps) {
        return false;
    }
    s = s_steps[n];
    return true;
}
void seq(uint32_t v[5])
{
    const uint32_t k[5] = {1u, 3u, 2u, 4u, 2150u};
    memcpy(v, k, sizeof(k));
}
uint32_t rangeTimeNs() { return 12860u; }
void     cal(CalNow &c)
{
    c = {(uint8_t)(s_calGot ? 2u : 0u), s_calPt, s_calGot ? "ldo" : "none", s_calGot ? 2999870 : 0, false, 20261216u, 41u};
}
const char *calPoint(uint8_t i, uint8_t n) { s_calItem = i; s_calPt = n; s_calGot = true; return nullptr; }
const char *calValue(uint8_t i, uint8_t n, uint32_t v)
{
    if (!s_calGot || i != s_calItem || n != s_calPt) {
        return "take this point first";
    }
    s_calGot = false;
    s_calV   = v;
    printf("calv %u\n", v);
    fflush(stdout);
    return nullptr;
}
const char *calSave() { return nullptr; }
const char *calAbort() { s_calGot = false; return nullptr; }
const char *calGuideSave() { return "nothing to save"; }
bool        clock(uint32_t &t) { t = s_clock; return s_clock != 0u; }
const char *setClock(uint32_t t) { s_clock = t; return nullptr; }
const char *trigger() { return get(Par::TrigPort) == 2u ? "pulse still running" : nullptr; }
const char *setPulse(uint32_t d, uint32_t w) { s_pd = d; s_pw = w; return nullptr; }
void        pulse(uint32_t &d, uint32_t &w) { d = s_pd; w = s_pw; }
uint8_t     pulsesIn(uint32_t &run, uint32_t &n, uint32_t (&at)[CFG_TRIG_KEEP]) { run = 3u; n = 20u; at[0] = 4000000000u; at[1] = 7u; return 2u; }
void        link(bool &up, bool &fast, bool &full) { up = fast = full = true; }
const char *logicPins(uint8_t &p) { p = 0xA5u; return get(Par::Logic) ? nullptr : "logic port off"; }
}  // namespace ScpiDev

namespace {

/* ---- the web server's card: FatW on a RAM image ---- */
std::vector<uint8_t> s_img;
alignas(16) uint8_t  s_work[FatW::kWork];
alignas(16) uint8_t  s_buf[CFG_WEB_IO_BYTES];
const char           kUpd[11] = {'U', 'P', 'D', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' '};

void p16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
void p32(uint8_t *p, uint32_t v) { p16(p, v); p16(p + 2, v >> 16); }

void formatImg()
{
    const uint32_t spc = 8u, clusters = 2048u, vol = 2048u, rsvd = 32u, fatSz = (clusters + 2u + 127u) / 128u;
    const uint32_t tot = rsvd + 2u * fatSz + clusters * spc;
    s_img.assign((size_t)(vol + tot) * 512u, 0u);
    uint8_t *m = &s_img[0];
    m[446 + 4] = 0x0C;
    p32(m + 446 + 8, vol);
    p32(m + 446 + 12, tot);
    m[510] = 0x55;
    m[511] = 0xAA;
    uint8_t *v = &s_img[vol * 512u];
    v[0] = 0xEB; v[1] = 0x58; v[2] = 0x90;
    p16(v + 11, 512); v[13] = (uint8_t)spc; p16(v + 14, rsvd); v[16] = 2; p32(v + 32, tot); p32(v + 36, fatSz);
    p32(v + 44, 2); p16(v + 48, 1); memcpy(v + 82, "FAT32   ", 8); v[510] = 0x55; v[511] = 0xAA;
    uint8_t *fs = v + 512;
    p32(fs, 0x41615252u); p32(fs + 484, 0x61417272u); p32(fs + 488, clusters - 1u); p32(fs + 492, 3u);
    fs[510] = 0x55; fs[511] = 0xAA;
    for (uint32_t k = 0; k < 2u; k++) {
        uint8_t *f = &s_img[(vol + rsvd + k * fatSz) * 512u];
        p32(f, 0x0FFFFFF8u); p32(f + 4, 0x0FFFFFFFu); p32(f + 8, 0x0FFFFFFFu);
    }
}

WebStore::Req s_req;      /* queued while the card is busy, like V3F's SdIo */
bool          s_queued, s_cancel;
uint32_t      s_startMs;

bool cardRun(const WebStore::Req &r)
{
    const char *dir = r.dir == WebStore::kUpd ? kUpd : nullptr, *dir2 = r.dir2 == WebStore::kUpd ? kUpd : nullptr;
    switch (r.op) {
    case WebStore::Op::Stat:   return FatW::stat(dir, r.name);
    case WebStore::Op::Read:   return FatW::read(dir, r.name, r.off, s_buf, r.len);
    case WebStore::Op::Create: return FatW::create(dir, r.name);
    case WebStore::Op::Append: return FatW::append(s_buf, r.len);
    case WebStore::Op::Remove: return FatW::remove(dir, r.name);
    case WebStore::Op::Move:   return FatW::move(dir, r.name, dir2);
    case WebStore::Op::Mkdir:  return FatW::mkdir(r.name);
    case WebStore::Op::Rmdir:  return FatW::rmdir(r.name);
    case WebStore::Op::List:   return FatW::list(r.off, s_buf, r.len);
    default:                   return false;
    }
}

bool cardStart(const WebStore::Req &r)
{
    s_req     = r;
    s_queued  = true;
    s_cancel  = false;
    s_startMs = ::ms();
    return true;
}

WebStore::Res cardPoll(uint32_t &size, uint32_t &got)
{
    if (s_queued) {
        if (s_cancel) {
            s_queued = false;
            return WebStore::Res::Cancelled;
        }
        if ((int32_t)(s_busyUntil - ::ms()) > 0) {
            return WebStore::Res::Busy;
        }
        s_queued = false;
        if (!cardRun(s_req)) {
            return WebStore::Res::Bad;
        }
    }
    FatW::Io r;
    if (FatW::want(r)) {
        const bool ok = (size_t)(r.lba + r.n) * 512u <= s_img.size();
        if (ok && r.write) {
            memcpy(&s_img[r.lba * 512u], r.buf, r.n * 512u);
        } else if (ok) {
            memcpy(r.buf, &s_img[r.lba * 512u], r.n * 512u);
        }
        FatW::done(ok);
    }
    const FatW::Res res = FatW::result();   /* first: it may end the job, as SdIo does */
    size = FatW::size();
    got  = FatW::got();
    return (WebStore::Res)res;
}

uint8_t cardQueued(uint32_t &waited)
{
    waited = ::ms() - s_startMs;
    return s_queued && (int32_t)(s_busyUntil - ::ms()) > 0 ? (uint8_t)WebStore::kWaitClip : (uint8_t)0u;
}
void     cardCancel() { s_cancel = true; }
uint32_t cardCount() { return 1u; }

/* a correction the test can work out from the frame itself: every 5th frame has none, every 3rd waits 0.5 ms for
 * its step, by the samples done alone as the board does: two streams must not hold each other up */
StreamCorr::Got corr(uint32_t first, uint32_t seq, uint32_t done, int32_t &na, int32_t &g24, uint8_t &marks, StreamCorr::Ends &e, int32_t &)
{
    marks = 0u;
    const uint32_t  f    = first / 2048u;
    if (f % 3u == 0u && (int32_t)(done - (first + 2048u)) < 400) {
        return StreamCorr::Got::Wait;
    }
    if (s_simOn && Sim::copyUs() != 0u) {   /* the copy that follows comes this much later */
        s_simUs += Sim::copyUs();
        sampleTask();
    }
    if (f % 5u == 0u) {
        return StreamCorr::Got::No;
    }
    na  = f % 7u == 0u ? StreamCorr::kNone : -(int32_t)(first % 1000003u);
    g24 = -(int32_t)(seq % 8388608u);
    const int32_t k = (int32_t)(first % 1000003u);
    e = {k, k + 1, k + 2, k + 3, k + 4, -k};
    return StreamCorr::Got::Yes;
}

const WebStore::Port s_card = {cardStart, cardPoll, s_buf, sizeof(s_buf), cardQueued, cardCancel, cardCount};

/* ---- net/FwUpdate: the flash, the loader and the panel made up, the card and the network real ---- */
alignas(4) uint8_t s_flash[960 * 1024];
uint32_t s_restart, s_panelAt;
bool s_outOn;
bool fwErase(uint32_t a) { for (uint32_t i = 0; i < 8192; i += 4) { memcpy(s_flash + a + i, &FwState::kBlank, 4); } return true; }
bool fwProgram(uint32_t a, const void *p) { memcpy(s_flash + a, p, 256); return true; }
bool fwYes() { return true; }
void fwRestart(uint32_t r) { s_restart = r; }
bool fwPanelStart() { s_panelAt = ms(); return true; }
uint8_t fwPanelState(const char *&, uint8_t &pct) { const uint32_t t = ms() - s_panelAt; pct = (uint8_t)(t / 10u); return t > 990u ? 1u : 0u; }
void fwPanelVersion(char o[8]) { strcpy(o, "0.1"); }
void fwBegin()
{
    static char ver[41];
    memcpy(ver, s_flash + BOOT_REC_ADDR + 4u * BOOT_REC_VER_WORD, 40);
    FwUpdate::Port p{};
    p.ms = ms; p.flash = s_flash; p.dual = true; p.erase = fwErase; p.program = fwProgram;
    p.blocked = []() -> const char * { return s_outOn ? "Output is on." : nullptr; };
    p.unwell = []() -> const char * { return nullptr; };
    p.settled = fwYes; p.restart = fwRestart; p.panelStart = fwPanelStart; p.panelState = fwPanelState; p.version = ver; p.panelVersion = fwPanelVersion; p.note = 0x20u;
    FwUpdate::begin(p);
}
/* What the loader does (tools/loader_sim runs the real one): the staged sectors in, done, try */
void fwSwap()
{
    const FwState::Head &h = *(const FwState::Head *)(s_flash + BOOT_STATE_ADDR);
    for (uint32_t k = 0; h.magic == FwState::kMagic && k < h.v3Sectors + h.v5Sectors; k++) {
        std::swap_ranges(s_flash + BOOT_STAGE_ADDR + k * 8192u, s_flash + BOOT_STAGE_ADDR + (k + 1u) * 8192u, s_flash + FwState::sectorAddr(h.v3Sectors, k));
    }
    for (uint32_t e : {FwState::kDone, FwState::kTry}) {
        const uint32_t p = FwState::readLog((const uint32_t *)(s_flash + BOOT_STATE_ADDR)).free, v = FwState::kLog | e;
        for (uint32_t i = 0; i < 256u; i += 4u) { memcpy(s_flash + BOOT_STATE_ADDR + p * 256u + i, &v, 4); }
    }
}

#include "net_sim.h"
uint32_t Sim::copyUs() { return s_copyUs; }

}  // namespace

/* The logic port (board/DigIo.h): D6 wired to D7, D3 to D2, on I2C an EEPROM at 0x50 and a sensor at 0x48. A transfer takes 3 ms. */
#include "board/DigIo.h"
#include "board/Cal.h"
#include "board/CalGuide.h"
#include "system/Hal.h"
/* The guided calibration (board/CalGuide.h): what arrives is kept and told, 600 bytes stand for the calibration */
static uint8_t s_image[600];
namespace Hal { void uid(uint32_t out[3]) { out[0] = 0x5E6F7788u; out[1] = 0x1A2B3C4Du; out[2] = 0u; } }
namespace Cal {
uint8_t *image(uint32_t at) { return at < sizeof(s_image) ? s_image + at : nullptr; }
uint32_t imageCrc() { uint32_t c = 0u; for (uint8_t b : s_image) { c = c * 31u + b; } return c; }
bool     unsaved() { return false; }
}
namespace CalGuide {
static Now s_now = {St::Idle, Volt, Note::None, true, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
static Point s_pt = {false, 1, 3300, 330000, 328710, 3299800, 330120, 328705};
bool busy() { return false; }
void touch() {}
bool volts() { return s_now.part < Low; }
const char *start(Part p, Set s, uint32_t r, uint32_t w)
{
    if (p == Low && r == 0u) {
        return "use a resistor";
    }
    printf("guide %u %u %u %u\n", p, (unsigned)s, r, w);
    fflush(stdout);
    s_now = {St::Wire, p, Note::Off, p != Low && p != Mid, 0, 2, 1, 0, 0, 0, 0, 0, 0, 0};
    return nullptr;
}
const char *next() { s_now.st = St::Read; s_now.note = Note::None; s_now.k = 1; s_now.setMv = 3300; s_now.ask = 330000; s_now.uv = 3300120; s_now.i = -329990; s_now.still = 4; return nullptr; }
const char *take() { return nullptr; }
const char *value(int64_t m, int32_t, bool, int32_t) { return m < 0 ? "negative" : nullptr; }
const char *skip() { return nullptr; }
const char *back() { return "no point"; }
const char *apply() { s_now.st = St::Idle; s_now.note = Note::Applied; return nullptr; }
const char *save(uint32_t) { return nullptr; }
const char *dataIn(uint16_t, const char *hex) { return strlen(hex) == 512u || strlen(hex) == 176u ? nullptr : "damaged"; }
const char *dataEnd(bool whole, bool right) { return !whole ? "other firmware" : right ? nullptr : "damaged"; }
void        abort() { s_now.st = St::Idle; s_now.note = Note::Aborted; }
void        now(Now &n) { n = s_now; }
bool        point(uint8_t n, Point &p) { p = s_pt; return n == 1u; }
}
namespace DigIo {
static Bus d_bus; static uint8_t d_dir, d_out, d_rx[264];  static uint16_t d_n; static uint8_t d_mem[256], d_ptr; static Uart d_u = {115200u, 8u, 'N', 1u}; static Spi d_s = {781250u, 0u, false, 0u};
static uint32_t d_i = 100000u, d_at, d_txAt; static const void *d_who; static Res d_r; static uint8_t d_q[1024]; static uint16_t d_qn;
bool g_active; void task() {} void giveCh8() {} void off() { d_bus = Bus::Off; d_dir = d_out = 0u; d_who = nullptr; }
static bool port() { return ScpiDev::get(ScpiDev::Par::Logic) != 0u; }
Bus mode() { return port() ? d_bus : Bus::Off; } uint8_t used() { static const uint8_t m[4] = {0, 15, 0x30, 0xC0}; return d_bus == Bus::Spi && d_s.cs == 2u ? 14u : m[(int)d_bus]; }
Res mode(Bus b) { if (b != Bus::Off && !port()) return {-365, "Port is off"}; d_bus = b; d_dir &= (uint8_t)~used(); d_qn = 0u; return {0, nullptr}; }
Res dir(uint8_t m) { if (m && !port()) return {-365, "Port is off"}; if (m & used()) return {-221, "the bus uses this pin"}; d_dir = m; return {0, nullptr}; }
uint8_t dir() { return d_dir; } void out(uint8_t m, uint8_t v) { d_out = (uint8_t)((d_out & ~m) | (v & m)); } uint8_t out() { return d_out; }
Res pulse(uint8_t l, uint32_t) { return d_dir >> l & 1u ? Res{0, nullptr} : Res{-221, "the line is an input"}; }
void uart(const Uart &u) { d_u = u; } const Uart &uart() { return d_u; } void spi(const Spi &s) { d_s = s; } const Spi &spi() { return d_s; } void i2c(uint32_t h) { d_i = h; } uint32_t i2c() { return d_i; }
Res start(const void *who, Do w, uint8_t a, const uint8_t *tx, uint16_t nw, uint16_t nr)
{
    if (d_bus != (w == Do::Spi ? Bus::Spi : Bus::I2c)) return {-221, w == Do::Spi ? "mode is not SPI" : "mode is not I2C"};
    if (d_who) return {kWait, nullptr};
    d_who = who; d_at = ::ms(); d_r = {0, nullptr};
    if (w == Do::Spi) { memcpy(d_rx, tx, nw); d_n = nw; return {0, nullptr}; }
    if (w == Do::Free) { d_n = 0u; return {0, nullptr}; }
    if (w == Do::Scan) { memset(d_rx, 0, 16); d_rx[9] = 1u; d_rx[10] = 1u; d_n = 16u; return {0, nullptr}; }
    if (a != 0x50u && a != 0x48u) { d_r = {-365, "No answer from 0x3C"}; d_n = 0u; return {0, nullptr}; }
    if (nw) { d_ptr = tx[0]; for (uint16_t k = 1u; k < nw; k++) d_mem[d_ptr++] = tx[k]; }
    for (uint16_t k = 0u; k < nr; k++) d_rx[k] = d_mem[d_ptr++];
    d_n = nr; return {0, nullptr};
}
bool done(const void *who, Res &r, const uint8_t *&rx, uint16_t &n) { if (d_who != who) { r = {-221, "the bus was switched off"}; return true; } if (::ms() - d_at < 3u) return false; r = d_r; rx = d_rx; n = d_n; d_who = nullptr; return true; }
void drop(const void *who) { if (d_who == who) d_who = nullptr; }
uint32_t freed() { return 0u; }
uint32_t run() { return 7u; } uint32_t marks() { return 2u; } Mark mark(uint32_t n) { const uint32_t b = n ? 1000u : 2000u; return {{b, b + 1u, b + 2u, b + 3u}}; }
Res uartSend(const uint8_t *d, uint16_t n) { if (d_bus != Bus::Uart) return {-221, "mode is not UART"}; if (::ms() - d_txAt < 5u) return {kWait, nullptr}; d_txAt = ::ms(); for (uint16_t k = 0u; k < n && d_qn < sizeof(d_q); k++) d_q[d_qn++] = d[k]; return {0, nullptr}; }
uint16_t uartTake(uint8_t *d, uint16_t max, uint32_t &lost, uint32_t &bad) { const uint16_t n = d_qn < max ? d_qn : max; memcpy(d, d_q, n); memmove(d_q, d_q + n, d_qn - n); d_qn = (uint16_t)(d_qn - n); lost = bad = 0u; return n; }
uint16_t uartTimed(uint8_t *d, uint16_t max, uint32_t &lost, uint32_t &bad, Got (&g)[kGot], uint8_t &n) { const uint16_t m = uartTake(d, max, lost, bad); n = m ? 1u : 0u; g[0] = {m, 5000u}; return m; }
}  // namespace DigIo

int main(int argc, char **argv)
{
    const bool simPack = argc > 1 && strcmp(argv[1], "simpack") == 0, simStall = argc > 1 && strcmp(argv[1], "simstall") == 0, simSpill = argc > 1 && strcmp(argv[1], "simspill") == 0, simCard = argc > 1 && strcmp(argv[1], "simcard") == 0,
               sim = simPack || simStall || simSpill || simCard || (argc > 1 && strcmp(argv[1], "sim") == 0);
    s_fd = open("/dev/net/tun", O_RDWR | O_NONBLOCK);
    ifreq r{};
    r.ifr_flags = IFF_TAP | IFF_NO_PI;
    strncpy(r.ifr_name, argv[1], IFNAMSIZ - 1);
    if (!sim && (s_fd < 0 || ioctl(s_fd, TUNSETIFF, &r) < 0)) {
        perror("tap");
        return 1;
    }
    static const char *const kTxt[] = {"txtvers=1", "Manufacturer=PowerAnalyzer", "Model=PowerAnalyzer V1.0",
                                       "SerialNumber=0011223344556677", "FirmwareVersion=0.4.0+abcdef0"};
    Net::Id id{{0x02, 0x11, 0x22, 0x33, 0x1a, 0x2b}, "poweranalyzer-1a2b", "PowerAnalyzer 1A2B", kTxt, 5u,
               Services::kServices, Services::kServiceCount};
    Net::begin({txBuf, txSend, ms, rnd, false}, id);
    Services::begin({view, s_codes, s_flags, ms, us, console, corr, loan, logicOf, nullptr, {spRam, spSlots, spStart, spDone}});
    formatImg();
    FatW::init(s_work, CFG_SD_MAX_BLOCKS);
    s_busyUntil = ms();
    WebStore::attach(&s_card);
    if (FILE *f = getenv("PA_OLD_FLASH") ? fopen(getenv("PA_OLD_FLASH"), "rb") : nullptr) {
        if (fread(s_flash, 1, sizeof(s_flash), f) == 0) { return 1; }
        fclose(f);
    }
    fwBegin();
    if (sim) {
        return simCard ? Sim::card(argc > 2 ? argv[2] : "") : simSpill ? Sim::spill() : simStall ? Sim::stall() : Sim::main(simPack);
    }
    if (getenv("PA_USB")) {
        s_fdU = open("/dev/net/tun", O_RDWR | O_NONBLOCK);
        strncpy(r.ifr_name, "u0", IFNAMSIZ - 1);
        if (s_fdU < 0 || ioctl(s_fdU, TUNSETIFF, &r) < 0) {
            perror("tap u0");
            return 1;
        }
        Net::usbDriver({txBufU, txSendU, nullptr, nullptr, false});
    }
    unsigned a, b, c, d;
    if (argc > 2 && sscanf(argv[2], "%u.%u.%u.%u", &a, &b, &c, &d) == 4) {
        Net::setStatic(a << 24 | b << 16 | c << 8 | d, 0xFFFFFF00u);
    }
    s_loss             = argc > 3 ? (unsigned)(atof(argv[3]) * 10.0) : 0u;
    const unsigned sec = argc > 4 ? (unsigned)atoi(argv[4]) : 600u;
    usleep(300000);   /* the test script brings the device up */
    if (!getenv("PA_USB") || strcmp(getenv("PA_USB"), "only") != 0) {
        Net::link(true);
    }
    uint32_t     ip = 0u;
    const uint64_t t0 = us64();
    while (us64() - t0 < sec * 1000000ull) {
        static uint64_t s_was = us64();
        if (s_loopMs != 0u) {
            usleep(s_loopMs * 1000u);
            s_loopMs = 0u;
            s_was    = us64();
        }
        const uint64_t at = us64();
        s_longest         = at - s_was > s_longest ? (uint32_t)(at - s_was) : s_longest;
        s_was             = at;
        s_inOff = s_inOff && (int32_t)(s_inTo - ::ms()) > 0;
        uint8_t f[1600];
        for (int k = 0; k < (int)CFG_ETH_RX_BUFS; k++) {
            const ssize_t n = read(s_fd, f, sizeof(f));
            if (n <= 0) {
                break;
            }
            const bool gone = lost() || s_inOff;
            trace(f, (uint32_t)n, false, gone);
            if (!gone) {
                uint8_t *x = (uint8_t *)malloc((size_t)n);   /* exact size: the sanitizer sees any read past the frame */
                memcpy(x, f, (size_t)n);
                Net::input(x, (uint16_t)n);
                free(x);
            }
        }
        usbTask();
        sampleTask();
        Services::pump();   /* as v5f/App */
        Services::task();
        Net::task();
        s_outOn = access("/tmp/pa-net/out-on", F_OK) == 0;
        FwUpdate::task();
        if (s_restart != 0u) {
            s_restart = 0u;
            fwSwap();
            fwBegin();
        }
        traceDump();
        if (Net::ip() != ip) {
            ip = Net::ip();
            printf("ip %u.%u.%u.%u kind %u\n", ip >> 24, ip >> 16 & 255u, ip >> 8 & 255u, ip & 255u, (unsigned)Net::addrKind());
            fflush(stdout);
        }
        usleep(100);
    }
    const Net::Stats &s = Net::stats();
    printf("rx %u tx %u bad %u rto %u fast %u ooo %u refused %u resets %u dropped %u\n", s.rx, s.tx, s.rxBad, s.rto,
           s.fast, s.dropOoo, s.refused, s.resets, s_dropped);
    return 0;
}
