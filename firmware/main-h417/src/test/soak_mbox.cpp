/* soak_mbox.cpp - g_soak in the fixed .mailbox section. Built into both soak images. */
#include "soak_mailbox.hpp"

__attribute__((section(".mailbox"), used)) SoakMailbox g_soak;
