#include "system/Fault.h"

#include <string.h>

#include "system/Debug.h"
#include "system/Hal.h"
#include "system/Ladder.h"
#include "pa_cold.h"

/* Weak default. WP2 supplies the strong one from include/board_faults.h. */
extern "C" __attribute__((weak)) const char *faultRuntimeName(uint8_t code)
{
    (void)code;
    return "runtime";
}

namespace Fault {

static Store   *s_store;
static uint64_t s_live;
static uint8_t  s_new;   /* log entries of this start, up to the whole ring */
static uint32_t (*s_time)();

/* The mirror hook and the queue that holds what arrives before it is bound -
 * see Fault.h's essay. Both are RAM only: a fault that happens before the
 * EEPROM is up has nowhere else to go, and inventing a retained copy would
 * be a second history that can disagree with the first. */
static MirrorFn s_mirror;
static Entry    s_queue[CFG_FAULT_MIRROR_QUEUE];
static uint8_t  s_qn;
static uint8_t  s_dropped;

static uint32_t uptimeSeconds() { return Hal::millis() / 1000u; }

PA_COLD void begin(Store *store, bool fresh)
{
    s_store = store;
    s_live  = 0;
    if (!s_time) {
        s_time = uptimeSeconds;
    }
    if (fresh && store) {
        memset(store, 0, sizeof(*store));
    }
}

void setTimeHook(uint32_t (*fn)()) { s_time = fn ? fn : uptimeSeconds; }

void setMirrorHook(MirrorFn fn)
{
    s_mirror = fn;
    if (!fn) {
        return;
    }
    /* Drain oldest first - the queue is a boot's opening minutes, and the
     * order they were raised in is the only ordering information there is. */
    for (uint8_t i = 0; i < s_qn; i++) {
        fn(s_queue[i].code, s_queue[i].sev, s_queue[i].arg, s_queue[i].t);
    }
    s_qn = 0;
}

uint8_t mirrorDropped() { return s_dropped; }

PA_COLD void raise(uint8_t code, uint16_t arg, Sev sev)
{
    if (code >= 64u) {
        return;
    }
    s_live |= (uint64_t)1u << code;

    if (!s_store) {
        return;
    }
    if (s_store->count[code] < 0xFFu) {
        s_store->count[code]++;
    }

    Entry &e = s_store->log[s_store->head];
    e.code = code;
    e.sev  = (uint8_t)sev;
    e.arg  = arg;
    e.t    = s_time ? s_time() : 0u;

    s_store->head = (uint8_t)((s_store->head + 1u) % CFG_FAULT_LOG_ENTRIES);
    if (s_store->used < CFG_FAULT_LOG_ENTRIES) {
        s_store->used++;
    }
    s_new += s_new < CFG_FAULT_LOG_ENTRIES ? 1u : 0u;

    /* The persistent log. Same bytes, same timestamp, one call later - see
     * Fault.h. Queued rather than dropped when the EEPROM is not up yet. */
    if (s_mirror) {
        s_mirror(e.code, e.sev, e.arg, e.t);
    } else if (s_qn < CFG_FAULT_MIRROR_QUEUE) {
        s_queue[s_qn++] = e;
    } else if (s_dropped < 0xFFu) {
        s_dropped++;
    }
}

void clear(uint8_t code)
{
    if (code < 64u) {
        s_live &= ~((uint64_t)1u << code);
    }
}

bool     isLive(uint8_t code) { return code < 64u && (s_live >> code) & 1u; }
uint64_t live()               { return s_live; }

uint8_t count(uint8_t code)
{
    return (s_store && code < 64u) ? s_store->count[code] : 0u;
}

void clearAll()
{
    s_live = 0;
    if (s_store) {
        memset(s_store->log, 0, sizeof(s_store->log));
        s_store->head = 0;
        s_store->used = 0;
    }
    s_new = 0u;
}

PA_COLD bool logAt(uint8_t i, Entry &e, bool &before)
{
    if (!s_store || i >= s_store->used || i >= CFG_FAULT_LOG_ENTRIES) {
        return false;
    }
    e      = s_store->log[(s_store->head + CFG_FAULT_LOG_ENTRIES - 1u - i) % CFG_FAULT_LOG_ENTRIES];
    before = i >= s_new;
    return true;
}

const char *name(uint8_t code)
{
    return (code < CFG_LADDER_MAX_RUNGS) ? Ladder::rungName(code)
                                         : faultRuntimeName(code);
}

const char *sevName(uint8_t sev)
{
    switch (sev) {
        case Info:  return "info";
        case Warn:  return "warn";
        case Fatal: return "FATAL";
        default:    return "error";
    }
}

PA_COLD void report()
{
    Debug::printf("  live   : ");
    if (s_live == 0u) {
        Debug::print("none");
    } else {
        for (uint8_t c = 0; c < 64u; c++) {
            if (isLive(c)) {
                Debug::printf("%s ", name(c));
            }
        }
    }
    Debug::nl();

    Debug::printf("  counts : ");
    bool any = false;
    if (s_store) {
        for (uint8_t c = 0; c < 64u; c++) {
            if (s_store->count[c]) {
                Debug::printf("%s=%u ", name(c), (unsigned)s_store->count[c]);
                any = true;
            }
        }
    }
    if (!any) {
        Debug::print("none");
    }
    Debug::nl();

    Debug::printf("  log    : %u entr%s\r\n", s_store ? (unsigned)s_store->used : 0u,
                  (s_store && s_store->used == 1u) ? "y" : "ies");
    if (!s_store) {
        return;
    }
    for (uint8_t i = 0; i < s_store->used; i++) {
        /* Newest first: walk back from head. */
        const uint8_t idx =
            (uint8_t)((s_store->head + CFG_FAULT_LOG_ENTRIES - 1u - i) %
                      CFG_FAULT_LOG_ENTRIES);
        const Entry &e = s_store->log[idx];
        Debug::printf("  %2u  %-16s %-5s arg %u  t %lus\r\n", (unsigned)(i + 1u),
                      name(e.code), sevName(e.sev), (unsigned)e.arg,
                      (unsigned long)e.t);
    }
}

namespace {

PA_COLD void cmdCrash(uint8_t, char **)
{
    /* 0xFFFFFFF0 is unimplemented on this part - the bus fault it raises has
     * nowhere to go (BFHFNMIGN is 0 out of reset) and escalates straight to
     * HardFault. Print BEFORE the write: there is no printf after it. */
    Debug::print("  deliberate HardFault now - see the NEXT boot for the record\r\n");
    *(volatile uint32_t *)0xFFFFFFF0 = 1u;
    Debug::print("  (unreachable - HardFault_Handler resets before this line)\r\n");
}

}  // namespace

PA_COLD_DATA const Console::Cmd cmds[] = {
    { "crash", "deliberate HardFault - proves the capture path", cmdCrash },
};
const uint8_t kCmdCount = (uint8_t)(sizeof(cmds) / sizeof(cmds[0]));

}  // namespace Fault
