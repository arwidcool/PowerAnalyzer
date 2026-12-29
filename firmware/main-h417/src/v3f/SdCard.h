#pragma once
/*
 * v3f/SdCard.h - the SD card on the SDMMC controller (RM chapter 33), V3F only. 4-bit bus, internal DMA.
 *
 * Pins: SD_CLK PC12, SD_CMD PD2, SD_D0-D3 PC8-PC11, 47k pull-ups on SD_CMD and SD_D0-D3. These are the SDMMC
 * default map (RM 9.2.11.5 Table 9-32, SDMMC_RM = 00). The SDIO block's pins are elsewhere: this is not SDIO.
 *
 * MAIN RULE: nothing waits. begin() starts the card init, task() runs one step per call, the SDMMC interrupt collects
 * the flags. read() starts a block read by DMA and returns; readDone() reports it.
 * SD and SDHC/SDXC cards (CMD8 + ACMD41 HCS). 50 MHz (high speed, CMD6) when the card has it, else 25 MHz. The first
 * failed read at 50 MHz drops the clock to 25 MHz for good and is read again.
 */
#include <stdint.h>

namespace SdCard {

enum class State : uint8_t { Off, Init, Ready, Reading, NoCard, Failed };

void        pinsBeforeWake();   // RCC, reset, pins, interrupt line: all shared registers, so before V5F runs
void        begin();            // starts the card init
void        task();
State       state();
/** Sets the card up again after NoCard or Failed: one try, on a request (there is no card switch). true = under way. */
bool        again();
const char *stateName();
uint32_t    errors();           // commands or reads that failed
uint8_t     mhz();              // clock now
bool        highCapacity();     // block addressing (SDHC/SDXC)

/** n blocks of 512 B from block lba to dst (16-byte aligned, n * 512 B). false = not Ready. */
bool read(uint32_t lba, uint16_t n, uint8_t *dst);
/** n blocks from src (16-byte aligned) to block lba, not from the 64 KB page of s_away (SdCard.cpp). readDone() reports it too: true once the card has stored them. */
bool write(uint32_t lba, uint16_t n, const uint8_t *src, bool once = false, bool erase = false);   // erase: ACMD23 first, the card may erase that many blocks ahead
/** Blocks of the running write that the card has: their RAM is free. For a write with once: a failed one is not sent again by itself. */
uint16_t written();
/** true once the read() or write() has finished; ok says how. */
bool readDone(bool &ok);

}  // namespace SdCard
