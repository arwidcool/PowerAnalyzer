#pragma once
// Home - SCREEN-01, the home screen (DISPLAY-UI-SPEC), drawn from a View of formatted strings. PORTABLE.
// The board fills the View from the values V5F publishes (v3f/Panel.cpp); the PC draws kMockup, the approved
// mockup values (pc/board/home-v2.src.html).

#include <stdint.h>

#include "Frame.h"
#include "Gfx.h"

namespace Home {

struct View {
    char        out[10];       // status pill: "OUT ON" / "OUT OFF"
    bool        outOn;         // pill dot green, else grey
    char        mode[4];       // "CV", "CC", "CP" (LDO power limit) or empty
    const char *pills[3];      // right status pills, the first with a red dot; nullptr or "" = none
    char        v[10];         // VOLTAGE readout, V
    char        vset[10];      // SET, V
    char        i[10];         // CURRENT readout
    char        iUnit[4];      // "mA" or "A"
    char        lim[10];       // LIMIT
    char        limUnit[4];    // " A" or " mA"
    char        p[10], pUnit[6], pNote[6];   // POWER tile
    char        e[10], eUnit[6], eNote[8];   // ENERGY tile
    char        rangeMode[6];  // "AUTO" or "FIXED"
    char        range[8];      // the range now
    bool        hold;
};

extern const View kMockup;

void draw(Gfx &g, const View &v);

// The screen parts whose text differs between a and b (status bar, each half of a readout card, a tile, a soft key).
// Returns how many rectangles it wrote to out (at most kParts). Drawing only these with draw() gives the same picture
// as drawing everything.
constexpr uint8_t kParts = 9;
uint8_t changed(const View &a, const View &b, Frame::Rect *out);

}  // namespace Home
