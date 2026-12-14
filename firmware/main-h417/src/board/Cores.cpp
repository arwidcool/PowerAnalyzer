#include "board/Cores.h"
#include "system/Fmt.h"


#include "shared_mailbox.hpp"
#include "system/Arduino_h417.h"
#include "system/Debug.h"

#include "board_config.h"
#include "pa_cold.h"

namespace {

PA_COLD void cmdCores(uint8_t, char **)
{
    const SharedDisp &d = g_mailbox.disp;
    Debug::printf("  V5F %lu MHz  V3F %lu MHz  display %s  beat %lu  mailbox %s\r\n",
                  (unsigned long)(SystemCoreClock / 1000000u), (unsigned long)(d.v3f_hz / 1000000u),
                  d.magic == CFG_MBOX_MAGIC ? "up" : "DOWN", (unsigned long)d.beat,
                  g_mailbox.magic == CFG_MBOX_MAGIC ? "ok" : "WRONG");
}

}  // namespace

/* Tells V3F this core runs. Returns WAIT: the ladder polls verify() once per pass until the V3F beat moves or the
 * rung's budget (CFG_V3F_UP_TIMEOUT_MS) runs out. */
PA_COLD Ladder::Status Cores::begin()
{
    g_mailbox.v5f_hclk_hz = SystemCoreClock;
    mboxFence();
    g_mailbox.v5f_ready = CFG_MBOX_MAGIC;
    return Ladder::WAIT;
}

/* Up = mailbox magic right, display magic set and the beat moved since the last look. Never waits: a beat that has
 * not moved for less than CFG_V3F_BEAT_MS is WAIT, longer is stuck. */
PA_COLD Ladder::Status Cores::verify(char *detail, size_t n)
{
    static uint32_t s_beat, s_at;
    static bool     s_seen;

    if (g_mailbox.magic != CFG_MBOX_MAGIC) {
        Fmt::format(detail, n, "mailbox %08lX, want %08lX: V3F image from another build", (unsigned long)g_mailbox.magic,
                 (unsigned long)CFG_MBOX_MAGIC);
        return Ladder::FAIL;
    }
    if (g_mailbox.disp.magic != CFG_MBOX_MAGIC) {
        Fmt::format(detail, n, "V3F display loop silent");
        return Ladder::WAIT;
    }
    const uint32_t b   = g_mailbox.disp.beat;
    const uint32_t now = millis();
    if (!s_seen || b == s_beat) {
        if (!s_seen) {
            s_seen = true;
            s_beat = b;
            s_at   = now;
        }
        Fmt::format(detail, n, "V3F beat stuck at %lu", (unsigned long)b);
        return (now - s_at < CFG_V3F_BEAT_MS) ? Ladder::WAIT : Ladder::FAIL;
    }
    s_beat = b;
    s_at   = now;
    Fmt::format(detail, n, "V3F display up at %lu MHz, beating", (unsigned long)(g_mailbox.disp.v3f_hz / 1000000u));
    return Ladder::OK;
}

PA_COLD_DATA const Console::Cmd Cores::cmds[] = {
    {"cores", "both cores: clocks, display core state, beat", cmdCores},
};
const uint8_t Cores::kCmdCount = (uint8_t)(sizeof(Cores::cmds) / sizeof(Cores::cmds[0]));
