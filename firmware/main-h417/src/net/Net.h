/*
 * net/Net.h - small IPv4 stack for the Ethernet port. PORTABLE: no hardware, no waiting, also built by test/net.
 *
 * Server side only: every packet answers one that came in, so a reply goes to the sender's MAC and there is no ARP
 * table, no gateway and no name lookup. ARP and ping answers, DHCP client with link-local fallback (169.254.x.x when a
 * PC is plugged in directly), mDNS ("poweranalyzer-xxxx.local" and the services), TCP listeners with fixed slots.
 * TCP: RFC 9293 server subset. In-order receive (a segment out of order is dropped and sent again by the peer), RTT
 * timer, slow start and congestion avoidance, NewReno fast retransmit, zero-window probe, keepalive, blind reset and
 * SYN checks of RFC 5961. A quick() connection resends after its round trip + 5 ms, not 200 ms. No options but MSS, no fragments.
 * All calls from one context (App::task). The driver owns the frames; tx frames are filled in place.
 */
#pragma once

#include <stdint.h>

namespace Net {

struct Driver {
    uint8_t *(*txBuf)();            /* a free frame buffer of kFrameMax bytes, nullptr = none now. Same one until txSend */
    void (*txSend)(uint16_t len);   /* sends the buffer txBuf() gave last */
    uint32_t (*ms)();
    uint32_t (*rnd)();              /* for sequence numbers, DHCP ids */
    bool hwCsum;                    /* the MAC fills the IP, TCP, UDP and ICMP checksums */
};

constexpr uint16_t kFrameMax = 1514u;   /* without CRC */
constexpr uint16_t kMss      = 1460u;

struct Service {   /* one DNS-SD service; names without the trailing ".local" */
    const char *type;   /* "_hislip._tcp" */
    uint16_t    port;
};

struct Id {
    uint8_t            mac[6];
    const char        *host;       /* "poweranalyzer-1a2b" */
    const char        *instance;   /* "PowerAnalyzer 1A2B" */
    const char *const *txt;        /* "key=value" strings for the TXT records */
    uint8_t            txtN;
    const Service     *svc;
    uint8_t            svcN;
};

enum class Addr : uint8_t { None, Dhcp, LinkLocal, Static };

void begin(const Driver &drv, const Id &id);
void link(bool up);
void input(const uint8_t *frame, uint16_t len, uint8_t nif = 0u);   /* one received frame, without CRC. nif 1: from the USB cable */
void task();

/* The USB cable as a second network (board/Usb, CDC-NCM): the unit is NET_USB_IP, the PC gets the next address from us. The same
 * slots serve both: a connection stays on the cable it came in on. */
void usbDriver(const Driver &drv);   /* txBuf, txSend and hwCsum of the USB side; after begin() */
void usb(bool up, uint8_t kind = 2u);
bool usbUp();
uint8_t usbKind();                   /* 0 not connected, 1 USB 2.0 (480 Mbit/s), 2 USB 3.0 */
void usbPcMac(uint8_t *mac);         /* the address the PC's adapter gets */

void     setStatic(uint32_t ip, uint32_t mask);   /* ip 0 = DHCP. Host byte order */
uint32_t ip();        /* host byte order, 0 = none yet */
uint32_t mask();
Addr     addrKind();
uint16_t    hostId();  /* its last four hex digits */
const char *host();   /* the name it announces, without ".local" */

/* ---- TCP. A slot is one connection: fixed buffers, bound to one port. Ring sizes are powers of 2. ---- */
typedef uint8_t Slot;
constexpr uint8_t kSlots = 13u;   /* net/Services.cpp: stream, console, 3 SCPI, 4 HiSLIP, 4 web */

void     bind(Slot s, uint16_t port, uint8_t *rx, uint32_t rxBytes, uint8_t *tx, uint32_t txBytes);
bool     open(Slot s);      /* connected, data can go out */
uint32_t conn(Slot s);      /* +1 for every new connection on the slot */
uint32_t peer(Slot s);      /* host byte order, 0 = nobody */
uint32_t avail(Slot s);     /* received, not read */
uint32_t read(Slot s, uint8_t *d, uint32_t n);
uint32_t peek(Slot s, uint8_t *d, uint32_t n);   /* like read, the bytes stay */
void     skip(Slot s, uint32_t n);               /* drops n bytes peeked before */
bool     peerDone(Slot s);  /* the peer closed its side and everything was read */
uint32_t space(Slot s);     /* room in the send ring */
uint32_t write(Slot s, const void *d, uint32_t n);
void     unwrite(Slot s, uint32_t n);             /* takes back the last n bytes written since task() */
void     rewrite(Slot s, uint32_t back, const void *d, uint32_t n);   /* n bytes again, back bytes before the end; written since task() */
void     quick(Slot s);     /* this connection is a stream: a lost segment goes again within ms. Until it closes */
/* A stream waits for the PC: ms since its oldest byte moved on, and since anything came. Both 0 with nothing on its way */
void     waits(Slot s, uint32_t &ack, uint32_t &any);
/** The send side: ms, ring, bytes not confirmed or not sent, on their way, cwnd, timeouts so far. */
struct SendState { uint32_t ms, ring, queued, out, cwnd, rto; };
void sendState(Slot s, SendState &x);
uint32_t quietTake();      /* the longest such wait for an ACK since the last call, ms */
bool     shut(Slot s);      /* the peer reads nothing: it left us a window of 4 segments or less */
void     close(Slot s);     /* after everything queued went out */
void     abort(Slot s);
/** Another send ring for the slot, not the one in use. What is queued or unacknowledged moves with it. false = it does not fit, or closing. */
bool     setTx(Slot s, uint8_t *tx, uint32_t txBytes);
/** A SYN to this port while all its slots are busy is kept and answered when one is free, oldest first. */
void     holdSyn(uint16_t port);
uint8_t  waiting();         /* SYNs kept that no slot is being freed for */

struct Stats {
    uint32_t rx, tx, rxBad, rto, late, fast, dropOoo, refused, resets;   /* late: of rto, the ACK came after all */
};
const Stats &stats();

}  // namespace Net
