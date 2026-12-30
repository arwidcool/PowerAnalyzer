#pragma once
/* stand-in for include/shared_mailbox.hpp in test/sdio_test.cpp: the names v3f/SdIo.cpp uses, no RISC-V fence */
#include <stdint.h>
#include "board_config.h"
static inline void mboxFence() {}
namespace Mbox {
enum SdIoState : uint8_t { kSdIoIdle, kSdIoQueued, kSdIoRunning };
enum SdIoWait : uint8_t { kSdWaitNone, kSdWaitClip, kSdWaitFonts, kSdWaitPanelFile, kSdWaitTest, kSdWaitCard };
}
struct SharedSdIo {
    volatile uint32_t seq;
    volatile uint8_t  op, dir, dir2, pad;
    volatile char     name[12];
    volatile uint32_t off, len, ack;
    volatile uint8_t  res, pad2[3];
    volatile uint32_t size, got, ops, ioErrors, cancel;
    volatile uint8_t  state, why, pad3[2];
    volatile uint32_t cards;
    volatile uint32_t fails, refused, failLba;
    volatile uint8_t  failOp, failRes, failCard, failMiss;
    volatile char     failName[12];
    alignas(16) uint8_t buf[CFG_WEB_IO_BYTES];
};
struct SharedDisp { volatile uint32_t sd_io, ram; };
struct SharedMailbox { SharedDisp disp; };
extern SharedMailbox g_mailbox;
