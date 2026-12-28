/*
 * board/Watchdog.cpp - see Watchdog.h.
 */
#include "board/Watchdog.h"

#include <string.h>

#include "board/SourceEnable.h"
#include "system/Arduino_h417.h"
#include "system/Debug.h"

#include "board_config.h"
#include "board_pins.h"
#include "boot_map.h"
#include "pa_cold.h"
#include "pa_irq.h"

extern "C" uint32_t pa_flash_op, pa_flash_word;   /* board/FwBoard.cpp */
extern "C" uint32_t pa_dbg_readback;   /* runctl_v5f.S: CSR 0x7C0, bit 8 = the watchdog stops with the debugger */

namespace {

WatchLogic::Logic s_l;
bool              s_armed;
enum Test : uint8_t { kNone, kKick, kHang, kIrq, kStream };
uint8_t s_test;

/* Kept over a reset, never zeroed. A watchdog reset always comes back to the same image, so the name's address is good. */
struct Keep {
    uint32_t    magic;
    const char *task;   /* the last task that ended */
    uint32_t    pc;     /* where the main loop stood when the tick interrupt gave up on it */
};
__attribute__((section(".dtcmkeep"))) Keep s_keep;
/* The last watchdog restart, kept over the software restarts that may follow it: 12-28 an update stopped and a second restart wiped where */
struct Box {
    uint32_t    magic, n, boots;   /* restarts by the watchdog, and starts since the last one */
    const char *task;
    uint32_t    pc, op, word;      /* board/FwBoard.cpp: the flash step it stood in, 0 none */
    uint32_t    irq, irqN, irqPc;  /* pa_irq.h: the handler it stood in, 0 none */
};
__attribute__((section(".dtcmkeep"))) Box s_box;
}  // namespace
extern "C" {
__attribute__((section(".dtcmkeep"))) uint32_t pa_irq_in;
__attribute__((section(".dtcmkeep"))) uint32_t pa_irq_n;
__attribute__((section(".dtcmkeep"))) uint32_t pa_irq_pc;
}
namespace {
const char *s_lastTask;   /* of the run a watchdog ended */
uint32_t    s_lastPc;

constexpr uint16_t kFeed = 0xAAAAu, kOpen = 0x5555u, kGo = 0xCCCCu;   /* RM 7.3.1 */
static_assert(CFG_WDG_RELOAD <= 4096u && CFG_WDG_IWDG_MIN_MS > CFG_WDG_STALE_MS + 2u, "the interrupt acts first");

/* A test starts once its answer is out. */
PA_COLD void runTest()
{
    if (!Hal::dbgTxIdle()) {
        return;
    }
    const uint8_t t = s_test;
    if (t == kKick) {
        return;   /* stays: passEnd() no longer feeds */
    }
    s_test = kNone;
    if (t == kStream) {
        TIM9->CTLR1 &= (uint16_t)~TIM_CEN;   /* behind Acq's back: no frame, no sample, no error flag */
        return;
    }
    if (t == kIrq) {
        (void)Hal::irqDisable();
    }
    for (;;) {   /* fw-rules: allow(spin) the hang under test, 'wdt loop' and 'wdt irq' */
        __asm volatile("");
    }
}

PA_COLD void cmdWdt(uint8_t argc, char **argv)
{
    static PA_COLD_DATA const char *const kName[] = {"", "kick", "loop", "irq", "stream"};
    if (argc < 2) {
        Watchdog::report();
        return;
    }
    uint8_t t = kStream;
    while (t != kNone && strcmp(argv[1], kName[t]) != 0) {
        t--;
    }
    if (t == kNone) {
        Debug::print("  usage: wdt [kick|loop|irq|stream] [on]\r\n");
        return;
    }
    if (SourceEnable::cosOn() && (argc < 3 || strcmp(argv[2], "on") != 0)) {
        Debug::printf("  refused: output on. 'wdt %s on' to test anyway\r\n", kName[t]);
        return;
    }
    if (!s_armed) {
        Debug::print("  refused: watchdog not started yet\r\n");
        return;
    }
    Debug::print(t == kStream ? "  samples stopped, 'reboot' after the test\r\n" : "  restart follows\r\n");
    s_test = t;
}

}  // namespace

/* Every ms from the tick interrupt (system/Arduino_h417.cpp). pc: where it cut in. */
extern "C" void paTick(uint32_t pc)
{
    if (!s_armed || s_l.tick(SourceEnable::cosOn()) == WatchLogic::None) {
        return;
    }
    s_keep.pc = pc;
    if (SourceEnable::cosOn()) {   /* off: only the PC is kept, the relay is the modules' own */
        digitalWrite(PIN_RELAY_CTRL, LOW);
        digitalWrite(PIN_EN_COS, LOW);
    }
}

namespace Watchdog {

PA_COLD void start(Hal::Reset cause)
{
    if (s_box.magic != CFG_RETAIN_MAGIC || cause == Hal::Reset::PowerOn) {
        s_box = Box{CFG_RETAIN_MAGIC, 0u, 0u, nullptr, 0u, 0u, 0u, 0u, 0u, 0u};
    }
    s_box.boots++;
    if (s_keep.magic == CFG_RETAIN_MAGIC && cause == Hal::Reset::Watchdog) {
        const uint32_t a = (uint32_t)(uintptr_t)s_keep.task;
        s_box = Box{CFG_RETAIN_MAGIC, s_box.n + 1u, 0u, a >= BOOT_V5F_ADDR && a < BOOT_APP_END ? s_keep.task : "?", s_keep.pc, pa_flash_op, pa_flash_word, pa_irq_in, pa_irq_n, pa_irq_pc};
    }
    pa_flash_op = pa_flash_word = pa_irq_in = 0u;
    if (s_keep.magic == CFG_RETAIN_MAGIC && cause == Hal::Reset::Watchdog) {
        const uint32_t a = (uint32_t)(uintptr_t)s_keep.task;
        s_lastTask = a >= BOOT_V5F_ADDR && a < BOOT_APP_END ? s_keep.task : "?";
        s_lastPc   = s_keep.pc;
    }
    s_keep = Keep{CFG_RETAIN_MAGIC, nullptr, 0u};
}

/* RM 7.2.1. The new time counts from the first feed after the registers have taken it, 5 LSI clocks. */
PA_COLD void arm()
{
    if (s_armed) {
        return;
    }
    IWDG->CTLR = kOpen;
    IWDG->PSCR = 0u;   /* LSI / 4 */
    IWDG->RLDR = CFG_WDG_RELOAD - 1u;
    IWDG->CTLR = kFeed;
    IWDG->CTLR = kGo;  /* starts the LSI too, RM 3.3.5.4 */
    s_l.loopMs = 0u;
    s_armed    = true;
}

PA_COLD const char *notReady()
{
    return s_armed && (RCC->RSTSCKR & RCC_LSIRDY) != 0u && IWDG->STATR == 0u && IWDG->PSCR == 0u &&
                   IWDG->RLDR == CFG_WDG_RELOAD - 1u
               ? nullptr
               : "watchdog not running";
}

void passEnd()
{
    if (!s_armed) {
        if (millis() >= CFG_WDG_ARM_MS) {
            arm();
        }
        return;
    }
    if (s_test != kNone) {
        runTest();
    }
    if (s_l.passEnd() && s_test != kKick) {
        IWDG->CTLR = kFeed;
    }
}

void             powerOk() { s_l.powerOk(); }
WatchLogic::What take() { return s_l.take(); }
void             lapDone(const char *task) 
{
    s_keep.task = task;
    pa_irq_n    = 0u;
}

PA_COLD void report()
{
    if (s_box.n != 0u) {
        Debug::printf("  watchdog restarts %lu, %lu starts since: after task '%s', pc %08lX, flash step %08lX word %lu, handler %08lX, %lu times, over %08lX\r\n", (unsigned long)s_box.n,
                      (unsigned long)s_box.boots, s_box.task, (unsigned long)s_box.pc, (unsigned long)s_box.op, (unsigned long)s_box.word, (unsigned long)s_box.irq, (unsigned long)s_box.irqN, (unsigned long)s_box.irqPc);
    }
    const char *no = notReady();
    Debug::printf("  watchdog %s, restart after %u to %u ms, output off after %u ms\r\n", no ? "OFF" : "on",
                  (unsigned)CFG_WDG_IWDG_MIN_MS, (unsigned)CFG_WDG_IWDG_MAX_MS, (unsigned)CFG_WDG_STALE_MS);
    Debug::printf("  longest gap: main loop %u ms, power limit %u ms. Registers %lu %lu %lu, debug %08lX\r\n",
                  (unsigned)s_l.loopPeak, (unsigned)s_l.powerPeak, (unsigned long)IWDG->PSCR, (unsigned long)IWDG->RLDR,
                  (unsigned long)IWDG->STATR, (unsigned long)pa_dbg_readback);
    s_l.loopPeak  = 0u;
    s_l.powerPeak = 0u;
    if (s_lastTask != nullptr) {
        Debug::printf("  last restart: main loop held after task '%s', pc %08lX\r\n", s_lastTask, (unsigned long)s_lastPc);
    }
}

PA_COLD_DATA const Console::Cmd cmds[] = {
    {"wdt", "wdt [kick|loop|irq|stream] [on]: watchdog and its tests", cmdWdt},
};
const uint8_t kCmdCount = (uint8_t)(sizeof(cmds) / sizeof(cmds[0]));

}  // namespace Watchdog
