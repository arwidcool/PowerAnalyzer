#pragma once
/*
 * display/BattFile.h - BATT.TXT on the SD card: the batteries of the app and of the unit's battery page. One source: the app's
 * build writes it (app/scripts/pack-device.mjs from ui/src/state/batttypes.ts), the app reads it from the unit. PORTABLE.
 *
 * Plain text of fixed lines, so it can be read in parts. Head, 64 B: "PABATT" version "01" ' ' count (3 digits) ' ' record
 * bytes (4 digits) ' ' CRC32 (8 hex, PanelCrc::words over the records), spaces, '\n'.
 * A record, 160 B: name 16 (space padded), id 8, capacity uAh 10 digits, resistance uOhm 10, cut-off mV 5, then 21 x 5
 * digits: mV of one cell at 0, 5 ... 100 %, spaces, '\n'.
 */
#include <stdint.h>
#include <string.h>

#include "pa_cold.h"
#include "panel_crc.h"

namespace BattFile {

constexpr uint32_t kHead = 64u, kRec = 160u, kPoints = 21u;
constexpr uint8_t  kMax = 10u;                          /* V3F RAM: 68 B each */
constexpr uint32_t kBytes = kHead + 12u * kRec;         /* the most that is read: more records than kMax are left out */

enum Why : uint8_t { kNotRead = 0, kReading, kOk, kNoCard, kNoFile, kBad, kReadError };

struct Type {
    char     name[14];
    uint16_t cutMv;
    uint32_t capUah, resUohm;
    uint16_t mv[kPoints];
};

PA_COLD_INL inline bool digits(const uint8_t *p, uint32_t n, uint32_t &v)
{
    v = 0u;
    for (uint32_t i = 0; i < n; i++) {
        if (p[i] < '0' || p[i] > '9') {
            return false;
        }
        v = v * 10u + (uint32_t)(p[i] - '0');
    }
    return true;
}

/* No-load volts of a pack in mV at a charge in 0.01 % (app: battmath.ts ocvAt) */
PA_COLD_INL inline uint32_t ocvMv(const uint16_t (&mv)[kPoints], uint32_t soc)
{
    const uint32_t k = soc / 500u < 19u ? soc / 500u : 19u, f = soc - k * 500u;
    return mv[k] + ((uint32_t)(mv[k + 1u] - mv[k]) * (f < 500u ? f : 500u) + 250u) / 500u;
}

/* The charge in 0.01 % at which the no-load voltage falls below uv: the cut-off plus the drop (app: battend.ts socAtVolts) */
PA_COLD_INL inline uint32_t endSoc(const uint16_t (&mv)[kPoints], uint32_t uv)
{
    if (mv[20] * 1000u < uv) {
        return 10000u;
    }
    for (int i = 19; i >= 0; i--) {
        if (mv[i] * 1000u < uv) {
            return (uint32_t)i * 500u + (uv - mv[i] * 1000u) / 2u / (uint32_t)(mv[i + 1] - mv[i]);   /* uV / mV = 1/1000 of a step */
        }
    }
    return 0u;
}

/* The records of the file into out. 0: not a battery file, or damaged. The file may be padded behind its records. */
PA_COLD_INL inline uint8_t parse(const uint8_t *d, uint32_t n, Type *out, uint8_t max)
{
    uint32_t count = 0u, rec = 0u, crc = 0u;
    if (n < kHead || memcmp(d, "PABATT01 ", 9) != 0 || !digits(d + 9, 3u, count) || !digits(d + 13, 4u, rec) || rec != kRec ||
        count == 0u || kHead + count * kRec > n) {
        return 0u;
    }
    crc = PanelCrc::words(PanelCrc::kInit, d + kHead, count * (kRec / 4u));
    for (uint32_t i = 0; i < 8u; i++) {
        if (d[18u + i] != (uint8_t)"0123456789abcdef"[crc >> (28u - 4u * i) & 15u]) {
            return 0u;
        }
    }
    uint8_t got = 0u;
    for (uint32_t k = 0; k < count && got < max; k++) {
        const uint8_t *const r = d + kHead + k * kRec;
        Type                &t = out[got];
        uint32_t             cut = 0u, v = 0u, len = sizeof(t.name) - 1u;
        while (len != 0u && r[len - 1u] == ' ') {
            len--;
        }
        memcpy(t.name, r, len);
        t.name[len] = '\0';
        if (len == 0u || !digits(r + 24, 10u, t.capUah) || !digits(r + 34, 10u, t.resUohm) || !digits(r + 44, 5u, cut) || cut > 15000u ||
            t.capUah == 0u) {
            return 0u;
        }
        t.cutMv = (uint16_t)cut;
        for (uint32_t i = 0; i < kPoints; i++) {
            if (!digits(r + 49u + i * 5u, 5u, v) || v > 15000u || (i != 0u && v < t.mv[i - 1u])) {
                return 0u;
            }
            t.mv[i] = (uint16_t)v;
        }
        if (t.mv[kPoints - 1u] == 0u) {
            return 0u;
        }
        got++;
    }
    return got;
}

}  // namespace BattFile
