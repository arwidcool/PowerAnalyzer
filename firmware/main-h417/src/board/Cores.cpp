#include "board/Cores.h"

#include <stdio.h>

#include "shared_mailbox.hpp"
#include "system/Arduino_h417.h"
#include "system/Debug.h"

#include "board_config.h"

namespace {

void cmdCores(uint8_t, char **)
{
    char f[CFG_FIXED_WIDTH];
    Debug::fixed(f, sizeof(f), (int32_t)(g_mailbox.v5f_hclk_hz / 1000u), 3);
    Debug::printf("  V3F %lu MHz  V5F %s  %s MHz  beat %lu\r\n", (unsigned long)(SystemCoreClock / 1000000u),
                  g_mailbox.v5f_ready == CFG_MBOX_MAGIC ? "up" : "DOWN", f, (unsigned long)g_mailbox.v5f_beat);
}

}  // namespace

Ladder::Status Cores::begin()
{
    g_mailbox.v5f_ready   = 0u;
    g_mailbox.v5f_hclk_hz = 0u;
    g_mailbox.v5f_beat    = 0u;
    g_mailbox.magic       = CFG_MBOX_MAGIC;
    g_mailbox.v3f_wake_ms = millis();
    NVIC_WakeUp_V5F(Core_V5F_StartAddr);

    const uint32_t t0 = millis();
    while (g_mailbox.v5f_ready != CFG_MBOX_MAGIC) {
        if (millis() - t0 > CFG_V5F_UP_TIMEOUT_MS) return Ladder::FAIL;
    }
    return Ladder::OK;
}

Ladder::Status Cores::verify(char *detail, size_t n)
{
    if (g_mailbox.v5f_ready != CFG_MBOX_MAGIC) {
        snprintf(detail, n, "V5F silent - image flashed at 0x%05lX?", (unsigned long)Core_V5F_StartAddr);
        return Ladder::FAIL;
    }
    const uint32_t b0 = g_mailbox.v5f_beat;
    delay(2);
    if (g_mailbox.v5f_beat == b0) {
        snprintf(detail, n, "V5F up but beat stuck at %lu", (unsigned long)b0);
        return Ladder::FAIL;
    }
    snprintf(detail, n, "V5F up at %lu MHz, beating", (unsigned long)(g_mailbox.v5f_hclk_hz / 1000000u));
    return Ladder::OK;
}

const Console::Cmd Cores::cmds[] = {
    {"cores", "both cores: clock, V5F state, heartbeat", cmdCores},
};
const uint8_t Cores::kCmdCount = (uint8_t)(sizeof(Cores::cmds) / sizeof(Cores::cmds[0]));
