#pragma once
/*
 * v3f/SdSpill.h - the display core's side of the sample stream's waiting line (net/Spill.h): lends it the first part of the clip ring and
 * moves chunks to and from the last CFG_SPILL_SECTORS of the card. Raw blocks: FatW gives that part to no file, and it is used only when
 * the FAT says that no file lies there. Never waits: one transfer at a time, task() starts it or collects it.
 */
#include <stdint.h>

namespace SdSpill {

void begin();        // publishes SharedSpill
void task();
void lend(bool free);   // once a pass, before anyone else: the ring's first part is not needed here
bool xfer();         // the card is busy for us: nobody else starts a transfer
bool wants();        // the ring is needed to read the FAT of a new card
bool ringMine();     // this core may write the first part of the ring
bool used();
uint32_t lba();      // first block of the line's part, 0 = no card, or no room on it

}  // namespace SdSpill
