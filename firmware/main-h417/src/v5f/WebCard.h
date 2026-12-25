#pragma once
/*
 * v5f/WebCard.h - net/WebStore's card on the unit: posts each file operation to V3F through SharedSdIo
 * (include/shared_mailbox.hpp) and collects the result. V3F runs it on the card (v3f/SdIo).
 * Never spins on shared SRAM: poll() looks at the block at most every CFG_WEB_IO_POLL_US.
 */
namespace WebCard {

void task();   /* every main loop pass: attaches the store once V3F has published the block */

}  // namespace WebCard
