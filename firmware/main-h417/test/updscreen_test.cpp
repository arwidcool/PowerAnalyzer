// updscreen_test.cpp - the firmware update screen (display/UpdateScreen): updscreen_test FONTS.BIN DIR writes every state as PNG.
#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "FontPack.h"
#include "Gfx.h"
#include "UpdateScreen.h"
#include "png_write.h"
#include "shared_ui.hpp"

int main(int argc, char **argv)
{
    if (argc < 3) return 2;
    static std::vector<uint32_t> al(64 * 1024);
    FILE *f = fopen(argv[1], "rb");
    const size_t n = f ? fread(al.data(), 1, al.size() * 4, f) : 0;
    if (FontPack::load((const uint8_t *)al.data(), (uint32_t)n) != FontPack::Status::Ok) { printf("no fonts\n"); return 1; }
    static uint16_t fb[480 * 320];
    static const char *const kName[] = {"", "copy", "restart", "trial", "panel", "done", "failed", "panel-restart", "panel-trial"};
    for (uint8_t u = UiShare::kUpdCopy; u <= UiShare::kUpdPanelTrial; u++) {
        const UpdateScreen::Now now = {u, (uint8_t)(u == UiShare::kUpdRestart ? 100 : u == UiShare::kUpdTrial ? 7 : 43)};
        Gfx g;
        g.begin(fb, 480, 320);
        UpdateScreen::scene(g, &now);
        std::vector<uint8_t> rgb;
        for (uint16_t c : fb) { rgb.push_back((uint8_t)((c >> 11) * 255 / 31)); rgb.push_back((uint8_t)((c >> 5 & 63) * 255 / 63)); rgb.push_back((uint8_t)((c & 31) * 255 / 31)); }
        if (!png_write_rgb((std::string(argv[2]) + "/upd-" + kName[u] + ".png").c_str(), 480, 320, rgb.data())) return 1;
    }
    printf("8 screens\n");
    return 0;
}
