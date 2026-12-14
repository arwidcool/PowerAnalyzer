#pragma once
// Tick - the V3F 1 ms tick on TIM7 (Tick_v3f.cpp). millis()/micros() as declared in system/Arduino_h417.h.

namespace Tick {

void begin();   // before the V5F wake: it enables a clock in the shared RCC

}  // namespace Tick
