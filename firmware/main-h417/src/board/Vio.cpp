#include "pa_cold.h"
#include "board/Vio.h"
#include "system/Fmt.h"


#include "system/Arduino_h417.h"

#include "board_config.h"

void Vio::begin()
{
    RCC_HB1PeriphClockCmd(RCC_HB1Periph_PWR, ENABLE);
    /* One write: software mode and LDO off together, so the LDO is never told 1.2 V (VSEL reset value). */
    PWR->CTLR = (PWR->CTLR & ~(uint32_t)(PWR_CTLR_VIO_SWCR | PWR_CTLR_VSEL_VIO18)) | PWR_CTLR_VIO_SWCR |
                CFG_VIO_VSEL;
}

PA_COLD Ladder::Status Vio::verify(char *detail, size_t n)
{
    const uint32_t c    = PWR->CTLR;
    const bool     sw   = (c & PWR_CTLR_VIO_SWCR) != 0u;
    const uint32_t vsel = (c & PWR_CTLR_VSEL_VIO18) >> 10;
    if (!sw || (c & PWR_CTLR_VSEL_VIO18) != CFG_VIO_VSEL) {
        Fmt::format(detail, n, "PWR_CTLR %08lX  sw %u  vsel %lu, want sw 1 vsel 7", (unsigned long)c, sw ? 1u : 0u,
                 (unsigned long)vsel);
        return Ladder::FAIL;
    }
    Fmt::format(detail, n, "VIO18 on VDDIO, LDO off (vsel %lu)", (unsigned long)vsel);
    return Ladder::OK;
}
