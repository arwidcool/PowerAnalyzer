#include "board/DebugUart.h"
#include "system/Fmt.h"


#include "system/Arduino_h417.h"
#include "system/Debug.h"

#include "board_pins.h"
#include "pa_cold.h"

PA_COLD Ladder::Status DebugUart::verify(char *detail, size_t n)
{
    /* Read the peripheral, not our configuration. The pins must read AF: PB6 TX, PB5 RX is a floating input. */
    USART_TypeDef *u    = DBG_USART;
    const uint32_t brr  = u->BRR;
    const bool     en   = (u->CTLR1 & USART_CTLR1_UE) != 0u;
    const bool     txrx = (u->CTLR1 & (USART_CTLR1_TE | USART_CTLR1_RE)) == (USART_CTLR1_TE | USART_CTLR1_RE);
    const bool     tx   = pinModeRead(PIN_DBG_TX) == ALTERNATE;

    if (!en || !txrx || brr == 0u || !tx) {
        Fmt::format(detail, n, "USART7 down  UE%u TE/RE%u BRR %lu TX %s", en ? 1u : 0u, txrx ? 1u : 0u,
                 (unsigned long)brr, pinModeName(pinModeRead(PIN_DBG_TX)));
        return Ladder::FAIL;
    }
    Fmt::format(detail, n, "USART7 PB6/PB5  BRR %lu", (unsigned long)brr);
    return Ladder::OK;
}

void DebugUart::suspend() { Debug::end(); }
void DebugUart::resume()  { Debug::resume(); }
