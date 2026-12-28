#pragma once
/* stand-in for include/shared_mailbox.hpp in test/battcard_test.cpp: the names v3f/SdFile.cpp uses, no RISC-V fence */
#include <stdint.h>
static inline void mboxFence() {}
namespace Mbox {
enum File : uint8_t { kFileNone = 0, kFileLoading, kFileReady, kFileNoCard, kFileNoFile, kFileTooBig, kFileReadError };
}
struct SharedDisp { volatile uint8_t file_state; volatile uint32_t file_addr, file_bytes; };
struct SharedMailbox { SharedDisp disp; };
extern SharedMailbox g_mailbox;
