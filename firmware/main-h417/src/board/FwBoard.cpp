#include "board/FwBoard.h"

#include <stdlib.h>
#include <string.h>

#include "board/Acq.h"
#include "board/CurCal.h"
#include "board/PanelLink.h"
#include "board/Protect.h"
#include "board/SourceEnable.h"
#include "board/SourceMode.h"
#include "board/Store.h"
#include "board/ZeroAll.h"
#include "board/ZeroSweep.h"
#include "net/FwUpdate.h"
#include "net/Scpi.h"
#include "net/WebUpdate.h"
#include "shared_mailbox.hpp"
#include "v5f/PanelUi.h"
#include "system/Arduino_h417.h"
#include "system/Debug.h"
#include "system/Fault.h"
#include "system/Hal.h"
#include "system/Ladder.h"

#include "board_config.h"
#include "board_faults.h"
#include "board_info.h"
#include "boot_map.h"
#include "fw_state.h"
#include "pa_cold.h"

namespace {

constexpr uint32_t kFlash = 0x08000000u;
constexpr uint32_t kBsy = 1u, kWrBsy = 1u << 1, kWrErr = 1u << 4, kEop = 1u << 5;
constexpr uint32_t kPer = 1u << 1, kStrt = 1u << 6, kFtpg = 1u << 16, kPgStrt = 1u << 21;
static_assert(CFG_WDG_STALE_MS >= 3u * 10u && CFG_WDG_IWDG_MIN_MS > 30u, "one flash operation fits between two passes");

/* V5F lets a register read go ahead of a write that is still on its way: STATR then says ready before the flash has seen the word,
 * and the next one overruns it (seen on the unit 12-26: "Flash error" in the first sectors). WCH's driver fences here too, on V5F only. */
inline void out() { __asm volatile("fence" : : : "memory"); }

uint32_t s_badAt, s_badSt, s_badIs, s_badWant;   /* the last page or sector that was not taken, for 'fw' */

/* In ITCM, interrupts on. 20 us between two looks, so the register is not hammered. */
PA_HOT __attribute__((noinline)) bool ready(uint32_t mask)
{
    const uint32_t t0 = micros();
    uint32_t       at = t0;
    while ((FLASH->STATR & mask) != 0u) {   /* fw-rules: allow(spin) flash code cannot run until this is over, at most 10 ms, output off */
        while (micros() - at < 20u && mask == kBsy) {   /* fw-rules: allow(spin) as above */
        }
        at = micros();
        if (at - t0 > 25000u) {
            return false;
        }
    }
    return true;
}

PA_HOT __attribute__((noinline)) bool flashOp(uint32_t addr, const uint32_t *page)
{
    if ((FLASH->CTLR & (1u << 7)) != 0u) {   /* RM 46.5.2, 46.5.5. Left open until the restart that follows: no
                                                second unlock is needed, and nothing else writes these registers */
        FLASH->KEYR = 0x45670123u;
        FLASH->KEYR = 0xCDEF89ABu;
    }
    if ((FLASH->CTLR & (1u << 15)) != 0u) {
        FLASH->MODEKEYR = 0x45670123u;
        FLASH->MODEKEYR = 0xCDEF89ABu;
    }
    if (!ready(kBsy)) {
        return false;
    }
    FLASH->STATR = kEop | kWrErr;
    out();
    bool ok      = true;
    if (page == nullptr) {
        FLASH->CTLR |= kPer;
        FLASH->ADDR = kFlash + addr;
        FLASH->CTLR |= kStrt;
        out();
    } else {
        FLASH->CTLR |= kFtpg;
        out();
        ok = ready(kBsy | kWrBsy);
        for (uint32_t i = 0; i < BOOT_PAGE_BYTES / 4u && ok; i++) {
            ((volatile uint32_t *)(kFlash + addr))[i] = page[i];
            out();
            ok = ready(kWrBsy);
        }
        FLASH->CTLR |= kPgStrt;
        out();
    }
    ok      = ready(kBsy) && ok && (FLASH->STATR & kWrErr) == 0u;
    s_badSt = FLASH->STATR;
    FLASH->CTLR &= ~(kPer | kFtpg);
    out();
    return ok;
}

/* Sums of what an operation in the spare flash must never touch: the first loader, the image record's sector, the firmware. */
PA_COLD void sums(uint32_t (&v)[4])
{
    static const uint32_t kEnd[4] = {BOOT_REC_ADDR, BOOT_REC_ADDR + BOOT_SECTOR, BOOT_V5F_ADDR, BOOT_STATE_ADDR};
    uint32_t a = 0u;
    for (uint8_t k = 0; k < 4u; k++) {
        v[k] = 0u;
        for (; a < kEnd[k]; a += 4u) {
            v[k] = v[k] * 31u + *(const volatile uint32_t *)(kFlash + a);
        }
    }
}

/* Only the areas of the staged update: never the first loader or the firmware that runs. */
PA_COLD bool mine(uint32_t addr) { return addr >= BOOT_STATE_ADDR && addr < BOOT_LDR2_ADDR + BOOT_SECTOR; }

PA_COLD bool erase(uint32_t addr)
{
    if (!mine(addr) || !flashOp(addr, nullptr)) {
        s_badAt = addr;
        return false;
    }
    const volatile uint32_t *p = (const volatile uint32_t *)(kFlash + addr);
    bool blank = true;
    for (uint32_t i = 0; i < BOOT_SECTOR / 4u && blank; i++) {
        blank = p[i] == 0xE339E339u;   /* RM 46.5.4 note */
        if (!blank) {
            s_badAt = addr + 4u * i, s_badIs = p[i], s_badWant = 0xE339E339u;
        }
    }
    return blank;
}

PA_COLD bool program(uint32_t addr, const void *page)
{
    __attribute__((section(".itcmdata"))) static uint32_t w[BOOT_PAGE_BYTES / 4u];   /* a page in flash itself could not be read meanwhile */
    for (uint32_t i = 0; i < BOOT_PAGE_BYTES / 4u; i++) {
        ((volatile uint32_t *)w)[i] = ((const uint32_t *)page)[i];
    }
    if (!mine(addr) || !flashOp(addr, w)) {
        s_badAt = addr;
        return false;
    }
    const volatile uint32_t *p = (const volatile uint32_t *)(kFlash + addr);
    bool same = true;
    for (uint32_t i = 0; i < BOOT_PAGE_BYTES / 4u && same; i++) {
        same = p[i] == w[i];
        if (!same) {
            s_badAt = addr + 4u * i, s_badIs = p[i], s_badWant = w[i];
        }
    }
    return same;
}

PA_COLD const char *blocked()
{
    uint32_t mv = 0u;
    /* before the output: the zero after every start has the LDO on behind the open relay */
    if (Store::busy() || CurCal::busy() || ZeroAll::busy() || ZeroSweep::running()) {
        return "Calibration running.";
    }
    if (SourceEnable::cosOn() || ScpiDev::out() != ScpiDev::Out::Off) {
        return "Output is on.";
    }
    if (SourceMode::active() || PanelUi::sweeping()) {
        return "Sequence or sweep running.";
    }
    if (ScpiDev::recording()) {
        return "Recording.";
    }
    if (!Protect::vinMv(mv, CFG_LIVE_MAX_AGE_MS) || mv < CFG_SUPPLY_LOW_MV) {
        return "Input voltage too low.";
    }
    if (mv > CFG_SUPPLY_HIGH_MV) {
        return "Input voltage too high.";
    }
    constexpr uint64_t kPanel = 1ull << FAULT_PANEL | 1ull << FAULT_PANEL_UPD;   /* an update is the way out of these two */
    if ((Fault::live() & ~kPanel) != 0u) {   /* owner 12-26: not while a fault is on. 'faults', SYST:FAUL:CLE */
        return "Fault on. Clear it first.";
    }
    if (PanelLink::updating()) {
        return "Front panel update running.";
    }
    return WebUpdate::staging() ? "Web app update running." : nullptr;
}

PA_COLD const char *unwell()
{
    static uint32_t beat, atMs;
    const uint32_t  b = g_mailbox.disp.beat, now = millis();
    if (b != beat) {
        beat = b;
        atMs = now;
    }
    if (Ladder::verdict() == Ladder::Verdict::Failed) {
        return "Start-up check failed.";
    }
    return g_mailbox.disp.magic != CFG_MBOX_MAGIC || now - atMs > 1000u ? "Display core silent." : nullptr;
}

/* What the panel keeps and is not saved yet goes out first, as SYST:REB does it */
PA_COLD bool settled()
{
    static bool s_asked;
    if (!s_asked) {
        s_asked = true;
        PanelUi::flush();
    }
    const bool done = !PanelUi::saving() && !PanelLink::saving() && !Store::busy();
    s_asked         = !done;
    return done;
}

PA_COLD void restart(uint32_t request)
{
    volatile uint32_t *const req = (volatile uint32_t *)BOOT_REQ_ADDR;
    req[0] = request;
    req[1] = ~request;
    __asm volatile("fence");
    Hal::reboot();
}

PA_COLD bool panelStart() { return PanelLink::update(); }
PA_COLD void panelVersion(char out[8]) { PanelLink::version(out); }

PA_COLD void cmdFw(uint8_t argc, char **argv)
{
    const char *no = nullptr;
    if (argc >= 3u && strcmp(argv[1], "start") == 0) {
        no = FwUpdate::start((uint8_t)(argv[2][0] - '0'));
    } else if (argc >= 2u && strcmp(argv[1], "check") == 0) {
        no = FwUpdate::check();
    } else if (argc >= 3u && strcmp(argv[1], "try") == 0) {   /* one spare sector erased and written: does anything else change? */
        const uint32_t a = (uint32_t)strtoul(argv[2], nullptr, 16);
        if (const char *w = blocked()) {
            Debug::printf("  refused: %s\r\n", w);
            return;
        }
        static uint32_t pg[BOOT_PAGE_BYTES / 4u];
        for (uint32_t i = 0; i < BOOT_PAGE_BYTES / 4u; i++) {
            pg[i] = a ^ (i * 0x01010101u);
        }
        uint32_t v[3][4];
        sums(v[0]);
        const bool e = mine(a) && erase(a);
        sums(v[1]);
        const bool p = argc < 4u && mine(a) && program(a, pg);
        sums(v[2]);
        Debug::printf("  %05lX erased %u written %u, loader %08lX %08lX %08lX, record %08lX %08lX %08lX, V3F %u %u, V5F %u %u\r\n", (unsigned long)a, e, p, (unsigned long)v[0][0],
                      (unsigned long)v[1][0], (unsigned long)v[2][0], (unsigned long)v[0][1], (unsigned long)v[1][1], (unsigned long)v[2][1], v[0][2] == v[1][2], v[1][2] == v[2][2],
                      v[0][3] == v[1][3], v[1][3] == v[2][3]);
    } else if (argc >= 2u && strcmp(argv[1], "back") == 0) {
        no = FwUpdate::back();
    } else if (argc >= 2u) {
        Debug::print("  fw [check | start 1 main, 2 panel, 3 both, 4 loader | back]\r\n");
        return;
    }
    if (no != nullptr) {
        Debug::printf("  refused: %s\r\n", no);
        return;
    }
    const FwUpdate::Now n = FwUpdate::now();
    Debug::printf("  update: %s %s %u %% %s\r\n", n.stage, n.what, (unsigned)n.pct, n.error);
    const uint32_t *const f = (const uint32_t *)kFlash;
    const uint32_t *const b = (const uint32_t *)(kFlash + BOOT_LDR2_ADDR);
    const bool            d = (*(volatile uint32_t *)FLASH_CFGR0_BASE & (1u << 28)) != 0u;
    const uint32_t        v = *(volatile uint32_t *)BOOT_NOTE_ADDR;
    Debug::printf("  flash %u KB (DBMODE %u), first loader %lu, second %lu, note %08lX\r\n", d ? 960u : 480u, d ? 1u : 0u,
                  (unsigned long)(f[1] == BOOT_LDR_MAGIC ? f[2] : 1u), (unsigned long)(d && b[1] == BOOT_LDR_MAGIC ? b[5] : 0u), (unsigned long)v);
    if (s_badAt != 0u) {
        Debug::printf("  not taken: %05lX, STATR %08lX, reads %08lX, wanted %08lX\r\n", (unsigned long)s_badAt, (unsigned long)s_badSt, (unsigned long)s_badIs,
                      (unsigned long)s_badWant);
    }
}

}  // namespace

namespace FwBoard {

PA_COLD void begin()
{
    const volatile uint32_t *const n = (const volatile uint32_t *)BOOT_NOTE_ADDR;
    FwUpdate::Port p{};
    p.ms           = millis;
    p.flash        = (const uint8_t *)kFlash;
    p.dual         = (*(volatile uint32_t *)FLASH_CFGR0_BASE & (1u << 28)) != 0u;   /* DBMODE, RM 46.4.11 */
    p.erase        = erase;
    p.program      = program;
    p.blocked      = blocked;
    p.unwell       = unwell;
    p.settled      = settled;
    p.restart      = restart;
    p.panelStart   = panelStart;
    p.panelState   = PanelLink::updateState;
    p.version      = FW_BUILD_STR;
    p.panelVersion = panelVersion;
    p.note         = n[0] == ~n[1] && (n[0] & 0xFFFF0000u) == BOOT_NOTE_MAGIC ? n[0] & 0xFFFFu : 0u;
    p.quiet        = Acq::rest;
    FwUpdate::begin(p);
}

PA_COLD bool onTrial()
{
    const uint32_t *const s = (const uint32_t *)(kFlash + BOOT_STATE_ADDR);
    if ((*(volatile uint32_t *)FLASH_CFGR0_BASE & (1u << 28)) == 0u || s[0] != FwState::kMagic) {
        return false;
    }
    const FwState::Log l = FwState::readLog(s);
    return l.has(FwState::kDone) && l.tries != 0u && !l.has(FwState::kGood) && !l.back() && !l.has(FwState::kDrop);
}

PA_COLD_DATA const Console::Cmd cmds[] = {
    {"fw", "fw [check|start <n>|back]: firmware update, flash size, loaders", cmdFw},
};
const uint8_t kCmdCount = (uint8_t)(sizeof(cmds) / sizeof(cmds[0]));

}  // namespace FwBoard
