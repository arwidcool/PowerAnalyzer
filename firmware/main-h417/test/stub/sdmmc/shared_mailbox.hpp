#pragma once
#include <stdint.h>
struct SharedMailbox { struct { uint32_t sd_rsp[4]; uint16_t sd_fg[4], sd_lines; } disp; };
extern SharedMailbox g_mailbox;
