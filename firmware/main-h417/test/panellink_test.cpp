/*
 * panellink_test.cpp - a front panel update with the real board/PanelLink.cpp against a small panel, frame by frame. New panel
 * firmware is on trial: the panel keeps it at the first STATE 1. It must come after 10 s without a restart, not before, and it must come.
 * Real chip header, memory at the registers' addresses. Build: test/host_tests.bat.
 */
#include <initializer_list>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "../src/system/Debug.h"   /* before the chip header */
#include "../src/system/Arduino_h417.h"
#define __asm
#define volatile(...)
#include "shared_mailbox.hpp"
#undef volatile
#include "../src/board/PanelLink.cpp"

extern "C" __declspec(dllimport) void *__stdcall VirtualAlloc(void *, size_t, unsigned long, unsigned long);

SharedMailbox g_mailbox;
static uint32_t g_ms = 1000u;
uint32_t millis() { return g_ms; }
uint32_t micros() { return g_ms * 1000u; }
void pinAlternate(uint8_t, uint8_t, GPIOMode_TypeDef, GPIOSpeed_TypeDef) {}
void RCC_HB1PeriphClockCmd(uint32_t, FunctionalState) {}
void Dma2::setup(uint8_t, uint32_t, volatile void *, bool, bool, uint8_t, uint32_t) {}
void Debug::printf(const char *, ...) {}
void Debug::print(const char *) {}
int  Fmt::format(char *, size_t, const char *, ...) { return 0; }
void Fault::raise(uint8_t, uint16_t, Sev) {}
void Fault::clear(uint8_t) {}
Fault::Sev faultRuntimeSeverity(uint8_t) { return Fault::Warn; }
bool Relay::k1Closed() { return false; }
void ScpiBoard::powerDown() {}
bool Settings::done() { return false; }
bool Store::busy() { return false; }
bool Store::load(Rec &, DoneFn, uint32_t) { return false; }
bool Store::save(Rec &, DoneFn) { return false; }
bool DisplayLink::request(uint8_t, uint8_t, const char *) { return true; }
bool DisplayLink::idle() { return true; }
void PanelUi::key(uint8_t, uint8_t) {}

/* ---- the panel */
static int g_state = -1;   /* the last STATE since it started */
static uint32_t g_goodAt;            /* STATE 1 came: this firmware is kept */
static void say(uint8_t type, std::initializer_list<uint8_t> d)
{
    uint8_t f[40] = {kSof, (uint8_t)(d.size() + 1u), type};
    size_t  n = 3u;
    for (uint8_t b : d) { f[n++] = b; }
    const uint16_t c = crc16(f + 1, (uint32_t)n - 1u);
    f[n++] = (uint8_t)c;
    f[n++] = (uint8_t)(c >> 8);
    DMA_Channel_TypeDef *const ch = Dma2::ch(kRxCh);
    for (size_t i = 0u; i < n; i++) {
        s_rx[(CFG_PANEL_RX_RING - ch->CNTR) & kRingMsk] = f[i];
        ch->CNTR = ch->CNTR == 1u ? CFG_PANEL_RX_RING : ch->CNTR - 1u;
    }
}
static void hello() { g_state = -1; say(PHello, {2u, 0u, 9u, 0u, 9u}); }
static void hear()    /* the frame the main board sent just now */
{
    if (!s_txBusy || (DMA2->INTFR & Dma2::tcif(kTxCh)) != 0u) {
        return;
    }
    DMA2->INTFR = DMA2->INTFR | Dma2::tcif(kTxCh);
    switch (s_tx[2]) {
    case TState:
        g_state = s_tx[3];
        g_goodAt = g_state == 1 && g_goodAt == 0u ? g_ms : g_goodAt;
        break;
    case TPing:   say(PPong, {0u, 0u, 0u, 0u}); break;
    case TUpdate: say(PUpdate, {0u}); say(LReady, {0u}); break;
    case LInfo:   say(LInfo | LAns, {0u, 5u, 1u}); break;
    case LStart:  say(LStart | LAns, {0u}); break;
    case LData: {
        const uint32_t next = get32(s_tx + 3) + s_tx[1] - 5u;
        say(LData | LAns, {0u, (uint8_t)next, (uint8_t)(next >> 8), 0u, 0u});
        break;
    }
    case LEnd:    say(LEnd | LAns, {0u}); break;
    case LBoot:   say(LBoot | LAns, {0u}); break;
    default: break;
    }
}
static void run(uint32_t ms)
{
    while (ms--) {
        g_ms++;
        DMA2->INTFR = DMA2->INTFR & ~DMA2->INTFCR;
        DMA2->INTFCR = 0u;
        PanelLink::task();
        hear();
    }
}
/* until the new firmware has started and said HELLO */
static bool update()
{
    hello();
    run(100u);
    g_goodAt = 0u;
    if (!PanelLink::update()) { return false; }
    g_state = -1;
    for (uint32_t k = 0u; k < 20000u && s_upd != Upd::Hello; k++) { run(1u); }
    g_goodAt = 0u;
    run(300u);
    hello();
    run(50u);
    return s_upd == Upd::Trial;
}

int main()
{
    if (!VirtualAlloc((void *)0x40000000ull, 0x60000u, 0x3000u, 4u) || !VirtualAlloc((void *)0x30000000ull, 0x10000u, 0x3000u, 4u)) {
        puts("no memory at the registers");
        return 1;
    }
    g_mailbox.disp.file_addr  = 0x30000000u;
    g_mailbox.disp.file_bytes = 2048u;
    g_mailbox.disp.file_state = Mbox::kFileReady;
    (void)PanelLink::begin();
    int  bad   = 0;
    auto check = [&](bool ok, const char *what) { bad += !ok; printf("%s  %s\n", ok ? "PASS" : "FAIL", what); };

    check(update() && g_state == 4, "updated, on trial: STATE 4");
    uint32_t t0 = g_ms;
    run(9000u);
    check(g_goodAt == 0u, "9 s: nothing yet");
    run(3000u);
    check(s_upd == Upd::Off && s_updRes == 1u, "10 s: the trial is over");
    printf("      STATE 1 after %u ms\n", g_goodAt ? (unsigned)(g_goodAt - t0) : 0u);
    check(g_goodAt != 0u, "the panel is told, its keys work again");
    hello();
    run(50u);
    check(g_state == 1, "a later restart: STATE 1");

    check(update() && g_state == 4, "updated again, on trial");
    run(2000u);
    hello();   /* watchdog: its second start */
    run(50u);
    check(g_state == 4 && g_goodAt == 0u, "restarted after 2 s: still on trial, not kept");
    run(5000u);
    hello();
    run(9000u);
    check(s_upd == Upd::Trial && g_goodAt == 0u, "restarted 5 s later: 10 s from there");
    say(LReady, {0u});   /* its loader gave up on it */
    run(50u);
    check(s_upd == Upd::Off && s_updRes == 2u && g_goodAt == 0u, "its loader is back: update failed, never kept");

    check(update(), "updated, a panel whose loader does not count");
    for (int k = 0; k < 9; k++) { run(3000u); hello(); run(50u); }
    check(s_upd == Upd::Off && s_updRes == 2u, "restarts every 3 s: update failed, not on trial for ever");
    puts(bad ? "PANELLINK FAIL" : "PANELLINK PASS");
    return bad != 0;
}
