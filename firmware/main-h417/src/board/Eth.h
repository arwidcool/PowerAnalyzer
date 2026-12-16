/*
 * board/Eth.h - Ethernet 10/100: the MAC with its DMA and the built-in PHY (RM chapter 31), under net/Net.
 *
 * Reference: WCH EVT ETH/NetLib eth_driver_100M.c. The same register order, PHY supervision and link rules, but
 * no waiting (PLL, resets and every MDIO transfer are steps of task()) and no interrupt: task() looks at the
 * descriptors once per pass. CFG_ETH_RX_BUFS frames of receive buffer cover a pass.
 * The frame buffers and descriptors are in DTCM; the MAC's DMA reads them there [HW].
 * What runs on top, and the ports: net/Services.h. The output and the meter behind SCPI: board/ScpiBoard.cpp.
 * Address: DHCP, else 169.254.x.x; or fixed ('eth ip <address>', kept in the EEPROM settings).
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "system/Console.h"
#include "system/Ladder.h"

namespace Eth {

Ladder::Status begin();                          /* WAIT: PLL, resets, PHY answers */
Ladder::Status verify(char *detail, size_t n);
void           task();
bool           linkUp();

extern const Console::Cmd cmds[];
extern const uint8_t      kCmdCount;

}  // namespace Eth
