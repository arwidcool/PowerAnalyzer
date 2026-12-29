/*
 * board/CapTake.h - board/CapCurrent.h on the unit: every frame of the sample ring once, what is taken off its samples for all streams.
 * CFG_DEV_CORR 0: not in the image.
 */
#pragma once

#include <stdint.h>

namespace CapTake {

void task();   /* each pass, behind CapModel: a frame at most */
/* The list (board/CapList.h) of the frame from sample first on. b: CapList::kMost bytes. -1: comes within 5 ms, 0: none. done: samples read */
int32_t list(uint32_t first, uint32_t done, uint8_t *b);

}  // namespace CapTake
