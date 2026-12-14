#pragma once
// LcdBus - the ONLY boundary between the ILI9488 driver and the hardware (F23, F24).
//
// Two backends implement it:
//   src/board/LcdBus_h417.cpp  H417: FSMC bank 1, 8080 8-bit. Command at 0x60000000 (D/CX low),
//                              data at 0x60080000 (D/CX = FSMC_A19 on PE3, AF12). Data writes by DMA.
//   pc/LcdBus_pc.cpp           PC (F23): feeds every byte to the software ILI9488 model.
// The driver (src/display/) includes only this header, never an H417 header, so the same driver
// code builds for the board and for the PC.
//
// MAIN RULE: nothing here blocks. data() starts the transfer and returns; the caller keeps the
// buffer untouched until busy() is false. cmd() is a single bus write (one FSMC cycle).
// The panel RD pin is tied to +3.3V on the front panel: the bus is write-only.

#include <stddef.h>
#include <stdint.h>

namespace LcdBus {

void begin();                                  // bus, pins, DMA. Leaves RESET asserted
void reset(bool asserted);                     // panel RESET line (TFT_RST), active low on the pin
void cmd(uint8_t c);                           // one command byte, D/CX low
void data(const uint8_t *p, uint32_t n);       // n bytes, D/CX high; starts DMA and returns at once
bool busy();                                   // true while a data() transfer is running
uint32_t frames_te();                          // count of TE (tearing effect) rising edges seen

}  // namespace LcdBus
