/*
 * board/ScpiBoard.h - the instrument behind net/Scpi: ScpiDev (declared in net/Scpi.h) on the board's modules.
 * MEAS averages the acquisition's own samples over the aperture; it starts the acquisition when it is off. It stays on:
 * the front panel reads from it too.
 */
#pragma once

#include <stdint.h>

namespace ScpiBoard {
void begin();                      /* the learned drift from before a reset */
void task();
void powerDown();                  /* the panel wants to switch off: output off, save, PanelLink::goingDown() */
void    tableNew();                /* 'cal lt' changed: what was learned on the old table goes */
bool    outMoved();                /* OUT+ moved behind the slow mean that is complete now */
int32_t outSpan();                 /* how far OUT+ moved since Sense::slowUv() said have, uV */
int32_t dropUv();                  /* remote sense: OUT+ over SENSE+, less Sense::leadUv() */
bool    dropFits();                /* dropUv() is of the last slow mean */
void    dropMoved(int32_t uv);     /* this much of it is in leadUv() now */
int32_t fixAt(uint32_t uv);        /* table and learned drift at this fast reading */
int32_t fixMiss();                 /* what the drift's limits kept out, uV: 0 = it fits */
void    learnUv(uint32_t rawUv);   /* one capacitor step's CapModel::outUv: the drift against the slow ADC */
int32_t addUv(uint32_t rawUv);     /* what MEAS adds to CapModel::outUv: the fast table, the slow mean's trim, the leads */
int32_t shownUv(uint32_t rawUv);   /* CapModel::outUv as MEAS shows it, at the sense leads; learns nothing */
}
