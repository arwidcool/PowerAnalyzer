#pragma once
// v3f/SdFonts.h - FONTS.BIN from the SD card root into V3F RAM at boot, then FontPack::load(). V3F only.
// Never waits: task() drives the card (v3f/SdCard), the FAT32 walk (v3f/Fat32) and the DMA reads.

#include <stdint.h>

#include "display/FontPack.h"

namespace SdFonts {

void             begin();     // after SdCard::pinsBeforeWake()
void             task();
bool             finished();  // ok or failed: status() says which
FontPack::Status status();
uint32_t         bytes();     // file size read
uint32_t         volumeBlocks();

}  // namespace SdFonts
