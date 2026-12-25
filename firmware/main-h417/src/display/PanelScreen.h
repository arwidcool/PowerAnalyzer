#pragma once
// PanelScreen - the front panel screens: Home, Graph, Stats, Log and the five Setup pages, their keys and themes.
// The approved mockup SMU/mockups/front-panel/ui.js is the spec, one for one. PORTABLE (board, host test, simulator).
//
// refresh() writes the screen as a list of items (boxes, texts, curves) and marks what changed since the list before
// as dirty; scene() draws the list for each band. Call refresh() only while no frame is on its way: the list and the
// curves are the scene's data.

#include <stdint.h>

#include "Gfx.h"
#include "shared_ui.hpp"

namespace PanelScreen {

// ui: where commands go (V5F takes them). fence: orders the writes. version: the firmware's, for the System page.
void begin(SharedUi *ui, void (*fence)(), const char *version);
void update(const UiShare::State &st);            // a new snapshot from V5F
void key(uint8_t kind, uint8_t id, int8_t val);   // Mbox::KeyKind, DATA/PANEL_LINK.md ids
void tick(uint32_t ms);                           // time passed: messages and SURE? run out
bool refresh(bool all);                           // true: something changed. all: no dirty marks, the caller shows it all
void scene(Gfx &g, const void *);

const char *page();                               // name of the page shown
bool        lost();                               // an item or text did not fit the list (host test)
#if !defined(CH32H417)
const char *badText();                            // host test: a text outside its place
#endif

}  // namespace PanelScreen
