// letdown_test: when the output relay opens after OUTPUT OFF (board/LetDown.h)
#include <math.h>
#include <stdio.h>
#include "board/LetDown.h"
static int g_bad;
static void run(const char *n, double v, double c, double (*amps)(double v, double t), double lo, double hi, double vlo, double vhi, uint32_t stale = 0) {
  LetDown l; l.start(1000, (uint32_t)(v * 1000)); double t = 0;
  for (;; t += 1e-3) { v -= amps(v, t) / c * 1e-3; if (v < 0) v = 0; if (l.done(1000 + (uint32_t)lround(t * 1e3), (uint32_t)lround(v * 1e3), !stale || t * 1e3 < stale)) break; if (t > 60) break; }
  const bool ok = t >= lo && t <= hi && v >= vlo && v <= vhi; g_bad += !ok; printf("  %-4s %-44s opens after %6.2f s at %6.3f V\n", ok ? "ok" : "FAIL", n, t, v);
}
int main() {
  run("8.2 V, 1 kOhm", 8.2, 44e-6, [](double v, double) { return v / 1e3; }, .15, .4, 0, .051);
  run("8.2 V, nothing connected, 100 uA own draw", 8.2, 44e-6, [](double v, double) { return v > .1 ? 1e-4 : 0; }, .29, .31, 7, 7.7);
  run("4 V, 1000 uF and 5 mA", 4, 1044e-6, [](double v, double) { return v > .05 ? 5e-3 : 0; }, .29, .31, 2.4, 2.7);
  run("15 V, 1 mF and 1 mA: falls slowly, 0.3 s at most", 15, 1e-3, [](double, double) { return 1e-3; }, .29, .31, 14.6, 14.8);
  run("a battery of 4 V holds it", 4, 44e-6, [](double, double) { return 0.; }, .09, .11, 3.99, 4.01);
  run("a supply pushes it up", 4, 44e-6, [](double, double) { return -1e-3; }, 0, .01, 4, 4.1);
  run("no reading any more", 8, 44e-6, [](double, double) { return 1e-5; }, .19, .21, 7, 8.1, 200);
  puts(g_bad ? "LETDOWN FAIL" : "LETDOWN PASS"); return g_bad != 0;
}
