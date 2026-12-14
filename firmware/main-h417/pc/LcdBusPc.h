#pragma once
// PC-only access to the model behind LcdBus_pc.cpp.
#include <cstdio>

#include "Ili9488Model.h"

namespace LcdBusPc {
Ili9488Model &model();
void set_log(FILE *f);
uint32_t te_every();           // frames_te() advances once per this many polls (default 1)
void set_te_every(uint32_t n);
}
