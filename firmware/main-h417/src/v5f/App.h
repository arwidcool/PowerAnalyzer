/*
 * App.h - the loop, and the policy in it. main.cpp calls exactly these three. Same contract as the
 * Water Meter boards.
 */
#pragma once

#include <stdint.h>

namespace App {

/** Runs once after a successful ladder. `faults` is the live bitmap the boot left behind. */
void begin(uint64_t faults);

void task();

/** A Critical rung did not come up. safeState() has run; this keeps the console answering and never returns. */
void haltSafe();

}  // namespace App
