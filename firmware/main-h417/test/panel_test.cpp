// panel_test - the front panel screens (display/PanelScreen) on the PC, with a pretend main core and the pretend sensor
// of the mockup (SMU/mockups/front-panel/ui.js, the same random numbers), so each picture has the mockup's own values.
//   panel_test FONTS.BIN                flow checks, partial redraw = full redraw, random keys
//   panel_test FONTS.BIN shots DIR      one PNG per approved screen, same names as the mockup's make.mjs
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <string>
#include <vector>

#include "display/FontPack.h"
#include "display/Frame.h"
#include "display/PanelData.h"
#include "display/PanelScreen.h"
#include "display/PanelText.h"
#include "board_config.h"
#include "board_faults.h"
#include "div64.h"
#include "../pc/png_write.h"

using namespace UiShare;

static int g_bad = 0;
#define CHECK(x) do { if (!(x)) { g_bad++; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)

// ---- Frame stand-in: the marked rectangles, drawn into a kept picture as the panel would ----
static std::vector<Frame::Rect> g_rects;
void Frame::dirty(const Rect &r) { g_rects.push_back(r); }
static std::vector<uint16_t> g_panel(480 * 320), g_full(480 * 320);
static uint64_t g_px;

static void full(std::vector<uint16_t> &fb) { Gfx g; g.begin(fb.data(), 480, 320); PanelScreen::scene(g, nullptr); }

static uint32_t g_rs;
static double rnd() { g_rs = (g_rs * 1103515245u + 12345u) & 0x7fffffffu; return (g_rs >> 8) / (double)0x7fffff; }

// ---- the main core ----
static SharedUi ui;
struct Core {
  State st{}; uint32_t rd = 0; double q = 0, e = 0; int n = 0; double tt = 0; std::string load = "sensor"; double sec = 14 * 3600 + 22 * 60;
  int zeros[2] = {0, 0};   // quick, full
  double run = -1, v0 = 0; std::vector<Step> sw, kept; uint8_t trip = 0; bool dist = false; int curN = 0; uint8_t din = 0x69;
  void note(const char *s) { strcpy(st.note, s); st.noteSeq++; }
  void defaults() { st.set = Set{}; Set &s = st.set; s.mv = 3300; s.ua = 500000; s.ovpMv = 16000; s.ldoMw = 5000; s.guard = 1; s.backlight = 60; s.keyLights = 13; s.volume = 40; s.fan = 255; s.trigSrc = 3; s.trigPre = 20; s.limitMs = 100; }
  bool on() const { return st.flags & kOn; }
  void output(bool x) { if (x && trip) { note("Clear the trip first"); return; } st.flags = x ? st.flags | kOn : st.flags & ~kOn; if (!x && run >= 0) { run = -1; } }
  void cmd(uint8_t op, uint32_t a) {
    Set &s = st.set;
    switch (op) {
      case kSetMv: s.mv = a; break; case kSetUa: s.ua = a; break; case kSetOvpMv: s.ovpMv = a; break; case kSetLdoMw: s.ldoMw = a; break;
      case kRange: s.range = (uint8_t)a; break; case kSense: s.sense = (uint8_t)a; break; case kDischarge: s.discharge = (uint8_t)a; break;
      case kGuard: s.guard = (uint8_t)a; break; case kBacklight: s.backlight = (uint8_t)a; break; case kKeyLights: s.keyLights = (uint8_t)a; break;
      case kVolume: s.volume = (uint8_t)a; break; case kAverage: s.average = (uint8_t)a; break; case kIntro: s.introOff = !a; break;
      case kFan: s.fan = (uint8_t)a; break; case kHide: s.hide = (uint8_t)a; break; case kAtLimit: s.atLimit = (uint8_t)a; break; case kLimitMs: s.limitMs = (uint16_t)a; break; case kUnits: s.units = (uint8_t)a; break; case kLook: s.look = (uint8_t)a; break; case kKeyTheme: s.keyTheme = (uint8_t)a; break;
      case kZero: zeros[a != 0u]++; note("Current zeroed"); break; case kClearTrip: trip = 0; break; case kResetTotals: q = e = tt = 0; break;
      case kInputs: st.flags = a ? st.flags | kInputsOn : st.flags & ~(uint32_t)(kInputsOn | kArmed); break;
      case kSweep: if (a) { sw.assign(ui.sweep, ui.sweep + ui.sweepN); output(true); run = 0; } else { output(false); note("Sweep stopped"); } break;
      case kResetAll: defaults(); st.flags &= ~(uint32_t)kArmed; break;
      case kTrigSrc: s.trigSrc = (uint8_t)a; break; case kTrigEdge: s.trigFall = (uint8_t)a; break; case kTrigPre: s.trigPre = (uint8_t)a; break;
      case kTrigArm: st.flags = a ? st.flags | kArmed | kInputsOn : st.flags & ~(uint32_t)kArmed; break; case kKeepSweep: kept.assign(ui.sweep, ui.sweep + ui.sweepN); break;
    }
  }
  void take() { while (rd != ui.wr) { cmd(ui.cmd[rd & 7].op, ui.cmd[rd & 7].arg); rd++; } }
  void push() {
    take(); st.ack = rd; st.trip = trip; st.clockS = (uint32_t)sec; st.nC = (int64_t)(q * 1e9); st.nJ = (int64_t)(e * 1e9); st.totalMs = (uint32_t)(tt * 1000 + .5);
    st.flags = (st.flags & ~(uint32_t)kSweeping) | (run >= 0 ? kSweeping : 0u) | kVoltOk | kAmpOk | kVinOk | kClockOk | kSettings; st.flags = on() && load == "folded" ? st.flags | kFolded : st.flags & ~kFolded; st.sweepMs = run > 0 ? (uint32_t)(run * 1000 + .5) : 0;
    st.faultsHi = (trip ? 1u << (trip - 32) : 0) | (dist ? 1u << (FAULT_DISTURBED - 32) : 0); st.faultsLo = 0; st.vinMv = 23600; st.tempDc = 340; st.ip = 0xC0A80132u; st.inputs = din;
    PanelScreen::update(st);
  }
  void tick() {
    n++;
    if (run >= 0) { double t = run; size_t i = 0; double a = sw[0].mv; while (i < sw.size() && t >= sw[i].ms / 1000. - 1e-9) { t -= sw[i].ms / 1000.; a = sw[i].mv; i++; }
      if (i >= sw.size()) { run = -1; output(false); note("Sweep done"); } else { st.set.mv = (uint32_t)(sw[i].ramp ? a + (sw[i].mv - a) * t / (sw[i].ms / 1000.) : sw[i].mv); run += .1; } }
    const Set &s = st.set; const double nz = 1 + (rnd() - .5) * .004; double v = on() ? s.mv / 1000. : 0, i = 0, a = 0, b = 0, lim = s.ua / 1e6; st.mode = on() ? kCv : kModeNone;
    if (on() && v > 0) {
      const double res = load == "r1k" ? 1e3 : load == "r10" ? 10 : 0;
      if (load == "folded") { i = a = b = .1; v = .002; st.mode = kShort; }
      else if (load == "short") { i = a = b = s.guard ? fmin(.067, lim) : lim; v = i * .02; st.mode = s.guard ? kShort : kCc; }
      else if (load == "wideu" || load == "widem") { i = a = b = load == "wideu" ? 999.99e-6 : .999999; }
      else if (load == "midneg") { i = a = b = -.03998884; }
      else if (load == "tiny") { i = 12e-9 + (rnd() - .5) * 40e-9; a = i - 15e-9; b = i + 15e-9; }
      else if (res != 0) { i = v / res; if (i > lim) { i = lim; v = i * res; st.mode = kCc; } i *= nz; a = b = i; }
      else { a = 4.2e-6 * v / 3.3 * nz; const double pk = n % 50 == 20 ? .118 : n % 10 == 0 ? 2e-3 : 0; b = fmin(pk != 0 ? pk : a, lim); i = a + (pk != 0 ? b * (pk > .01 ? .03 : .01) : 0); }
    }
    v += (rnd() - .5) * 1e-4 + (on() ? 0 : 4e-4); v = fmax(0, v);
    Reading &r = st.r; r.v[0] = r.v[1] = r.v[2] = (uint32_t)(v * 1e6 + .5); r.i[0] = llround(i * 1e9); r.i[1] = llround(a * 1e9); r.i[2] = llround(b * 1e9);
    r.p[0] = llround(v * i * 1e9); r.p[1] = llround(v * a * 1e9); r.p[2] = llround(v * b * 1e9); st.n++;
    st.rangeNow = b < 400e-6 ? 1 : b < 40e-3 ? 2 : 3; q += i * .1; e += v * i * .1; tt += .1;
    if (n % 17 == 0) { const int k = (n / 17 * 5) % 8; din ^= (uint8_t)(1u << k);
      if ((st.flags & kArmed) && k == s.trigSrc && ((din >> k) & 1) == !s.trigFall) { st.flags = (st.flags & ~(uint32_t)kArmed) ^ kHit; note("Triggered"); } }
    push(); sec += .1;
  }
};
static Core core;

static void fence() {}
static void restart() { memset(&ui, 0, sizeof(ui)); core = Core(); core.defaults(); core.st.flags = kInputsOn; g_rs = 1; }

static void ticks(int n) { for (int i = 0; i < n; i++) { core.tick(); PanelScreen::tick(100); } }

// a name of make.mjs: SOFT1.. SIDE1.. PUSH ENTER DEL 0..9 . +3 -5 wait3 TRIP OUTPUT
static void press(const std::string &k) {
  auto key = [](uint8_t id) { PanelScreen::key(1, id, 0); PanelScreen::key(2, id, 0); core.push(); };
  if ((k[0] == '+' || k[0] == '-') && k.size() > 1) { for (int i = 0; i < atoi(&k[1]); i++) { PanelScreen::key(5, 0, k[0] == '+' ? 1 : -1); core.push(); } }
  else if (k.rfind("wait", 0) == 0) ticks((int)(atof(&k[4]) * 10 + .5));
  else if (k == "TRIP") { core.trip = FAULT_ILIM_TRIP; core.output(false); core.push(); }
  else if (k == "LIMOFF") { core.trip = FAULT_LIMIT_OFF; core.output(false); core.push(); }
  else if (k == "OUTPUT") { core.output(!core.on()); PanelScreen::key(1, 9, 0); core.push(); }
  else if (k.rfind("SOFT", 0) == 0) key((uint8_t)(k[4] - '1')); else if (k.rfind("SIDE", 0) == 0) key((uint8_t)(5 + k[4] - '1'));
  else if (k == "PUSH") key(8); else if (k == ".") key(10); else if (k == "DEL") key(11); else if (k == "ENTER") key(12); else key((uint8_t)(16 + k[0] - '0'));
}

// Marks from refresh() must be enough: the kept picture equals a full redraw. No text lost or out of place.
static bool show(const char *what) {
  g_rects.clear(); PanelScreen::refresh(false);
  for (const Frame::Rect &r : g_rects) {
    int x0 = r.x < 0 ? 0 : r.x, y0 = r.y < 0 ? 0 : r.y, x1 = r.x + r.w - 1, y1 = r.y + r.h - 1; if (x1 > 479) x1 = 479; if (y1 > 319) y1 = 319; if (x1 < x0 || y1 < y0) continue;
    Gfx g; g.target(g_panel.data(), 480, 320, 0, 1, 480, x0, y0, x1, y1, false); PanelScreen::scene(g, nullptr); g_px += (uint64_t)(x1 - x0 + 1) * (y1 - y0 + 1);
  }
  full(g_full); bool ok = true;
  if (g_full != g_panel) { printf("%s: partial redraw differs on %s\n", what, PanelScreen::page()); ok = false; g_panel = g_full; }
  if (PanelScreen::lost()) { printf("%s: list full on %s\n", what, PanelScreen::page()); ok = false; }
  if (const char *t = PanelScreen::badText()) { printf("%s: '%s' out of place on %s\n", what, t, PanelScreen::page()); ok = false; }
  if (!ok) g_bad++; return ok;
}

static void run(const std::vector<std::string> &keys, void (*before)() = nullptr) {
  restart(); PanelScreen::begin(&ui, fence, "1.0.0"); if (before) before();
  ticks(10); press("OUTPUT"); ticks(123); for (const auto &k : keys) press(k); ticks(1); PanelScreen::refresh(true); full(g_panel); PanelScreen::update(core.st); show("shot");
}

static std::vector<uint8_t> file(const char *p) { std::vector<uint8_t> d; if (FILE *f = fopen(p, "rb")) { fseek(f, 0, SEEK_END); d.resize((size_t)ftell(f)); rewind(f); d.resize(fread(d.data(), 1, d.size(), f)); fclose(f); } return d; }

struct Shot { const char *name; std::vector<std::string> keys; void (*before)(); };
static void f1() { core.st.set.look = 1; }
static const Shot kShots[] = {
  {"01-home", {}, nullptr}, {"02-home-off", {"OUTPUT", "wait1"}, nullptr}, {"03-home-edit", {"SIDE1", "+3"}, nullptr}, {"16-home-set-current", {"SIDE2", "1", "0", "0"}, nullptr},
  {"04-home-trip", {"TRIP", "wait1"}, nullptr}, {"46-home-disturbed", {"wait1"}, [] { core.dist = true; }}, {"47-focused-disturbed", {"wait1"}, [] { f1(); core.dist = true; }}, {"05-graph", {"SOFT2"}, nullptr}, {"06-graph-cursor", {"SOFT2", "SIDE3"}, nullptr}, {"17-graph-one", {"SOFT2", "SIDE1"}, nullptr},
  {"07-stats", {"SOFT3"}, nullptr}, {"08-log", {"TRIP", "wait3", "ENTER", "OUTPUT", "wait2", "SIDE3", "wait2", "SOFT4"}, nullptr}, {"09-source", {"SOFT5", "SOFT1"}, nullptr},
  {"10-source-edit", {"SOFT5", "SOFT1", "PUSH", "+3"}, nullptr}, {"11-sweep", {"SOFT5", "SOFT2", "+1"}, nullptr}, {"12-limits", {"SOFT5", "SOFT3", "+4", "TRIP"}, nullptr},
  {"13-io", {"SOFT5", "SOFT4", "+1"}, nullptr}, {"14-system", {"SOFT5", "SOFT5", "+3"}, nullptr}, {"15-system-more", {"SOFT5", "SOFT5", "+9", "-5", "PUSH", "+1", "ENTER"}, nullptr},
  {"18-focused-home", {}, f1}, {"19-focused-cc", {"wait1"}, [] { f1(); core.load = "r10"; core.st.set.ua = 100000; }}, {"20-focused-edit", {"SIDE1", "+3"}, f1},
  {"21-focused-graph", {"SOFT2", "SIDE3"}, f1}, {"22-focused-limits", {"SOFT5", "SOFT3", "+4", "TRIP"}, f1}, {"23-focused-io", {"SOFT5", "SOFT4", "+1"}, f1},
  {"29-home-wide-ua", {}, [] { core.load = "wideu"; }}, {"30-home-wide-ma", {}, [] { core.load = "widem"; }}, {"36-home-mid", {}, [] { core.load = "midneg"; core.st.set.range = 2; }}, {"37-focused-mid", {}, [] { f1(); core.load = "midneg"; core.st.set.range = 2; }}, {"31-stats-wide-ma", {"SOFT3"}, [] { core.load = "widem"; }}, {"32-graph-wide-ma", {"SOFT2", "SIDE1"}, [] { core.load = "widem"; }},
  {"26-graph-tiny", {"SOFT2", "SIDE1", "SIDE2", "wait9"}, [] { core.load = "tiny"; }}, {"27-graph-tiny-all", {"SOFT2", "wait9"}, [] { core.load = "tiny"; }}, {"28-home-tiny", {}, [] { core.load = "tiny"; }},
  {"40-io-armed", {"SOFT5", "SOFT4", "SIDE1", "wait2"}, nullptr}, {"41-graph-held", {"SOFT5", "SOFT4", "SIDE1", "SIDE3", "SOFT2", "wait40"}, nullptr}, {"42-graph-i-held", {"SOFT5", "SOFT4", "SIDE1", "SIDE3", "SOFT2", "SIDE1", "wait40"}, f1},
  {"43-rec-cc", {}, [] { core.load = "r10"; core.st.set.ua = 100000; core.st.flags |= kRec; }}, {"43-rec-cc-zero", {}, [] { core.load = "r10"; core.st.set.ua = 100000; core.st.flags |= kRec | kZeroed; }}, {"44-stats-held", {"SOFT5", "SOFT4", "SIDE1", "SIDE3", "SOFT3", "wait40"}, nullptr}, {"45-log", {"SOFT5", "SOFT4", "SIDE1", "SIDE3", "SOFT4", "wait40"}, nullptr}, {"46-io-hit", {"SOFT5", "SOFT4", "SIDE1", "wait40"}, nullptr},
  {"50-limit-row", {"SOFT5", "SOFT1", "+2"}, nullptr}, {"51-limit-choose", {"SOFT5", "SOFT1", "+2", "PUSH", "+1"}, nullptr}, {"52-limit-delay", {"SOFT5", "SOFT1", "+2", "PUSH", "+2", "ENTER"}, nullptr}, {"53-limit-off-set", {"SOFT5", "SOFT1", "+2"}, [] { core.st.set.atLimit = 2; }},
  {"54-home-fold", {}, [] { core.st.set.atLimit = 1; }}, {"55-home-off", {}, [] { core.st.set.atLimit = 2; }}, {"56-home-folded", {}, [] { core.st.set.atLimit = 1; core.load = "folded"; }}, {"57-home-limit-off", {"LIMOFF", "wait1"}, [] { core.st.set.atLimit = 2; }},
  {"58-limits-off", {"SOFT5", "SOFT3", "+1", "LIMOFF"}, [] { core.st.set.atLimit = 2; }}, {"59-focused-folded", {}, [] { f1(); core.st.set.atLimit = 1; core.load = "folded"; }}, {"60-log-off", {"LIMOFF", "wait1", "SOFT4"}, [] { core.st.set.atLimit = 2; }},
  {"24-focused-system", {"SOFT5", "SOFT5", "+7", "PUSH"}, f1}, {"25-safe-home", {}, [] { core.st.set.look = 2; }},
};

static bool is(const PanelText::Val &v, const char *s) { const std::string a = std::string(v.v.s) + " " + v.u; if (a == s) return true; printf("got '%s', want '%s'\n", a.c_str(), s); return false; }

static void numbers() {
  using namespace PanelText;
  CHECK(is(eng(0, 4, kA), "0.000 A")); CHECK(is(eng(4198123, 3, kA), "4.20 mA")); CHECK(is(eng(4198, 3, kA), "4.20 \xC2\xB5" "A")); CHECK(is(eng(999, 3, kA), "999 nA"));
  CHECK(is(eng(999499999, 3, kA), "999 mA")); CHECK(is(eng(999500000, 3, kA), "1.00 A")); CHECK(is(eng(9999600000ull, 4, kW), "10.00 W")); CHECK(is(eng(12, 3, kA), "12.0 nA"));
  const char *const UA = "\xC2\xB5" "A"; const auto micro = [&](const char *n) { static std::string s; s = std::string(n) + " " + UA; return s.c_str(); };
  CHECK(is(current(0, 3), micro("0.00"))); CHECK(is(current(4, 3), micro("0.00"))); CHECK(is(current(-4, 3), micro("0.00"))); CHECK(is(current(-22, 3), micro("-0.02"))); CHECK(is(current(5, 4), micro("0.01"))); CHECK(is(current(994, 3), micro("0.99"))); CHECK(is(current(995, 4), micro("1.00")));
  CHECK(is(current(4198, 4), micro("4.20"))); CHECK(is(current(9994, 4), micro("9.99"))); CHECK(is(current(9995, 4), micro("10.00"))); CHECK(is(current(-9995, 3), micro("-10.0"))); CHECK(is(current(12345, 4), micro("12.35"))); CHECK(is(current(4194996, 3), "4.19 mA")); CHECK(is(current(-1500000000ll, 4), "-1.500 A"));
  { const auto rg = [](int64_t n, uint8_t r, const char *v, const char *u, Unit q = kA) { const Val x = ranged(n, r, q); return !strcmp(x.v.s, v) && !strcmp(x.u, u); };
    CHECK(rg(-96000ll, 3, "-100", eng(12000, 3, kA).u)); CHECK(rg(-40000ll, 3, "-40", eng(12000, 3, kA).u)); CHECK(rg(-4000ll, 3, "0", eng(12000, 3, kA).u)); CHECK(rg(7000ll, 3, "10", eng(12000, 3, kA).u)); CHECK(rg(994000ll, 3, "990", eng(12000, 3, kA).u)); CHECK(rg(996000ll, 3, "1.00", eng(12000000, 3, kA).u)); CHECK(rg(26026000ll, 3, "26.03", eng(12000000, 3, kA).u)); CHECK(rg(999994000ll, 3, "999.99", eng(12000000, 3, kA).u)); CHECK(rg(999996000ll, 3, "1.0000", eng(12000000000ll, 3, kA).u)); CHECK(rg(2512340000ll, 3, "2.5123", eng(12000000000ll, 3, kA).u)); CHECK(rg(-500000000ll, 3, "-500.00", eng(12000000, 3, kA).u)); CHECK(rg(-39988840ll, 2, "-39.989", eng(12000000, 3, kA).u)); CHECK(rg(-131963000ll, 2, "-131.96", eng(12000000, 3, kW).u, kW)); CHECK(rg(0ll, 2, "0.0", eng(12000, 3, kA).u)); CHECK(rg(7000ll, 2, "7.0", eng(12000, 3, kA).u)); CHECK(rg(-40ll, 2, "0.0", eng(12000, 3, kA).u)); CHECK(rg(-400ll, 2, "-0.4", eng(12000, 3, kA).u)); CHECK(rg(512340ll, 2, "512.3", eng(12000, 3, kA).u)); CHECK(rg(999940ll, 2, "999.9", eng(12000, 3, kA).u)); CHECK(rg(999960ll, 2, "1.0000", eng(12000000, 3, kA).u)); CHECK(rg(26224440ll, 2, "26.2244", eng(12000000, 3, kA).u)); CHECK(rg(39999960ll, 2, "40.0000", eng(12000000, 3, kA).u)); CHECK(rg(0ll, 1, "0", eng(12, 3, kA).u)); CHECK(rg(4ll, 1, "0", eng(12, 3, kA).u)); CHECK(rg(-22ll, 1, "-20", eng(12, 3, kA).u)); CHECK(rg(422ll, 1, "420", eng(12, 3, kA).u)); CHECK(rg(994ll, 1, "990", eng(12, 3, kA).u)); CHECK(rg(996ll, 1, "1.00", eng(12000, 3, kA).u)); CHECK(rg(7123ll, 1, "7.12", eng(12000, 3, kA).u)); CHECK(rg(399994ll, 1, "399.99", eng(12000, 3, kA).u)); CHECK(rg(999996ll, 1, "1.000", eng(12000000, 3, kA).u)); CHECK(rg(111900000ll, 3, "111.90", eng(12000000, 3, kW).u, kW)); CHECK(rg(960000ll, 3, "960", eng(12000, 3, kW).u, kW)); CHECK(rg(30100ll, 2, "30", eng(12000, 3, kW).u, kW)); CHECK(rg(4224440ll, 2, "4.224", eng(12000000, 3, kW).u, kW)); CHECK(rg(4979080000ll, 3, "4.9791", eng(12000000000ll, 3, kW).u, kW)); }
  CHECK(is(reading(0), micro("0.00"))); CHECK(is(reading(-4), micro("0.00"))); CHECK(is(reading(-22), micro("-0.02"))); CHECK(is(reading(4198), micro("4.20"))); CHECK(is(reading(118004), micro("118.00"))); CHECK(is(reading(999994), micro("999.99"))); CHECK(is(reading(999995), "1.000 mA")); CHECK(is(reading(-4194996), "-4.195 mA")); CHECK(is(reading(999999499), "999.999 mA")); CHECK(is(reading(999999500), "1.0000 A")); CHECK(is(reading(3000000000ll), "3.0000 A"));
  CHECK(is(eng(45000000000ull, 4, kW), "45.00 W")); CHECK(is(eng(12345678000000ull, 4, kJ), "12346 J"));
  CHECK(is(volt(3300049999ull), "3.3000 V")); CHECK(is(volt(9999949999ull), "9.9999 V")); CHECK(is(volt(9999950000ull), "10.000 V")); CHECK(is(volt(15000000000ull), "15.000 V"));
  CHECK(is(amp(500000), "500.0 mA")); CHECK(is(amp(3000000), "3000 mA")); CHECK(is(amp(1000), "1.0 mA"));
  for (int i = 0; i < 200000; i++) { const uint64_t x = ((uint64_t)rand() << 45) ^ ((uint64_t)rand() << 30) ^ ((uint64_t)rand() << 15) ^ (uint64_t)rand(); const uint32_t d = 1u + (uint32_t)(rand() * 2 % 65535), e = 1u + ((uint32_t)rand() << 16 ^ (uint32_t)rand()); uint32_t r;
    if (divSmall(x, d, &r) != x / d || r != x % d || div64(x, e) != x / e) { CHECK(!"divide"); break; } }
  for (uint64_t x = 1; x < 60000000000ull; x = x * 21 / 20 + 1) { const double u = (double)PanelData::unpack(PanelData::pack(x, 15), 15); if (fabs(u - (double)x) > (double)x / 60000 + .5) { CHECK(!"pack"); break; } }
}

static bool three(int64_t na) { return llabs(na - 3000000000ll) <= 50000; }   // stored to 1 in 65536

static void atLimit() {   // Hold current, Fold back, Turn off with its delay
  run({"SOFT5", "SOFT1", "+2"}); Set &s = core.st.set; CHECK(s.atLimit == 0 && s.limitMs == 100);
  press("PUSH"); press("+1"); CHECK(show("at the limit, choosing")); CHECK(s.atLimit == 0); press("ENTER"); CHECK(s.atLimit == 1);
  press("PUSH"); press("+1"); press("ENTER"); CHECK(s.atLimit == 2); CHECK(show("delay")); press("+1"); press("ENTER"); CHECK(s.limitMs == 200); CHECK(show("turn off, 200 ms"));
  press("PUSH"); press("ENTER"); press("-60"); press("ENTER"); CHECK(s.limitMs == 1); press("PUSH"); press("ENTER"); press("+60"); press("ENTER"); CHECK(s.limitMs == 10000); CHECK(show("10 s"));
  press("PUSH"); press("ENTER"); press("-1"); press("SIDE2"); CHECK(s.limitMs == 10000 && s.atLimit == 2);
  press("SIDE3"); press("LIMOFF"); CHECK(show("turned off")); CHECK(!core.on()); press("ENTER"); CHECK(!core.trip);
  for (uint32_t ms : {1u, 9u, 10u, 90u, 100u, 900u, 1000u, 9000u, 10000u}) { s.limitMs = (uint16_t)ms; core.push(); press("SOFT5"); press("SOFT1"); press("PUSH"); press("ENTER"); press("ENTER"); CHECK(s.limitMs == ms); press("SIDE3"); }
  for (uint8_t look = 0; look < 3; look++) { core.st.set.look = look; core.load = "folded"; press("OUTPUT"); ticks(3); core.st.flags |= kRec; ticks(1); CHECK(show("folded back")); press("OUTPUT"); core.st.flags &= ~kRec; }
}

static void below() {   // a reading under zero keeps its sign, through every store
  using namespace PanelData; reset(); CHECK(PanelText::eng(-4198123, 3, PanelText::kA).v.s == std::string("-4.20"));
  Reading r{}; for (int k = 0; k < 7201; k++) { r.v[0] = r.v[1] = r.v[2] = 3300000; r.i[0] = k % 2 ? -12 : -8; r.i[1] = -20; r.i[2] = 3; r.p[0] = -33; r.p[1] = -66; r.p[2] = 10; add(r, true); }
  for (uint8_t t = 0; t < 4; t++) { const Stat i = stat(t, kI), p = stat(t, kP); CHECK(i.mean <= -9 && i.mean >= -10 && i.lo == -20 && i.hi == 3); CHECK(p.mean == -33 && p.lo == -66 && p.hi == 10); }
  for (uint8_t w = 0; w < 3; w++) { const Point &p = at(w, (uint16_t)(have(w) - 1)); CHECK(have(w) == points(w) && nano(p, kI, 1) == -20 && nano(p, kI, 2) == 3 && nano(p, kP, 0) == -33); }
  r.i[0] = r.i[1] = r.i[2] = 3000000000ll; add(r, true); CHECK(three(stat(0, kI).hi)); reset();
  add(r, false); CHECK(stat(0, kI).mean == PanelData::kNone && stat(3, kP).hi == PanelData::kNone && stat(0, kV).mean == 3300000000ll && nano(at(0, 0), kP, 0) == PanelData::kNone && nano(at(0, 0), kV, 0) == 3300000000ll);
  add(r, true); CHECK(three(stat(0, kI).mean) && three(stat(2, kI).mean)); reset();
}

static void type(const char *s) { for (; *s; s++) press(std::string(1, *s)); }

static void flow() {
  run({}); Set &s = core.st.set;
  press("SIDE1"); type("5.25"); CHECK(s.mv == 3300); press("ENTER"); CHECK(s.mv == 5250);
  press("SIDE2"); type("120"); press("ENTER"); CHECK(s.ua == 120000);
  press("+1"); press("SIDE3"); CHECK(s.ua == 120000);                       // the knob starts an edit, CANCEL drops it
  press("+2"); press("ENTER"); CHECK(s.ua == 140000);
  press("SIDE1"); type("16"); press("ENTER"); CHECK(s.mv == 5250); press("SIDE3");   // too high: refused
  press("SIDE1"); type("1.23456"); press("ENTER"); CHECK(s.mv == 1235);     // five digits at most, then rounded to 1 mV
  press("SIDE1"); type("7"); press("DEL"); press("ENTER"); CHECK(s.mv == 1235);
  press("SIDE1"); press("PUSH"); press("+1"); press("ENTER"); CHECK(s.mv == 1245);
  press("SIDE1"); type("."); press("ENTER"); CHECK(s.mv == 1245);
  press("SIDE1"); type("3"); press("SIDE2"); press("ENTER"); CHECK(s.mv == 1245 && s.ua == 140000);
  core.dist = true; core.push(); press("wait3"); CHECK(show("disturbed reading")); press("ENTER"); CHECK(core.on()); press("wait1"); core.dist = false; core.push(); show("normal again");
  press("TRIP"); CHECK(core.trip); press("OUTPUT"); CHECK(!core.on()); press("ENTER"); CHECK(!core.trip); press("OUTPUT"); CHECK(core.on());
  press("SOFT5"); press("SOFT1"); press("+4"); press("PUSH"); press("+1"); press("ENTER"); CHECK(s.range == 1);
  run({"SOFT5", "SOFT5"}); press("PUSH"); press("-1"); CHECK(core.st.set.backlight == 55); press("SIDE2"); CHECK(core.st.set.backlight == 60);
  for (int i = 0; i < 20; i++) { if (!i) press("PUSH"); press("-1"); } press("ENTER"); CHECK(core.st.set.backlight == CFG_UI_BL_MIN);
  press("+4"); press("PUSH"); press("+1"); press("ENTER"); CHECK(core.st.set.introOff == 1);
  press("+3"); press("PUSH"); press("+1"); press("ENTER"); CHECK(core.st.set.look == 1);
  press("+1"); press("PUSH"); press("-1"); press("ENTER"); CHECK(core.st.set.keyTheme == 11);
  press("SIDE1"); CHECK(core.st.set.look == 1); press("SIDE1"); CHECK(core.st.set.look == 0 && core.st.set.introOff == 0);
  press("SIDE1"); press("wait4"); press("PUSH"); press("SIDE2");
  press("SOFT2"); press("OUTPUT"); press("SIDE1"); press("wait1"); CHECK(ui.sweepN == 4 && core.run >= 0); press("SIDE2"); CHECK(ui.sweepN == 4);
  press("wait15"); CHECK(core.run < 0 && !core.on());
  press("SIDE2"); press("PUSH"); press("+1"); press("ENTER"); type("2.5"); press("ENTER"); type("0.5"); press("ENTER"); press("SIDE1"); CHECK(ui.sweepN == 5);
  bool found = false; for (uint32_t k = 0; k < ui.sweepN; k++) found |= ui.sweep[k].mv == 2500 && ui.sweep[k].ms == 500 && ui.sweep[k].ramp == 1; CHECK(found);
  press("SIDE1"); CHECK(!core.on());
  // the averages: 0.1 s shows each reading, 2 s only every twentieth
  uint32_t st = core.st.n; CHECK(st > 0);
}

// The 1 ms steps the main core writes between two readings, as CapModel does.
static void ms(uint32_t uv, int64_t na, bool none = false, uint32_t t = 1) {
  const bool big = na > INT32_MAX;
  ui.ms[ui.msWr % kMsRing] = {uv / 4u | (none ? kMsNone : big ? kMsBig : 0u) | t << kMsShift, none ? 0 : (int32_t)(big ? na >> 10 : na)}; ui.msWr = ui.msWr + 1u;
}
// n frames of the panel at 62.0 Hz with a load of the given kind. Returns the frames in which a pixel changed.
static int g_ms; static double g_most;
static int frames(int n, const char *kind, const char *what) {
  int moved = 0; double at = 0; static std::vector<uint16_t> was; g_most = 0;
  for (int f = 0; f < n; f++) {
    for (at += 16.128; at >= 1; at -= 1) {
      const double s = g_ms++ / 1000.; double v = 3.3, i = 4.2e-6;
      if (!strcmp(kind, "pulses")) { i = g_ms % 1000 < 5 ? .118 : g_ms % 100 < 2 ? 2e-3 : 4.2e-6 * (1 + (rnd() - .5) * .02); v = 3.3 - i * .1 + (rnd() - .5) * 1e-4; }
      if (!strcmp(kind, "sensor")) { i = g_ms % 5000 >= 2000 && g_ms % 5000 < 2005 ? .118 : g_ms % 1000 < 2 ? 2e-3 : 4.2e-6 * (1 + (rnd() - .5) * .02); v = 3.3 - i * .1; }
      if (!strcmp(kind, "sine")) { i = .05 + .04 * sin(s * 3); v = 3.3 + .3 * sin(s * 2); }
      ms((uint32_t)(v * 1e6), llround(i * 1e9)); PanelScreen::tick(1);
      if (g_ms % 100 == 0) { core.tick(); }
    }
    was = g_panel; const uint64_t p = g_px; show(what); moved += was != g_panel ? 1 : 0; g_most = fmax(g_most, (double)(g_px - p) / 1536);
  }
  return moved;
}

static void moving() {
  // the line's points: lowest and highest of their own steps, their times, gaps, over 2.147 A, power
  PanelData::reset(); int64_t lo, hi;
  const auto fine = [](uint16_t k, PanelData::Q q, int64_t &a, int64_t &b) { uint16_t x, y; const bool ok = PanelData::fine(k, q, x, y); a = PanelData::wide(x); b = PanelData::wide(y); return ok; };
  for (int k = 0; k < 60; k++) PanelData::step({(uint32_t)(3300000 + k * 4) / 4u | 1u << kMsShift, 1000 + (k == 30 ? 500000 : k)});
  CHECK(PanelData::fineHave() == 3 && PanelData::fineAgo(2) == 5 && PanelData::fineAgo(1) == 23 && PanelData::fineAgo(0) == 48);
  CHECK(fine(0, PanelData::kI, lo, hi) && lo == 1000 && hi == 1024);
  CHECK(fine(1, PanelData::kI, lo, hi) && lo == 1025 && llabs(hi - 501000) <= 256);
  CHECK(fine(1, PanelData::kP, lo, hi) && llabs(lo - 3383) <= 3 && llabs(hi - 1653330) <= 1700);
  CHECK(fine(2, PanelData::kV, lo, hi) && llabs(lo - 3300200000ll) < 1700000 && llabs(hi - 3300236000ll) < 1700000);
  PanelData::gap(50); PanelData::step({825000u | kMsBig | 1u << kMsShift, 2929688}); PanelData::step({825000u | kMsNone | 20u << kMsShift, 0});
  CHECK(PanelData::fineHave() == 6 && !fine(3, PanelData::kI, lo, hi) && fine(4, PanelData::kI, lo, hi) && llabs(lo - 3000000512ll) <= 1500000 && hi == lo);
  CHECK(!fine(5, PanelData::kI, lo, hi) && fine(5, PanelData::kV, lo, hi) && llabs(lo - 3300000000ll) < 1700000);
  CHECK(PanelData::fineTop(PanelData::kI) == 3000000512ll || llabs(PanelData::fineTop(PanelData::kI) - 3000000512ll) < 1500000);

  // the trigger holds the line with its window, ENTER starts it empty
  { PanelData::reset(); Reading x{}; const auto part = [&](int n) { for (int k = 0; k < n; k++) { for (int j = 0; j < 100; j++) PanelData::step({825000u | 1u << kMsShift, 1000}); PanelData::add(x, true); } };
    part(120); PanelData::hold(20); part(79); CHECK(!PanelData::held(0)); part(1); CHECK(PanelData::held(0));
    const uint32_t ago = PanelData::fineAgo(0); part(3); PanelData::step({825000u | 7u << kMsShift, 900000}); PanelData::gap(40);
    CHECK(PanelData::fineAgo(0) == ago && PanelData::fineTop(PanelData::kI) < 2000 && PanelData::fineHave() == 400);
    PanelData::live(); CHECK(PanelData::fineHave() == 0); part(1); CHECK(PanelData::fineHave() == 4); PanelData::reset(); }

  // the graph moves with the panel's refresh, a partial redraw is a full one, the figures change with the readings only
  struct { const char *kind; std::vector<std::string> keys; const char *name; int least; } const kRun[] = {
    {"pulses", {"SOFT2"}, "graph, all three, pulses", 612}, {"sensor", {"SOFT2"}, "graph, all three, sensor", 612}, {"sine", {"SOFT2"}, "graph, all three, sine", 612}, {"sine", {"SOFT2", "SIDE1"}, "graph, current, sine", 612},
    {"sine", {"SOFT2", "SIDE2"}, "graph, all three, sine, linear", 612}, {"pulses", {"SOFT2", "SIDE1", "SIDE1"}, "graph, voltage, pulses", 612}, {"sine", {}, "home", 0}};
  for (const auto &r : kRun) {
    run(r.keys); g_ms = 0; frames(700, r.kind, r.name); g_px = 0;
    const int m = frames(620, r.kind, r.name);
    printf("  %s: %d of 620 frames move, %.1f %% of the screen a frame, at most %.1f %%\n", r.name, m, (double)g_px / 620 / 1536, g_most);
    CHECK(m >= r.least); if (r.keys.empty()) CHECK(m <= 101);
  }
  // the steps stop and come back
  run({"SOFT2"}); g_ms = 0; frames(300, "sine", "steps on"); for (int i = 0; i < 20; i++) { ticks(1); show("steps off"); } frames(300, "sine", "steps on again");
  // the main core held for 200 ms: the ring ran over
  for (int i = 0; i < 200; i++) ms(3300000, 1000); PanelScreen::tick(200); show("ring over"); frames(100, "sine", "after it");
  // the sweep's bar goes with the clock: 2 s over 270 px at 62 Hz moves every frame, 14 s only 19 times a second
  run({"SOFT5", "SOFT2", "SOFT2"}); if (!strcmp(PanelScreen::page(), "sweep")) {
    press("SIDE1"); int m = 0; for (int f = 0; f < 124; f++) { static std::vector<uint16_t> was; was = g_panel; PanelScreen::tick(16); if (f % 6 == 5) core.tick(); show("sweep bar"); m += was != g_panel; }
    printf("  sweep of 14 s: %d of 124 frames move\n", m); CHECK(m >= 36);
  } else { CHECK(!"sweep page"); }
  // after a start the first reading shows at once, also with the 2 s average
  restart(); PanelScreen::begin(&ui, fence, "1.0.0"); core.st.set.average = 4; PanelScreen::refresh(true); full(g_panel); show("start");
  static std::vector<uint16_t> none; none = g_panel; ticks(1); show("first reading"); int diff = 0;
  for (int y = 50; y < 100; y++) for (int x = 10; x < 200; x++) diff += none[(size_t)(y * 480 + x)] != g_panel[(size_t)(y * 480 + x)];
  CHECK(diff > 100);
}

static void trigger() {   // armed, triggered, each window stands still with the event at its place, ENTER goes on
  using namespace PanelData;
  Reading x{}; reset(); for (int k = 0; k < 6000; k++) add(x, true);
  hold(20); CHECK(mark(0) == -1 && !held(0)); for (int k = 0; k < 7000; k++) { x.v[0] = x.v[1] = x.v[2] = 1000000u + (uint32_t)k; add(x, true); }
  for (uint8_t w = 0; w < 3; w++) { CHECK(held(w) && have(w) == points(w) && mark(w) == points(w) / 5); CHECK(at(w, (uint16_t)(mark(w) - 1)).v == 0 && at(w, (uint16_t)mark(w)).v >= 1000000u); }
  live(); CHECK(!held(0) && have(0) == 0 && have(2) == 0 && mark(0) == -1); add(x, true); CHECK(have(0) == 1);
  hold(100); add(x, true); CHECK(held(0) && mark(0) == points(0) - 1); hold(0); CHECK(!held(0)); for (int k = 0; k < 100; k++) add(x, true); CHECK(held(0) && mark(0) == 0); reset(); CHECK(!held(0));
  auto armed = [] { return (core.st.flags & kArmed) != 0; };
  run({}); Set &s = core.st.set; press("SOFT5"); press("SOFT4"); press("SIDE1"); CHECK(armed()); show("armed"); press("SIDE1"); CHECK(!armed());
  press("ENTER"); CHECK(armed()); press("SIDE2"); CHECK(!armed()); press("SIDE1"); CHECK(armed() && (core.st.flags & kInputsOn)); press("SIDE1");
  press("+1"); press("PUSH"); press("+2"); press("ENTER"); CHECK(s.trigSrc == 5); press("+1"); press("PUSH"); press("+1"); press("ENTER"); CHECK(s.trigFall == 1);
  press("+1"); press("PUSH"); press("+2"); press("ENTER"); CHECK(s.trigPre > 20); press("SIDE1");
  for (int i = 0; i < 600 && armed(); i++) { ticks(1); } CHECK(!armed()); show("triggered"); CHECK(!held(0)); ticks(110); CHECK(held(0) && !held(2)); show("held");
  press("SIDE3"); press("SOFT2"); show("graph held"); press("SIDE1"); show("graph I held"); press("SIDE1"); show("graph V held"); press("SIDE1"); show("graph P held"); press("SIDE3"); show("graph cursor held"); press("SOFT3"); show("stats held"); press("SOFT4"); show("log"); press("SOFT2"); press("ENTER"); CHECK(!held(0)); show("graph live");
  // the saved sweep comes in once, a changed one goes out
  restart(); ui.sweepN = 2; ui.sweep[0] = {0, 0, 1000, 500}; ui.sweep[1] = {1, 0, 2000, 700}; PanelScreen::begin(&ui, fence, "1.0.0"); core.st.flags |= kSweepIn; ticks(2);
  press("SOFT5"); press("SOFT2"); press("SIDE2"); CHECK(core.kept.size() == 3 && core.kept[0].mv == 1000 && core.kept[2].mv == 2000 && core.kept[2].ramp == 1); press("DEL"); CHECK(core.kept.size() == 2);
  // the recording mark
  run({}); core.st.flags |= kRec; ticks(1); show("rec"); core.load = "short"; ticks(2); show("rec, short"); core.load = "r10"; core.st.set.ua = 100000; ticks(2); show("rec, CC");
}

static void monkey(uint32_t seed, int n) {
  restart(); srand(seed); PanelScreen::begin(&ui, fence, "1.0.0"); ticks(5); show("start");
  static const char *const K[] = {"SOFT1", "SOFT2", "SOFT3", "SOFT4", "SOFT5", "SOFT5", "SIDE1", "SIDE2", "SIDE3", "PUSH", "PUSH", "ENTER", "DEL", ".", "1", "5", "9", "0", "+1", "-1", "+4", "-3", "OUTPUT", "wait0.3", "wait2", "TRIP", "wait12"};
  static const char *const L[] = {"sensor", "r1k", "r10", "short"};
  for (int i = 0; i < n; i++) { const char *k = K[rand() % (sizeof(K) / sizeof(K[0]))]; if (!strcmp(k, "TRIP") && rand() % 4) k = "+1"; press(k); if (rand() % 40 == 0) core.st.flags ^= kRec; if (rand() % 50 == 0) core.load = L[rand() % 4]; if (rand() % 3 == 0) ticks(1);
    char w[64]; sprintf(w, "seed %u step %d %s", seed, i, k); if (!show(w) && g_bad > 10) return; }
}

// ZERO: released before 2 s = quick, held 2 s = full at once and nothing more on release, another key in between = nothing
static void zeroKey() {
  const auto want = [](const char *what, int quick, int fullZ) {
    core.push(); const bool ok = core.zeros[0] == quick && core.zeros[1] == fullZ; g_bad += !ok;
    printf("%s ZERO %s: quick %d, full %d\n", ok ? "ok  " : "FAIL", what, core.zeros[0], core.zeros[1]); core.zeros[0] = core.zeros[1] = 0; };
  run({}); core.zeros[0] = core.zeros[1] = 0;
  PanelScreen::key(1, 7, 0); core.push(); want("down, not released yet", 0, 0);
  ticks(3); PanelScreen::key(2, 7, 0); want("released after 0.3 s", 1, 0);
  PanelScreen::key(1, 7, 0); ticks(19); want("held 1.9 s", 0, 0); ticks(1); want("held 2 s", 0, 1);
  PanelScreen::key(3, 7, 0); PanelScreen::key(4, 7, 0); ticks(30); PanelScreen::key(2, 7, 0); want("held on, then released", 0, 0);
  PanelScreen::key(1, 7, 0); ticks(2); PanelScreen::key(1, 1, 0); PanelScreen::key(2, 7, 0); ticks(30); want("another key in between", 0, 0);
}

int main(int argc, char **argv) {
  if (argc < 2) return 2;
  static std::vector<uint32_t> al; const auto f = file(argv[1]); al.resize(f.size() / 4 + 1); memcpy(al.data(), f.data(), f.size());
  if (FontPack::load((const uint8_t *)al.data(), (uint32_t)f.size()) != FontPack::Status::Ok) { printf("no fonts\n"); return 1; }
  if (argc >= 4 && !strcmp(argv[2], "shots")) {
    const auto save = [&](const std::string &name) { std::vector<uint8_t> rgb(480 * 320 * 3);
      for (size_t i = 0; i < g_full.size(); i++) { const uint16_t c = g_full[i]; rgb[i * 3] = (uint8_t)((c >> 11) * 255 / 31); rgb[i * 3 + 1] = (uint8_t)(((c >> 5) & 63) * 255 / 63); rgb[i * 3 + 2] = (uint8_t)((c & 31) * 255 / 31); }
      png_write_rgb((std::string(argv[3]) + "/" + name + ".png").c_str(), 480, 320, rgb.data()) ? (void)0 : exit(1); };
    for (const Shot &s : kShots) { run(s.keys, s.before); save(s.name); }
    // the graph from the 1 ms steps, 60 a second
    struct { const char *kind; std::vector<std::string> keys; const char *name; } const kLive[] = {{"sensor", {"SOFT2"}, "33-graph-live"}, {"sine", {"SOFT2"}, "34-graph-live-sine"}, {"sensor", {"SOFT2", "SIDE1"}, "35-graph-one-live"}};
    for (const auto &r : kLive) { run(r.keys); g_ms = 0; frames(700, r.kind, r.name); full(g_full); save(r.name); }
    return g_bad ? 1 : 0;
  }
  zeroKey(); numbers(); below(); atLimit(); flow(); trigger(); moving();
  run({"SOFT2"}); g_px = 0; for (int i = 0; i < 100; i++) { ticks(1); show("graph"); } printf("graph, all three: %.0f %% of the screen per reading\n", (double)g_px / 100 / 1536);
  press("SOFT1"); show("home"); g_px = 0; for (int i = 0; i < 100; i++) { ticks(1); show("home"); } printf("home: %.0f %% of the screen per reading\n", (double)g_px / 100 / 1536);
  for (const char *l : {"wideu", "tiny", "widem", "tiny"}) { core.load = l; ticks(3); show("home, wide values"); }
  for (uint32_t s = 1; s <= 4; s++) monkey(s, 1500);
  printf(g_bad ? "panel_test: %d FAILED\n" : "panel_test: all pass\n", g_bad); return g_bad ? 1 : 0;
}
