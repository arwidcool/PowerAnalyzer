// FontPack - FONTS.BIN to Fonts::Font. PORTABLE (board and PC).
//
// FONTS.BIN, little-endian, written by tools/gen_lcd_font.py:
//   0   char[4]  "PAFN"
//   4   u16      version (1)
//   6   u16      fonts
//   8   u32      file bytes
//   12  u32      CRC-32 (zlib) of bytes 16 .. end
//   16  fonts x 32 B: char name[8], u16 count, u8 asc, desc, h, cap, digitAdv, track,
//                     u32 cp offset, u32 glyph offset, u32 data offset, u32 data bytes   (offsets from file start)
//   cp: count x u16, ascending. glyph: count x 8 B = struct Fonts::Glyph. data: run-length tokens (Fonts.h).
#include "FontPack.h"

#include <stddef.h>
#include <string.h>

#include "Fonts.h"
#include "Shot.h"

namespace Fonts {

// Unloaded: count 0, so a lookup finds nothing and no glyph is drawn. Names stay for logs.
Font kXL     = {"xl", nullptr, nullptr, nullptr, 0u, 0u, 0u, 0u, 0u, 0u, 0u, {}};
Font kValue  = {"value", nullptr, nullptr, nullptr, 0u, 0u, 0u, 0u, 0u, 0u, 0u, {}};
Font kLabel  = {"label", nullptr, nullptr, nullptr, 0u, 0u, 0u, 0u, 0u, 0u, 0u, {}};
Font kSmall  = {"small", nullptr, nullptr, nullptr, 0u, 0u, 0u, 0u, 0u, 0u, 0u, {}};
Font kSmallT = {"small", nullptr, nullptr, nullptr, 0u, 0u, 0u, 0u, 0u, 0u, 1u, {}};
Font kText   = {"label", nullptr, nullptr, nullptr, 0u, 0u, 0u, 0u, 0u, 0u, 0u, {}};
Font kTiny   = {"tiny", nullptr, nullptr, nullptr, 0u, 0u, 0u, 0u, 0u, 0u, 0u, {}};
Font kMono   = {"mono", nullptr, nullptr, nullptr, 0u, 0u, 0u, 0u, 0u, 0u, 0u, {}};

Font *const   kAll[]    = {&kXL, &kValue, &kLabel, &kSmall, &kTiny, &kMono};
const uint8_t kAllCount = 6u;

}  // namespace Fonts

namespace FontPack {

namespace {

constexpr uint32_t kHdr     = 16u;
constexpr uint32_t kDir     = 32u;
constexpr uint16_t kVersion = 1u;
constexpr uint16_t kMaxFonts = 16u;

static_assert(sizeof(Fonts::Glyph) == 8u, "pack glyph record is 8 bytes");
static_assert(offsetof(Fonts::Glyph, off) == 0u && offsetof(Fonts::Glyph, w) == 2u &&
                  offsetof(Fonts::Glyph, h) == 3u && offsetof(Fonts::Glyph, x) == 4u &&
                  offsetof(Fonts::Glyph, y) == 5u && offsetof(Fonts::Glyph, adv) == 6u,
              "pack glyph layout = struct Fonts::Glyph");

uint16_t u16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
uint32_t u32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

/* a .. a + len inside n, no overflow */
bool inside(uint32_t a, uint32_t len, uint32_t n) { return a <= n && len <= n - a; }

struct Bind {
    const char  *name;
    Fonts::Font *font;
};
const Bind kBind[] = {
    {"xl", &Fonts::kXL}, {"value", &Fonts::kValue}, {"label", &Fonts::kLabel},
    {"small", &Fonts::kSmall}, {"tiny", &Fonts::kTiny}, {"mono", &Fonts::kMono},
};
constexpr uint8_t kBindCount = sizeof(kBind) / sizeof(kBind[0]);

void clear(Fonts::Font &f)
{
    f.data     = nullptr;
    f.glyph    = nullptr;
    f.cp       = nullptr;
    f.count    = 0u;
    f.asc      = 0u;
    f.desc     = 0u;
    f.h        = 0u;
    f.cap      = 0u;
    f.digitAdv = 0u;
}

/* One directory entry: every table inside the file, aligned, glyph offsets inside the data, code points ascending. */
bool entryOk(const uint8_t *buf, uint32_t n, const uint8_t *d)
{
    const uint16_t count = u16(d + 8);
    const uint32_t oc = u32(d + 16), og = u32(d + 20), od = u32(d + 24), dl = u32(d + 28);
    if (count == 0u || (oc & 1u) != 0u || (og & 1u) != 0u || !inside(oc, 2u * count, n) ||
        !inside(og, 8u * count, n) || !inside(od, dl, n) || dl > 0xFFFFu) {
        return false;
    }
    if ((uint32_t)d[12] != (uint32_t)d[10] + d[11]) {   /* h = asc + desc */
        return false;
    }
    uint16_t last = 0u;
    for (uint16_t i = 0; i < count; i++) {
        const uint16_t cp = u16(buf + oc + 2u * i);
        if (i != 0u && cp <= last) {
            return false;
        }
        last = cp;
        if (u16(buf + og + 8u * i) >= dl) {
            return false;
        }
    }
    return true;
}

}  // namespace

const char *statusName(Status s)
{
    switch (s) {
        case Status::None:        return "none";
        case Status::Ok:          return "ok";
        case Status::NoCard:      return "no card";
        case Status::NoFile:      return "no FONTS.BIN";
        case Status::ReadError:   return "read error";
        case Status::TooBig:      return "file too big";
        case Status::BadHeader:   return "bad header";
        case Status::BadCrc:      return "bad CRC";
        case Status::MissingFont: return "font missing";
        case Status::NoVolume:    return "no FAT32 volume";
    }
    return "?";
}

void unload()
{
    for (uint8_t i = 0; i < kBindCount; i++) {
        clear(*kBind[i].font);
    }
    clear(Fonts::kSmallT);
    clear(Fonts::kText);
}

Status load(const uint8_t *buf, uint32_t n)
{
    unload();
    if (buf == nullptr || ((uintptr_t)buf & 3u) != 0u || n < kHdr || memcmp(buf, "PAFN", 4) != 0) {
        return Status::BadHeader;
    }
    const uint16_t fonts = u16(buf + 6);
    if (u16(buf + 4) != kVersion || u32(buf + 8) != n || fonts == 0u || fonts > kMaxFonts ||
        !inside(kHdr, kDir * fonts, n)) {
        return Status::BadHeader;
    }
    if (Shot::crc32(0u, buf + kHdr, n - kHdr) != u32(buf + 12)) {
        return Status::BadCrc;
    }
    for (uint16_t i = 0; i < fonts; i++) {
        if (!entryOk(buf, n, buf + kHdr + kDir * i)) {
            return Status::BadHeader;
        }
    }
    for (uint8_t b = 0; b < kBindCount; b++) {
        const uint8_t *hit = nullptr;
        for (uint16_t i = 0; i < fonts && hit == nullptr; i++) {
            const uint8_t *d = buf + kHdr + kDir * i;
            if (strncmp(reinterpret_cast<const char *>(d), kBind[b].name, 8) == 0) {
                hit = d;
            }
        }
        if (hit == nullptr) {
            unload();
            return Status::MissingFont;
        }
        Fonts::Font &f = *kBind[b].font;
        f.data     = buf + u32(hit + 24);
        f.glyph    = reinterpret_cast<const Fonts::Glyph *>(buf + u32(hit + 20));
        f.cp       = reinterpret_cast<const uint16_t *>(buf + u32(hit + 16));
        f.count    = u16(hit + 8);
        f.asc      = hit[10];
        f.desc     = hit[11];
        f.h        = hit[12];
        f.cap      = hit[13];
        f.digitAdv = hit[14];
        f.track    = hit[15];
        for (uint8_t c = 0; c < 96u; c++) {
            f.ascii[c] = 0xFFu;
        }
        for (uint16_t i = 0; i < f.count && f.cp[i] < 128u; i++) {   /* cp ascending: ASCII first, index < 96 */
            if (f.cp[i] >= 32u) {
                f.ascii[f.cp[i] - 32u] = (uint8_t)i;
            }
        }
    }
    const uint8_t track = Fonts::kSmallT.track;   /* the alias keeps its own tracking */
    Fonts::kSmallT       = Fonts::kSmall;
    Fonts::kSmallT.track = track;
    Fonts::kText         = Fonts::kLabel;
    Fonts::kText.track   = 0u;
    return Status::Ok;
}

}  // namespace FontPack
