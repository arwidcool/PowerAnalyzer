/*
 * net/Net.cpp - see Net.h. Wire fields are read and written as bytes: no alignment assumed.
 */
#include "net/Net.h"

#include <string.h>

#include "board_config.h"
#include "net/NetCfg.h"
#include "pa_cold.h"

namespace {

constexpr uint16_t kEthIp = 0x0800u, kEthArp = 0x0806u;
constexpr uint8_t  kIcmp = 1u, kTcp = 6u, kUdp = 17u;
constexpr uint16_t kEthH = 14u, kIpH = 20u, kUdpH = 8u;
constexpr uint32_t kBcast = 0xFFFFFFFFu, kMdnsIp = 0xE00000FBu;
constexpr uint8_t  kFin = 1u, kSyn = 2u, kRst = 4u, kPsh = 8u, kAck = 16u;

const uint8_t kMacBcast[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
const uint8_t kMacMdns[6]  = {0x01, 0x00, 0x5E, 0x00, 0x00, 0xFB};

enum class Dh : uint8_t { Off, Discover, Request, Bound, Renew };
enum class Ll : uint8_t { Off, Probe, Up };
enum class Ts : uint8_t { Free, SynRcvd, Estab, CloseWait, LastAck, FinWait1, FinWait2, Closing };

struct Tcb {
    /* set by bind() */
    uint8_t *rx, *tx;
    uint32_t rxN, txN;
    uint16_t port;
    /* the connection */
    Ts       st;
    uint16_t pport, mss;
    uint8_t  pmac[6];
    uint32_t pip, serial;
    uint32_t iss, una, nxt, max, head;   /* head: sequence number after the last queued byte; max: after the last sent */
    uint32_t wnd, wl1, wl2;
    uint32_t irs, rcv;                   /* rcv: next expected */
    uint32_t rd;                         /* next byte the application reads */
    uint32_t advEnd;                     /* right edge of the window last advertised */
    uint32_t cwnd, ssthr, recover;
    uint32_t rto, srtt8, rttvar4, rttSeq, rttAt, timerAt, aliveAt, stAt;
    uint8_t  dup, tries, kaN;
    bool     finQ, ackNow, rttOn, timerOn, inRec, peerFin;
    bool     quick;                      /* a stream: NET_RTO_QUICK_MS */
    bool     asked;                      /* timed out, only the first segment went again: the next ACK says if any was lost (RFC 5682) */
    bool     once;                       /* asked for what is out up to askTo: a second timeout there is a loss */
    uint32_t wasCwnd, wasSsthr, askEnd, askTo;   /* before that, and the end of that segment */
    uint8_t  nif;                        /* 0 Ethernet, 1 the USB cable */
    uint8_t  ws;                         /* the peer's window scale, RFC 7323; kNoWs = none, no window over 64 KB. Ours is 0 */
    uint32_t movedAt;                    /* a stream: when una last moved, or data went out with nothing on its way */
    bool     again;                      /* the first unacknowledged segment goes out again next tcpOut */
};

Net::Driver s_d, s_u;    /* Ethernet; the USB cable, board/Usb */
Net::Id     s_id;
Net::Stats  s_st;
uint32_t    s_quiet;   /* quietTake() */
Tcb         s_t[Net::kSlots];
bool        s_link;
uint32_t    s_ip, s_mask, s_staticIp, s_staticMask;
Net::Addr   s_kind;
uint16_t    s_ipId;
uint8_t     s_first;   /* the slot that sends first this pass */
uint16_t    s_holdPort;   /* a SYN to this port while its slots are busy waits here, it gets no reset */

constexpr uint8_t kNoWs = 0xFFu;

struct Syn {
    uint32_t ip, seq, at;   /* at: when it was last sent */
    uint16_t pport, mss, wnd;
    uint8_t  mac[6];
    uint8_t  ws, nif;
};
Syn     s_syn[NET_HELD_SYN];   /* oldest first */
uint8_t s_synN;
Syn     s_one;            /* the same for one SYN to any other port: a program that closes and connects again at once */
uint16_t s_onePort;       /* 0 = none */

Dh       s_dh;
uint32_t s_dhXid, s_dhAt, s_dhWait, s_dhIp, s_dhSrv, s_dhT1, s_dhEnd, s_dhBound;
uint8_t  s_dhTries;

Ll       s_ll;
uint32_t s_llIp, s_llAt, s_llSeed;
uint8_t  s_llN;
uint8_t  s_annN;      /* gratuitous ARP and mDNS announcements left */
uint32_t s_annAt;

/* The USB cable is a network of two: we are NET_USB_IP and hand the PC the next address. */
uint8_t  s_if;        /* where the frame in hand came from, or goes to: 0 Ethernet, 1 USB */
bool     s_usb;
uint8_t  s_usbMac[6];
uint8_t  s_usbAnnN;
uint32_t s_usbAnnAt;

inline uint16_t g16(const uint8_t *p) { return (uint16_t)((p[0] << 8) | p[1]); }
inline uint32_t g32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
inline void p16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
inline void p32(uint8_t *p, uint32_t v) { p16(p, (uint16_t)(v >> 16)); p16(p + 2, (uint16_t)v); }
inline bool lt(uint32_t a, uint32_t b) { return (int32_t)(a - b) < 0; }
inline bool le(uint32_t a, uint32_t b) { return (int32_t)(a - b) <= 0; }
inline uint32_t umin(uint32_t a, uint32_t b) { return a < b ? a : b; }
inline bool due(uint32_t at) { return (int32_t)(s_d.ms() - at) >= 0; }

inline uint32_t       myIp() { return s_if ? NET_USB_IP : s_ip; }
inline const uint8_t *myMac() { return s_if ? s_usbMac : s_id.mac; }
inline uint8_t       *txBuf() { return s_if ? s_u.txBuf() : s_d.txBuf(); }
inline bool           up(uint8_t nif) { return nif ? s_usb : s_link && s_ip != 0u; }

/* ones' complement sum of big-endian words; at most 1500 bytes, so 32 bits hold it */
uint32_t sum(const uint8_t *p, uint32_t n, uint32_t s)
{
    for (; n > 1u; n -= 2u, p += 2) {
        s += (uint32_t)((p[0] << 8) | p[1]);
    }
    if (n) {
        s += (uint32_t)p[0] << 8;
    }
    return s;
}
uint16_t fold(uint32_t s)
{
    s = (s & 0xFFFFu) + (s >> 16);
    s = (s & 0xFFFFu) + (s >> 16);
    return (uint16_t)~s;
}
uint32_t pseudo(uint32_t src, uint32_t dst, uint8_t proto, uint16_t n)
{
    return (src >> 16) + (src & 0xFFFFu) + (dst >> 16) + (dst & 0xFFFFu) + proto + n;
}

void ethHdr(uint8_t *f, const uint8_t *dst, uint16_t type)
{
    memcpy(f, dst, 6);
    memcpy(f + 6, myMac(), 6);
    p16(f + 12, type);
}

/* Finishes and sends the IP packet built in f: n payload bytes at f + 34, its checksum field at csumOff in it. */
void ipSend(uint8_t *f, const uint8_t *dmac, uint32_t src, uint32_t dst, uint8_t proto, uint16_t n, uint16_t csumOff,
            uint8_t ttl)
{
    ethHdr(f, dmac, kEthIp);
    uint8_t *h = f + kEthH, *p = h + kIpH;
    h[0] = 0x45u;
    h[1] = 0u;
    p16(h + 2, (uint16_t)(kIpH + n));
    p16(h + 4, s_ipId++);
    p16(h + 6, 0x4000u);   /* don't fragment */
    h[8] = ttl;
    h[9] = proto;
    p16(h + 10, 0u);
    p32(h + 12, src);
    p32(h + 16, dst);
    p16(p + csumOff, 0u);
    const Net::Driver &d = s_if ? s_u : s_d;
    if (!d.hwCsum) {
        p16(h + 10, fold(sum(h, kIpH, 0u)));
        uint16_t c = fold(sum(p, n, proto == kIcmp ? 0u : pseudo(src, dst, proto, n)));
        if (proto == kUdp && c == 0u) {
            c = 0xFFFFu;
        }
        p16(p + csumOff, c);
    }
    s_st.tx++;
    d.txSend((uint16_t)(kEthH + kIpH + n));
}

void udpSend(uint8_t *f, const uint8_t *dmac, uint32_t src, uint32_t dst, uint16_t sp, uint16_t dp, uint16_t n, uint8_t ttl)
{
    uint8_t *u = f + kEthH + kIpH;
    p16(u, sp);
    p16(u + 2, dp);
    p16(u + 4, (uint16_t)(kUdpH + n));
    ipSend(f, dmac, src, dst, kUdp, (uint16_t)(kUdpH + n), 6u, ttl);
}

/* ------------------------------------------------------------------ ARP */

PA_COLD bool arpSend(uint16_t op, const uint8_t *dmac, const uint8_t *tha, uint32_t spa, uint32_t tpa)
{
    uint8_t *f = txBuf();
    if (!f) {
        return false;
    }
    ethHdr(f, dmac, kEthArp);
    uint8_t *a = f + kEthH;
    p16(a, 1u);
    p16(a + 2, kEthIp);
    a[4] = 6u;
    a[5] = 4u;
    p16(a + 6, op);
    memcpy(a + 8, myMac(), 6);
    p32(a + 14, spa);
    memcpy(a + 18, tha, 6);
    p32(a + 24, tpa);
    memset(a + 28, 0, 18);   /* to the 60-byte minimum */
    s_st.tx++;
    (s_if ? s_u : s_d).txSend(60u);
    return true;
}

PA_COLD void llNext()
{
    s_llSeed = s_llSeed * 1103515245u + 12345u;
    /* 169.254.1.0 .. 169.254.254.255 (RFC 3927) */
    s_llIp = 0xA9FE0000u | (0x100u + ((s_llSeed >> 8) & 0xFFFFu) % 0xFE00u);
    s_ll   = Ll::Probe;
    s_llN  = 0u;
    s_llAt = s_d.ms();
}

PA_COLD void arpIn(const uint8_t *f, uint16_t n)
{
    const uint8_t *a = f + kEthH;
    if (n < kEthH + 28u || g16(a) != 1u || g16(a + 2) != kEthIp || a[4] != 6u || a[5] != 4u ||
        memcmp(a + 8, myMac(), 6) == 0) {
        return;
    }
    const uint32_t spa = g32(a + 14), tpa = g32(a + 24);
    if (s_if == 0u && s_ll == Ll::Probe && (spa == s_llIp || (spa == 0u && tpa == s_llIp))) {
        llNext();   /* someone has it, or wants it too */
        return;
    }
    if (s_if == 0u && s_ip != 0u && spa == s_ip) {   /* someone else uses our address */
        if (s_kind == Net::Addr::LinkLocal) {
            s_ip   = 0u;
            s_kind = Net::Addr::None;
            llNext();
        }
        return;
    }
    if (up(s_if) && tpa == myIp() && g16(a + 6) == 1u) {
        (void)arpSend(2u, a + 8, a + 8, tpa, spa);   /* no buffer: the peer asks again */
    }
}

/* ------------------------------------------------------------------ addresses */

void resetAll(uint8_t nif);

PA_COLD void setIp(uint32_t ip, uint32_t mask, Net::Addr kind)
{
    if (ip != s_ip) {
        resetAll(0u);   /* connections belong to the old address */
    }
    s_ip    = ip;
    s_mask  = mask;
    s_kind  = kind;
    s_annN  = ip ? 3u : 0u;
    s_annAt = s_d.ms();
}

PA_COLD bool dhcpSend(uint8_t type)
{
    uint8_t *f = txBuf();
    if (!f) {
        return false;
    }
    uint8_t *b = f + kEthH + kIpH + kUdpH;
    memset(b, 0, 400);
    const bool renew = s_dh == Dh::Renew;
    b[0] = 1u;
    b[1] = 1u;
    b[2] = 6u;
    p32(b + 4, s_dhXid);
    if (!renew) {
        b[10] = 0x80u;   /* broadcast the answer: we have no address yet */
    } else {
        p32(b + 12, s_dhIp);
    }
    memcpy(b + 28, s_id.mac, 6);
    p32(b + 236, 0x63825363u);
    uint8_t *o = b + 240;
    *o++ = 53u; *o++ = 1u; *o++ = type;
    *o++ = 61u; *o++ = 7u; *o++ = 1u;
    memcpy(o, s_id.mac, 6);
    o += 6;
    if (type == 3u && !renew) {
        *o++ = 50u; *o++ = 4u; p32(o, s_dhIp); o += 4;
        *o++ = 54u; *o++ = 4u; p32(o, s_dhSrv); o += 4;
    }
    const uint8_t hn = (uint8_t)strlen(s_id.host);
    *o++ = 12u; *o++ = hn;
    memcpy(o, s_id.host, hn);
    o += hn;
    *o++ = 55u; *o++ = 3u; *o++ = 1u; *o++ = 3u; *o++ = 51u;
    *o++ = 255u;
    uint16_t n = (uint16_t)(o - b);
    if (n < 300u) {
        n = 300u;   /* some servers drop anything shorter */
    }
    udpSend(f, kMacBcast, renew ? s_dhIp : 0u, kBcast, 68u, 67u, n, 64u);
    return true;
}

PA_COLD void dhcpStart()
{
    s_dh      = Dh::Discover;
    s_dhXid   = s_d.rnd();
    s_dhAt    = s_d.ms();
    s_dhWait  = NET_DHCP_FIRST_MS;
    s_dhTries = 0u;
}

PA_COLD void dhcpIn(const uint8_t *b, uint16_t n)
{
    if (n < 244u || b[0] != 2u || g32(b + 4) != s_dhXid || memcmp(b + 28, s_id.mac, 6) != 0 ||
        g32(b + 236) != 0x63825363u) {
        return;
    }
    uint8_t  type = 0u;
    uint32_t mask = 0u, lease = 0u, t1 = 0u, srv = 0u;
    for (const uint8_t *o = b + 240, *e = b + n; o < e && *o != 255u;) {
        if (*o == 0u) {
            o++;
            continue;
        }
        if (o + 2 > e || o + 2 + o[1] > e) {
            return;
        }
        const uint32_t v = o[1] >= 4u ? g32(o + 2) : 0u;
        switch (o[0]) {
        case 53u: type = o[1] ? o[2] : 0u; break;
        case 1u:  mask = v; break;
        case 51u: lease = v; break;
        case 58u: t1 = v; break;
        case 54u: srv = v; break;
        default:  break;
        }
        o += 2 + o[1];
    }
    if (type == 2u && s_dh == Dh::Discover) {
        s_dhIp    = g32(b + 16);
        s_dhSrv   = srv;
        s_dh      = Dh::Request;
        s_dhAt    = s_d.ms();
        s_dhWait  = NET_DHCP_FIRST_MS;
        s_dhTries = 0u;
    } else if (type == 5u && (s_dh == Dh::Request || s_dh == Dh::Renew)) {
        s_dhIp    = g32(b + 16);
        s_dh      = Dh::Bound;
        s_dhBound = s_d.ms();
        lease     = lease == 0u || lease > NET_LEASE_MAX_S ? NET_LEASE_MAX_S : lease;
        s_dhEnd   = lease * 1000u;
        s_dhT1    = t1 != 0u && t1 < lease ? t1 * 1000u : s_dhEnd / 2u;
        s_ll      = Ll::Off;
        if (s_ip != s_dhIp || s_kind != Net::Addr::Dhcp) {
            setIp(s_dhIp, mask ? mask : 0xFFFFFF00u, Net::Addr::Dhcp);
        }
    } else if (type == 6u && (s_dh == Dh::Request || s_dh == Dh::Renew)) {
        if (s_kind == Net::Addr::Dhcp) {
            setIp(0u, 0u, Net::Addr::None);
        }
        dhcpStart();
    }
}

PA_COLD void dhcpStep()
{
    const uint32_t now = s_d.ms(), age = now - s_dhBound;
    if (s_dh == Dh::Bound) {
        s_dh     = Dh::Renew;
        s_dhXid  = s_d.rnd();
        s_dhAt   = now;
        s_dhWait = NET_DHCP_RENEW_MS;
    }
    if (s_dh == Dh::Renew && age >= s_dhEnd) {   /* lease over */
        setIp(0u, 0u, Net::Addr::None);
        dhcpStart();
    }
    if (s_dh == Dh::Request && s_dhTries >= 4u) {
        dhcpStart();
    }
    /* nobody answers: link-local, and DHCP keeps asking in the background */
    if (s_dh == Dh::Discover && s_dhTries >= NET_DHCP_TRIES && s_ll == Ll::Off && s_ip == 0u) {
        llNext();
    }
    if (!dhcpSend(s_dh == Dh::Discover ? 1u : 3u)) {
        return;   /* no buffer: next pass */
    }
    s_dhAt = now + s_dhWait;
    if (s_dh != Dh::Renew) {
        s_dhWait = umin(s_dhWait * 2u, NET_DHCP_MAX_MS);
    }
    if (s_dhTries < 250u) {
        s_dhTries++;
    }
}

void dhcpTask()
{
    if (s_dh == Dh::Off) {
        return;
    }
    if (s_dh == Dh::Bound ? s_d.ms() - s_dhBound >= s_dhT1
                          : due(s_dhAt) || (s_dh == Dh::Renew && s_d.ms() - s_dhBound >= s_dhEnd)) {
        dhcpStep();
    }
}

PA_COLD void llStep()
{
    static const uint8_t kNone[6] = {0, 0, 0, 0, 0, 0};
    if (s_llN < 3u) {
        if (arpSend(1u, kMacBcast, kNone, 0u, s_llIp)) {
            s_llN++;
            s_llAt = s_d.ms() + NET_LL_PROBE_MS;
        }
        return;
    }
    s_ll = Ll::Up;
    setIp(s_llIp, 0xFFFF0000u, Net::Addr::LinkLocal);
}

/* ------------------------------------------------------------------ mDNS / DNS-SD (RFC 6762, 6763) */

constexpr uint16_t kA = 1u, kPtr = 12u, kTxt = 16u, kSrv = 33u, kAny = 255u;
#define NET_DNSSD "_services._dns-sd._udp"

struct Wr {   /* bounded writer */
    uint8_t *p, *e;
    bool     ok;
    /* The parts that run once per byte or name are PA_HOT: only PA_COLD code calls them, so the compiler put them in flash
     * too, and each of the 3 announcements after a link up held the loop for 33 ms [V] 12-23 23:29, one answer 10 ms 26.127 */
    PA_HOT __attribute__((noinline)) void b(uint8_t v)
    {
        if (p < e) {
            *p++ = v;
        } else {
            ok = false;
        }
    }
    PA_HOT __attribute__((noinline)) void w(uint16_t v) { b((uint8_t)(v >> 8)); b((uint8_t)v); }
    PA_HOT __attribute__((noinline)) void d(uint32_t v) { w((uint16_t)(v >> 16)); w((uint16_t)v); }
    PA_HOT __attribute__((noinline)) void label(const char *s, size_t n)
    {
        b((uint8_t)n);
        while (n--) {
            b((uint8_t)*s++);
        }
    }
    /* [inst .] dotted . local, e.g. "PowerAnalyzer 1A2B" + "_hislip._tcp" */
    PA_HOT __attribute__((noinline)) void name(const char *inst, const char *s)
    {
        if (inst) {
            label(inst, strlen(inst));
        }
        while (*s) {
            const char  *q = strchr(s, '.');
            const size_t n = q ? (size_t)(q - s) : strlen(s);
            label(s, n);
            s += n + (q ? 1u : 0u);
        }
        label("local", 5u);
        b(0u);
    }
    uint8_t *open() { uint8_t *l = p; w(0u); return l; }   /* RDLENGTH, filled by shut() */
    void     shut(uint8_t *l)
    {
        if (ok) {
            p16(l, (uint16_t)(p - l - 2));
        }
    }
    void rr(uint16_t type, uint16_t cls, uint32_t ttl) { w(type); w(cls); d(ttl); }
};

/* Reads a (compressed) name at off into out as lower-case labels "a.b.c"; returns the offset after it, 0 = bad */
PA_HOT __attribute__((noinline)) uint16_t readName(const uint8_t *m, uint16_t n, uint16_t off, char *out, uint16_t max)
{
    uint16_t end = 0u, o = 0u;
    uint8_t  jumps = 0u;
    for (;;) {
        if (off >= n) {
            return 0u;
        }
        const uint8_t l = m[off];
        if ((l & 0xC0u) == 0xC0u) {
            if (off + 1u >= n || ++jumps > 8u) {
                return 0u;
            }
            if (end == 0u) {
                end = (uint16_t)(off + 2u);
            }
            off = (uint16_t)(((l & 0x3Fu) << 8) | m[off + 1u]);
            continue;
        }
        if (l & 0xC0u) {
            return 0u;
        }
        off++;
        if (l == 0u) {
            break;
        }
        if (off + l > n || o + l + 2u > max) {
            return 0u;
        }
        if (o) {
            out[o++] = '.';
        }
        for (uint8_t i = 0; i < l; i++) {
            const char c = (char)m[off + i];
            out[o++]     = c >= 'A' && c <= 'Z' ? (char)(c + 32) : c;
        }
        off = (uint16_t)(off + l);
    }
    out[o] = '\0';
    return end ? end : off;
}

/* q == [inst .] dotted . local, q already in lower case */
PA_HOT __attribute__((noinline)) bool same(const char *q, const char *inst, const char *dotted)
{
    const char *parts[3] = {inst ? inst : dotted, inst ? dotted : "local", inst ? "local" : nullptr};
    for (uint8_t i = 0; i < 3u && parts[i]; i++) {
        if (i && *q++ != '.') {
            return false;
        }
        for (const char *s = parts[i]; *s; s++, q++) {
            if (*q != (*s >= 'A' && *s <= 'Z' ? (char)(*s + 32) : *s)) {
                return false;
            }
        }
    }
    return *q == '\0';
}

/* One answer with every record we have. q: a plain DNS client asked (RFC 6762 6.7), its id and question go back. */
/* an answer to a name question, seconds apart */
PA_COLD bool mdnsSend(const uint8_t *dmac, uint32_t dip, uint16_t dport, uint16_t id, const uint8_t *q, uint16_t qn)
{
    uint8_t *f = txBuf();
    if (!f) {
        return false;
    }
    uint8_t       *m = f + kEthH + kIpH + kUdpH, *l;
    Wr             w{m, f + Net::kFrameMax, true};
    const uint32_t ttl   = q ? 10u : 120u;
    const uint16_t flush = q ? 1u : 0x8001u;
    w.w(id);
    w.w(0x8400u);
    w.w(q ? 1u : 0u);
    w.w((uint16_t)(1u + 4u * s_id.svcN));
    w.d(0u);
    for (uint16_t i = 0; i < qn; i++) {
        w.b(q[i]);
    }
    w.name(nullptr, s_id.host);
    w.rr(kA, flush, ttl);
    w.w(4u);
    w.d(myIp());
    for (uint8_t i = 0; i < s_id.svcN; i++) {
        const Net::Service &s = s_id.svc[i];
        w.name(nullptr, NET_DNSSD);
        w.rr(kPtr, 1u, ttl);
        l = w.open();
        w.name(nullptr, s.type);
        w.shut(l);
        w.name(nullptr, s.type);
        w.rr(kPtr, 1u, ttl);
        l = w.open();
        w.name(s_id.instance, s.type);
        w.shut(l);
        w.name(s_id.instance, s.type);
        w.rr(kSrv, flush, ttl);
        l = w.open();
        w.d(0u);   /* priority, weight */
        w.w(s.port);
        w.name(nullptr, s_id.host);
        w.shut(l);
        w.name(s_id.instance, s.type);
        w.rr(kTxt, flush, ttl);
        l = w.open();
        for (uint8_t k = 0; k < s_id.txtN; k++) {
            w.label(s_id.txt[k], strlen(s_id.txt[k]));
        }
        w.shut(l);
    }
    if (w.ok) {   /* always, with our records: the network test counts them */
        udpSend(f, dmac, myIp(), dip, 5353u, dport, (uint16_t)(w.p - m), 255u);
    }
    return true;
}

PA_COLD void mdnsIn(const uint8_t *eth, uint32_t src, uint16_t sport, const uint8_t *m, uint16_t n)
{
    if (n < 12u || !up(s_if) || (m[2] & 0xF8u) != 0u) {
        return;   /* an answer, or another opcode */
    }
    char     q[128];
    uint16_t off = 12u;
    for (uint16_t i = g16(m + 4); i; i--) {
        const uint16_t at = off;
        off = readName(m, n, off, q, sizeof(q));
        if (off == 0u || off + 4u > n) {
            return;
        }
        const uint16_t type = g16(m + off);
        off = (uint16_t)(off + 4u);
        bool hit = ((type == kA || type == kAny) && same(q, nullptr, s_id.host)) ||
                   ((type == kPtr || type == kAny) && same(q, nullptr, NET_DNSSD));
        for (uint8_t k = 0; k < s_id.svcN && !hit; k++) {
            const char *t = s_id.svc[k].type;
            hit = ((type == kPtr || type == kAny) && same(q, nullptr, t)) ||
                  ((type == kSrv || type == kTxt || type == kAny) && same(q, s_id.instance, t));
        }
        if (!hit) {
            continue;
        }
        if (sport == 5353u) {
            (void)mdnsSend(kMacMdns, kMdnsIp, 5353u, 0u, nullptr, 0u);
        } else if (at == 12u) {
            (void)mdnsSend(eth + 6, src, sport, g16(m), m + at, (uint16_t)(off - at));
        }
        return;
    }
}

/* ------------------------------------------------------------------ TCP */

uint32_t rxFree(const Tcb &t) { return t.rxN - (t.rcv - (t.peerFin ? 1u : 0u) - t.rd); }

void freeT(Tcb &t)
{
    t.st      = Ts::Free;
    t.timerOn = false;
}

/* One segment: n bytes of the send ring from seq. false = no frame buffer. */
bool seg(Tcb &t, uint32_t seq, uint32_t n, uint8_t flags, bool mssOpt = false)
{
    s_if       = t.nif;
    uint8_t *f = txBuf();
    if (!f) {
        return false;
    }
    uint8_t       *h  = f + kEthH + kIpH;
    const uint16_t hl = mssOpt ? (t.ws != kNoWs ? 28u : 24u) : 20u;
    const uint32_t w  = umin(rxFree(t), 0xFFFFu);
    p16(h, t.port);
    p16(h + 2, t.pport);
    p32(h + 4, seq);
    p32(h + 8, t.rcv);
    h[12] = (uint8_t)(hl << 2);
    h[13] = flags;
    p16(h + 14, (uint16_t)w);
    p16(h + 18, 0u);
    if (mssOpt) {
        p32(h + 20, 0x02040000u | Net::kMss);
        if (hl == 28u) {
            p32(h + 24, 0x01030300u);   /* no-op, window scale 0: only answered, never offered */
        }
    }
    if (n) {
        const uint32_t i = (seq - t.iss - 1u) & (t.txN - 1u), k = umin(n, t.txN - i);
        memcpy(h + hl, t.tx + i, k);
        memcpy(h + hl + k, t.tx, n - k);
    }
    t.advEnd = t.rcv + w;
    t.ackNow = false;
    ipSend(f, t.pmac, myIp(), t.pip, kTcp, (uint16_t)(hl + n), 16u, 64u);
    return true;
}

/* Reset for a segment no slot wants. */
PA_COLD void rstFor(const uint8_t *f, uint32_t src, const uint8_t *h, uint32_t len)
{
    if (h[13] & kRst) {
        return;
    }
    uint8_t *o = txBuf();
    if (!o) {
        return;
    }
    uint8_t *r = o + kEthH + kIpH;
    memset(r, 0, 20);
    memcpy(r, h + 2, 2);
    memcpy(r + 2, h, 2);
    if (h[13] & kAck) {
        memcpy(r + 4, h + 8, 4);
        r[13] = kRst;
    } else {
        p32(r + 8, g32(h + 4) + len);
        r[13] = kRst | kAck;
    }
    r[12] = 0x50u;
    s_st.refused++;
    ipSend(o, f + 6, myIp(), src, kTcp, 20u, 16u, 64u);
}

PA_COLD void drop(Tcb &t, bool rst)
{
    if (t.st == Ts::Free) {
        return;
    }
    if (rst) {
        s_st.resets++;
        (void)seg(t, t.nxt, 0u, kRst | kAck);   /* no buffer: the peer finds out at its next segment */
    }
    freeT(t);
}

PA_COLD void resetAll(uint8_t nif)
{
    s_synN = 0u;
    for (Tcb &t : s_t) {
        if (t.nif == nif) {
            drop(t, up(nif));
        }
    }
}

void timer(Tcb &t, uint32_t ms)
{
    t.timerAt = s_d.ms() + ms;
    t.timerOn = true;
}

void rtoFromRtt(Tcb &t)
{
    if (t.srtt8 != 0u) {
        const uint32_t v = t.quick && t.rttvar4 < NET_RTO_QUICK_MS ? NET_RTO_QUICK_MS : t.rttvar4;
        const uint32_t r = t.srtt8 / 8u + v;
        t.rto = r < NET_RTO_MIN_MS && !t.quick ? NET_RTO_MIN_MS : umin(r, t.quick ? NET_RTO_QUICK_MAX_MS : NET_RTO_MAX_MS);
    } else {
        t.rto = NET_RTO_FIRST_MS;
    }
}

void rttSample(Tcb &t, uint32_t r)   /* RFC 6298 */
{
    if (t.srtt8 == 0u) {
        t.srtt8   = r * 8u + 1u;
        t.rttvar4 = r * 2u;
        return;
    }
    const int32_t d = (int32_t)r - (int32_t)(t.srtt8 / 8u);
    t.rttvar4 = t.rttvar4 - t.rttvar4 / 4u + (uint32_t)(d < 0 ? -d : d);
    t.srtt8   = (uint32_t)((int32_t)t.srtt8 + d);
}

/* the window in a segment that is no SYN */
uint32_t peerWnd(const Tcb &t, const uint8_t *h) { return (uint32_t)g16(h + 14) << (t.ws != kNoWs ? t.ws : 0u); }

uint32_t finEnd(const Tcb &t) { return t.head + (t.finQ ? 1u : 0u); }

PA_COLD Syn readSyn(const uint8_t *f, uint32_t src, const uint8_t *h, uint16_t hl)
{
    uint16_t mss = 536u;
    uint8_t  ws  = kNoWs;
    for (uint16_t i = 20u; i + 1u < hl && h[i] != 0u;) {
        if (h[i] == 1u) {
            i++;
            continue;
        }
        if (h[i + 1u] < 2u) {
            break;
        }
        if (h[i] == 2u && i + 3u < hl) {
            mss = g16(h + i + 2u);
        }
        if (h[i] == 3u && h[i + 1u] == 3u && i + 2u < hl) {
            ws = h[i + 2u] > 14u ? (uint8_t)14u : h[i + 2u];
        }
        i = (uint16_t)(i + h[i + 1u]);
    }
    Syn y{src, g32(h + 4), s_d.ms(), g16(h), mss, g16(h + 14), {}, ws, s_if};
    memcpy(y.mac, f + 6, 6);
    return y;
}

PA_COLD void synIn(Tcb &t, const Syn &y)
{
    uint8_t *const rx = t.rx, *const tx = t.tx;
    const uint32_t rxN = t.rxN, txN = t.txN, serial = t.serial;
    const uint16_t port = t.port;
    t        = Tcb{};
    t.rx     = rx;
    t.tx     = tx;
    t.rxN    = rxN;
    t.txN    = txN;
    t.port   = port;
    t.nif    = y.nif;
    t.serial = serial + 1u;
    t.pport  = y.pport;
    t.pip    = y.ip;
    memcpy(t.pmac, y.mac, 6);
    t.mss = y.mss < 64u ? (uint16_t)64u : y.mss > Net::kMss ? Net::kMss : y.mss;
    t.irs = y.seq;
    t.rcv = t.rd = t.irs + 1u;
    t.iss = s_d.rnd();
    t.una = t.iss;
    t.nxt = t.max = t.head = t.iss + 1u;
    t.wnd   = y.wnd;   /* a SYN's window is never scaled */
    t.ws    = y.ws;
    t.wl1   = t.irs;
    t.cwnd  = 4u * t.mss;
    t.recover = t.iss;
    t.ssthr = 0xFFFFu;
    t.rto   = NET_RTO_FIRST_MS;
    t.st    = Ts::SynRcvd;
    t.stAt = t.aliveAt = s_d.ms();
    if (t.ws != kNoWs && (t.port == CFG_ETH_PORT_STREAM || t.port == CFG_WEB_PORT)) {
        timer(t, NET_LATE_SYN_MS);   /* timeout() sends it */
        return;
    }
    (void)seg(t, t.iss, 0u, kSyn | kAck, true);
    timer(t, t.rto);
}

/* The old connection closes a moment after the new SYN came in: a reset here costs a Windows PC 0.5 s [V] 12-23 */
PA_COLD void serveOne()
{
    if (s_d.ms() - s_one.at > NET_ONE_MS) {
        return;   /* kept: the same SYN again gets the reset */
    }
    for (Tcb &t : s_t) {
        /* The PC closed and its one reset got lost: Windows answers nothing after that, 1000 resends in 18 s [V] 26.545 */
        if (t.port == s_onePort && t.st != Ts::Free && t.pip == s_one.ip && t.quick && t.max != t.una &&
            s_d.ms() - t.aliveAt > NET_ONE_DEAD_MS) {
            drop(t, true);
        }
        if (t.st == Ts::Free && t.port == s_onePort) {
            s_onePort = 0u;
            synIn(t, s_one);
            return;
        }
    }
}

/* false = the port stays busy: reset */
PA_COLD bool holdOne(const Syn &y, uint16_t port)
{
    bool served = false;
    for (const Tcb &t : s_t) {
        served |= t.port == port;
    }
    if (!served || (s_onePort != 0u && s_d.ms() - s_one.at <= (s_onePort == port ? NET_TRY_MS : NET_ONE_MS))) {
        return false;
    }
    s_one     = y;
    s_onePort = port;
    return true;
}

/* The oldest waiting SYNs get the free slots. Without the order a peer's retry takes the slot made for another: a page got
   no stream for 7 s and more behind connections its browser had opened ahead [V] 12-23. */
PA_COLD void serveHeld()
{
    const uint32_t now = s_d.ms();
    for (Tcb &t : s_t) {
        if (t.port != s_holdPort) {
            continue;
        }
        while (s_synN != 0u && now - s_syn[0].at > NET_HELD_MS) {   /* its peer has given up */
            memmove(s_syn, s_syn + 1, --s_synN * sizeof(Syn));
        }
        if (s_synN == 0u) {
            return;
        }
        if (t.st == Ts::FinWait2 && now - t.stAt > NET_HELD_FIN_MS) {   /* closed here, the peer keeps its side open */
            freeT(t);
        }
        if (t.st == Ts::Free) {
            const Syn y = s_syn[0];
            memmove(s_syn, s_syn + 1, --s_synN * sizeof(Syn));
            synIn(t, y);
        }
    }
}

/* A SYN sent again keeps its place. No room: dropped, the peer sends it again. */
PA_COLD void hold(const Syn &y)
{
    for (uint8_t i = 0; i < s_synN; i++) {
        if (s_syn[i].ip == y.ip && s_syn[i].pport == y.pport) {
            s_syn[i] = y;
            return;
        }
    }
    if (s_synN < NET_HELD_SYN) {
        s_syn[s_synN++] = y;
    }
}

/* false = no frame buffer: t.again stays set, the next pass sends it */
bool retransmitFirst(Tcb &t)
{
    const uint32_t n = umin(umin(t.head - t.una, t.mss), t.max - t.una);
    const bool     f = t.finQ && t.una + n == t.head && lt(t.head, t.max);
    t.rttOn = false;
    return seg(t, t.una, n, (uint8_t)(kAck | (n ? kPsh : 0u) | (f ? kFin : 0u)));
}

uint32_t halfFlight(const Tcb &t)
{
    const uint32_t h = (t.max - t.una) / 2u, m = t.quick ? NET_QUICK_WND : 2u * t.mss;
    return h < m ? m : h;
}

void ackIn(Tcb &t, uint32_t seq, uint32_t ack, uint32_t wnd, bool pure)
{
    const uint32_t oldWnd = t.wnd;
    if (lt(t.wl1, seq) || (t.wl1 == seq && le(t.wl2, ack))) {
        t.wnd = wnd;
        t.wl1 = seq;
        t.wl2 = ack;
    }
    if (le(ack, t.una)) {
        if (ack != t.una || !pure || t.max == t.una) {
            return;
        }
        if (oldWnd == 0u && t.wnd != 0u) {   /* the window opened: the probe byte goes again, with the rest */
            t.nxt   = t.una;
            t.tries = 0u;
            rtoFromRtt(t);
            timer(t, t.rto);
        } else if ((wnd == oldWnd || (t.quick && (wnd < oldWnd || wnd >= t.txN))) && wnd != 0u) {
            /* duplicate ACK. A larger window is the reader's, a smaller one holds what came after the hole. A window over our whole
             * send ring stops nothing: no reader has to tell us of it, so a larger one is a duplicate too */
            if (t.inRec) {
                t.cwnd += t.mss;
            } else if (!lt(t.recover, t.una)) {
                /* Sent again already up to 'recover': the peer had some of it and says so with these. Taken for a new loss, all of it
                 * went out again, and so on for good after one pause of the PC (RFC 6582, 3.2) [V] 12-28 */
            } else if (++t.dup == 3u) {
                s_st.fast++;
                t.ssthr   = halfFlight(t);
                t.recover = t.max;
                t.inRec   = true;
                t.cwnd    = t.ssthr + 3u * t.mss;
                t.again   = true;
                timer(t, t.rto);
            }
        }
        return;
    }
    const uint32_t acked = ack - t.una;
    if (t.asked) {
        t.asked = false;
        if (lt(t.askEnd, ack)) {   /* it had what was not sent again: the ACK was late, nothing was lost. A busy PC confirms after up to 72 ms,
                                    * and each time all went out twice from 4 segments on: the stream fell behind [V] 12-29 */
            s_st.late++;
            t.cwnd    = t.wasCwnd;
            t.ssthr   = t.wasSsthr;
            t.nxt     = t.max;
            t.recover = ack - 1u;  /* if there is a hole after all, three duplicates show it */
        } else {                   /* lost, and the peer is there: everything from here again at once */
            t.nxt     = ack;
            t.cwnd    = NET_QUICK_WND;
        }
    }
    if (t.once && !lt(ack, t.askTo)) {
        t.once = false;
    }
    if (t.quick) {
        const uint32_t now = s_d.ms();
        s_quiet   = now - t.movedAt > s_quiet ? now - t.movedAt : s_quiet;
        t.movedAt = now;
    }
    t.una   = ack;
    t.dup   = 0u;
    t.tries = 0u;
    if (lt(t.nxt, t.una)) {
        t.nxt = t.una;   /* going again from una after a timeout, but the peer had it */
    }
    if (t.rttOn && lt(t.rttSeq, ack)) {
        t.rttOn = false;
        rttSample(t, s_d.ms() - t.rttAt);
    }
    rtoFromRtt(t);
    if (t.inRec) {
        if (lt(ack, t.recover) && t.quick && NET_GO_BACK) {   /* a second hole: all of it again at once. One hole a round trip took 80 ms
                                                               * for a group of damaged packets, the unit holds 40 [V] 26.746 */
            t.inRec   = t.again = false;
            t.recover = t.max;
            t.nxt     = t.una;
            t.cwnd    = NET_QUICK_WND;
        } else if (lt(ack, t.recover)) {   /* partial: the next hole */
            t.again = true;
            t.cwnd = t.cwnd > acked ? t.cwnd - acked + t.mss : t.mss;
        } else {
            t.inRec = false;
            t.cwnd  = t.ssthr;
        }
    } else if (t.cwnd < t.ssthr) {
        t.cwnd += t.quick ? acked : umin(acked, t.mss);
    } else {
        t.cwnd += (uint32_t)t.mss * t.mss / t.cwnd + 1u;
    }
    if (!t.inRec && lt(t.recover, t.una)) {
        t.recover = t.una - 1u;   /* follows, or it looks ahead again after 2 GB */
    }
    t.cwnd = umin(t.cwnd, 0x20000u);
    if (t.max == t.una) {
        t.timerOn = false;
    } else {
        timer(t, t.rto);
    }
}

PA_COLD void finIn(Tcb &t)   /* the peer has closed its side */
{
    t.rcv++;
    t.peerFin = true;
    if (t.st == Ts::Estab) {
        t.st = Ts::CloseWait;
    } else if (t.st == Ts::FinWait1) {
        t.st = Ts::Closing;
    } else if (t.st == Ts::FinWait2) {
        /* No TIME-WAIT: the slot is free at once. A FIN sent again gets a reset, harmless here. */
        (void)seg(t, t.nxt, 0u, kAck);
        freeT(t);
    }
}

/* A segment of no connection here: a new one, or a reset goes back */
PA_COLD void noSlot(const uint8_t *f, uint32_t src, const uint8_t *h, uint16_t hl, uint32_t segLen)
{
    const uint8_t  fl = h[13];
    const uint16_t dp = g16(h + 2);
    if ((fl & (kSyn | kAck | kRst)) == kSyn) {
        const Syn y = readSyn(f, src, h, hl);
        if (dp == s_holdPort && dp != 0u) {   /* behind those that wait already */
            hold(y);
            serveHeld();
            return;
        }
        for (Tcb &t : s_t) {
            if (t.st == Ts::Free && t.port == dp && t.port != 0u) {
                synIn(t, y);
                return;
            }
        }
        if (dp != 0u && holdOne(y, dp)) {
            return;
        }
    }
    rstFor(f, src, h, segLen);
}

void tcpIn(const uint8_t *f, uint32_t src, const uint8_t *h, uint16_t n)
{
    if (n < 20u) {
        return;
    }
    const uint16_t hl = (uint16_t)((h[12] >> 4) * 4u);
    if (hl < 20u || hl > n) {
        return;
    }
    const uint8_t  fl  = h[13];
    uint32_t       seq = g32(h + 4);
    const uint32_t ack = g32(h + 8);
    const uint8_t *d   = h + hl;
    uint32_t       len = (uint32_t)(n - hl);
    const uint32_t segLen = len + ((fl & kSyn) ? 1u : 0u) + ((fl & kFin) ? 1u : 0u);
    const uint16_t sp = g16(h), dp = g16(h + 2);

    Tcb *c = nullptr;
    for (Tcb &t : s_t) {
        if (t.st != Ts::Free && t.port == dp && t.pport == sp && t.pip == src && t.nif == s_if) {
            c = &t;
        }
    }
    if (!c) {
        noSlot(f, src, h, hl, segLen);
        return;
    }
    Tcb           &t   = *c;
    const uint32_t win = umin(rxFree(t), 0xFFFFu);

    if (t.st == Ts::SynRcvd && (fl & (kSyn | kAck)) == kSyn && seq == t.irs) {   /* our SYN-ACK was lost */
        (void)seg(t, t.iss, 0u, kSyn | kAck, true);
        return;
    }
    /* acceptable: some of it inside the window */
    const uint32_t end = seq + segLen;
    const bool ok = segLen == 0u ? (seq == t.rcv || (lt(t.rcv, seq) && lt(seq, t.rcv + win)))
                                 : seq == t.rcv || (lt(seq, t.rcv + win) && lt(t.rcv, end));
    if (fl & kRst) {
        if (seq == t.rcv) {
            freeT(t);
        } else if (ok) {
            t.ackNow = true;   /* RFC 5961: only an exact reset counts */
        }
        return;
    }
    if (fl & kSyn) {
        t.ackNow = true;       /* RFC 5961 challenge; a peer that restarted answers it with a reset */
        return;
    }
    if (!(fl & kAck)) {
        return;
    }
    if (!ok) {
        /* a keepalive or an old duplicate: answer it, and still take its ACK if it ends at the edge */
        t.ackNow = true;
        if (end != t.rcv) {
            return;
        }
        len = 0u;
        seq = t.rcv;
    }
    t.aliveAt = s_d.ms();
    t.kaN     = 0u;
    if (lt(t.max, ack)) {
        t.ackNow = true;   /* acks what was never sent */
        return;
    }
    if (t.st == Ts::SynRcvd) {
        if (ack != t.iss + 1u) {
            rstFor(f, src, h, segLen);
            return;
        }
        t.una     = ack;
        t.wnd     = peerWnd(t, h);
        t.wl1     = seq;
        t.wl2     = ack;
        t.st      = Ts::Estab;
        t.timerOn = false;
        t.tries   = 0u;
    } else {
        ackIn(t, seq, ack, peerWnd(t, h), segLen == 0u);
        if (t.finQ && t.una == t.head + 1u) {   /* our FIN is acknowledged */
            if (t.st == Ts::FinWait1) {
                t.st   = Ts::FinWait2;
                t.stAt = s_d.ms();
            } else if (t.st == Ts::Closing || t.st == Ts::LastAck) {
                freeT(t);
                return;
            }
        }
    }
    /* data, in order only */
    bool fin = (fl & kFin) != 0u;
    if (len == 0u && !fin) {
        return;
    }
    t.ackNow = true;
    if (lt(seq, t.rcv)) {
        const uint32_t cut = umin(t.rcv - seq, len);
        d += cut;
        len -= cut;
        seq = t.rcv;
    }
    if (seq != t.rcv) {
        s_st.dropOoo++;
        return;
    }
    if (len > win) {
        len = win;
        fin = false;
    }
    if (t.st == Ts::FinWait1 || t.st == Ts::FinWait2) {
        t.rd += len;   /* closed on our side: nobody reads it */
        t.rcv += len;
    } else if (!t.peerFin && len) {
        const uint32_t i = (t.rcv - t.irs - 1u) & (t.rxN - 1u), k = umin(len, t.rxN - i);
        memcpy(t.rx + i, d, k);
        memcpy(t.rx, d + k, len - k);
        t.rcv += len;
    }
    if (fin && !t.peerFin) {
        finIn(t);
    }
}

/* A timer ran out. false = the connection is gone. */
PA_COLD bool timeout(Tcb &t)
{
    if (t.quick ? s_d.ms() - t.aliveAt > NET_QUICK_DEAD_MS : ++t.tries > NET_TRIES) {
        drop(t, true);
        return false;
    }
    if (!t.quick) {
        t.rto = umin(t.rto * 2u, NET_RTO_MAX_MS);
    } else {
        t.rto = umin(t.rto * 2u, NET_RTO_QUICK_MAX_MS);
    }
    t.rttOn = false;
    timer(t, t.rto);
    if (t.st == Ts::SynRcvd) {
        (void)seg(t, t.iss, 0u, kSyn | kAck, true);
        return true;
    }
    if (t.wnd == 0u && t.head != t.una) {   /* closed window: one byte, for as long as the peer answers */
        if (seg(t, t.una, 1u, kAck) && t.max == t.una) {
            t.nxt = t.max = t.una + 1u;
        }
        if (s_d.ms() - t.aliveAt < NET_KEEP_MS) {
            t.tries = 0u;
        }
    } else if (t.max == t.una) {
        t.timerOn = false;                  /* the window opened meanwhile */
    } else {                                /* everything from una again */
        s_st.rto++;
        const bool ask = t.quick && !t.once && t.dup == 0u && !t.inRec && t.nxt == t.max && t.max - t.una > 2u * t.mss;
        if (ask) {
            t.once     = true;
            t.askTo    = t.max;
            t.wasCwnd  = t.cwnd;
            t.wasSsthr = t.ssthr;
            t.askEnd   = t.una + t.mss;
        }
        t.ssthr = halfFlight(t);
        t.cwnd  = t.quick ? 4u * t.mss : t.mss;   /* one segment alone: the peer holds its ACK back up to 50 ms */
        t.nxt   = ask ? t.max : t.una;
        t.asked = ask;
        t.inRec = false;
        t.again = ask;
        t.dup   = 0u;
        t.recover = t.max;
    }
    return true;
}

/* The retransmission timer. A quick connection with one segment out at most: its ACK may be held back, so NET_RTO_MIN_MS more. */
bool expired(const Tcb &t)
{
    return t.timerOn && due(t.timerAt) &&
           (!t.quick || t.wnd == 0u || t.max - t.una > t.mss || due(t.timerAt + NET_RTO_MIN_MS));
}

PA_COLD bool keepalive(Tcb &t)
{
    if (t.kaN >= NET_KEEP_N) {
        drop(t, true);
        return false;
    }
    if (seg(t, t.nxt - 1u, 0u, kAck)) {
        t.kaN++;
    }
    return true;
}

void tcpOut(Tcb &t)
{
    if (t.st == Ts::Free) {
        return;
    }
    const uint32_t now = s_d.ms();
    if ((t.st == Ts::SynRcvd && now - t.stAt > NET_SYN_MS) || (t.st == Ts::FinWait2 && now - t.stAt > NET_FIN_MS)) {
        drop(t, true);
        return;
    }
    if (expired(t) && !timeout(t)) {
        return;
    }
    if (t.st == Ts::SynRcvd) {
        return;
    }
    if (t.max == t.una && now - t.aliveAt > NET_KEEP_MS + t.kaN * NET_KEEP_GAP_MS && !keepalive(t)) {
        return;
    }
    if (t.again) {
        t.again = t.max != t.una && !retransmitFirst(t);
    }
    const uint32_t wnd = umin(t.wnd, t.cwnd);
    while (lt(t.nxt, finEnd(t))) {
        const uint32_t fl   = t.nxt - t.una;
        const uint32_t left = lt(t.nxt, t.head) ? t.head - t.nxt : 0u;
        const uint32_t room = wnd > fl ? wnd - fl : 0u;
        const uint32_t k    = umin(umin(left, t.mss), room);
        if (left) {
            if (k == 0u) {
                if (t.wnd == 0u && fl == 0u && !t.timerOn) {
                    timer(t, t.rto);   /* closed window: probe it */
                }
                break;
            }
            if (k < t.mss && k < left && fl != 0u) {
                break;                 /* no slivers while more is on the way */
            }
        }
        const bool fin = t.finQ && t.nxt + k == t.head;
        if (!seg(t, t.nxt, k, (uint8_t)(kAck | (k == left && k ? kPsh : 0u) | (fin ? kFin : 0u)))) {
            break;
        }
        if (!t.rttOn && t.nxt == t.max) {
            t.rttOn  = true;
            t.rttSeq = t.nxt;
            t.rttAt  = now;
        }
        t.movedAt = t.max == t.una ? now : t.movedAt;
        t.nxt += k + (fin ? 1u : 0u);
        if (lt(t.max, t.nxt)) {
            t.max = t.nxt;
        }
        if (!t.timerOn) {
            timer(t, t.rto);
        }
    }
    /* the window opened by half the buffer or two segments since it was last told */
    const uint32_t grow = t.rcv + umin(rxFree(t), 0xFFFFu) - t.advEnd;
    if (t.ackNow || (!t.peerFin && (int32_t)grow > 0 && grow >= umin(t.rxN / 2u, 2u * Net::kMss))) {
        (void)seg(t, t.nxt, 0u, kAck);
    }
}

/* ------------------------------------------------------------------ IP in */

/* The USB cable: the PC asks for an address and gets the one after ours. No gateway and no name server in the answer: the PC keeps
 * its way to the internet. */
PA_COLD void dhcpServe(const uint8_t *b, uint16_t n)
{
    if (n < 244u || b[0] != 1u || g32(b + 236) != 0x63825363u) {
        return;
    }
    uint8_t  type = 0u;
    uint32_t want = g32(b + 12), srv = NET_USB_IP;
    for (const uint8_t *o = b + 240, *e = b + n; o < e && *o != 255u;) {
        if (*o == 0u) {
            o++;
            continue;
        }
        if (o + 2 > e || o + 2 + o[1] > e) {
            return;
        }
        type = o[0] == 53u && o[1] ? o[2] : type;
        want = o[0] == 50u && o[1] == 4u ? g32(o + 2) : want;
        srv  = o[0] == 54u && o[1] == 4u ? g32(o + 2) : srv;
        o += 2 + o[1];
    }
    if ((type != 1u && type != 3u && type != 8u) || srv != NET_USB_IP) {
        return;
    }
    const uint8_t  ans = type == 1u ? 2u : type == 3u && want != NET_USB_IP + 1u ? 6u : 5u;   /* offer; no; yes */
    uint8_t *const f   = txBuf();
    if (!f) {
        return;   /* the PC asks again */
    }
    uint8_t *r = f + kEthH + kIpH + kUdpH;
    memset(r, 0, 300);
    r[0] = 2u;
    r[1] = 1u;
    r[2] = 6u;
    memcpy(r + 4, b + 4, 4);
    memcpy(r + 10, b + 10, 2);
    memcpy(r + 28, b + 28, 16);
    if (ans != 6u && type != 8u) {
        p32(r + 16, NET_USB_IP + 1u);
    }
    p32(r + 236, 0x63825363u);
    uint8_t *o = r + 240;
    *o++ = 53u; *o++ = 1u; *o++ = ans;
    *o++ = 54u; *o++ = 4u; p32(o, NET_USB_IP); o += 4;
    if (ans != 6u) {
        *o++ = 51u; *o++ = 4u; p32(o, NET_USB_LEASE_S); o += 4;
        *o++ = 1u; *o++ = 4u; p32(o, NET_USB_MASK); o += 4;
    }
    *o = 255u;
    udpSend(f, kMacBcast, NET_USB_IP, kBcast, 67u, 68u, 300u, 64u);
}

/* DHCP and names; the rest of the LAN's broadcasts end here too */
PA_COLD void udpIn(const uint8_t *f, uint32_t src, uint32_t dst, const uint8_t *p, uint16_t pn, bool mine)
{
    const uint16_t ul = g16(p + 4), dp = g16(p + 2);
    if (ul < kUdpH || ul > pn || (g16(p + 6) != 0u && fold(sum(p, ul, pseudo(src, dst, kUdp, ul))) != 0u)) {
        s_st.rxBad++;
        return;
    }
    if (s_if != 0u && dp == 67u) {
        dhcpServe(p + kUdpH, (uint16_t)(ul - kUdpH));
    } else if (s_if == 0u && dp == 68u && s_dh != Dh::Off) {
        dhcpIn(p + kUdpH, (uint16_t)(ul - kUdpH));
    } else if (dp == 5353u && (dst == kMdnsIp || mine)) {
        mdnsIn(f, src, g16(p), p + kUdpH, (uint16_t)(ul - kUdpH));
    }
}

PA_COLD void pingIn(const uint8_t *f, uint32_t src, const uint8_t *p, uint16_t pn)
{
    uint8_t *o = txBuf();
    if (o) {
        uint8_t *q = o + kEthH + kIpH;
        memcpy(q, p, pn);
        q[0] = 0u;
        ipSend(o, f + 6, myIp(), src, kIcmp, pn, 2u, 64u);
    }
}

void ipIn(const uint8_t *f, uint16_t n)
{
    const uint8_t *h = f + kEthH;
    n = (uint16_t)(n - kEthH);
    if (n < kIpH || (h[0] >> 4) != 4u) {
        return;
    }
    const uint16_t hl = (uint16_t)((h[0] & 0xFu) * 4u), tot = g16(h + 2);
    if (hl < kIpH || tot < hl || tot > n || fold(sum(h, hl, 0u)) != 0u) {
        s_st.rxBad++;
        return;
    }
    if ((g16(h + 6) & 0x3FFFu) != 0u) {
        return;   /* a fragment */
    }
    const uint32_t src = g32(h + 12), dst = g32(h + 16);
    const uint8_t *p = h + hl;
    const uint16_t pn = (uint16_t)(tot - hl);
    const bool     mine = up(s_if) && dst == myIp();
    switch (h[9]) {
    case kTcp:
        if (mine && src != 0u && src != kBcast) {
            if (fold(sum(p, pn, pseudo(src, dst, kTcp, pn))) != 0u) {
                s_st.rxBad++;
                return;
            }
            tcpIn(f, src, p, pn);
        }
        return;
    case kUdp:
        if (pn >= kUdpH) {
            udpIn(f, src, dst, p, pn, mine);
        }
        return;
    case kIcmp:
        if (mine && pn >= 8u && p[0] == 8u && p[1] == 0u && pn <= Net::kFrameMax - kEthH - kIpH &&
            fold(sum(p, pn, 0u)) == 0u) {
            pingIn(f, src, p, pn);
        }
        return;
    default:
        return;
    }
}

}  // namespace

namespace Net {

PA_COLD void begin(const Driver &drv, const Id &id)
{
    s_d      = drv;
    s_id     = id;
    s_link   = false;
    s_llSeed = g32(id.mac + 2) ^ id.mac[1];
    s_ip = s_mask = 0u;
    s_kind = Addr::None;
    s_dh   = Dh::Off;
    s_ll   = Ll::Off;
    memcpy(s_usbMac, id.mac, 6);
    s_usbMac[0] = (uint8_t)((s_usbMac[0] & 0xFCu) | 2u);   /* locally administered */
}

PA_COLD void usbDriver(const Driver &drv) { s_u = drv; }

PA_COLD void usbPcMac(uint8_t *mac)
{
    memcpy(mac, s_usbMac, 6);
    mac[5] ^= 1u;
}

static uint8_t s_usbKind;

PA_COLD void usb(bool on, uint8_t kind)
{
    s_usbKind = kind;
    if (on == s_usb || s_d.ms == nullptr) {   /* no stack without the Ethernet rung */
        return;
    }
    s_usb = on;
    s_if  = 1u;
    if (!on) {
        resetAll(1u);
    }
    s_usbAnnN  = 3u;
    s_usbAnnAt = s_d.ms() + NET_ANNOUNCE_MS;
}

bool usbUp() { return s_usb; }
PA_COLD uint8_t usbKind() { return s_usb ? s_usbKind : 0u; }

PA_COLD void bind(Slot s, uint16_t port, uint8_t *rx, uint32_t rxBytes, uint8_t *tx, uint32_t txBytes)
{
    if (s < kSlots) {
        Tcb &t = s_t[s];
        t      = Tcb{};
        t.port = port;
        t.rx   = rx;
        t.rxN  = rxBytes;
        t.tx   = tx;
        t.txN  = txBytes;
    }
}

PA_COLD void link(bool up)
{
    if (up == s_link) {
        return;
    }
    s_link = up;
    s_ll   = Ll::Off;
    s_dh   = Dh::Off;
    if (!up) {
        if (s_staticIp == 0u) {   /* a static address keeps its connections over a short cable pull */
            setIp(0u, 0u, Addr::None);
        }
    } else if (s_staticIp != 0u) {
        setIp(s_staticIp, s_staticMask, Addr::Static);
    } else {
        dhcpStart();
    }
}

PA_COLD void setStatic(uint32_t ip, uint32_t mask)
{
    s_staticIp   = ip;
    s_staticMask = mask;
    if (s_link) {
        setIp(0u, 0u, Addr::None);
        s_link = false;
        link(true);
    } else {
        setIp(0u, 0u, Addr::None);
    }
}

void input(const uint8_t *f, uint16_t n, uint8_t nif)
{
    if (n < kEthH + 20u) {
        return;
    }
    s_if = nif;
    s_st.rx++;
    switch (g16(f + 12)) {
    case kEthIp:  ipIn(f, n); break;
    case kEthArp: arpIn(f, n); break;
    default:      break;
    }
}

PA_COLD static void announce(uint8_t nif, uint8_t &n, uint32_t &at)
{
    s_if = nif;
    if (arpSend(1u, kMacBcast, kMacBcast, myIp(), myIp()) && mdnsSend(kMacMdns, kMdnsIp, 5353u, 0u, nullptr, 0u)) {
        n--;
    }
    at = s_d.ms() + NET_ANNOUNCE_MS;
}

void task()
{
    s_if = 0u;
    if (s_link) {
        dhcpTask();
        if (s_ll == Ll::Probe && due(s_llAt)) {
            llStep();
        }
        if (s_ip != 0u && s_annN && due(s_annAt)) {   /* tell the network, a second apart */
            announce(0u, s_annN, s_annAt);
        }
    }
    if (s_usb && s_usbAnnN && due(s_usbAnnAt)) {
        announce(1u, s_usbAnnN, s_usbAnnAt);
    }
    if (!up(0u) && !s_usb) {
        return;
    }
    if (s_synN != 0u) {
        serveHeld();
    }
    if (s_onePort != 0u) {
        serveOne();
    }
    for (uint8_t i = 0; i < kSlots; i++) {   /* another slot first each pass: a busy one never starves the rest */
        Tcb &t = s_t[(uint8_t)(s_first + i) % kSlots];
        if (up(t.nif)) {   /* a static address keeps its connections over a cable pull */
            tcpOut(t);
        }
    }
    s_first = (uint8_t)((s_first + 1u) % kSlots);
}

uint32_t ip() { return s_ip; }
uint32_t mask() { return s_mask; }
Addr     addrKind() { return s_kind; }
PA_COLD const char *host() { return s_id.host; }
PA_COLD uint16_t hostId() { return (uint16_t)(s_id.mac[4] << 8 | s_id.mac[5]); }

bool open(Slot s) { return s < kSlots && (s_t[s].st == Ts::Estab || s_t[s].st == Ts::CloseWait); }
uint32_t conn(Slot s) { return s < kSlots ? s_t[s].serial : 0u; }
PA_COLD uint32_t peer(Slot s) { return s < kSlots && s_t[s].st != Ts::Free ? s_t[s].pip : 0u; }

uint32_t avail(Slot s)
{
    if (!open(s)) {
        return 0u;
    }
    const Tcb &t = s_t[s];
    return t.rcv - (t.peerFin ? 1u : 0u) - t.rd;
}

uint32_t read(Slot s, uint8_t *d, uint32_t n)
{
    n = umin(n, avail(s));
    if (n == 0u) {
        return 0u;
    }
    Tcb           &t = s_t[s];
    const uint32_t i = (t.rd - t.irs - 1u) & (t.rxN - 1u), k = umin(n, t.rxN - i);
    memcpy(d, t.rx + i, k);
    memcpy(d + k, t.rx, n - k);
    t.rd += n;
    return n;
}

uint32_t peek(Slot s, uint8_t *d, uint32_t n)
{
    n = umin(n, avail(s));
    if (n == 0u) {
        return 0u;
    }
    const Tcb     &t = s_t[s];
    const uint32_t i = (t.rd - t.irs - 1u) & (t.rxN - 1u), k = umin(n, t.rxN - i);
    memcpy(d, t.rx + i, k);
    memcpy(d + k, t.rx, n - k);
    return n;
}

void skip(Slot s, uint32_t n) { s_t[s].rd += umin(n, avail(s)); }

bool peerDone(Slot s) { return open(s) && s_t[s].peerFin && avail(s) == 0u; }

uint32_t space(Slot s) { return open(s) ? s_t[s].txN - (s_t[s].head - s_t[s].una) : 0u; }

uint32_t write(Slot s, const void *d, uint32_t n)
{
    n = umin(n, space(s));
    if (n == 0u) {
        return 0u;
    }
    Tcb           &t = s_t[s];
    const uint32_t i = (t.head - t.iss - 1u) & (t.txN - 1u), k = umin(n, t.txN - i);
    memcpy(t.tx + i, d, k);
    memcpy(t.tx, (const uint8_t *)d + k, n - k);
    t.head += n;
    return n;
}

void unwrite(Slot s, uint32_t n) { s_t[s].head -= umin(n, s_t[s].head - s_t[s].max); }

void rewrite(Slot s, uint32_t back, const void *d, uint32_t n)
{
    Tcb           &t = s_t[s];
    const uint32_t i = t.head - t.iss - 1u - back;
    if (n > back || back > t.head - t.max) {
        return;
    }
    for (uint32_t k = 0u; k < n; k++) {
        t.tx[(i + k) & (t.txN - 1u)] = ((const uint8_t *)d)[k];
    }
}

void quick(Slot s) { s_t[s].quick = true; }

PA_COLD void waits(Slot s, uint32_t &ack, uint32_t &any)
{
    const Tcb &t = s_t[s];
    const bool w = t.max != t.una;
    ack = w ? s_d.ms() - t.movedAt : 0u;
    any = w ? s_d.ms() - t.aliveAt : 0u;
}
/* The send side at one moment, for 'eth' */
PA_COLD void sendState(Slot s, SendState &x)
{
    const Tcb &t = s_t[s];
    x = {s_d.ms(), t.txN, t.head - t.una, t.max - t.una, t.cwnd, s_st.rto};
}
PA_COLD uint32_t quietTake()
{
    const uint32_t q = s_quiet;
    s_quiet = 0u;
    return q;
}
bool shut(Slot s) { return s_t[s].wnd <= 4u * s_t[s].mss; }

PA_COLD void close(Slot s)
{
    if (!open(s)) {
        return;
    }
    Tcb &t = s_t[s];
    t.finQ = true;
    t.st   = t.st == Ts::CloseWait ? Ts::LastAck : Ts::FinWait1;
    t.stAt = s_d.ms();
}

PA_COLD void abort(Slot s)
{
    if (s < kSlots) {
        drop(s_t[s], true);
    }
}

PA_COLD bool setTx(Slot s, uint8_t *tx, uint32_t txBytes)
{
    if (s >= kSlots) {
        return false;
    }
    Tcb &t = s_t[s];
    if (t.st != Ts::Free) {
        const uint32_t n = t.head - t.una;
        if ((t.st != Ts::Estab && t.st != Ts::CloseWait) || t.finQ || n > txBytes) {
            return false;
        }
        for (uint32_t i = 0u; i < n;) {   /* queued or in flight, placed as in write() */
            const uint32_t at = t.una + i - t.iss - 1u, a = at & (t.txN - 1u), b = at & (txBytes - 1u);
            uint32_t       k = n - i;
            k = k > t.txN - a ? t.txN - a : k;
            k = k > txBytes - b ? txBytes - b : k;
            memcpy(tx + b, t.tx + a, k);
            i += k;
        }
    }
    t.tx  = tx;
    t.txN = txBytes;
    return true;
}

PA_COLD void holdSyn(uint16_t port) { s_holdPort = port; }

uint8_t waiting()
{
    uint8_t n = s_synN;
    if (n == 0u) {
        return 0u;
    }
    const uint32_t now = s_d.ms();
    for (const Tcb &t : s_t) {
        if (n != 0u && t.port == s_holdPort && (t.st == Ts::Free || (t.finQ && now - t.stAt <= NET_HELD_FIN_MS))) {
            n--;
        }
    }
    return n;
}

const Stats &stats() { return s_st; }

}  // namespace Net
