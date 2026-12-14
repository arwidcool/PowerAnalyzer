/*
 * v3f/LcdBus_h417.h - the H417 side of include/LcdBus.h (F23/F24): the ILI9488 on FSMC bank 1, 8080 8-bit. V3F only.
 *
 * Bus: CSX = FSMC_NE1 (PD7), WRX = FSMC_NWE (PD5), D/CX = FSMC_A19 (PE3), D0-D7, all AF12. RD is tied high.
 * cmd() is one CPU write to 0x60000000. data() is DMA1 ch7, memory to the FSMC data address 0x60080000, fixed
 * destination; its transfer-complete interrupt starts the next piece (CNTR is 16-bit) and ends the transfer.
 * TE (PD8, EXTI line 8, rising) counts frames: V5F owns the EXTI15_8 interrupt and counts them in g_mailbox.te.
 * begin() runs before V5F wakes (pin and EXTI setup are shared read-modify-writes). TFT_RST (PF13) is a level.
 * Every output passes the 74LVC16244A display buffer; OE_BUF (PF12, pull-up = off) low enables it in begin().
 */
#pragma once

#include <stdint.h>

namespace LcdBusH417 {

bool     up();            /* begin() has run */
uint32_t errors();        /* DMA transfer errors (an FSMC HB error ends the DMA) */
uint32_t bytes();         /* data bytes sent since begin() */

}  // namespace LcdBusH417
