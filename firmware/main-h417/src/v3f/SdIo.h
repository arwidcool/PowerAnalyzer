#pragma once
/*
 * v3f/SdIo.h - the V3F side of the web server's card access (net/WebStore): runs v3f/FatW on the SD card for the
 * requests V5F posts in SharedSdIo (include/shared_mailbox.hpp, DATA/DUAL_CORE.md section 0).
 *
 * The card stays V3F's (it owns SDMMC, its interrupt and DMA). One card user at a time: a request waits while the
 * font load, a clip, the panel file or the card test uses the card, and they wait (refuse) while a request runs.
 * Appends of a file with more to come are answered at once and written behind, up to 64 KB at a time (SdIo.cpp).
 * Never waits: task() starts one block transfer or collects one, once per loop pass.
 */
#include <stdint.h>

namespace SdIo {

void begin();   /* publishes the block in disp.sd_io */
void task();
uint32_t ringEnd();   /* the first byte of the clip ring after the upload pages */
bool xfer();      /* its card transfer runs, or its end is not collected yet */
bool wantsRing(); /* an upload uses the ring, or waits for it */
bool busy();    /* a request holds the card: other card users stay off */

}  // namespace SdIo
