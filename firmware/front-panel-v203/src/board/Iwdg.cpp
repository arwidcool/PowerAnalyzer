#include "board/Iwdg.h"

#include "board_config.h"
#include "pa_cold.h"
#include "system/Arduino_v203.h"
#include "system/Debug.h"
#include "system/Fmt.h"
#include "system/Hal.h"

namespace {
constexpr uint16_t kStart = 0xCCCCu, kFeed = 0xAAAAu, kUnlock = 0x5555u;
uint32_t s_feeds;
bool     s_stopFeed;   /* `wdt hang`: the loop runs on, unfed */
}

PA_COLD Ladder::Status Iwdg::begin()
{
    RCC->RSTSCKR |= RCC_LSION;
    IWDG->CTLR = kStart;   /* starts LSI and the counter */
    IWDG->CTLR = kUnlock;
    IWDG->PSCR = CFG_IWDG_PR;
    IWDG->RLDR = CFG_IWDG_RELOAD;
    IWDG->CTLR = kFeed;   /* the new values load at the next reload; STATR shows them pending until then */
    return Ladder::WAIT;  /* verify() until LSI runs and the new divider and reload are in */
}

void Iwdg::task()
{
    if (s_stopFeed) {
        return;
    }
    IWDG->CTLR = kFeed;
    s_feeds++;
}

PA_COLD Ladder::Status Iwdg::verify(char *detail, size_t n)
{
    if ((RCC->RSTSCKR & RCC_LSIRDY) == 0u || (IWDG->STATR & 3u) != 0u) {
        Fmt::format(detail, n, "LSI %s, STATR 0x%lx", (RCC->RSTSCKR & RCC_LSIRDY) ? "ready" : "starting",
                    (unsigned long)IWDG->STATR);
        return Ladder::WAIT;
    }
    if (IWDG->PSCR != CFG_IWDG_PR || IWDG->RLDR != CFG_IWDG_RELOAD) {
        Fmt::format(detail, n, "PSCR %lu RLDR %lu", (unsigned long)IWDG->PSCR, (unsigned long)IWDG->RLDR);
        return Ladder::FAIL;
    }
    Fmt::format(detail, n, "LSI /%u, reload %u: %u ms typ, %s reset", 4u << CFG_IWDG_PR, (unsigned)CFG_IWDG_RELOAD,
                (unsigned)((CFG_IWDG_RELOAD * (4u << CFG_IWDG_PR)) / 40u), Hal::resetName(Hal::resetCause()));
    return Ladder::OK;
}

/* wdt: state. wdt hang: stop feeding (proves the reset and the PWR_HOLD restore). */
PA_COLD static void cmdWdt(uint8_t argc, char **argv)
{
    if (argc >= 2u && argv[1][0] == 'h') {
        Debug::printf("  feeding stops: watchdog reset in about 0.5 s\r\n");
        s_stopFeed = true;
        return;
    }
    Debug::printf("  feeds %lu  PSCR %lu RLDR %lu STATR 0x%lx  last reset %s\r\n", (unsigned long)s_feeds,
                  (unsigned long)IWDG->PSCR, (unsigned long)IWDG->RLDR, (unsigned long)IWDG->STATR,
                  Hal::resetName(Hal::resetCause()));
}

PA_COLD_DATA const Console::Cmd Iwdg::cmds[] = {
    {"wdt", "watchdog: state; wdt hang stops feeding", cmdWdt},
};
const uint8_t Iwdg::kCmdCount = sizeof(Iwdg::cmds) / sizeof(Iwdg::cmds[0]);
