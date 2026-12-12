/*
 * mailbox.cpp - g_mailbox in the fixed .mailbox section. Built into both images (platformio.ini).
 */
#include "shared_mailbox.hpp"

__attribute__((section(".mailbox"), used)) SharedMailbox g_mailbox;
