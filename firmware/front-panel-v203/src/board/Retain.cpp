#include "board/Retain.h"

#include <string.h>

#include "board_config.h"
#include "pa_cold.h"
#include "system/Debug.h"
#include "system/Fault.h"
#include "system/Hal.h"
#include "system/Ladder.h"

namespace {

struct Block {
    uint32_t     magic;
    uint32_t     magicInv;   /* ~magic: random SRAM after power-on matches both by chance 1 in 2^64 */
    uint32_t     size;       /* sizeof(Block): a layout change starts fresh even with the same magic */
    uint32_t     bootCount;
    Fault::Store faults;
    uint8_t      ladderStatus[CFG_LADDER_MAX_RUNGS];
    uint16_t     ladderTime01[CFG_LADDER_MAX_RUNGS];
    uint32_t     trap[4];    /* the last trap: PC, return address, MCAUSE, MTVAL */
    uint32_t     trapBoot;   /* the boot it ended; 0 = none since power-on */
};

/* NO INITIALISER: an initialised variable lands in .data and is rewritten on every boot. */
__attribute__((section(".noinit"))) Block s_block;

static_assert(sizeof(Block) <= CFG_RETAIN_BYTES, "Retain block outgrew .noinit in panel_app.ld");

bool       s_bound;
bool       s_kept;   /* the last boot's contents were valid and kept */
Hal::Reset s_cause;

PA_COLD void ensure()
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

/* Called from the trap handler (Hal_v203.cpp): plain stores only. */
void Hal::onFault(uint32_t pc, uint32_t ra, uint32_t cause, uint32_t tval, uint32_t)
{
    s_block.trap[0]  = pc;
    s_block.trap[1]  = ra;
    s_block.trap[2]  = cause;
    s_block.trap[3]  = tval;
    s_block.trapBoot = s_block.bootCount;
}

PA_COLD bool Retain::kept()
{
    ensure();
    return s_kept;
}

PA_COLD bool Retain::trapped()
{
    ensure();
    return s_block.trapBoot != 0u && s_block.trapBoot + 1u == s_block.bootCount;
}

extern "C" PA_COLD uint32_t conbatBootCount(void)
{
    ensure();
    return s_block.bootCount;
}

extern "C" PA_COLD void conbatRetainReport(void)
{
    ensure();
    Debug::printf("  boot %lu, reset %s (flags %02x), block %u of %u B, %s\r\n", (unsigned long)s_block.bootCount,
                  Hal::resetName(s_cause), (unsigned)Hal::resetFlags(), (unsigned)sizeof(Block), (unsigned)CFG_RETAIN_BYTES,
                  s_kept ? "kept from the last boot" : "fresh (power-on or new layout)");
    if (s_block.trapBoot != 0u) {
        Debug::printf("  trap in boot %lu: pc %08lX ra %08lX cause %lX value %08lX\r\n", (unsigned long)s_block.trapBoot,
                      (unsigned long)s_block.trap[0], (unsigned long)s_block.trap[1], (unsigned long)s_block.trap[2],
                      (unsigned long)s_block.trap[3]);
    }
}
