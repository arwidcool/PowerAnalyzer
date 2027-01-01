#pragma once
/* stand-in for include/shared_mailbox.hpp in test/spillfile_test.cpp: the names v3f/SdFile.cpp and v3f/SdSpill.cpp use, no RISC-V fence */
#include <stdint.h>
#include "board_config.h"
static inline void mboxFence() {}
namespace Mbox {
enum File : uint8_t { kFileNone = 0, kFileLoading = 1, kFileReady = 2, kFileNoCard = 3, kFileNoFile = 4, kFileTooBig = 5, kFileReadError = 6 };
}
struct SharedSdIo { volatile uint32_t spill; };
struct SharedSpill { volatile uint32_t ram, used, slots, seq, write, slot, buf, n, ack, ok, got; };
struct SharedDisp { volatile uint32_t sd_io, file_addr, file_bytes; volatile uint8_t file_state; };
struct SharedMailbox { SharedDisp disp; };
extern SharedMailbox g_mailbox;
