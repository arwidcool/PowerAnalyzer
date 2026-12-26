/*
 * fw_file.h - the update file .pafw. Written by tools/fw_file.py, read by net/FwUpdate and by the page
 * (app/ui/src/update/pafw.ts). Little-endian.
 *
 * One head of 512 B, then the parts, each from a 512 B boundary. The head holds the SHA-256 of every part and ends with its own
 * CRC32 (the chip's CRC unit). That finds damage. It proves nothing about who made the file: there is no signature.
 */
#pragma once

#include <stdint.h>

namespace FwFile {

constexpr uint32_t kMagic = 0x57464150u;   /* "PAFW" */
constexpr uint32_t kFormat = 1u;
constexpr uint32_t kHead = 512u;
constexpr uint32_t kParts = 5u;
constexpr uint32_t kMaxBytes = 1024u * 1024u;   /* a file for this board is never larger */

enum Kind : uint32_t {
    kV3f = 1,   /* image record and V3F image, from BOOT_REC_ADDR */
    kV5f,       /* from BOOT_V5F_ADDR */
    kPanel,     /* the front panel's panel_app.bin */
    kLoader,    /* the second loader: head and RAM image, from BOOT_LDR2_ADDR */
    kPics,      /* src/loader/pics.bin, beside the update state */
};

struct Part {
    uint32_t kind, off, bytes;
    uint32_t crc;       /* CRC32 as the chip's unit makes it, over whole words */
    uint8_t  sha[32];
    char     version[24];
};
static_assert(sizeof(Part) == 72u, "layout");

struct Head {
    uint32_t magic, format, fileBytes, parts;
    char     board[16];     /* CFG_FW_BOARD */
    char     version[40];
    Part     part[kParts];
    uint32_t spare[19];
    uint32_t crc;           /* of the 508 B before it */
};
static_assert(sizeof(Head) == kHead, "layout");

}  // namespace FwFile
