#include "board/Retain.h"
#include "board/Watchdog.h"

#include <string.h>

#include "system/Debug.h"
#include "system/Fault.h"
#include "system/Hal.h"
#include "system/Ladder.h"

#include "board_config.h"
#include "board_faults.h"
#include "pa_cold.h"

namespace {

struct Block {
    uint32_t     magic;
    uint32_t     magicInv;   /* ~magic: random SRAM after power-on matches both by chance 1 in 2^64 */
    uint32_t     size;       /* sizeof(Block): a layout change starts fresh even with the same magic */
    uint32_t     bootCount;
    Fault::Store faults;
    uint8_t      ladderStatus[CFG_LADDER_MAX_RUNGS];
    uint16_t     ladderTime01[CFG_LADDER_MAX_RUNGS];
    uint32_t     trap[4];    /* the last trap: PC, return address, MCAUSE, MTVAL. PC 0 = none since power-on */
    uint32_t     trapBoot;   /* the boot it ended */
};

/* Written every 1 ms model step, so in V5F's own DTCM and off the shared bus. Never zeroed, kept over a reset like the
 * block above. */
struct Hot {
    uint32_t         magic, magicInv, size;
    int32_t          zlive[3];   /* the learned live zero per range, nA x 256 */
    uint32_t         zliveN[3];  /* its steps */
    int16_t          zfine[2u * CFG_ZFINE_N + 2u];
    uint32_t         creepOk;    /* 1: creep holds the branches of the last step */
    CreepLogic::Slow creep;
    uint32_t         fitOk[Retain::kFits];
    uint32_t         fit[Retain::kFits][sizeof(DriftFit) / 4u];   /* plain words: a constructor here would clear them at every start */
};

/* NO INITIALISER: an initialised variable lands in .data and is rewritten on every boot. */
__attribute__((section(".noinit"))) Block s_block;

__attribute__((section(".dtcmkeep"))) Hot s_hot;

static_assert(sizeof(Block) <= CFG_RETAIN_BYTES, "Retain block outgrew RETAIN in CH32H417_v3f_shared.ld");

bool       s_bound;
bool       s_kept;   /* the last boot's contents were valid and kept */
bool       s_hotKept;
Hal::Reset s_cause;

PA_COLD void ensure()   /* works once, at the start */
{
    if (s_bound) {
        return;
    }
    s_bound = true;
    s_cause = Hal::resetCause();

    const bool valid = s_block.magic == CFG_RETAIN_MAGIC && s_block.magicInv == ~CFG_RETAIN_MAGIC &&
                       s_block.size == sizeof(Block);
    s_kept = valid && s_cause != Hal::Reset::PowerOn;
    if (!s_kept) {
        memset(&s_block, 0, sizeof(Block));
        s_block.magic    = CFG_RETAIN_MAGIC;
        s_block.magicInv = ~CFG_RETAIN_MAGIC;
        s_block.size     = sizeof(Block);
    }
    s_hotKept = s_hot.magic == CFG_RETAIN_MAGIC && s_hot.magicInv == ~CFG_RETAIN_MAGIC && s_hot.size == sizeof(Hot) &&
                s_cause != Hal::Reset::PowerOn;
    if (!s_hotKept) {
        memset(&s_hot, 0, sizeof(Hot));
        s_hot.magic    = CFG_RETAIN_MAGIC;
        s_hot.magicInv = ~CFG_RETAIN_MAGIC;
        s_hot.size     = sizeof(Hot);
    }
    s_block.bootCount++;
    Ladder::bindRetain(s_block.ladderStatus, s_block.ladderTime01, CFG_LADDER_MAX_RUNGS);
    Fault::begin(&s_block.faults, false);   /* zeroed above when not kept */
    Watchdog::start(s_cause);
    /* The run before did not end by a command: its output is off now, and the user is told */
    uint16_t arg = 0u;
    if (s_cause == Hal::Reset::Watchdog) {
        arg = Watchdog::kRestart;
    } else if (s_cause == Hal::Reset::LowPower) {
        arg = Watchdog::kLockUp;
    } else if (s_kept && s_cause == Hal::Reset::Software && s_block.trap[0] != 0u && s_block.trapBoot + 1u == s_block.bootCount) {
        arg = Watchdog::kCrash;
    }
    if (arg != 0u) {
        Fault::raise(FAULT_WATCHDOG, arg, faultRuntimeSeverity(FAULT_WATCHDOG));
    }
}

}  // namespace

/* Called from the trap handler (Hal_h417.cpp): plain stores only. Shared SRAM is not cached, the reset keeps it. */
void Hal::onFault(uint32_t pc, uint32_t ra, uint32_t cause, uint32_t tval, uint32_t)
{
    s_block.trap[0]  = pc;
    s_block.trap[1]  = ra;
    s_block.trap[2]  = cause;
    s_block.trap[3]  = tval;
    s_block.trapBoot = s_block.bootCount;
}

int32_t *Retain::zlive()
{
    ensure();
    return s_hot.zlive;
}

int16_t *Retain::zfine()
{
    ensure();
    return s_hot.zfine;
}

uint32_t *Retain::zliveN()
{
    ensure();
    return s_hot.zliveN;
}

void Retain::creepKeep(const CreepLogic::Model &m)
{
    m.keep(s_hot.creep);
    s_hot.creepOk = 1u;
}

void Retain::creepBack(CreepLogic::Model &m)
{
    ensure();
    if (s_hot.creepOk == 1u) {
        m.back(s_hot.creep);
    }
}

static_assert(sizeof(DriftFit) % 4u == 0u && __is_trivially_copyable(DriftFit), "copied as words");

PA_COLD void Retain::fitKeep(Fit k, const DriftFit &f)
{
    memcpy(s_hot.fit[k], &f, sizeof(f));
    s_hot.fitOk[k] = 1u;
}

PA_COLD void Retain::fitBack(Fit k, DriftFit &f)
{
    ensure();
    if (s_hot.fitOk[k] == 1u) {
        memcpy(&f, s_hot.fit[k], sizeof(f));
    }
}

PA_COLD void Retain::fitForget(Fit k) { s_hot.fitOk[k] = 0u; }

extern "C" uint32_t conbatBootCount(void)
{
    ensure();
    return s_block.bootCount;
}

extern "C" PA_COLD void conbatRetainReport(void)
{
    ensure();
    Debug::printf("  boot %lu, reset %s, block %u of %u B, %s\r\n", (unsigned long)s_block.bootCount,
                  Hal::resetName(s_cause), (unsigned)sizeof(Block), (unsigned)CFG_RETAIN_BYTES,
                  s_kept ? "kept from the last boot" : "fresh (power-on or new layout)");
    Debug::printf("  zero, capacitor model and voltage drift: %s\r\n", s_hotKept ? "kept from the last boot" : "fresh");
    if (s_block.trap[0] != 0u) {
        Debug::printf("  trap in boot %lu: pc %08lX ra %08lX cause %lX value %08lX\r\n", (unsigned long)s_block.trapBoot,
                      (unsigned long)s_block.trap[0], (unsigned long)s_block.trap[1], (unsigned long)s_block.trap[2],
                      (unsigned long)s_block.trap[3]);
    }
}
