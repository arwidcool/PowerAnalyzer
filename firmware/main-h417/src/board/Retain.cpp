#include "board/Retain.h"

#include <string.h>

#include "system/Debug.h"
#include "system/Fault.h"
#include "system/Hal.h"
#include "system/Ladder.h"

#include "board_config.h"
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
    int32_t      zlive[3];   /* the learned live zero per range, nA x 256 */
    uint32_t     zliveN[3];  /* its steps */
};

/* NO INITIALISER: an initialised variable lands in .data and is rewritten on every boot. */
__attribute__((section(".noinit"))) Block s_block;

static_assert(sizeof(Block) <= CFG_RETAIN_BYTES, "Retain block outgrew RETAIN in CH32H417_v3f_shared.ld");

bool       s_bound;
bool       s_kept;   /* the last boot's contents were valid and kept */
Hal::Reset s_cause;

void ensure()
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
    s_block.bootCount++;
    Ladder::bindRetain(s_block.ladderStatus, s_block.ladderTime01, CFG_LADDER_MAX_RUNGS);
    Fault::begin(&s_block.faults, false);   /* zeroed above when not kept */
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
    return s_block.zlive;
}

uint32_t *Retain::zliveN()
{
    ensure();
    return s_block.zliveN;
}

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
    if (s_block.trap[0] != 0u) {
        Debug::printf("  trap in boot %lu: pc %08lX ra %08lX cause %lX value %08lX\r\n", (unsigned long)s_block.trapBoot,
                      (unsigned long)s_block.trap[0], (unsigned long)s_block.trap[1], (unsigned long)s_block.trap[2],
                      (unsigned long)s_block.trap[3]);
    }
}
