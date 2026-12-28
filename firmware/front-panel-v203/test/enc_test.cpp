// enc_test - include/enc_logic.h on a model of the EC11 (15 pulses, 30 detents a turn) and the timer's encoder mode.
#include <stdio.h>
#include <stdlib.h>

#include "enc_logic.h"

static int g_bad;
static void want(const char *n, long got, long exp) { g_bad += got != exp; printf("%s %s: %ld, want %ld\n", got == exp ? "ok  " : "FAIL", n, got, exp); }

struct Knob {   // place in counts, 2 a detent, detents at the even ones: A and B equal there
  long q = 0; uint16_t cnt = 0; EncLogic l{}; long det = 0;
  bool a() const { return ((q % 4 + 4) % 4) >= 2; }
  bool b() const { const long k = (q % 4 + 4) % 4; return k == 1 || k == 2; }
  void edge(int d, bool seen = true) { q += d; cnt = (uint16_t)(cnt + d); if (seen) det += l.edge(cnt); }
  void click(int d, int bounce) { for (int k = 0; k < 2; k++) { edge(d); for (int i = 0; i < bounce; i++) { edge(-d); edge(d); } } }
};

int main() {
  static_assert(CFG_ENC_COUNTS_PER_DETENT == 2u, "EC11 with 30 detents");
  { Knob k; k.l.begin(0); for (int i = 0; i < 30; i++) k.click(1, 0); want("a turn right", k.det, 30); want("its counts", k.cnt, 60); for (int i = 0; i < 45; i++) k.click(-1, 0); want("one and a half back", k.det, -15); }
  { Knob k; k.l.begin(0); bool each = true; for (int i = 1; i <= 100; i++) { k.click(1, rand() % 6); each &= k.det == i; } want("100 clicks, contacts bounce", k.det, 100); want("one step after each click", each, 1); }
  { Knob k; k.l.begin(0); for (int i = 0; i < 1000; i++) { k.edge(1); k.edge(-1); } want("wobble inside a detent", k.det, 0); }
  { Knob k; k.l.begin(0); for (int i = 0; i < 40000; i++) k.click(1, 0); want("the 16 bit counter goes round", k.det, 40000); }
  { Knob k; k.l.begin(0); for (int i = 0; i < 50; i++) { k.edge(1, false); k.edge(1, i % 5 == 0); } k.edge(1); k.edge(1); want("edges the interrupt saw late", k.det, 51); }
  { Knob k; k.q = 1; k.l.begin(0); k.edge(1); k.l.still(k.cnt, k.a(), k.b()); const long d0 = k.det; bool each = true; for (int i = 1; i <= 20; i++) { k.click(1, 0); each &= k.det - d0 == i; } want("started between two detents: 20 clicks", k.det - d0, 20); want("... each at its click", each, 1); want("... set right once", (long)k.l.slips, 1); }
  { Knob k; k.l.begin(0); k.click(1, 0); k.edge(1); k.l.still(k.cnt, k.a(), k.b()); want("held between two detents: nothing is set", (long)k.l.slips, 0); k.edge(1); want("... and the click counts once", k.det, 2); }
  printf(g_bad ? "enc_test: %d FAILED\n" : "enc_test: all pass\n", g_bad); return g_bad ? 1 : 0;
}
