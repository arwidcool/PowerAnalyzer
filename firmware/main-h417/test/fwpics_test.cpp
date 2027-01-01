/*
 * fwpics_test.cpp - 'fw pic' and 'fw pics clear' on the real board/FwBoard.cpp, memory at the flash and its registers. Both write
 * the flash: neither does while the output is on, while something is saved or over a stored update.
 */
#include <initializer_list>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#define __asm
#define volatile(...)
#include "../src/system/Debug.h"
#undef __asm
#undef volatile
#include "../src/system/Arduino_h417.h"
#include <stdlib.h>
static struct { volatile uint32_t CTLR, ISR; volatile uint64_t CNT, CMP; } g_tick;
#define SysTick0 (&g_tick)
#define __builtin_bswap32 _byteswap_ulong
#define __asm
#define volatile(...)
#include "../src/board/FwBoard.cpp"

extern "C" __declspec(dllimport) void *__stdcall VirtualAlloc(void *, size_t, unsigned long, unsigned long);

static bool        g_k1, g_busy;
static const char *g_said;   /* why it was refused */
SharedMailbox      g_mailbox;
uint32_t millis() { return 0u; }
uint32_t micros() { static uint32_t t; return t += 10u; }
void Debug::print(const char *) {}
void Debug::printf(const char *f, ...)
{
    va_list a;
    va_start(a, f);
    g_said = strstr(f, "refused") != nullptr ? va_arg(a, const char *) : g_said;
    va_end(a);
}
bool            Relay::k1Closed() { return g_k1; }
bool            Store::busy() { return g_busy; }
Ladder::Verdict Ladder::verdict() { return Verdict(); }
bool            Acq::rest(bool) { return true; }
void            CurCal::stop() {}
bool            CurCal::busy() { return false; }
namespace PanelLink {
bool    update() { return false; }
bool    updating() { return false; }
uint8_t updateState(const char *&, uint8_t &) { return 0u; }
void    version(char *) {}
bool    saving() { return false; }
void    swapSoon(bool) {}
bool    told() { return true; }
}
bool Protect::vinMv(uint32_t &, uint32_t) { return true; }
bool SourceEnable::cosOn() { return false; }
bool SourceMode::active() { return false; }
bool ZeroSweep::running() { return false; }
void ZeroSweep::yield() {}
namespace FwUpdate {
void        begin(const Port &) {}
const char *check() { return nullptr; }
const char *start(uint8_t) { return nullptr; }
const char *back() { return nullptr; }
Now         now() { return Now(); }
}
ScpiDev::Out ScpiDev::out() { return Out::Off; }
bool         ScpiDev::recording() { return false; }
bool         WebUpdate::staging() { return false; }
void         PanelUi::flush() {}
bool         PanelUi::saving() { return false; }
bool         PanelUi::sweeping() { return false; }
uint64_t     Fault::live() { return 0u; }
uint32_t     Hal::irqDisable() { return 0u; }
void         Hal::irqRestore(uint32_t) {}
void         Hal::reboot() {}

/* true: the flash was touched */
static bool line(const char *a, const char *b, const char *c = nullptr, const char *d = nullptr)
{
    char  w[5][260] = {"fw"};
    char *v[5];
    int   n = 1;
    for (const char *s : {a, b, c, d}) {
        if (s != nullptr) {
            strcpy(w[n++], s);
        }
    }
    for (int i = 0; i < 5; i++) {
        v[i] = w[i];
    }
    pa_flash_op = 0u;
    g_said      = nullptr;
    FwBoard::cmds[0].fn((uint8_t)n, v);
    return pa_flash_op != 0u;
}

int main()
{
    if (!VirtualAlloc((void *)0x40000000ull, 0x60000u, 0x3000u, 4u) || !VirtualAlloc((void *)(uintptr_t)kFlash, 0xF0000u, 0x3000u, 4u)) {
        puts("no memory at the flash");
        return 1;
    }
    *(volatile uint32_t *)FLASH_CFGR0_BASE = 1u << 28;   /* DBMODE */
    uint32_t *const state = (uint32_t *)(uintptr_t)(kFlash + BOOT_STATE_ADDR);
    char            hex[257];
    memset(hex, '5', 256);
    hex[256] = '\0';
    int bad = 0;
    for (int c = 0; c < 4; c++) {
        static const char *const kCase[] = {"nothing in the way", "output on", "saving", "an update is stored"};
        g_k1     = c == 1;
        g_busy   = c == 2;
        state[0] = c == 3 ? FwState::kMagic : 0u;
        const bool  clear = line("pics", "clear");
        const char *why   = g_said;
        state[0]          = c == 3 ? FwState::kMagic : 0u;
        (void)line("pic", "0", "0", hex);
        const bool page = line("pic", "0", "1", hex);
        const bool ok   = clear == (c == 0) && page == (c == 0) && (c == 0 || (why != nullptr && g_said != nullptr && strcmp(why, g_said) == 0));
        bad += !ok;
        printf("%s  %s: clear %s, page %s (%s)\n", ok ? "PASS" : "FAIL", kCase[c], clear ? "erases" : "refused", page ? "writes" : "refused", g_said ? g_said : "-");
    }
    puts(bad ? "FWPICS FAIL" : "FWPICS PASS");
    return bad != 0;
}
