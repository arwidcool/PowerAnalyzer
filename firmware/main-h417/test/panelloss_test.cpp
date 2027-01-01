// panelloss_test.cpp - the update of the front panel over a line that loses one frame: the real board/PanelLink.cpp against a panel that
// answers as front-panel-v203/src/loader/Loader.cpp does. One frame of every kind is lost or damaged, either way, in turn: the panel ends
// up with the new firmware each time, and the main board must say so. Build: test/host_tests.bat.
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include <vector>

#include "../src/board/PanelLink.cpp"

// ---- the chip
static uint32_t g_ms = 1000u;
uint32_t millis() { return g_ms; }
uint32_t micros() { return g_ms * 1000u; }
USART_TypeDef g_usart2;
DMA_Regs      g_dma2;
SharedMailbox g_mailbox;
static DMA_Channel_TypeDef g_rx = {0u, CFG_PANEL_RX_RING}, g_txCh;
DMA_Channel_TypeDef *Dma2::ch(uint8_t n) { return n == kRxCh ? &g_rx : &g_txCh; }
static uint8_t *g_ring;

// ---- the rest of the firmware
namespace Debug {
static bool show;
void print(const char *s) { if (show) fputs(s, stdout); }
void printf(const char *f, ...) { if (show) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); } }
}  // namespace Debug
static bool g_fault;
namespace Fault {
void raise(uint8_t c, uint16_t, Sev) { g_fault = g_fault || c == FAULT_PANEL_UPD; }
void clear(uint8_t c) { g_fault = g_fault && c != FAULT_PANEL_UPD; }
}  // namespace Fault
Fault::Sev faultRuntimeSeverity(uint8_t) { return Fault::Warn; }
namespace Settings { bool done() { return true; } }
namespace Store {
bool busy() { return false; }
bool load(Rec &r, DoneFn done, uint32_t) { r.res = Blank; done(r); return true; }
bool save(Rec &r, DoneFn done) { r.res = Ok; done(r); return true; }
}  // namespace Store
bool Relay::k1Closed() { return false; }
namespace ScpiBoard { void powerDown() {} }
namespace PanelUi { void key(uint8_t, uint8_t) {} }
/* the address of the file goes through a uint32_t: memory below 4 GB */
extern "C" __declspec(dllimport) void *__stdcall VirtualAlloc(void *, size_t, unsigned long, unsigned long);
constexpr uint32_t kFile = 3000u;
static uint8_t    *g_file;
namespace DisplayLink {
bool request(uint8_t kind, uint8_t arg, const char *)
{
    if (kind == Mbox::kReqFile && arg != 0u) {
        g_mailbox.disp.file_bytes = kFile;
        g_mailbox.disp.file_addr  = (uint32_t)(uintptr_t)g_file;
        g_mailbox.disp.file_state = Mbox::kFileReady;
    }
    return true;
}
bool idle() { return true; }
}  // namespace DisplayLink

// ---- the panel
static int      g_lose = -1, g_n, g_how;   // the g_n-th frame of kind g_lose from now on is lost (g_how 0) or damaged (1)
static std::vector<uint8_t> g_kinds;       // what went over the line
static bool     g_hit, g_loader, g_valid, g_started, g_new;
static uint32_t g_next, g_resetAt, g_link;
static std::vector<uint8_t> g_flash;

static bool line(std::vector<uint8_t> &f)   // false = nothing comes out
{
    g_kinds.push_back(f[2]);
    if (f[2] != g_lose || g_n-- != 0) return true;
    g_hit = true;
    f[f.size() / 2u] ^= 0x10u;
    return g_how == 1;
}
static void answer(uint8_t type, std::vector<uint8_t> p)
{
    std::vector<uint8_t> f = {0xA5u, (uint8_t)(p.size() + 1u), type};
    f.insert(f.end(), p.begin(), p.end());
    const uint16_t c = crc16(&f[1], (uint32_t)p.size() + 2u);
    f.push_back((uint8_t)c); f.push_back((uint8_t)(c >> 8));
    if (!line(f)) return;
    for (uint8_t b : f) {
        s_rx[(CFG_PANEL_RX_RING - g_rx.CNTR) % CFG_PANEL_RX_RING] = b;
        g_rx.CNTR = g_rx.CNTR == 1u ? CFG_PANEL_RX_RING : g_rx.CNTR - 1u;
    }
}
static void said(uint8_t type, uint8_t st) { answer((uint8_t)(type | 0x80u), {st, (uint8_t)g_next, (uint8_t)(g_next >> 8), 0u, 0u, 0u, 0u, 0u, 0u}); }
static uint32_t le(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

void Dma2::go(uint8_t n, const volatile void *mem, uint16_t count)
{
    if (n != kTxCh) return;
    g_dma2.INTFR |= 2u;   // gone at once
    std::vector<uint8_t> f((const uint8_t *)mem, (const uint8_t *)mem + count);
    if (!line(f) || g_ms < g_resetAt) return;
    const uint8_t t = f[2], *p = &f[3];
    const uint16_t c = crc16(&f[1], (uint32_t)f[1] + 1u);
    if (c != (uint16_t)(f[f.size() - 2u] | f[f.size() - 1u] << 8)) return;
    if (!g_loader) {   // the firmware: Link.cpp. Any good frame while its link is down: HELLO
        if (t == THello || g_link == 0u) { g_link = 1u; answer(PHello, {2u, 0u, 3u, 0u, 1u}); }
        if (t == TPing) answer(PPong, {0u, 0u, 0u, 0u});
        if (t == TUpdate) { answer(PUpdate, {}); g_loader = true; g_link = 0u; g_resetAt = g_ms + 50u; g_started = false; }
        return;
    }
    switch (t) {
    case LInfo: { std::vector<uint8_t> a(28u, 0u); a[1] = 5u; a[2] = g_valid ? 1u : 0u; answer(LInfo | LAns, a); break; }
    case LStart: g_started = true; g_valid = g_new = false; g_next = 0u; g_flash.clear(); said(t, StOk); break;
    case LData: {
        const uint32_t off = le(p), k = f[1] - 5u;
        if (off + k == g_next && k != 0u) { said(t, StOk); break; }
        if (off != g_next) { said(t, StSeq); break; }
        g_flash.insert(g_flash.end(), p + 4, p + 4 + k);
        g_next += k;
        said(t, StOk);
        break;
    }
    case LEnd:
        if (!g_started || g_next != kFile) { said(t, (uint8_t)(g_started ? 2u : 6u)); break; }
        g_new = g_valid = g_flash.size() == kFile && memcmp(&g_flash[0], g_file, kFile) == 0;
        g_started = false;
        said(t, (uint8_t)(g_valid ? 0u : 4u));
        break;
    case LBoot:
        if (!g_valid) { said(t, 6u); break; }
        said(t, StOk);
        g_loader = false; g_link = 0u; g_resetAt = g_ms + 50u;
        break;
    default: break;
    }
}

static void run(uint32_t ms) { while (ms--) { g_ms++; PanelLink::task(); } }

static bool update(const char *&why)   // from a panel whose firmware runs
{
    g_loader = g_started = g_new = g_fault = false;
    g_valid = true; g_link = 0u; g_resetAt = 0u;
    g_lose = -1;
    run(3000u);
    g_kinds.clear();
    return PanelLink::up() && PanelLink::update() && (why = nullptr, true);
}

int main()
{
    int bad = 0;
    g_file = (uint8_t *)VirtualAlloc((void *)(uintptr_t)0x20000000u, 65536u, 0x3000ul, 4ul);
    for (uint32_t i = 0; i < kFile; i++) g_file[i] = (uint8_t)(i * 7u + (i >> 5));
    g_dma2.INTFR = 2u;
    PanelLink::begin();
    const char *why = nullptr;
    uint8_t     pct;
    if (!update(why)) { printf("FAIL  no link\n"); return 1; }
    run(40000u);
    const bool ok = PanelLink::updateState(why, pct) == FwUpdate::kPanelDone && g_new && !g_fault;
    printf("%s  nothing lost\n", ok ? "PASS" : "FAIL");
    bad += !ok;
    std::vector<uint8_t> kinds = g_kinds;
    for (g_how = 0; g_how < 2; g_how++) {
        for (uint32_t k = 0; k < kinds.size(); k++) {
            const uint8_t t = kinds[k], low = t & 0x7Fu;
            int nth = 0;
            for (uint32_t m = 0; m < k; m++) nth += kinds[m] == t;
            if ((low < 0x40u && low != TUpdate) || nth > 2) continue;
            if (!update(why)) { printf("FAIL  no link\n"); return 1; }
            g_hit = false; g_n = nth; g_lose = t;
            run(60000u);
            const uint8_t st = PanelLink::updateState(why, pct);
            const bool    good = g_hit && g_new && st == FwUpdate::kPanelDone && !g_fault;
            if (!good) printf("FAIL  frame %02x number %d %s: the panel has the %s firmware, the main board says %s\n", (unsigned)t, nth + 1, g_how ? "damaged" : "lost",
                              g_new ? "new" : "old", st == FwUpdate::kPanelDone ? "done" : st == FwUpdate::kPanelFailed ? "failed" : "something else");
            bad += !good;
        }
    }
    printf(bad ? "PANEL LOSS TEST FAIL: %d\n" : "PANEL LOSS TEST PASS\n", bad);
    return bad ? 1 : 0;
}
