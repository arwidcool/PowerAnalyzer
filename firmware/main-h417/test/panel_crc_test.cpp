// panel_crc_test.cpp - include/panel_crc.h against front-panel-v203/tools/loader_pack.py crc32_unit (the values below
// are its output), and in pieces as the update sends it.
#include <stdio.h>

#include "panel_crc.h"

int main()
{
    static uint8_t a[768];
    for (int i = 0; i < 768; i++) {
        a[i] = (uint8_t)i;
    }
    const uint8_t z[4] = {0, 0, 0, 0}, m[8] = {0x12, 0x34, 0x56, 0x78, 0xFF, 0xFF, 0xFF, 0xFF};
    int           bad = 0;
    bad += PanelCrc::words(PanelCrc::kInit, a, 192) != 0x3D52FFF0u;
    bad += PanelCrc::words(PanelCrc::kInit, z, 1) != 0xC704DD7Bu;
    bad += PanelCrc::words(PanelCrc::kInit, m, 2) != 0x40673E58u;
    uint32_t c = PanelCrc::kInit;   // 64 words a pass, then the rest, from an odd address
    static uint8_t odd[769];
    for (int i = 0; i < 768; i++) {
        odd[i + 1] = a[i];
    }
    for (uint32_t off = 0; off < 768;) {
        const uint32_t k = (768 - off) / 4 < 64 ? (768 - off) / 4 : 64;
        c                = PanelCrc::words(c, odd + 1 + off, k);
        off += k * 4;
    }
    bad += c != 0x3D52FFF0u;
    printf("panel_crc_test: %s\n", bad ? "FAIL" : "PASS");
    return bad;
}
