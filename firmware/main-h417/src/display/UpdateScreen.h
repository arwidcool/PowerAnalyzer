#pragma once
// UpdateScreen - the whole screen of a firmware update. Same places as the loader's (src/loader/Lcd.h), which goes on
// with it over the restart. PORTABLE. Never PA_COLD: the V5F programs the flash while this is drawn.
#include <stdint.h>

#include "Gfx.h"

namespace UpdateScreen {

struct Now {
    uint8_t upd, pct;   // UiShare::Upd, percent
};
void scene(Gfx &g, const void *now);

}  // namespace UpdateScreen
