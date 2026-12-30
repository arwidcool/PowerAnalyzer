// knob_test - the front panel screens with the knob alone (turn, push, long push), on the harness of panel_test.
//   knob_test FONTS.BIN              every page, place, value, question reached, changed and left; safety; random input
//   knob_test FONTS.BIN shots DIR    pictures with the frame and the edit marks
//   knob_test FONTS.BIN tasks        detents and pushes of ten common tasks
// Hard rules checked after every single event: the output goes on only by an answered question, the set voltage and the
// current limit change only by a push that ends an edit of that very number.
#define main panel_main
#include "panel_test.cpp"
#undef main

#include <map>
#include <set>

enum { aBar = 0, aV, aI, aRow, aPlot, aLive, aList, aSide, aTab, aCharge, aEnergy, aAvg };                                 // PanelScreen At
enum { eNone = 0, eStep, eType, ePct, eOpt, eAsk, eSpan, eCur, eList };                              // Ed
enum { pHome = 0, pGraph, pStats, pLog, pSource, pSweep, pLimits, pIo, pSystem, pBatt, pMeas, pDisp, pPanel, pNet, pUnit };
enum { qOut = 0, qRun, qReset, qTotals, qLog, qZero, qBatt };
enum { fV = 0, fI };
static const char *const kPg[] = {"home", "graph", "stats", "log", "source", "sweep", "limits", "io", "system", "battery", "measurement", "display", "panel", "network", "unit"};

static int g_det, g_push, g_long;   // what the hand did
static std::string g_err;
static PanelScreen::Where at() { return PanelScreen::where(); }

// One event with the hard rules around it.
static void event(uint8_t kind, uint8_t id, int8_t v) {
  const PanelScreen::Where w = at(); const Set s = core.st.set; const bool on = core.on(), sw = core.run >= 0;
  PanelScreen::key(kind, id, v); core.push();
  const bool set = kind == 2 && id == 8 && (w.ed == eStep || w.ed == eType);
  if (core.st.set.mv != s.mv && !(set && w.f == fV) && !sw && !(kind == 2 && w.ed == eAsk && (w.f == qReset || w.f == qRun))) g_err = "voltage changed outside its edit";
  if (core.st.set.ua != s.ua && !(set && w.f == fI) && !(kind == 2 && w.ed == eAsk && w.f == qReset)) g_err = "current limit changed outside its edit";
  if (core.on() && !on && !(kind == 2 && id == 8 && w.ed == eAsk && w.val == 1 && (w.f == qOut || w.f == qRun || w.f == qBatt))) g_err = "output on without its question";
  if (!g_err.empty()) { g_bad++; printf("FAIL %s: page %s, place %d/%d, edit %d/%d, event %d\n", g_err.c_str(), kPg[w.page], w.at, w.i, w.ed, w.f, kind); g_err.clear(); }
}
static void (*g_wait)(uint32_t ms) = [](uint32_t ms) { PanelScreen::tick(ms); };   // time goes by
static void click(int d) { touch(); for (int i = 0; i < abs(d); i++) { event(5, 0, d < 0 ? -1 : 1); g_det++; g_wait(100); } }
static void push() { touch(); event(1, 8, 0); g_wait(80); event(2, 8, 0); g_push++; }
static void hold(int reps = 5) { event(1, 8, 0); PanelScreen::tick(400); for (int i = 1; i <= reps; i++) { event(4, 8, 0); if (i == 4) event(3, 8, 0); PanelScreen::tick(50); } event(2, 8, 0); g_long++; }

// Turns to a place of this page. false: it is not there.
static bool to(uint8_t a, uint8_t i = 0) {
  uint8_t p[32][2]; const int n = PanelScreen::places(p); int from = -1, goal = -1; const PanelScreen::Where w = at();
  for (int k = 0; k < n; k++) { if (p[k][0] == w.at && p[k][1] == w.i) from = k; if (p[k][0] == a && p[k][1] == i) goal = k; }
  if (from < 0 || goal < 0) return false;
  click(goal - from); const PanelScreen::Where z = at(); return z.at == a && z.i == i;
}
static bool page(uint8_t p) {   // from anywhere, by turning and pushing only
  if (at().ed != eNone) hold();
  if (at().page == p) return true;
  if (p < pSource) { if (at().page >= pSource) { if (!to(aSide, 2)) return false; push(); } if (p != pHome && !(to(aTab, p) && (push(), true))) return false; if (p == pHome && at().page != pHome) { if (!to(aTab, 0)) return false; push(); } return at().page == p; }
  if (at().page < pSource) { if (!to(aTab, 4)) return false; push(); }
  if (p == pBatt) { if (!page(pSource) || !to(aRow, 12)) return false; push(); return at().page == p; }
  if (p > pBatt) { if (!page(pSystem) || !to(aRow, (uint8_t)(p - pMeas))) return false; push(); return at().page == p; }
  if (at().page != p) { if (!to(aTab, (uint8_t)(p - pSource))) return false; push(); }
  return at().page == p;
}
static void fresh(void (*before)() = nullptr) { restart(); PanelScreen::begin(&ui, fence, "1.0.0"); if (before) before(); ticks(15); PanelScreen::refresh(true); full(g_panel); PanelScreen::update(core.st); g_det = g_push = g_long = 0; }

static int g_n, g_ok;   // inventory: things, reached and changed and left by the knob
static void thing(const char *name, bool ok) { g_n++; g_ok += ok; if (!ok) g_bad++; printf("  %-4s %s\n", ok ? "ok" : "FAIL", name); if (at().ed != eNone) { hold(); if (at().ed != eNone) { g_bad++; printf("FAIL stuck in an edit after %s\n", name); } } show(name); }

// Set a list value of a row: opens, turns, is unchanged when cancelled, changed when pushed.
static bool choice(uint8_t p, uint8_t row, const uint8_t &v, int d = 1) {
  if (!page(p) || !to(aRow, row)) return false; const uint8_t was = v;
  push(); if (at().ed != eOpt && at().ed != ePct) return false; show("choice"); click(d); show("choice turned"); hold(); if (v != was || at().ed != eNone) { printf("cancel left %d for %d\n", v, was); return false; }
  push(); click(d); push(); return v != was && at().ed == eNone;
}
template <class T> static bool number(uint8_t p, uint8_t a, uint8_t row, const T &v, long step, int d) {   // one detent one step, cancel, set, one digit finer
  if (!page(p) || !to(a, row)) return false; const long was = (long)v;
  push(); if (at().ed != eStep) return false; click(d); show("number turned"); hold(); if ((long)v != was) return false;
  push(); click(d); push(); if ((long)v != was + step * d) { printf("%ld, want %ld\n", (long)v, was + step * d); return false; } show("number set");
  push(); click(d); push(); show("number set, finer"); if ((long)v != was + step * d + step / 10 * d) { printf("finer: %ld, want %ld\n", (long)v, was + step * d + step / 10 * d); return false; }
  return at().ed == eNone;
}

template <class T> static bool set(uint8_t p, uint8_t row, const T &v, long want, int d) {   // a number with no finer digit
  if (!page(p) || !to(aRow, row)) return false; push(); if (at().ed != eStep) return false; click(d); push(); if ((long)v != want) printf("%ld, want %ld\n", (long)v, want); return (long)v == want && at().ed == eNone;
}

static void settingsPages() {
  Set &s = core.st.set; fresh(); static const char *const kN[] = {"Measurement", "Display", "Front panel", "Network", "System"};
  for (int k = 0; k < 5; k++) { char b[60]; sprintf(b, "System: %s opens, long push back to its row", kN[k]); thing(b, page((uint8_t)(pMeas + k)) && (show("sub"), hold(), at().page == pSystem && at().at == aRow && at().i == k)); }
  thing("Measurement: range", choice(pMeas, 0, s.range));
  s.lowUa = 300; s.midMa = 30; core.push();
  thing("Measurement: LOW up to", set(pMeas, 1, s.lowUa, 320, 2)); thing("Measurement: MID up to", set(pMeas, 2, s.midMa, 32, 2));
  thing("Measurement: switch time read", to(aRow, 3)); thing("Measurement: readings", choice(pMeas, 4, s.average)); thing("Measurement: hide current peak", choice(pMeas, 5, s.hide));
  thing("Measurement: zero, asks", page(pMeas) && to(aRow, 6) && (push(), at().ed == eAsk) && (push(), core.zeros[0] == 1));
  thing("Measurement: auto-zero at start", choice(pMeas, 7, s.startZero));
  thing("Display: theme", choice(pDisp, 0, s.look)); s.look = 0; core.push(); thing("Display: charge and energy", choice(pDisp, 1, s.units));
  thing("Front panel: brightness", choice(pPanel, 0, s.backlight)); thing("Front panel: keys pressed", choice(pPanel, 1, s.keyLights)); thing("Front panel: keys at rest", choice(pPanel, 2, s.keyRest)); thing("Front panel: sound", choice(pPanel, 3, s.volume));
  s.keyRest = 5; core.push(); thing("Front panel: keys at rest from 5 to 0 %, 1 % a step", page(pPanel) && to(aRow, 2) && (push(), click(-1), s.keyRest == 4) && (click(-1), click(-1), click(-1), click(-1), push(), s.keyRest == 0));
  thing("Front panel: keys at rest up again, 5 % a step over 10", page(pPanel) && to(aRow, 2) && (push(), [&] { for (int k = 0; k < 12; k++) click(1); }(), push(), s.keyRest == 20));
  thing("Front panel: startup intro", choice(pPanel, 4, s.introOff)); thing("Front panel: fan", choice(pPanel, 5, s.fan)); thing("Front panel: key theme", choice(pPanel, 6, s.keyTheme));
  { const uint32_t was = core.st.flags & kInputsOn; thing("Front panel: logic port", page(pPanel) && to(aRow, 7) && (push(), click(1), push(), (core.st.flags & kInputsOn) != was)); }
  thing("Front panel: trigger port", choice(pPanel, 8, s.trigPort));
  thing("Front panel: pulse delay", set(pPanel, 9, s.pulseDelayUs, 20, 2)); thing("Front panel: pulse width", set(pPanel, 10, s.pulseWidthUs, 120, 2));
  s.trigPort = 2; core.push(); thing("Front panel: send pulse", page(pPanel) && to(aRow, 11) && (push(), core.pulses == 1));
  thing("Network: address", choice(pNet, 4, s.dhcp)); thing("Network: ports read", to(aRow, 8));
  thing("System: serial and input read", page(pUnit) && to(aRow, 3));
  thing("System: restart asks first", to(aRow, 4) && (push(), at().ed == eAsk) && (push(), core.reboots == 0) && (push(), click(1), push(), core.reboots == 1));
  thing("System: factory reset asks first", to(aRow, 5) && (push(), at().ed == eAsk) && (push(), core.facts == 0) && (push(), click(1), push(), core.facts == 1));
}

// A train of short pulses as the 1 ms steps bring it: 4.2 uA with the noise of LOW, every 50 ms 120 mA for 10 us with OUT+ 40 mV down.
static uint32_t g_t; static bool g_pulses = true;
static void train(int n, bool pulses = true) {
  g_pulses = pulses; core.load = pulses ? "train" : "quiet";
  for (int k = 0; k < n; k++) {
    const bool p = pulses && ++g_t % 50 == 0; const int64_t noise = 1800000 + rand() % 800000;
    ms(core.on() ? 3300000 : 0, core.on() ? p ? 1204200 : 4200 : 0, false, 1, core.on() ? noise / 1000 : 0, core.on() ? p ? 118795800 : noise / 1000 : 0, core.on() ? p ? 40000 : 300 : 0, core.on() ? 300 : 0);
    PanelScreen::tick(1); if (k % 100 == 99) core.tick(); if (k % 16 == 15) show("train");
  }
}
static bool text(const char *s) { show(s); return PanelScreen::find(s) != nullptr; }
static bool finds(const char *s) { if (text(s)) return true; printf("no '%s' on %s\n", s, PanelScreen::page()); return false; }

static void graphNumbers() {   // the number now, the mean, the last one; pause; the value under a cursor; peaks of single readings
  using namespace PanelData; const auto want = [](const char *n, bool ok) { g_n++; g_ok += ok; g_bad += !ok; printf("  %-4s %s\n", ok ? "ok" : "FAIL", n); show(n); };   // stays in an edit, thing() leaves it
  const auto word = [](const char *s) { show(s); return PanelScreen::shows(s); };
  const auto alone = g_wait; g_wait = [](uint32_t t) { train((int)t); };   // the steps come while the hand turns
  fresh(); core.output(true); page(pGraph); train(20500);
  want("Graph: the numbers are the newest reading", word("Now") && PanelScreen::shows("28.2 \xC2\xB5" "A") && !word("Avg"));
  const auto places = [] { uint8_t p[32][2]; const int n = PanelScreen::places(p); for (int k = 0; k + 1 < n; k++) if (p[k][0] == aLive) return p[k + 1][0] == aAvg; return false; };
  want("Graph: Now or Avg is the stop after Live", places() && to(aAvg) && at().at == aAvg);
  core.st.set.mv = 5000; core.push(); train(100);
  want("Graph: 5 V set: Now says it at once, Avg does not", word("5.000 V") && (push(), word("Avg") && !PanelScreen::shows("5.000 V") && finds("3.3") && at().at == aAvg));
  want("Graph: pushed again, Now", (push(), word("Now")) && word("5.000 V")); core.st.set.mv = 3300; core.push(); train(20500);
  // the single readings: a pulse of 10 us is 1.2 mA as a 1 ms mean, 120 mA as a reading
  { Stat s = stat(2, kI); want("Graph: highest is the single reading, 120 mA", llabs(s.hi - 120000000) < 100000); s = stat(2, kV); want("Graph: lowest voltage is the single reading, 3.26 V", llabs(s.lo - 3260000000ll) < 300000); s = stat(2, kP); want("Graph: highest power, that current times the voltage of its ms", llabs(s.hi - 396000000) < 500000); }
  page(pStats); want("Stats: MAX of 20 s is 120 mA", ([] { for (int i = 0; i < 6 && !PanelScreen::shows("20 s"); i++) { to(aSide, 1); push(); show("stats"); } return finds("119.99"); })());
  // pause: by the word, by the key, and what stays
  page(pGraph); want("Graph: a push on Live pauses", to(aLive) && (push(), held(0) && held(1) && held(2) && held(3)) && finds("Push: live") && word("Last") && !text("PAUSED"));
  click(1); want("Graph: Paused is said once", finds("Paused") && !text("PAUSED") && !text("Push:") && word("0 s"));
  { const uint16_t n0 = count(0, true), n1 = count(1, true), n2 = count(2, true); const auto plot = [] { std::vector<uint16_t> v; for (int y = 33; y < 252; y++) for (int x = 106; x < 377; x++) v.push_back(g_panel[(size_t)(y * 480 + x)]); return v; }; const auto pic = plot(); train(3000); show("paused"); want("Graph: paused, the picture stands still", pic == plot()); PanelScreen::tick(2000); show("no steps"); want("Graph: ... and when no steps come any more", pic == plot());
    core.st.set.mv = 5000; core.push(); train(1000); want("Graph: paused, the number is the last one before it", word("3.300 V") && !PanelScreen::shows("5.000 V")); core.st.set.mv = 3300; core.push();
    to(aPlot); push(); click(-1); show("2 s"); want("Graph: paused, zoomed to 2 s", word("-2 s") && held(1) && word("Last") && finds("Paused")); push(); push(); click(-1); show("200 ms"); want("Graph: paused, zoomed to 200 ms", word("-200 ms") && held(0)); click(2); push(); show("20 s again");
    want("Graph: paused, nothing lost by the zoom", pic == plot() && count(0, true) == n0 && count(1, true) == n1 && count(2, true) == n2); }
  want("Graph: a push on Paused goes live", to(aLive) && (push(), !held(0) && !held(1) && !held(2) && !held(3)) && word("Now"));
  want("Graph: the . key pauses and goes live", (::press("."), held(2)) && (::press("."), !held(2)));
  fresh(); core.output(true); page(pGraph); to(aLive); PanelData::reset(); train(300); push(); want("Graph: paused in its first second, the 10 min window too", held(3) && held(2)); train(3000); want("Graph: ... and it stays", count(3, false) == 0 && held(3)); push(); want("Graph: ... until live", !held(3) && !held(2));
  // the cursor: every point, its own readings, its time
  fresh(); core.output(true); page(pGraph); train(20500); to(aPlot); push(); click(-1); push();   // 2 s: 8 ms a point, a pulse in every sixth
  to(aSide, 2); push(); want("Graph: cursor A pauses, its time is on its key", held(1) && at().ed == eCur && word("-1.400 s"));
  { std::set<std::string> times; int high = 0, low = 0, moved = 0; for (int k = 0; k < 90; k++) click(-1); show("left end"); want("Graph: the cursor reaches the oldest point", word("-1.992 s"));
    for (int k = 0; k < 249; k++) { PanelScreen::tick(300); event(5, 0, 1); show("cursor"); for (int m = 1992; m >= 0; m -= 8) { char b[20]; sprintf(b, m ? "-%d.%03d s" : "%d.%03d s", m / 1000, m % 1000); if (PanelScreen::shows(b)) { times.insert(b); moved++; break; } } high += PanelScreen::shows("120 mA"); low += PanelScreen::shows("3.260 V"); }
    printf("  %d places of the cursor on the way right, 120 mA at %d of them, 3.260 V at %d\n", (int)times.size(), high, low);
    for (int m = 0; m < 1992; m += 8) { char b[20]; sprintf(b, m ? "-%d.%03d s" : "%d.%03d s", m / 1000, m % 1000); if (!times.count(b)) printf("  never at %s\n", b); }
    want("Graph: every point of 2 s has its own place", times.size() == 249 && moved == 249); want("Graph: 40 pulses under it, voltage dips too", high >= 39 && high <= 41 && low == high); }
  want("Graph: a fast turn crosses the window in under 40 detents", ([] { PanelScreen::tick(400); int n = 0; while (n < 300) { PanelScreen::tick(12); event(5, 0, -1); n++; show("fast"); if (PanelScreen::shows("-1.992 s")) break; } printf("  %d detents\n", n); return n < 40; })());
  fresh(); core.output(true); page(pGraph); train(20500); to(aAvg); push(); to(aSide, 2); push(); want("Graph: with Avg the cursor gives the mean of its point", word("-14.0 s") && !PanelScreen::shows("120 mA") && finds("Peak 120 mA"));
  // the relay open and the unit zeroing itself: the steps say 0, as Home
  fresh(); page(pGraph); train(3000); want("Graph: output off, 0 on the graph as on Home", stat(1, kV).hi < 1000000 && ([] { Sample x{}; return sampleAt(1, true, 10, kV, x) && x.hi == 0; })());
  g_wait = alone;
}

static void walk() {
  Set &s = core.st.set; printf("everything on the screens, by the knob alone\n");
  fresh(); core.st.set.discharge = 0;
  thing("Home: set voltage", number(pHome, aV, 0, s.mv, 100, 2));
  thing("Home: current limit", number(pHome, aI, 0, s.ua, 10000, -2));
  thing("Home: output on", (page(pHome), to(aBar), push(), show("ask"), click(1), show("ask yes"), push(), core.on()));
  thing("Home: output off", (push(), !core.on()));
  thing("Home: quick zero", (to(aSide, 2), push(), push(), core.zeros[0] == 1));
  thing("Home: full zero", (to(aSide, 2), push(), click(1), push(), core.zeros[1] == 1));
  core.st.flags |= kZeroed; core.push(); thing("Home: zero taken off", (to(aSide, 2), push(), core.zeros[0] == 2)); core.st.flags &= ~(uint32_t)kZeroed; core.push();
  core.trip = FAULT_ILIM_TRIP; ticks(20); thing("Trip: frame on it, one push clears", at().at == aBar && (show("trip"), push(), core.trip == 0));
  core.trip = FAULT_OVP; ticks(20); thing("Trip: CLEAR TRIP on Home", (to(aSide, 0) && (push(), core.trip == 0)));
  core.trip = FAULT_OVP; ticks(20); thing("Trip: CLEAR TRIP on Limits", (page(pLimits) && to(aSide, 0) && (push(), core.trip == 0)));
  core.trip = FAULT_SUPPLY_DROP; ticks(20); thing("Trip that stays: every page still opens", (page(pSystem) && page(pLog) && page(pGraph) && page(pHome))); core.trip = 0; ticks(20);
  core.dist = true; ticks(2); thing("Disturbed: output still reached", (page(pHome) && to(aBar) && (show("disturbed"), push(), at().ed == eAsk))); core.dist = false; ticks(2);
  for (uint8_t p = 0; p < 9; p++) { char b[60]; sprintf(b, "Page %s: there and back by turning and pushing", kPg[p]); const bool a = page(p); show(b); thing(b, a && page(pHome)); }
  for (uint8_t p = 1; p < 9; p++) { char b[60]; sprintf(b, "Page %s: a long push goes Home", kPg[p]); const bool a = page(p); hold(); thing(b, a && at().page == pHome); }

  // Graph: what is changed shows in the picture
  const auto differs = [](void (*f)()) { static std::vector<uint16_t> was; show("before"); was = g_panel; f(); show("after"); return was != g_panel; };
  thing("Graph: trace", page(pGraph) && to(aSide, 0) && differs(push)); push(); push(); push();
  thing("Graph: scale", page(pGraph) && to(aSide, 1) && differs(push)); push();
  thing("Graph: time span", page(pGraph) && to(aPlot) && (push(), at().ed == eSpan) && differs([] { click(-1); }) && (push(), at().ed == eNone));
  thing("Graph: cursor A moves", page(pGraph) && to(aSide, 2) && (push(), at().ed == eCur) && differs([] { click(3); }) && (push(), at().ed == eNone));
  thing("Graph: cursor B moves", to(aSide, 2) && (push(), at().ed == eCur) && differs([] { click(-3); }) && (push(), at().ed == eNone));
  thing("Graph: cursors off", to(aSide, 2) && differs(push) && at().ed == eNone);
  thing("Graph: live again, pause, live", page(pGraph) && PanelData::held(2) && to(aLive) && (push(), !PanelData::held(2)) && to(aLive) && (push(), PanelData::held(2)) && to(aLive) && (push(), !PanelData::held(2)));
  thing("Stats: what is shown", page(pStats) && to(aSide, 0) && differs(push));
  thing("Stats: over what time", page(pStats) && to(aSide, 1) && differs(push));
  core.output(true); ticks(5); core.output(false); ticks(2);
  core.output(true); ticks(60);
  thing("Home: energy reset by one push, charge stays", page(pHome) && to(aEnergy) && core.e > 0 && core.q > 0 && (show("home-energy"), push(), core.e == 0 && core.tt == 0 && core.q > 0));
  { const int c0 = g_push; ticks(30); thing("Stats: the charge by itself, energy stays", page(pStats) && ([] { for (int i = 0; i < 6 && !to(aCharge); i++) { to(aSide, 1); push(); } return at().at == aCharge; })() && core.q > 0 && (show("stats-charge"), push(), core.q == 0 && core.e > 0) && g_push > c0); }
  ticks(30); thing("Stats: the energy by itself", to(aEnergy) && core.e > 0 && (push(), core.e == 0 && core.q > 0));
  ticks(5); core.output(false); ticks(2); page(pStats); to(aSide, 1); push();   // as before: output off, a window
  thing("Stats: reset totals", page(pStats) && to(aSide, 2) && (push(), push(), core.tt > 0) && (push(), click(1), push(), core.tt == 0));
  for (int i = 0; i < 6; i++) { core.output(true); ticks(1); core.output(false); ticks(1); }
  thing("Log: scroll", page(pLog) && to(aList) && (push(), at().ed == eList) && differs([] { click(2); }) && (push(), at().ed == eNone));
  thing("Log: top", to(aSide, 2) && differs(push));
  thing("Log: filter", to(aSide, 0) && differs(push)); push();
  thing("Log: clear", to(aSide, 1) && (push(), push(), true) && (push(), click(1), differs(push)));

  thing("Source: set voltage", number(pSource, aRow, 0, s.mv, 100, 3));
  thing("Source: current limit", number(pSource, aRow, 1, s.ua, 10000, 3));
  thing("Source: at the limit, fold back", choice(pSource, 2, s.atLimit));
  s.atLimit = 1; core.push(); { const uint16_t was = s.limitMs; thing("Source: turn off, and its delay", page(pSource) && to(aRow, 2) && (push(), click(1), push(), s.atLimit == 2) && (show("delay"), click(1), push(), s.limitMs != was && at().ed == eNone)); }
  thing("Source: over-voltage trip", number(pSource, aRow, 11, s.ovpMv, 1000, -2));
  thing("Source: range", choice(pSource, 10, s.range)); thing("Source: sense", choice(pSource, 3, s.sense)); thing("Source: auto discharge", choice(pSource, 7, s.discharge));
  core.output(true); ticks(5); thing("Source: output relay, closed", choice(pSource, 4, s.relay)); thing("Source: charge first", choice(pSource, 5, s.chargeFirst)); core.output(false); ticks(2);
  thing("Source: discharge relay", choice(pSource, 6, s.disRelay));
  thing("Source: discharge time", set(pSource, 8, s.disMs, 8000, -2));
  s.disRelay = 0; core.push(); thing("Source: discharge now asks first", page(pSource) && to(aRow, 9) && (push(), at().ed == eAsk) && (push(), !s.disRelay) && (push(), click(1), show("discharge?"), push(), s.disRelay == 1)); s.disRelay = 0; core.push();

  // battery mode: seen and left from Home and from Source, set from its page (owner 12-27), as the app's battery
  const auto batt = [](uint8_t b) { fakeBatt(0, 1, 8000); core.st.battUah = 12340; core.st.batt = b; core.output(true); core.push(); ticks(2); };
  thing("Battery: SOURCE row opens its page", page(pSource) && to(aRow, 12) && (push(), at().page == pBatt)); hold();
  thing("Battery: a type from the list", page(pBatt) && to(aRow, 0) && (push(), at().ed == eOpt) && (click(3), show("list"), push(), core.st.battSet == 1 && core.st.battMv[20] == 3530));
  thing("Battery: list, hold leaves it", page(pBatt) && to(aRow, 0) && (push(), click(-2), hold(), core.st.battMv[20] == 3530 && at().ed == eNone));
  thing("Battery: cells", number(pBatt, aRow, 1, core.st.battMv[20], 3530, 2) || core.st.battMv[20] > 3530);
  thing("Battery: start charge", page(pBatt) && to(aRow, 2) && (push(), at().ed == eStep) && (click(-5), push(), core.st.battStart < 8000));
  thing("Battery: capacity", set(pBatt, 3, core.st.set.battCapUah, core.st.set.battCapUah + 200000, 2)); thing("Battery: resistance", set(pBatt, 4, core.st.set.battResUohm, core.st.set.battResUohm + 20000 * (core.st.battMv[20] / 3530), 2));
  thing("Battery: cut-off", page(pBatt) && to(aRow, 5) && (push(), at().ed == eStep) && (click(1), push(), at().ed == eNone));
  thing("Battery: drain speed", choice(pBatt, 6, core.st.set.battSpeed)); thing("Battery: when empty", choice(pBatt, 7, core.st.set.battEmpty));
  thing("Battery: START asks first", page(pBatt) && to(aSide, 0) && (push(), push(), core.st.batt == kBattOff) && (push(), click(1), show("start?"), push(), core.st.batt == kBattRuns && core.on()));
  batt(kBattRuns); thing("Battery: the voltage on Home opens its page", page(pHome) && to(aV) && (show("battery home"), push(), at().page == pBatt) && (show("battery page"), true));
  thing("Battery: PAUSE", to(aSide, 1) && (push(), core.st.batt == kBattPaused)); thing("Battery: RESUME", to(aSide, 1) && (push(), core.st.batt == kBattRuns));
  thing("Battery: set charge, 1 % and 0.1 %", number(pBatt, aRow, 0, core.st.battSoc, 100, 3));
  thing("Battery: other battery, cancel", page(pBatt) && to(aRow, 1) && (push(), to(aRow, 0)) && (to(aSide, 1), push(), to(aRow, 1)) && core.st.batt == kBattRuns);
  thing("Battery: other battery, start", page(pBatt) && to(aRow, 1) && (push(), to(aRow, 0)) && (push(), click(1), push(), core.st.batt == kBattRuns && core.st.battMv[20] == 4200) && to(aSide, 0) && (push(), click(1), push(), core.st.batt == kBattRuns && core.st.battMv[20] != 4200));
  batt(kBattRuns); thing("Battery: STOP, output off", page(pBatt) && to(aSide, 0) && (push(), core.st.batt == kBattOff && !core.on())); show("battery off");
  { const uint32_t was = s.mv; batt(kBattRuns); thing("Battery: a fixed voltage ends it, past Other battery", page(pBatt) && to(aRow, 1) && (push(), to(aRow, 8)) && (push(), at().ed == eStep) && (click(2), push(), s.mv == was + 200 && core.st.batt == kBattOff && core.on())); }
  batt(kBattRuns); core.output(false); ticks(2); thing("Battery: waits with the output off, on again it goes on", core.st.batt == kBattWaits && page(pBatt) && (show("waits"), to(aBar)) && (push(), click(1), push(), core.on() && core.st.batt == kBattRuns));
  thing("Battery: Source voltage opens its page too", page(pSource) && to(aRow, 0) && (push(), at().page == pBatt)); batt(kBattEmpty); thing("Battery: empty, new charge", page(pBatt) && (show("empty"), to(aRow, 0)) && (push(), click(3), push(), core.st.batt == kBattRuns)); thing("Battery: long push goes Home", page(pBatt) && (hold(), at().page == pHome));
  core.st.batt = kBattOff; core.output(false); core.push();

  thing("Sweep: a step's kind, voltage and time", page(pSweep) && to(aRow, 1) && (push(), click(-1), push(), show("volts"), click(2), push(), show("time"), click(1), push(), at().ed == eNone) && ui.sweep[1].ramp == 0 && ui.sweep[1].mv == 4400 && ui.sweep[1].ms == 6000);
  thing("Sweep: a voltage to 10 mV", to(aRow, 1) && (push(), push(), click(3), push(), push(), ui.sweep[1].mv == 4430));
  thing("Sweep: add a step", to(aRow, 0) && (push(), click(2), show("add"), push(), ui.sweepN == 5) && at().i == 1);
  thing("Sweep: delete a step", to(aRow, 1) && (push(), click(-1), show("delete"), push(), ui.sweepN == 4));
  thing("Sweep: ADD at the end", to(aSide, 1) && (push(), ui.sweepN == 5));
  thing("Sweep: run, asks first", to(aSide, 0) && (push(), push(), core.run < 0 && !core.on()) && (push(), click(1), show("run?"), push(), core.run >= 0 && core.on())); ticks(3);
  thing("Sweep: stop", to(aSide, 0) && (push(), core.run < 0 && !core.on()));

  thing("Limits: over-voltage", number(pLimits, aRow, 0, s.ovpMv, 1000, 1)); thing("Limits: current limit", number(pLimits, aRow, 7, s.ua, 10000, 1));
  thing("Limits: over-current trip", number(pLimits, aRow, 1, s.overMa, 10, -2)); thing("Limits: trip delay", set(pLimits, 2, s.overUs, 7000, 2));
  s.ldoMw = 3000; core.push(); thing("Limits: LDO power", number(pLimits, aRow, 4, s.ldoMw, 1000, 1)); thing("Limits: short guard", choice(pLimits, 3, s.guard));
  thing("Limits: voltage ceiling", number(pLimits, aRow, 5, s.maxMv, 100, -2)); thing("Limits: current ceiling", number(pLimits, aRow, 6, s.maxUa, 100000, -1));
  thing("Limits: input read", to(aRow, 8)); thing("Limits: last fault read", to(aRow, 9));

  thing("I/O: arm at the row", page(pIo) && to(aRow, 0) && (push(), (core.st.flags & kArmed) != 0)); thing("I/O: STOP", to(aSide, 0) && (push(), !(core.st.flags & kArmed)));
  thing("I/O: source", choice(pIo, 1, s.trigSrc)); thing("I/O: edge", choice(pIo, 2, s.trigFall)); thing("I/O: before trigger", choice(pIo, 3, s.trigPre));
  thing("I/O: inputs off and on", to(aSide, 1) && (push(), !(core.st.flags & kInputsOn)) && (push(), (core.st.flags & kInputsOn) != 0));
  core.st.flags ^= kHit; core.push(); ticks(620);
  thing("Graph: a held window goes live", page(pGraph) && PanelData::held(1) && to(aLive) && (show("held"), push(), !PanelData::held(1)));
  core.st.flags ^= kHit; core.push(); ticks(620); thing("Stats: a held window goes live", page(pStats) && PanelData::held(1) && to(aLive) && (show("held"), push(), !PanelData::held(1)));

  thing("System: the pages open from their rows", page(pSystem) && to(aRow, 4));
  s.keyTheme = 5; core.push(); thing("System: reset all, asks first", to(aSide, 0) && (push(), push(), s.keyTheme == 5) && (push(), click(1), show("reset?"), push(), s.keyTheme == 0));
  printf("inventory: %d of %d by the knob alone\n", g_ok, g_n);
}

static void safety() {
  const auto want = [](const char *n, bool ok) { g_bad += !ok; printf("  %-4s %s\n", ok ? "ok" : "FAIL", n); };
  printf("safety\n"); Set &s = core.st.set;
  fresh(); core.output(true); core.push(); click(3); click(-9); want("turning on Home changes nothing", s.mv == 3300 && s.ua == 500000 && core.on());
  // The owner's two, 12-27: the frame stays on the bottom row, and SET V and SET I are places.
  fresh(); for (uint8_t i = 1; i < 4; i++) { to(aTab, i); push(); char b[80]; sprintf(b, "%s opened: the frame stays on it", kPg[i]); want(b, at().page == i && at().at == aTab && at().i == i); }
  click(-3); push(); want("three clicks left along the row and a push: Home", at().page == pHome && at().at == aTab && at().i == 0);
  push(); want("pushed again: into the page, the field used last", at().page == pHome && (at().at == aV || at().at == aI));
  to(aTab, 4); push(); want("SETUP opened: on its first page's button", at().page == pSource && at().at == aTab && at().i == 0);
  for (uint8_t i = 1; i < 5; i++) { click(1); push(); char b[80]; sprintf(b, "%s: one click and a push from the one before", kPg[pSource + i]); want(b, at().page == pSource + i && at().at == aTab && at().i == i); }
  fresh(); want("SET V reached", to(aSide, 0)); push(); click(1); push(); want("... changes the voltage, back on SET V", s.mv == 3400 && at().at == aSide && at().i == 0);
  want("SET I reached", to(aSide, 1)); const uint32_t was = s.ua; push(); click(1); push(); want("... changes the limit, back on SET I", s.ua != was && at().at == aSide && at().i == 1);
  push(); click(5); hold(); want("... a long push leaves it unchanged", at().ed == eNone && at().at == aSide && at().i == 1);
  fresh(); core.output(true); core.push(); click(3); click(-9);
  want("... and stops at the output, left end", at().at == aBar); click(60); want("right end is SETUP", at().at == aTab && at().i == 4);
  push(); click(60); want("... and SYSTEM", at().at == aTab && at().i == 4);
  for (uint8_t p = 0; p < 9; p++) { core.output(true); core.push(); page(p); to((uint8_t)(p == pGraph ? aPlot : p < pSource ? aSide : aRow), p == pHome ? 2 : 0); click(-40); push(); char b[80]; sprintf(b, "output off from %s: turn left to the end, push", kPg[p]); want(b, !core.on()); }
  for (uint8_t p = 0; p < 9; p++) { core.output(true); core.push(); page(p); hold(23); char b[80]; sprintf(b, "output off from %s: hold 1.5 s", kPg[p]); want(b, !core.on()); }
  fresh(); core.output(true); core.push(); to(aV); push(); click(5); hold(22); want("held 1.45 s in an edit: cancelled, output stays on", core.on() && s.mv == 3300);
  push(); click(5); hold(23); want("held 1.5 s in an edit: off, voltage unchanged", !core.on() && s.mv == 3300);
  fresh(); to(aBar); push(); push(); want("two pushes on the output: still off", !core.on()); push(); PanelScreen::tick(31000); want("the question goes away by itself", at().ed == eNone && !core.on());
  fresh(); push(); click(4); PanelScreen::tick(31000); PanelScreen::tick(1); push(); want("a forgotten edit is dropped", s.mv == 3300 && at().ed == eStep); hold();
  fresh(); push(); event(1, 8, 0); event(5, 0, 1); event(2, 8, 0); want("a detent while pushing does not count", s.mv == 3300);
  { // the frame goes after 5 s, the first touch shows it where it was and does nothing else
    const auto pic = []() { PanelScreen::tick(1); show("knob frame"); return g_panel; };
    fresh(); click(1); PanelScreen::tick(2000); const auto on = pic(); const auto a = at().at; PanelScreen::tick(2800); want("the frame is there at 4.9 s", pic() == on); PanelScreen::tick(300); const auto off = pic(); want("and gone after 5 s", off != on);
    event(5, 0, 1); want("a turn brings it back where it was", at().at == a && pic() == on); click(1); want("the next turn moves it", at().at != a); click(-1);
    PanelScreen::tick(5100); (void)pic(); event(1, 8, 0); PanelScreen::tick(80); event(2, 8, 0); want("a push brings it back and opens nothing", at().at == a && at().ed == eNone && pic() == on); push(); want("the next push opens", at().ed != eNone); PanelScreen::tick(6000); want("it stays in an edit", pic() != off && at().ed != eNone); hold();
    fresh(); core.output(true); core.push(); PanelScreen::tick(5100); hold(23); core.push(); want("held on, it switches the output off, also when away", !core.on());
    fresh(); PanelScreen::tick(5100); const auto o2 = pic(); press("ENTER"); want("ENTER works as before the knob was used", at().at == aV); (void)o2; }
  fresh(); event(1, 8, 0); PanelScreen::tick(600); click(1); want("a lost release does not stop the knob", at().at == aI);
  fresh(); click(1); core.trip = FAULT_OVP; core.push(); want("a trip under a moving hand leaves the frame", at().at == aI); core.trip = 0; core.push();
  // the way back when a commands ring is full
  fresh(); core.output(true); core.push(); to(aBar); for (int i = 0; i < 8; i++) { ui.cmd[ui.wr & 7].op = kNone; ui.wr = ui.wr + 1; } PanelScreen::key(1, 8, 0); PanelScreen::key(2, 8, 0); core.push(); PanelScreen::tick(1); core.push(); want("off waits for room in the ring", !core.on());
}

static void speed() {   // one detent one step at any slow speed, never a jump of more than one step more
  const auto spin = [](int n, uint32_t ms, int &most) { fresh(); core.st.set.mv = 0; core.push(); push(); int32_t was = 0; int jump = 0; most = 0; for (int i = 0; i < n; i++) { PanelScreen::tick(ms); event(5, 0, 1); const int st = (at().val - was) / 100; was = at().val; if (st > most + 1 && i) jump++; if (st > most) most = st; } if (jump) { g_bad++; printf("FAIL jump\n"); } return at().val; };
  printf("turning speed, set voltage from 0 V, 0.1 V a step\n"); int m;
  for (uint32_t ms : {250u, 150u, 100u, 80u, 65u, 60u, 50u, 40u, 30u, 20u, 15u}) { const int v = spin(30, ms, m); printf("  a detent every %3u ms (%4.1f turns a second): 30 detents = %5.1f V, at most %d steps a detent\n", ms, 1000. / ms / 30, v / 1000., m); if (ms >= 60 && v != 3000) { g_bad++; printf("FAIL slow turning must be 1 step\n"); } }
}

static void keysToo() {   // knob and keys mixed
  const auto want = [](const char *n, bool ok) { g_bad += !ok; printf("  %-4s %s\n", ok ? "ok" : "FAIL", n); }; Set &s = core.st.set;
  printf("knob and keys together\n");
  fresh(); ::press("SIDE1"); click(2); push(); want("SET V, turn, push", s.mv == 3500);
  ::press("5"); push(); want("type 5, push", s.mv == 5000);
  click(1); ::press("ENTER"); click(-1); ::press("ENTER"); want("frame on the limit, ENTER, turn, ENTER", s.ua == 490000);
  ::press("SIDE2"); want("SET I takes the frame along", at().at == aI && at().ed == eStep); ::press("SIDE3"); want("CANCEL", at().ed == eNone);
  ::press("SOFT5"); want("SETUP key: frame on a row", at().at == aRow); ::press("SIDE1"); want("EDIT opens it", at().ed == eStep); hold(); click(1); ::press("2"); ::press("0"); push(); want("row under the frame, type, push", s.ua == 20000);
  ::press("SIDE3"); ::press("SOFT2"); ::press("SIDE3"); click(2); want("CURSOR key: the knob moves it", at().ed == eCur); ::press("ENTER"); want("ENTER ends it", at().ed == eNone && at().at == aSide);
  ::press("SOFT1"); to(aBar); push(); ::press("SIDE1"); want("a key in a question drops it", at().ed == eStep && !core.on()); ::press("SIDE3");
  to(aBar); push(); click(1); ::press("ENTER"); want("ENTER answers", core.on());
}

static void random(uint32_t seed, long n) {
  static const uint32_t kMs[] = {5, 20, 60, 150, 400};   // the knob alone, nothing may get stuck
  fresh(); srand(seed); std::set<int> pages; std::set<int> places; long onN = 0, tripN = 0; const char *const L[] = {"sensor", "r1k", "r10", "short"};
  for (long i = 0; i < n; i++) {
    const int k = rand() % 100; const uint32_t ms = kMs[rand() % 5]; PanelScreen::tick(ms); if (rand() % 6 == 0) core.tick();
    if (k < 68) { const int d = rand() % 2 ? 1 : -1; for (int j = rand() % 6; j >= 0; j--) { event(5, 0, (int8_t)d); PanelScreen::tick(ms); } } else if (k < 95) push(); else if (k < 98) hold(); else if (k < 99) hold(23); else event((uint8_t)(1 + rand() % 4), 8, 0);
    if (rand() % 400 == 0) { core.trip = FAULT_OVP; core.output(false); tripN++; core.push(); } if (rand() % 500 == 0) core.load = L[rand() % 4]; if (rand() % 900 == 0) { core.st.flags ^= kHit; core.push(); } if (rand() % 700 == 0) { fakeBatt(rand() % 9, 1, (uint16_t)(rand() % 10001)); core.st.batt = (uint8_t)(rand() % 4); core.push(); }
    if (rand() % 900 == 0) g_cardWhy = (BattFile::Why)(BattFile::kOk + rand() % 5);
    const PanelScreen::Where w = at(); pages.insert(w.page); places.insert(w.page * 1000 + w.at * 20 + w.i); onN += core.on();
    if (rand() % 25 == 0) { char b[60]; sprintf(b, "random %u, %ld", seed, i); if (!show(b) && getenv("KNOB_PIC")) { std::vector<uint8_t> rgb(480 * 320 * 3); for (size_t j = 0; j < g_full.size(); j++) { const uint16_t c = g_full[j]; rgb[j * 3] = (uint8_t)((c >> 11) * 8); rgb[j * 3 + 1] = (uint8_t)(((c >> 5) & 63) * 4); rgb[j * 3 + 2] = (uint8_t)((c & 31) * 8); } png_write_rgb(getenv("KNOB_PIC"), 480, 320, rgb.data()); printf("range %d, load %s\n", core.st.set.range, core.load.c_str()); } }
    if (rand() % 200 == 0) { event(2, 8, 0); hold(); hold(); hold(); if (at().page != pHome || at().ed != eNone) { g_bad++; printf("FAIL three long pushes do not end on Home\n"); } }
    if (g_bad > 10) return;
  }
  printf("  seed %u: %ld inputs, %d pages, %d places, output on %ld, trips %ld\n", seed, n, (int)pages.size(), (int)places.size(), onN, tripN); CHECK(pages.size() == 15);
}

static void tasks() {
  printf("| Task | Detents | Pushes | Long |\n|---|---|---|---|\n");
  const auto row = [](const char *n, bool ok) { if (!ok) g_bad++; printf("| %s | %d | %d | %d |%s\n", n, g_det, g_push, g_long, ok ? "" : " FAIL"); };
  const auto off = [] { core.st.set.mv = 0; core.st.set.ua = 500000; }; Set &s = core.st.set;
  const auto spinTo = [](long want) { while (at().val != want) { const long left = want - at().val; PanelScreen::tick(labs(left) > 900 * (want > 20000 ? 100 : 1) ? 25 : 120); event(5, 0, left > 0 ? 1 : -1); g_det++; } };   // quick, slow near the end
  fresh(off); push(); spinTo(3300); push(); row("Set 3.3 V from 0 V", s.mv == 3300);
  fresh(off); to(aI); push(); spinTo(100000); push(); row("Set the limit to 100 mA from 500 mA", s.ua == 100000);
  fresh(off); to(aBar); push(); click(1); push(); row("Output on", core.on());
  g_det = g_push = 0; push(); row("Output off again", !core.on());
  fresh(off); push(); spinTo(3300); push(); push(); click(4); push(); push(); click(5); push(); row("Set 3.345 V from 0 V", s.mv == 3345);
  fresh(off); to(aTab, 1); push(); row("Look at the graph", at().page == pGraph);
  fresh(off); core.trip = FAULT_OVP; ticks(12); push(); row("Clear a trip", !core.trip);
  fresh(off); to(aTab, 4); push(); to(aRow, 10); push(); click(1); push(); row("Range to Low", s.range == 1);
  fresh(off); to(aTab, 4); push(); to(aTab, 4); push(); to(aRow, 2); push(); to(aRow, 0); push(); click(4); push(); row("Backlight from 60 to 80 %", s.backlight == 80);
  fresh(off); to(aTab, 4); push(); to(aTab, 1); push(); to(aSide, 0); push(); click(1); push(); row("Run the saved sweep", core.run >= 0);
  fresh(off); push(); spinTo(3300); push(); click(1); push(); spinTo(100000); push(); to(aBar); push(); click(1); push(); const bool on = core.on() && s.mv == 3300 && s.ua == 100000; push(); row("Newcomer: 3.3 V, 100 mA, on, off", on && !core.on());
}

struct Pic { const char *name; void (*f)(); };
static void look(uint8_t l) { core.st.set.look = l; core.push(); }
static void gr(int n = 20500, bool pulses = true) { g_pulses = pulses; g_wait = [](uint32_t ms) { train((int)ms, g_pulses); }; core.output(true); page(pGraph); train(n, pulses); }
static void one(int n) { to(aSide, 0); for (int i = 0; i < n; i++) push(); }
static void win(int d) { to(aPlot); push(); click(d); push(); }
static void onPulse() { for (int k = 0; k < 60; k++) { show("pulse"); if (PanelScreen::shows("120 mA")) break; click(-1); } }
static const Pic kPics[] = {
  {"g01-now", [] { gr(); to(aPlot); }}, {"g02-now-stop", [] { gr(); to(aAvg); }}, {"g03-avg", [] { gr(); to(aAvg); push(); }}, {"g04-avg-away", [] { gr(); to(aAvg); push(); to(aPlot); }},
  {"g05-live-stop", [] { gr(); to(aLive); }}, {"g06-paused-stop", [] { gr(); to(aLive); push(); }}, {"g07-paused", [] { gr(); to(aLive); push(); to(aPlot); }}, {"g08-paused-avg", [] { gr(); to(aLive); push(); to(aAvg); push(); }},
  {"g09-cursor-a", [] { gr(); win(-1); to(aSide, 2); push(); onPulse(); }}, {"g10-cursor-b", [] { gr(); win(-1); to(aSide, 2); push(); onPulse(); push(); push(); click(-3); }}, {"g11-cursor-set", [] { gr(); win(-1); to(aSide, 2); push(); onPulse(); push(); }}, {"g12-cursor-avg", [] { gr(); to(aAvg); push(); to(aSide, 2); push(); }},
  {"g13-one-now", [] { gr(); one(1); to(aPlot); }}, {"g14-one-avg", [] { gr(); one(1); to(aAvg); push(); }}, {"g15-one-paused", [] { gr(); one(1); to(aLive); push(); to(aPlot); }}, {"g16-one-cursor", [] { gr(); win(-1); one(1); to(aSide, 2); push(); onPulse(); }},
  {"g17-one-v-cursor", [] { gr(); win(-1); one(1); to(aSide, 2); push(); onPulse(); push(); one(1); }}, {"g18-one-p-cursor", [] { gr(); win(-1); one(1); to(aSide, 2); push(); onPulse(); push(); one(2); }},
  {"g19-small", [] { gr(20500, false); }}, {"g20-small-avg", [] { gr(20500, false); to(aAvg); push(); }}, {"g21-one-small", [] { gr(20500, false); one(1); }}, {"g22-one-small-avg", [] { gr(20500, false); one(1); to(aAvg); push(); }}, {"g23-one-small-200ms", [] { gr(20500, false); one(1); win(-2); }},
  {"g24-200ms", [] { gr(); win(-2); }}, {"g25-200ms-cursor", [] { gr(); win(-2); to(aSide, 2); push(); }}, {"g26-10min", [] { gr(60000); win(1); to(aSide, 2); push(); }}, {"g27-log", [] { gr(); to(aSide, 1); push(); }}, {"g28-log-avg", [] { gr(); to(aSide, 1); push(); to(aAvg); push(); }},
  {"g29-off", [] { page(pGraph); train(20500); }}, {"g30-held", [] { gr(); core.st.flags ^= kHit; train(17000); to(aPlot); }}, {"g31-focused", [] { look(1); gr(); to(aAvg); }}, {"g32-focused-cursor", [] { look(1); gr(); win(-1); to(aSide, 2); push(); onPulse(); }}, {"g33-stats", [] { gr(); page(pStats); }}, {"g34-keys-paused", [] { gr(); ::press("SOFT2"); ::press("ENTER"); }},
  {"36-cursor-frame", [] { core.output(true); ticks(120); page(pGraph); to(aSide, 2); push(); }}, {"34-home-energy", [] { core.output(true); ticks(60); to(aEnergy); }}, {"35-stats-charge", [] { core.output(true); ticks(60); page(pStats); for (int i = 0; i < 6 && !to(aCharge); i++) { to(aSide, 1); push(); } }},
  {"01-home-frame", [] { core.output(true); ticks(20); }}, {"02-home-edit", [] { core.output(true); ticks(20); push(); click(3); }}, {"03-home-set-finer", [] { core.output(true); ticks(20); push(); click(3); push(); }},
  {"04-output-question", [] { to(aBar); push(); click(1); }}, {"05-trip", [] { core.trip = FAULT_ILIM_TRIP; ticks(20); }}, {"06-graph-span", [] { core.output(true); ticks(120); page(pGraph); to(aPlot); push(); }},
  {"07-graph-cursor", [] { core.output(true); ticks(120); page(pGraph); to(aSide, 2); push(); click(2); }}, {"08-source-row", [] { page(pSource); to(aRow, 2); }}, {"09-source-edit", [] { page(pSource); to(aRow, 2); push(); click(1); }},
  {"10-sweep-delete", [] { page(pSweep); to(aRow, 1); push(); click(2); }}, {"11-system-tab", [] { page(pSystem); to(aTab, 3); }}, {"14-stays-on-graph", [] { to(aTab, 1); push(); }}, {"15-set-v", [] { to(aSide, 0); }}, {"16-set-v-edit", [] { to(aSide, 0); push(); click(1); }}, {"12-log-scroll", [] { for (int i = 0; i < 6; i++) { core.output(true); ticks(1); core.output(false); ticks(1); } ticks(20); page(pLog); push(); click(2); }},
  {"13-first-turn", [] { click(1); }}, {"14-home-output", [] { core.output(true); ticks(20); to(aBar); }}, {"15-focused-edit", [] { look(1); core.output(true); ticks(20); push(); click(3); }}, {"16-focused-row", [] { look(1); page(pPanel); to(aRow, 1); }},
  {"17-graph-held", [] { core.output(true); ticks(60); core.st.flags ^= kHit; ticks(110); page(pGraph); to(aLive); }}, {"18-zero", [] { to(aSide, 2); push(); }}, {"19-sweep-time", [] { page(pSweep); to(aRow, 1); push(); push(); push(); click(2); }},
  {"20-io-arm", [] { page(pIo); to(aSide, 0); }}, {"21-limits", [] { core.trip = FAULT_OVP; ticks(20); page(pLimits); to(aSide, 0); }}, {"22-backlight", [] { page(pPanel); to(aRow, 0); push(); click(2); }}, {"23-hold-warning", [] { core.output(true); ticks(20); event(1, 8, 0); for (int i = 0; i < 14; i++) event(4, 8, 0); }},
  {"27-batt-home", [] { fakeBatt(0, 1, 8740); core.st.batt = kBattRuns; core.output(true); ticks(20); }}, {"28-batt-page", [] { fakeBatt(0, 1, 8740); core.st.battUah = 12340; core.st.batt = kBattRuns; core.output(true); ticks(20); push(); }},
  {"29-batt-paused-cc", [] { fakeBatt(0, 1, 10000); core.st.batt = kBattPaused; core.load = "r10"; core.st.set.ua = 100000; core.output(true); ticks(20); }}, {"30-batt-off", [] { fakeBatt(0, 1, 8740); page(pBatt); }}, {"31-batt-charge", [] { fakeBatt(0, 1, 8740); core.st.batt = kBattRuns; ticks(2); push(); to(aRow, 0); push(); click(4); }}, {"32-source-batt", [] { fakeBatt(0, 1, 8740); core.st.batt = kBattRuns; ticks(2); page(pSource); to(aRow, 7); }},
  {"24-stats-held", [] { core.output(true); ticks(60); core.st.flags ^= kHit; ticks(110); page(pStats); to(aLive); }}, {"25-safe-edit", [] { look(2); core.output(true); ticks(20); click(1); push(); click(-2); }}, {"26-stats-reset", [] { page(pStats); to(aSide, 2); push(); }},
};

int main(int argc, char **argv) {
  if (argc < 2) return 2;
  static std::vector<uint32_t> al; const auto f = file(argv[1]); al.resize(f.size() / 4 + 1); memcpy(al.data(), f.data(), f.size());
  if (FontPack::load((const uint8_t *)al.data(), (uint32_t)f.size()) != FontPack::Status::Ok) { printf("no fonts\n"); return 1; }
  setvbuf(stdout, nullptr, _IONBF, 0);
  if (argc >= 4 && !strcmp(argv[2], "shots")) {
    for (const Pic &p : kPics) { fresh(); p.f(); if (strcmp(p.name, "03-home-set-finer") && strcmp(p.name, "13-first-turn") && strcmp(p.name, "23-hold-warning")) { if (p.name[0] == 'g') train(1900, g_pulses); else PanelScreen::tick(1900); } show(p.name); std::vector<uint8_t> rgb(480 * 320 * 3);
      for (size_t i = 0; i < g_full.size(); i++) { const uint16_t c = g_full[i]; rgb[i * 3] = (uint8_t)((c >> 11) * 255 / 31); rgb[i * 3 + 1] = (uint8_t)(((c >> 5) & 63) * 255 / 63); rgb[i * 3 + 2] = (uint8_t)((c & 31) * 255 / 31); }
      if (!png_write_rgb((std::string(argv[3]) + "/" + p.name + ".png").c_str(), 480, 320, rgb.data())) return 1; }
    return g_bad ? 1 : 0;
  }
  if (argc >= 3 && !strcmp(argv[2], "tasks")) { tasks(); return g_bad ? 1 : 0; }
  graphNumbers(); walk(); settingsPages(); safety(); speed(); keysToo(); tasks();
  printf("random input, the knob alone\n"); for (uint32_t s = 1; s <= 10; s++) random(s, 40000);
  printf(g_bad ? "knob_test: %d FAILED\n" : "knob_test: all pass\n", g_bad); return g_bad ? 1 : 0;
}
