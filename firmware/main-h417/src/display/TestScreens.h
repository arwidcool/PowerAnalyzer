#pragma once
// TestScreens - the screen list (F23/F24). PORTABLE: the PC renders each one by name. Bring-up screens (bars, fonts,
// sheets, grid) only with PA_TEST_SCREENS (PC, env main_v3f_debug); "home" always.
// Every screen fills the whole frame and works at any size; the layouts assume landscape 480 x 320.

#include <stdint.h>

#include "Gfx.h"

namespace TestScreens {

struct Screen {
    const char *name;
    void (*draw)(Gfx &g);
    const char *what;      // one line for 'lcd list'
    bool        animated;  // drawn again every frame (display/Frame::animate): the 30 fps checks
};

void draw_bars(Gfx &g);    // colour bars + R/G/B/grey ramps: RGB565, R/B order, byte order
void draw_font(Gfx &g);    // every font, one sample line each, size and weight tags
void draw_grid(Gfx &g);    // 40 px grid, 1 px border, coloured 1 px corner marks, centre cross: alignment, rotation
void draw_home(Gfx &g);    // SCREEN-01 home, static values (DISPLAY-UI-SPEC)
void draw_anim(Gfx &g);    // home screen redrawn whole every frame, a moving bar, frame time readout
void draw_animFill(Gfx &g);// moving full-screen gradient, moving XL text and disc: logo-animation class load

void draw_sheet(Gfx &g, const Fonts::Font &f);   // the whole glyph set of one font, tabular digits, confusable pairs

extern const Screen  kScreens[];
extern const uint8_t kCount;
const Screen *find(const char *name);   // nullptr if unknown

}  // namespace TestScreens
