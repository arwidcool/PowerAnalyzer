/*
 * test/usb/usbhs_test.cpp - board/Usb.cpp on USB 2.0 against a PC in software: Windows' enumeration, a slow PC, resets, a plug that
 * bounces, a SuperSpeed port, and the network adapter with transfers that end at the same moment. The registers are plain memory at
 * their own addresses; Host below does what the USB block and the PC do. RM chapter 25: DONE holds an endpoint until it is cleared.
 */
#include <sys/mman.h>
#include <deque>
#include <vector>
#include <random>
#include <string>
#include <stdarg.h>
static uint32_t g_ms, g_us; static bool g_det;
static int g_fail; static int g_hsIrq;
template <class... A> static void nv(A...) {}
#include "Usb_pc.cpp"

uint32_t millis() { return g_ms; } uint32_t micros() { return g_ms * 1000u + g_us; } int digitalRead(uint8_t) { return g_det; }
uint32_t Hal::millis() { return g_ms; } uint32_t Hal::micros() { return g_ms * 1000u; }
void Hal::uid(uint32_t o[3]) { o[0] = 0x11223344u; o[1] = 0x55667788u; o[2] = 0x99AABBCCu; }
void Hal::dbgTee(uint8_t, void (*)(const char *, size_t)) {}
extern "C" void RCC_HB2PeriphClockCmd(uint32_t, FunctionalState) {} extern "C" void RCC_HBPeriphClockCmd(uint32_t, FunctionalState) {}
extern "C" void RCC_PIPECmd(FunctionalState) {} extern "C" void RCC_UTMIcmd(FunctionalState) {} extern "C" void RCC_USBSSPLLReferConfig(uint32_t) {}
extern "C" uint32_t DBGMCU_GetCHIPID(void) { return 0x30u; }
static std::string g_line;
void Console::exec(char *l) { g_line = l; }
static uint16_t g_codes[CFG_ACQ_RING]; static uint8_t g_flags[CFG_ACQ_RING];
void Acq::view(View &v) { v = View{}; } const uint16_t *Acq::codeRing() { return g_codes; } const uint8_t *Acq::flagRing() { return g_flags; }
StreamCorr::Got CapModel::streamCorr(uint32_t, uint32_t, uint32_t, int32_t &, int32_t &, uint8_t &, StreamCorr::Ends &, int32_t &) { return StreamCorr::Got::No; }
uint8_t Logic::stream(uint32_t, uint32_t, const uint32_t *&) { return 0u; }
void Debug::print(const char *s) { printf("%s", s); }
void Debug::printf(const char *f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); }
void Fault::raise(uint8_t code, uint16_t arg , Sev sev ) { }
Fault::Sev faultRuntimeSeverity(uint8_t) { return Fault::Error; }
static Net::Driver g_drv; static bool g_net; static int g_kind; static std::vector<std::vector<uint8_t>> g_in;
void Net::usbDriver(const Driver &d) { g_drv = d; } void Net::usb(bool on, uint8_t k) { g_net = on; g_kind = k; }
void Net::usbPcMac(uint8_t *m) { memset(m, 2, 6); } void Net::input(const uint8_t *f, uint16_t n, uint8_t) { g_in.emplace_back(f, f + n); }

static bool g_rest; bool Acq::rest(bool on) { g_rest = on; return true; } bool Relay::k1Closed() { return false; }
static bool g_again; static int g_agains;
static bool g_slot; bool Spi2::inSlot() { return g_slot; }
#define CHECK(c, ...) do { if (!(c)) { g_fail++; printf("  FAIL %d ms, line %d: ", g_ms, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define OK(...) do { printf(g_fail == f0 ? "PASS " : "FAIL "); printf(__VA_ARGS__); printf("\n"); fflush(stdout); f0 = g_fail; } while (0)

struct Host {
    std::mt19937 rng{7};
    int  tog[2][5] = {};              /* what the PC sends and expects next */
    int  hw[2][5] = {};               /* the block's own toggle in automatic mode */
    int  drops = 0;                   /* times the unit left the bus */
    bool was = false;
    volatile uint8_t &rx(int e) { return *((volatile uint8_t *)&USBHSD->UEP0_RX_CTRL + 4 * e); }
    volatile uint8_t &tx(int e) { return *((volatile uint8_t *)&USBHSD->UEP0_TX_CTRL + 4 * e); }
    volatile uint16_t &txl(int e) { return *(volatile uint16_t *)((volatile uint8_t *)&USBHSD->UEP0_TX_LEN + 4 * e); }
    bool on() { return s_hs && (USBHSD->CONTROL & USBHS_UD_DEV_EN) && g_det; }
    void look() { const bool n = on(); drops += was && !n && g_det; was = n; }
    void isr()
    {
        for (int i = 0; i < 20; i++) {
            bool d = false;
            for (int e = 0; e <= 4; e++) { d = d || (tx(e) & 0x80) || (e != 1 && e != 3 && (rx(e) & 0x80)); }
            if (!d && !(USBHSD->INT_FG & 1u)) { USBHSD->INT_FG = 0u; return; }
            USBHSD->INT_FG = (USBHSD->INT_FG & 1u) | (d ? 0x10u : 0u);
            const uint8_t was0 = USBHSD->INT_FG;
            hsIsr();
            if (was0 & 1u) { USBHSD->INT_FG = 0u; }
            if (g_again && !(was0 & 1u) && rng() % 25 == 0) { bool any = false; for (int e = 0; e <= 4; e++) any = any || (tx(e) & 0x80) || (e != 1 && e != 3 && (rx(e) & 0x80));
                if (!any) { USBHSD->INT_FG = 0x10u; hsIsr(); g_agains++; } }   /* the flag clears late on V5F: the interrupt comes once more, nothing is done */
        }
        CHECK(false, "the interrupt never ends");
    }
    void run(uint32_t ms) { for (uint32_t i = 0; i < ms; i++) { g_ms++; Usb::task(); look(); Usb::task(); look(); } }
    void bus(bool pc, bool active)    /* no PC or no traffic: the bus sleeps */
    { USBHSD->MIS_ST = (pc ? USBHS_UDMS_HS_MOD : 0u) | (active ? 0u : USBHS_UDMS_SUSPEND); }
    void reset() { memset(tog, 0, sizeof tog); memset(hw, 0, sizeof hw); USBHSD->INT_FG = 1u; isr(); run(10); }
    void mark(bool in, int e, bool keep = false) { (in ? tx(e) : rx(e)) |= 0x80; USBHSD->INT_ST = (in ? 0x10 : 0) | e; if (!keep) isr(); }
    /* control transfer; -1 = stall, -2 = no answer */
    int ctl(uint8_t t, uint8_t r, uint16_t v, uint16_t i, uint16_t len, uint8_t *d = nullptr, bool back2back = false)
    {
        const uint8_t s[8] = {t, r, (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)i, (uint8_t)(i >> 8), (uint8_t)len, (uint8_t)(len >> 8)};
        memcpy((void *)(uintptr_t)(uint32_t)USBHSD->UEP0_DMA, s, 8);
        rx(0) = (uint8_t)((rx(0) & 3u) | 0x88u); USBHSD->UEP0_RX_LEN = 8; USBHSD->INT_ST = 0; isr();
        auto wait = [&](bool in) { for (int k = 0; k < 500; k++) { const uint8_t c = (in ? tx(0) : rx(0)) & 0x83u; if (c == 2u) return 1; if (c == 1u) return -1; run(1); if (!on()) return -2; } return -2; };
        int got = 0;
        if (t & 0x80u) {
            for (int dt = 1;; dt ^= 1) {
                const int w = wait(true); if (w < 0) return w;
                const int n = txl(0); CHECK(((tx(0) >> 2) & 1) == dt, "request %02x %02x: data toggle", t, r); CHECK(n <= 64, "a packet of %d", n);
                memcpy(d + got, (void *)(uintptr_t)(uint32_t)USBHSD->UEP0_DMA, n); got += n; mark(true, 0);
                if (n < 64 || got == len) break;
            }
            const int w = wait(false); if (w < 0) return w; USBHSD->UEP0_RX_LEN = 0; rx(0) &= (uint8_t)~8u;
            mark(false, 0);
        } else {
            if (len) { const int w = wait(false); if (w < 0) return w; memcpy((void *)(uintptr_t)(uint32_t)USBHSD->UEP0_DMA, d, len); USBHSD->UEP0_RX_LEN = len; rx(0) &= (uint8_t)~8u; mark(false, 0); }
            const int w = wait(true); if (w < 0) return w; CHECK(txl(0) == 0, "status with %d bytes", txl(0));
            mark(true, 0);
        }
        return got;
    }
    bool enumerate(uint32_t gap)      /* Windows' order, gap ms between the steps */
    {
        uint8_t b[600]; int n; const int f = g_fail;
        reset(); run(gap); n = ctl(0x80, 6, 0x100, 0, 64, b); if (n != 18) { CHECK(false, "device descriptor: %d", n); return false; }
        CHECK(b[2] == 0x10 && b[3] == 2 && b[7] == 64, "USB %x.%x, EP0 %d", b[3], b[2], b[7]);
        reset(); run(gap); CHECK(ctl(0, 5, 5, 0, 0) == 0, "address"); run(2); CHECK(USBHSD->DEV_AD == 5, "address %d", USBHSD->DEV_AD); run(gap);
        CHECK(ctl(0x80, 6, 0x100, 0, 18, b) == 18, "device"); n = ctl(0x80, 6, 0x200, 0, 255, b); int t = b[2] | b[3] << 8; CHECK(n == t && n > 60, "configuration %d of %d", n, t);
        int eps = 0; for (int at = 0; at < n; at += b[at]) { CHECK(b[at] >= 2 && b[at + 1] != 0x30, "descriptor at %d", at); if (b[at + 1] == 5) { eps++; const int m = b[at + 4] | b[at + 5] << 8; CHECK(m == ((b[at + 3] & 3) == 2 ? 512 : 16), "endpoint %02x: %d B", b[at + 2], m); } if (!b[at]) break; }
        CHECK(eps == 6, "%d endpoints", eps); run(gap);
        CHECK(ctl(0x80, 6, 0xF00, 0, 5, b) == 5 && ctl(0x80, 6, 0xF00, 0, b[2], b) == 50, "BOS"); CHECK(ctl(0xC0, CFG_USB_MS_VENDOR, 0, 7, 206, b) == 206, "MS OS 2.0");
        CHECK(ctl(0x80, 6, 0x300, 0, 255, b) == 4, "languages"); for (int i = 1; i < 6; i++) { n = ctl(0x80, 6, (uint16_t)(0x300 + i), 0x409, 255, b); CHECK(n > 2 && n == b[0], "string %d: %d of %d", i, n, b[0]); }
        CHECK(ctl(0x80, 6, 0x600, 0, 10, b) == 10, "qualifier"); CHECK(ctl(0x80, 6, 0x9900, 0, 10, b) == -1, "unknown descriptor not refused"); run(gap);
        CHECK(ctl(0, 9, 1, 0, 0) == 0 && s_cfg, "configuration set"); CHECK(ctl(0xA1, 0x80, 0, 1, 28, b) == 28, "NTB parameters"); uint8_t four[4] = {0, 8, 0, 0}; CHECK(ctl(0x21, 0x86, 0, 1, 4, four) == 0, "NTB size");
        CHECK(ctl(1, 11, 0, 2, 0) == 0, "closed"); CHECK(ctl(1, 11, 1, 2, 0) == 0 && g_net && g_kind == 1, "adapter open: %d kind %d", g_net, g_kind); CHECK(ctl(0x21, 0x43, 0x1F, 1, 0) == 0, "packet filter");
        std::vector<uint8_t> a, c; run(3); a = in(3); run(3); c = in(3); CHECK(a.size() == 16 && a[1] == 0x2A && *(uint32_t *)&a[8] == 480000000u, "speed note %zu", a.size()); CHECK(c.size() == 8 && c[1] == 0 && c[2] == 1, "connected note %zu", c.size());
        return g_fail == f;
    }
    /* one bulk packet from the unit; keep: its interrupt waits */
    bool can(int e) { return (tx(e) & 0x83u) == 2u; }
    std::vector<uint8_t> in(int e, bool keep = false)
    {
        if (!can(e)) return {};
        const int n = txl(e); uint32_t dma = (&USBHSD->UEP1_TX_DMA)[e - 1]; std::vector<uint8_t> r((uint8_t *)(uintptr_t)dma, (uint8_t *)(uintptr_t)dma + n); mark(true, e, keep); return r;
    }
    bool canOut(int e) { return (rx(e) & 0x83u) == 2u; }
    void out(int e, const uint8_t *d, int n, bool keep = false)
    { memcpy((void *)(uintptr_t)(uint32_t)(&USBHSD->UEP1_RX_DMA)[e - 1], d, n); *(volatile uint16_t *)((volatile uint8_t *)&USBHSD->UEP1_RX_LEN + 4 * (e - 1)) = n; rx(e) |= 0x10; mark(false, e, keep); }
};

static std::vector<uint8_t> ntb(const std::vector<std::vector<uint8_t>> &fr)   /* as Windows packs it: several frames, the table last */
{
    std::vector<uint8_t> b(12); std::vector<std::pair<int, int>> at;
    for (auto &f : fr) { while (b.size() % 4) b.push_back(0); at.push_back({(int)b.size(), (int)f.size()}); b.insert(b.end(), f.begin(), f.end()); }
    while (b.size() % 4) b.push_back(0); const int t = b.size(); b.resize(t + 8 + 4 * (at.size() + 1)); memcpy(&b[0], "NCMH", 4); put16(&b[4], 12); put16(&b[8], b.size()); put16(&b[10], t);
    memcpy(&b[t], "NCM0", 4); put16(&b[t + 4], 8 + 4 * (at.size() + 1)); for (size_t i = 0; i < at.size(); i++) { put16(&b[t + 8 + 4 * i], at[i].first); put16(&b[t + 10 + 4 * i], at[i].second); } return b;
}

int main()
{
    for (uint32_t a : {0x40000000u, 0x50000000u, 0xE0000000u}) { if (mmap((void *)(uintptr_t)a, 0x200000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) == MAP_FAILED) { perror("mmap"); return 2; } }
    int f0 = 0; Host h; char det[80];
    RCC->CTLR |= RCC_USBSS_PLLRDY | RCC_USBHS_PLLRDY; RCC->HBPCENR |= RCC_HBPeriph_USBSS; Usb::begin(); CHECK(Usb::verify(det, sizeof det) == Ladder::OK, "%s", det);
    g_det = false; h.bus(false, false); h.run(3000); CHECK(!s_hs, "USB 2.0 without a cable"); OK("no cable: off");
    for (int i = 0; i < 12; i++) { g_det = i & 1; h.run(3 + 7 * i); } g_det = true; h.run(25); CHECK(((AFIO->PCFR1 >> 24) & 7u) == 4u, "the programmer's port still pulls the PC's wires up"); for (int i = 0; i < (int)CFG_USB_SS_WAIT_MS - 125; i++) { h.run(1); CHECK(((AFIO->PCFR1 >> 24) & 7u) == 4u, "programmer's port back on the wires"); } CHECK(!s_hs, "too early"); h.run(200); CHECK(h.on(), "not on in time"); CHECK(((AFIO->PCFR1 >> 24) & 7u) == 4u, "debug port"); OK("cable in with a bouncing plug: USB 2.0 after the wait");
    h.run(12); CHECK(!(RCC->CTLR & RCC_USBSS_PLLON) && s_ssOff == 2u, "SuperSpeed still runs beside USB 2.0"); OK("SuperSpeed off while USB 2.0 runs"); h.bus(true, true); CHECK(h.enumerate(0), "enumeration"); OK("Windows' requests, one after the other");
    h.drops = 0; for (uint32_t gap : {50u, 900u, 5000u, 12000u}) { CHECK(h.enumerate(gap), "with %u ms", gap); } CHECK(h.drops == 0, "left the bus %d times", h.drops); OK("a slow PC, up to 12 s between two requests, resets in between: stays on the bus");
    for (int i = 0; i < 300; i++) { h.reset(); uint8_t b[64]; CHECK(h.ctl(0x80, 6, 0x100, 0, 64, b) == 18, "round %d", i); if (i % 3 == 0) h.run(h.rng() % 40); } CHECK(h.drops == 0, "left"); OK("300 resets with one request each");
    CHECK(h.enumerate(0), "again"); g_again = true;
    {   /* network both ways; ends of transfers held back and handed over together, in any mix */
        std::deque<std::vector<uint8_t>> toUnit, toPc; std::vector<uint8_t> blk, back; size_t at = 0; bool open = false; int sent = 0, recv = 0, both = 0, blocks = 0; g_in.clear(); const int N = 40000;
        std::deque<std::vector<std::vector<uint8_t>>> q; int made = 0, quiet = 0; uint32_t steps = 0;
        int wr = 0, writes = 0, waited = 0, most = 0, w1 = 0; g_slot = false;   /* DAC writes in between: 0 none, 1 waits, 2 to 5 runs */
        while ((sent < N || recv < N) && steps++ < 4000000u) {
            const uint32_t c = h.rng();
            if (!open && made < N) { std::vector<std::vector<uint8_t>> v; int room = 1900; for (int k = 1 + c % 5; k-- && made < N;) { int n = (c >> 8) % 7 == 0 ? 1514 : 60 + h.rng() % 500; if (n + 20 > room) break; room -= n + 20; std::vector<uint8_t> f(n); for (auto &x : f) x = h.rng(); v.push_back(f); toUnit.push_back(f); made++; }
                if (!v.empty()) { blk = ntb(v); if (c % 11 == 0) blk.resize(2048); at = 0; open = true; blocks++; } }
            if (wr == 0 && (c >> 13) % 9 == 0) { g_slot = true; wr = 1; w1 = 0; }
            if (wr == 1) { if (Usb::writeMayStart()) { wr = 2; writes++; } else { w1++; waited++; most = std::max(most, w1); } }
            else if (wr >= 2 && ++wr > 5) { wr = 0; g_slot = false; Usb::writeOver(); }
            const bool o = open && h.canOut(4) && (c >> 20) % 4, i = h.can(4) && (c >> 24) % 4;
            CHECK(!(wr >= 2 && h.can(4)), "a packet is out in a DAC write");
            if (o) { const int n = std::min<size_t>(512, blk.size() - at); h.out(4, &blk[at], n, true); at += n; if (at == blk.size() && (n < 512 || blk.size() == 2048)) open = false; else if (at == blk.size()) { h.isr(); h.out(4, &blk[0], 0, true); open = false; } }
            if (i) { auto p = h.in(4, true); back.insert(back.end(), p.begin(), p.end()); if (p.size() < 512) { CHECK(back.size() >= 28 && !memcmp(&back[0], "NCMH", 4) && le16(&back[8]) == back.size(), "block to the PC, %zu B", back.size()); std::vector<uint8_t> f(back.begin() + le16(&back[20]), back.begin() + le16(&back[20]) + le16(&back[22])); CHECK(!toPc.empty() && f == toPc.front(), "frame %d to the PC", recv); if (!toPc.empty()) toPc.pop_front(); recv++; back.clear(); } }
            both += o && i; if (o || i) h.isr();
            if (c % 3) { g_us++; Usb::task(); }
            while (!g_in.empty()) { CHECK(!toUnit.empty() && g_in.front() == toUnit.front(), "frame %d to the unit", sent); if (!toUnit.empty()) toUnit.pop_front(); sent++; g_in.erase(g_in.begin()); }
            if (recv + (int)toPc.size() < N) { if (uint8_t *b = g_drv.txBuf()) { const int n = (c >> 4) % 5 == 0 ? 1514 : 60 + (c >> 6) % 1400; std::vector<uint8_t> f(n); for (auto &x : f) x = h.rng(); memcpy(b, f.data(), n); toPc.push_back(f); g_drv.txSend(n); } }
            if (g_fail > 20) break;
        }
        CHECK(sent == N && recv == N && s_ncmBad == 0, "to the unit %d, to the PC %d, bad %u", sent, recv, s_ncmBad); printf("  %d blocks, %d times both ends at once\n", blocks, both); g_again = false; printf("  %d interrupts too many\n", g_agains); g_slot = false; Usb::writeOver(); printf("  %d DAC writes, waited %d steps in all, %d at most\n", writes, waited, most); CHECK(writes > 10000, "writes"); OK("network: %d frames each way, all right, DAC writes in between", N);
        const bool hs = s_hs; s_hs = false; s_out = 0; s_sqN[3] = 0; auto &e = ssTx(4); static uint8_t b1[2048], b2[64]; memset((void *)&e, 0, sizeof e);
        g_slot = true; ssSend(4u, b1, 2u, 100u); ssSend(4u, b2, 1u, 50u); CHECK(e.UEP_TX_CHAIN_EXP_NUMP == 0 && s_sqN[3] == 2 && Usb::writeMayStart(), "3.0: a chain went in a write");
        g_slot = false; Usb::writeOver(); CHECK(e.UEP_TX_CHAIN_EXP_NUMP == 1 && e.UEP_TX_CHAIN_LEN == 50 && e.UEP_TX_DMA == (uint32_t)(uintptr_t)b2 && s_sqN[3] == 0, "3.0: what waited did not go");
        e.UEP_TX_ST = USBSS_EP_TX_CHAIN_EN_MASK; CHECK(!Usb::writeMayStart(), "3.0: a write beside a chain"); e.UEP_TX_ST = 0; CHECK(Usb::writeMayStart() && s_out == 0, "3.0: taken");
        e.UEP_TX_ST = USBSS_EP_TX_CHAIN_EN_MASK; ssSend(4u, b2, 1u, 50u); CHECK(!Usb::writeMayStart(), "3.0"); g_us += 100; CHECK(Usb::writeMayStart(), "3.0: held up by a PC that does not read"); memset((void *)&e, 0, sizeof e);
        s_hs = hs; s_out = 0; OK("USB 3.0: chains wait for a DAC write, a write for a chain");
    }
    { const char *l = "usb\n"; CHECK(h.canOut(2), "console closed"); h.out(2, (const uint8_t *)l, 4); h.run(3); CHECK(g_line == "usb", "console got '%s'", g_line.c_str()); tee("hello", 5); h.run(2); auto r = h.in(2); if (r.size() == 5 && !memcmp(r.data(), "hello", 5)) {} else { std::string all(r.begin(), r.end()); CHECK(all.find("hello") != std::string::npos, "console answer %zu B", r.size()); } OK("console line and answer"); }
    h.drops = 0; h.bus(true, false); h.run(300000); CHECK(h.on() && s_cfg && h.drops == 0, "PC asleep: left %d times", h.drops); h.bus(true, true); CHECK(h.enumerate(20), "awake"); OK("PC asleep for 5 minutes, then a reset: still there");
    g_det = false; h.run(30); g_det = true; h.run(5); CHECK(s_hs, "a 30 ms gap took it off"); g_det = false; h.run(70); CHECK(!s_hs && !g_net && ((AFIO->PCFR1 >> 24) & 7u) == 0u, "cable out: hs %d net %d", s_hs, g_net); CHECK((RCC->CTLR & RCC_USBSS_PLLON) && s_ssOff == 0u && s_st == St::Up, "SuperSpeed not back"); OK("cable out: off, programmer's wires back; a 30 ms gap is no unplugging");
    g_det = true; h.bus(false, false); h.drops = 0; h.run(CFG_USB_SS_WAIT_MS + 100); CHECK(h.on(), "on"); h.run(600000); CHECK(h.drops == 0 && h.on() && ((AFIO->PCFR1 >> 24) & 7u) == 4u, "left %d times", h.drops); OK("a PC that gave up, or a charger, for 10 minutes: never comes and goes"); s_ssSeen = true; h.run(120000); CHECK(h.drops >= 1 && h.drops <= 6 && ((AFIO->PCFR1 >> 24) & 7u) == 4u, "%d times", h.drops); printf("  2 minutes on a sleeping SuperSpeed port: %d tries\n", h.drops); OK("sleeping SuperSpeed port: rare tries, the wires stay quiet");
    g_det = false; h.run(100); g_det = true; s_ssSeen = true; h.run(5500); CHECK(!s_hs, "did not wait for the SuperSpeed port"); s_link = 0; h.run(60000); CHECK(!s_hs, "USB 2.0 though SuperSpeed runs"); OK("SuperSpeed port: gets 6 s, and keeps the cable");
    g_det = false; s_link = 5; h.run(200); s_test = 1; h.bus(true, true); g_det = true; h.run(CFG_USB_SS_WAIT_MS + 100); CHECK(s_test == 3 && s_way == WayOld, "test %d way %d", s_test, s_way);
    { bool quiet = false; int seen = -1; for (int i = 0; i < 200000 && s_test; i++) { h.run(1); USBHSD->FRAME_NO = (uint16_t)(g_ms & 0x7FF); if (s_test == 3 && s_testI != seen) { seen = s_testI; quiet = quiet || g_rest; if (s_way != WayFull && !(s_way == WayOld && seen < 2)) CHECK(h.enumerate(0), "round %d", seen); } } 
      CHECK(s_test == 0 && s_testI == 24 && quiet && !g_rest, "test %d round %d, sampling rested %d, rests now %d", s_test, s_testI, quiet, g_rest);
      CHECK(s_try[0].ok == 4 && s_try[1].ok == 6 && s_try[2].ok == 6 && s_try[3].ok == 0 && s_try[3].n == 6, "%d %d %d %d", s_try[0].ok, s_try[1].ok, s_try[2].ok, s_try[3].ok); CHECK(s_way == WayEvt && h.on(), "stays with %d", s_way);
      CHECK(h.enumerate(0), "after the test"); cmdUsb(0, nullptr); OK("usb test: 24 rounds by itself, counts right, the best way stays, sampling back"); }
    printf(g_fail ? "FAILED %d\n" : "ALL PASS\n", g_fail); return g_fail != 0;
}
