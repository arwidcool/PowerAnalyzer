/*
 * net/FwUpdate.h - firmware updates: FW.PAF on the card (include/fw_file.h) into the staging flash, the front panel and the
 * second loader, and how the last one ended. PORTABLE: card = WebStore::Port, flash and board = Port below. Host test:
 * test/fwupdate_test.cpp. Design and every failure: SMU/notes/fw-update-2026-12-26/DESIGN.md.
 *
 *   file on the card   PUT /api/file/FW.PAF, the clip upload of net/WebUpdate: read back and moved there whole
 *   check()            head and the SHA-256 of every part, read from the card
 *   start(what)        kMain: staging, then the restart into the loader, which swaps. kPanel: PANEL.BIN and the relay of
 *                      board/PanelLink, after the new main firmware is confirmed. kLoader: alone, never with the others
 *   back()             the firmware before: it is still in the staging area
 * FWPANEL.FLG on the card says that a panel update is due: a power cut leaves it, the next start goes on with it.
 * Nothing waits: task() does one card operation or one flash page a pass. The output stays off while holds() says so.
 */
#pragma once

#include <stdint.h>

namespace FwUpdate {

enum What : uint8_t { kMain = 1u, kPanel = 2u, kLoader = 4u };
enum class Stage : uint8_t { Idle, Check, Ready, Copy, Restart, Trial, Panel, Done, Failed };

enum PanelNow : uint8_t { kPanelCopy = 0u, kPanelDone, kPanelFailed, kPanelUntouched, kPanelRestart, kPanelTrial };   /* Untouched: not begun, its firmware runs */

struct Port {
    uint32_t (*ms)();
    const uint8_t *flash;                                      /* address 0 of the chip's flash, for reading */
    bool dual;                                                 /* 960 KB: the staging area is there */
    bool (*erase)(uint32_t addr);                              /* one 8 KB sector, at most 10 ms */
    bool (*program)(uint32_t addr, const void *page);          /* one 256 B page, at most 3 ms, read back */
    const char *(*blocked)();                                  /* why no update can start now, nullptr = none */
    const char *(*unwell)();                                   /* why this start is not a good one yet, nullptr = it is */
    bool (*settled)();                                         /* before a restart: every setting is saved */
    void (*restart)(uint32_t request);                         /* BOOT_REQ_... of boot_map.h */
    bool (*panelStart)();                                      /* PANEL.BIN to the panel */
    uint8_t (*panelState)(const char *&why, uint8_t &pct);     /* PanelNow */
    const char *version;                                       /* of this firmware */
    void (*panelVersion)(char out[8]);                         /* "0.1", "" while it is silent */
    uint32_t note;                                             /* what the loader left at BOOT_NOTE_ADDR, 0 = nothing */
    void (*clear)();                                           /* an update goes first (owner 12-28): a zero run or calibration ends */
    bool (*still)();                                           /* the display core runs from RAM: pages may be written */
    bool (*quiet)(bool on);                                    /* sampling rests while the flash is written: true = it does */
};

void        begin(const Port &p);
void        task();
const char *check();               /* nullptr = started, else why not */
const char *start(uint8_t what);
const char *back();
void        seen();                /* the end was read: back to Idle */
const char *holds();               /* why the output stays off, nullptr = it may go on */
bool        busy();                /* the card's FW.PAF and PANEL.BIN are in use */
Stage       stage();
uint8_t     percent();
const char *status();              /* JSON, for GET /api/fw */
struct Now {
    const char *stage, *what, *error;
    uint8_t     pct;
};
Now now();                         /* the same for the display and the console */

}  // namespace FwUpdate
