// PC backend of include/LcdBus.h (F23): every byte goes into the software ILI9488.
#include "LcdBus.h"
#include "LcdBusPc.h"

namespace {
Ili9488Model g_model;
bool g_reset_asserted = true;
uint32_t g_te = 0, g_polls = 0, g_te_every = 1;
}

namespace LcdBusPc {
Ili9488Model &model() { return g_model; }
void set_log(FILE *f) { g_model.set_log(f); }
uint32_t te_every() { return g_te_every; }
void set_te_every(uint32_t n) { g_te_every = n ? n : 1; }
}

namespace LcdBus {

void begin() { g_reset_asserted = true; }

void reset(bool asserted) {
  if (g_reset_asserted && !asserted) g_model.hw_reset();  // release = panel restarts
  g_reset_asserted = asserted;
}

void cmd(uint8_t c) {
  if (!g_reset_asserted) g_model.command(c);
}

void data(const uint8_t *p, uint32_t n) {
  if (!g_reset_asserted) g_model.data(p, n);  // completes at once
}

bool busy() { return false; }

uint32_t frames_te() {
  if (++g_polls >= g_te_every) { g_polls = 0; g_te++; }  // simulated free-running TE
  return g_te;
}

}  // namespace LcdBus
