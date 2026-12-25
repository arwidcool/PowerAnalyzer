#pragma once
/*
 * v3f/SdFile.h - one file from the SD card root read whole into RAM for V5F (the panel update's PANEL.BIN). V3F only.
 *
 * V5F asks with Mbox::kReqFile and reads disp.file_state, file_addr, file_bytes. The file lies in the clip player's
 * ring (Play::ring()), so no clip plays and no SD test runs while it is held. Padded to 4 bytes with 0xFF.
 * Never waits: task() each loop pass, after SdFonts::task().
 */
#include <stdint.h>

namespace SdFile {

bool start(const char *name83, uint32_t maxBytes);   // false = the card or the ring is in use now
void release();                                      // the ring is the player's again
void task();
bool busy();                                         // loading: the card is in use
bool held();                                         // loading or loaded: the ring is taken

}  // namespace SdFile
