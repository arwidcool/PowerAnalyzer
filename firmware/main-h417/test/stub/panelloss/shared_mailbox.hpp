/* stand-in for include/shared_mailbox.hpp in test/panelloss_test.cpp: the real one, its RISC-V fence away */
#pragma once
#define __asm
#define volatile(...)
#include "../../../include/shared_mailbox.hpp"
#undef volatile
#undef __asm
