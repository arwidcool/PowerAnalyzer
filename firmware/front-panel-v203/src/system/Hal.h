/*
 * Hal.h - the whole framework shim. ADR-001 5.4.
 *
 * Shared code (Ladder, Debug, Fault, Console) calls Hal:: only. Modules call
 * their framework directly. That is what keeps this file short enough to have
 * a second backend without it becoming a porting layer.
 *
 * Backends, one per board: Hal_arduino.cpp (L431, H723) and Hal_wch.cpp
 * (CH32X035, the OTA MCU project). Each project carries only its own; it is
 * the one system/ file that differs per board.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace Hal {

/** Why the part came up. Decoded once - see resetCause(). */
enum class Reset : uint8_t {
    PowerOn, Pin, Software, Watchdog, LowPower, BrownOut, Unknown
};

uint32_t millis();
uint32_t micros();

/* The console. Never blocks: writes queue, dbgPoll() runs every loop pass. No delay in this layer. */
void dbgBegin(uint32_t baud, uint32_t settle_ms);
void dbgEnd();
void dbgWrite(const char *s, size_t n);
void dbgPoll();
bool dbgTxIdle();
int  dbgAvailable();
int  dbgRead();
/** Every console byte also goes to fn: slot 0 the USB reply channel, 1 Ethernet; nullptr = off. Main context only. */
void dbgTee(uint8_t slot, void (*fn)(const char *s, size_t n));

/** Decodes the reset flags and clears them. THE ONLY READER of RCC->CSR -
 *  those bits are clear-on-read, so a second reader would find nothing
 *  (AGENTS.md 3). Cached, so calling it again is free and still true. */
Reset       resetCause();
uint8_t     resetFlags();   /* RCC_RSTSCKR bits 24-31 as found at the start */
const char *resetName(Reset r);

void uid(uint32_t out[3]);

uint32_t irqDisable();            /* returns the previous mask */
void     irqRestore(uint32_t saved);
void     reboot();
void     rebootToLoader();   /* reset into the USB update loader (src/loader) */

/*
 * Called from HardFault_Handler (Hal_arduino.cpp) with the faulting frame
 * already decoded - never call this from anywhere else. Weak default here
 * does nothing; board/Retain.cpp supplies the strong one, same pattern as
 * conbatBootCount()/conbatRetainReport() (system/Ladder.h, system/Console.h).
 *
 * [!] IMPLEMENTATIONS MUST ASSUME NOTHING WORKS. No Debug::, no printf, no
 * peripheral HAL call - the console may be mid-transmission and the reason
 * you are here might BE the stack. Plain integer writes to retained RAM only.
 */
void onFault(uint32_t pc, uint32_t lr, uint32_t psr, uint32_t cfsr, uint32_t hfsr);

}  // namespace Hal

/*
 * Board identity. Every board defines these once - the Field Unit does it in
 * src/App.cpp from include/board_info.h. Deliberately extern rather than weak:
 * a board that forgets them fails to link, which is the point.
 */
namespace Board {
extern const char *const kProduct;     /* "Water Meter Field Unit"  */
extern const char *const kHwName;      /* "Field Unit Controller"   */
extern const char *const kHwRev;       /* "V1.0"                    */
extern const char *const kMcu;         /* "STM32L431VCT6"           */
extern const char *const kFwVersion;   /* "0.2.0+a1b2c3d"           */
extern const char *const kBuilt;       /* build stamp               */
extern const uint32_t    kDebugBaud;
}  // namespace Board
