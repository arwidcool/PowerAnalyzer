#pragma once
// FontPack - checks a loaded FONTS.BIN and points Fonts::kXL..kMono into it (F26, owner 2026-12-14: fonts are on the
// SD card, never in a flash image). PORTABLE: the V3F calls it on the bytes read from the card, lcdsim on the file.
//
// Zero copy: the fonts keep pointers into the buffer, so it must stay untouched while any font is in use.
// Buffer: 4-byte aligned. Layout of the file: FontPack.cpp.

#include <stdint.h>

namespace FontPack {

enum class Status : uint8_t {
    None = 0,     // nothing loaded yet
    Ok,
    NoCard,       // set by the card reader, not by load()
    NoFile,       // set by the card reader: FONTS.BIN not in the root
    ReadError,    // set by the card reader
    TooBig,       // set by the card reader: file larger than the buffer
    BadHeader,    // magic, version, size or a directory entry out of range
    BadCrc,
    MissingFont,  // a font the display uses is not in the pack
    NoVolume,     // set by the card reader: no FAT32 volume on the card
};

const char *statusName(Status s);

/** Checks header, CRC and every table bound, then binds the fonts. Anything wrong: no font bound, status says why. */
Status load(const uint8_t *buf, uint32_t n);

/** Unbinds every font (count 0: nothing draws). */
void unload();

}  // namespace FontPack
