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
/* The same for V3F itself (BATT.TXT): into the ring too, but nothing is told to V5F and nothing stays held. false = in use,
 * ask again. Then loaded() each pass: kFileLoading until it is done; data and n only with kFileReady, to be copied at once. */
bool load(const char *name83, uint32_t maxBytes);
uint8_t loaded(const uint8_t *&data, uint32_t &n);   // Mbox::File
void release();                                      // the ring is the player's again
void task();
bool busy();                                         // loading: the card is in use
bool reading();                                      // ... and the ring is ours: before, it waits for the stream's line, which may need the card to end (v3f/SdSpill)
bool held();                                         // loading or loaded: the ring is taken

}  // namespace SdFile
