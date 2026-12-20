/* panel_crc.h - the CRC32 the panel loader checks its firmware with: the CH32 CRC unit's. Poly 0x04C11DB7, start
 * 0xFFFFFFFF, one little-endian 32-bit word at a time, MSB first, no reflection, no final XOR.
 * Reference: front-panel-v203/tools/loader_pack.py crc32_unit. Host test: test/panel_crc_test.cpp.
 */
#pragma once
#include <stdint.h>

namespace PanelCrc {

constexpr uint32_t kInit = 0xFFFFFFFFu;

/** Takes nWords words from p (any alignment) into crc. Call again with the result for the next piece. */
inline uint32_t words(uint32_t crc, const uint8_t *p, uint32_t nWords)
{
    for (uint32_t i = 0; i < nWords; i++, p += 4) {
        crc ^= (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
        for (uint8_t b = 0; b < 32u; b++) {
            crc = (crc & 0x80000000u) ? (crc << 1) ^ 0x04C11DB7u : crc << 1;
        }
    }
    return crc;
}

}  // namespace PanelCrc
