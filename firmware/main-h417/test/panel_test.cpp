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
#include "battfile_make.h"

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
static std::vector<uint8_t> g_card = battMake();   // BATT.TXT on the card
static BattFile::Why g_cardWhy = BattFile::kOk;
static int g_cardReads;
static void serveCard() { if (PanelScreen::battWant()) { g_cardReads++; PanelScreen::battFile(g_card.data(), (uint32_t)g_card.size(), g_cardWhy); } }
struct Core {
  State st{}; uint32_t rd = 0; double q = 0, e = 0; int n = 0; double tt = 0; std::string load = "sensor"; double sec = 14 * 3600 + 22 * 60;
  int zeros[2] = {0, 0}, outs[2] = {0, 0};   // quick, full; output off, on by the knob
  uint8_t op = 0; uint32_t arg = 0; int sent = 0;   // the last command and how many
  int pulses = 0, reboots = 0, facts = 0;
  double run = -1, v0 = 0; std::vector<Step> sw, kept; uint8_t trip = 0; bool dist = false; int curN = 0; uint8_t din = 0x69, usb = 0; bool lan = true;
  void note(const char *s) { strcpy(st.note, s); st.noteSeq++; }
  void defaults() { st.set = Set{}; Set &s = st.set; s.mv = 3300; s.ua = 500000; s.ovpMv = 16000; s.ldoMw = 5000; s.guard = 1; s.backlight = 60; s.keyLights = 13; s.keyRest = 5; s.volume = 40; s.fan = 255; s.trigSrc = 3; s.trigPre = 20; s.limitMs = 100; s.disMs = 10000; s.overMa = 3300; s.overUs = 5000; s.maxMv = 15200; s.maxUa = 3300000; s.startZero = 1; s.dhcp = 1; s.lanLink = 4; s.lowUa = 400; s.midMa = 40; s.swNs = 13000; s.pulseWidthUs = 100; s.mask = 0xFFFFFF00u; s.battCapUah = 1000000; s.battResUohm = 150000; s.battCutMv = 3000; s.battSpeed = 1; }
  bool on() const { return st.flags & kOn; }
  void output(bool x) { if (x && trip) { note("Clear the fault first"); return; } st.flags = x ? st.flags | kOn : st.flags & ~kOn; if (!x && run >= 0) { run = -1; } }
  void cmd(uint8_t o, uint32_t a) {
    Set &s = st.set;
    this->op = o; arg = a; sent++;
    switch (op) {
      case kSetMv: s.mv = a; st.batt = kBattOff; break; case kSetUa: s.ua = a; break; case kSetOvpMv: s.ovpMv = a; break; case kSetLdoMw: s.ldoMw = a; break;
      case kRange: s.range = (uint8_t)a; break; case kSense: s.sense = (uint8_t)a; break; case kDischarge: s.discharge = (uint8_t)a; break;
      case kGuard: s.guard = (uint8_t)a; break; case kBacklight: s.backlight = (uint8_t)a; break; case kKeyLights: s.keyLights = (uint8_t)a; break; case kKeyRest: s.keyRest = (uint8_t)a; break;
      case kVolume: s.volume = (uint8_t)a; break; case kAverage: s.average = (uint8_t)a; break; case kIntro: s.introOff = !a; break;
      case kFan: s.fan = (uint8_t)a; break; case kHide: s.hide = (uint8_t)a; break; case kAtLimit: s.atLimit = (uint8_t)a; break; case kLimitMs: s.limitMs = (uint16_t)a; break; case kUnits: s.units = (uint8_t)a; break; case kLook: s.look = (uint8_t)a; break; case kKeyTheme: s.keyTheme = (uint8_t)a; break;
      case kZero: zeros[a != 0u]++; note("Current zeroed"); break; case kClearTrip: trip = 0; break; case kResetTotals: if (a != 2u) q = 0; if (a != 1u) e = tt = 0; break;
      case kInputs: st.flags = a ? st.flags | kInputsOn : st.flags & ~(uint32_t)(kInputsOn | kArmed); break;
      case kSweep: if (a) { sw.assign(ui.sweep, ui.sweep + ui.sweepN); output(true); run = 0; } else { output(false); note("Sequence stopped"); } break;
      case kOut: outs[a != 0u]++; output(a != 0u); break;
      case kBatt: if (a == 0) { st.batt = kBattOff; output(false); } else if (st.batt != kBattOff) st.batt = a == 2 ? kBattPaused : kBattRuns; else if (!st.battSet) note("Set the curve first"); else if (a == 1) { st.batt = kBattRuns; } break;
      case kBattSoc: st.battSoc = (uint16_t)(a / 10); if (st.batt == kBattEmpty) st.batt = kBattRuns; break;
      case kBattPick: pick(a != 0); break;
      case kResetAll: defaults(); st.flags &= ~(uint32_t)kArmed; break;
      case kDisRelay: if (a && on()) note("Turn the output off first"); else s.disRelay = (uint8_t)a; break;
      case kRelay: if (a == 2 && !on()) note("Output is off"); else { s.relay = (uint8_t)a; if (a == 1) output(false); } break;
      case kChargeFirst: s.chargeFirst = (uint8_t)a; break; case kDisTime: s.disMs = (uint16_t)(a / 1000); break;
      case kOverCurr: s.overMa = (uint16_t)(a / 1000); break; case kOverDelay: s.overUs = a; break;
      case kMaxMv: if (s.mv * 1000 > a) note("Lower the voltage first"); else s.maxMv = (uint16_t)(a / 1000); break;
      case kMaxMa: if (s.ua > a) note("Lower the current limit first"); else s.maxUa = a; break;
      case kRangeLow: s.lowUa = (uint16_t)a; break; case kRangeMid: s.midMa = (uint16_t)(a / 1000); break;
      case kStartZero: s.startZero = (uint8_t)a; break; case kDhcp: s.dhcp = (uint8_t)a; break; case kTrigPort: s.trigPort = (uint8_t)a; break;
      case kPulseDelay: s.pulseDelayUs = a; break; case kPulseWidth: s.pulseWidthUs = a; break;
      case kBattSpeed: s.battSpeed = (uint8_t)a; break; case kBattHold: s.battEmpty = (uint8_t)a; break;
      case kSendPulse: pulses++; break; case kReboot: reboots++; break; case kFactory: facts++; break;
      case kTrigSrc: s.trigSrc = (uint8_t)a; break; case kTrigEdge: s.trigFall = (uint8_t)a; break; case kTrigPre: s.trigPre = (uint8_t)a; break;
      case kTrigArm: st.flags = a ? st.flags | kArmed | kInputsOn : st.flags & ~(uint32_t)kArmed; break; case kKeepSweep: kept.assign(ui.sweep, ui.sweep + ui.sweepN); break;
    }
  }
  // PanelUi::battPick: the pack, then on. Refused over the trip or the ceiling, as SourceMode::battState does.
  void pick(bool start) {
    const Pick p = ui.pick;
    if (start && trip) { note("Clear the fault first"); return; }
    if (!start && st.batt != kBattOff) { note("Stop the battery first"); return; }
    if (start) st.batt = kBattOff;
    hold(p);
    if (!start) return;
    const uint32_t k = p.soc / 500 < 19 ? p.soc / 500 : 19, v = p.mv[k] + (p.mv[k + 1] - p.mv[k]) * (p.soc - k * 500) / 500;
    if (v > st.set.maxMv) note("Over the voltage ceiling");
    else if (v > st.set.ovpMv) note("Over the over-voltage limit");
    else { st.batt = kBattRuns; output(true); }
  }
  void hold(const Pick &p) {
    st.battSet = 1; memcpy(st.battMv, p.mv, sizeof(st.battMv)); st.set.battCapUah = p.capUah; st.set.battResUohm = p.resUohm; st.set.battCutMv = p.cutMv; st.battStart = st.battSoc = p.soc;
    const uint32_t k = p.soc / 500 < 19 ? p.soc / 500 : 19; (void)k;
  }
  void take() { while (rd != ui.wr) { cmd(ui.cmd[rd & 7].op, ui.cmd[rd & 7].arg); rd++; } }
  void push() {
    take(); st.ack = rd; st.trip = trip; st.clockS = (uint32_t)sec; st.nC = (int64_t)(q * 1e9); st.nJ = (int64_t)(e * 1e9); st.totalMs = (uint32_t)(tt * 1000 + .5);
    st.flags = (st.flags & ~(uint32_t)kSweeping) | (run >= 0 ? kSweeping : 0u) | kVoltOk | kAmpOk | kVinOk | kClockOk | kSettings; st.flags = on() && load == "folded" ? st.flags | kFolded : st.flags & ~kFolded; st.sweepMs = run > 0 ? (uint32_t)(run * 1000 + .5) : 0;
    st.faultsHi = (trip ? 1u << (trip - 32) : 0) | (dist ? 1u << (FAULT_DISTURBED - 32) : 0); st.faultsLo = 0; st.vinMv = 23600; st.tempDc = 340; st.ip = lan ? 0xC0A80132u : 0u; st.usb = usb; st.hostId = 0xEFAF; st.set.lanLink = lan ? 4 : 0; st.inputs = din;
    if (st.batt == kBattRuns || st.batt == kBattWaits) st.batt = on() ? kBattRuns : kBattWaits;
    PanelScreen::update(st);
    serveCard();
  }
  void tick() {
    n++;
    if (run >= 0) { double t = run; size_t i = 0; double a = sw[0].mv; while (i < sw.size() && t >= sw[i].ms / 1000. - 1e-9) { t -= sw[i].ms / 1000.; a = sw[i].mv; i++; }
      if (i >= sw.size()) { run = -1; output(false); note("Sequence done"); } else { st.set.mv = (uint32_t)(sw[i].ramp ? a + (sw[i].mv - a) * t / (sw[i].ms / 1000.) : sw[i].mv); run += .1; } }
    const Set &s = st.set; const double nz = 1 + (rnd() - .5) * .004; const bool batt = st.batt != kBattOff && st.battSet; double v = on() ? (batt ? (st.battMv[st.battSoc / 500 < 19 ? st.battSoc / 500 : 19]) / 1000. : s.mv / 1000.) : 0, i = 0, a = 0, b = 0, lim = s.ua / 1e6; st.mode = on() ? kCv : kModeNone;
    if (on() && v > 0) {
      const double res = load == "r1k" ? 1e3 : load == "r1" ? 5 : load == "r10" ? 10 : 0;
      if (load == "folded") { i = a = b = .1; v = .002; st.mode = kShort; }
      else if (load == "short") { i = a = b = s.guard ? fmin(.067, lim) : lim; v = i * .02; st.mode = s.guard ? kShort : kCc; }
      else if (load == "wideu" || load == "widem") { i = a = b = load == "wideu" ? 999.99e-6 : .999999; }
      else if (load == "neg") { i = a = b = -.005; }
      else if (load == "quiet") { i = a = b = 4.2e-6; }
      else if (load == "train") { a = 4.2e-6; b = 1.2042e-3; i = a + (b - a) * .02; }   // two pulses of 10 us and 120 mA in 100 ms, as 1 ms means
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
// The unit holds type t of kBattRows with this many cells (straight curve, or the real one with PA_BATT)
static void fakeBatt(int t, int cells, uint16_t soc) {
  BattFile::Type all[BattFile::kMax]; BattFile::parse(battMake().data(), (uint32_t)battMake().size(), all, BattFile::kMax);
  Pick p = {}; for (int i = 0; i < 21; i++) p.mv[i] = (uint16_t)(all[t].mv[i] * cells); p.capUah = all[t].capUah; p.resUohm = all[t].resUohm * cells; p.cutMv = (uint16_t)(all[t].cutMv * cells); p.soc = soc;
  core.hold(p);
}
static void restart() { memset(&ui, 0, sizeof(ui)); core = Core(); core.defaults(); core.st.flags = kInputsOn; g_rs = 1; }

static void ticks(int n) { for (int i = 0; i < n; i++) { core.tick(); PanelScreen::tick(100); } }

// the k-th sample of a window
static bool sampleAt(uint8_t win, bool fine, uint16_t k, PanelData::Q q, PanelData::Sample &x) { PanelData::Walk w(win, fine, q); for (uint16_t i = 0; w.next(x); i++) if (i == k) return w.ok; return false; }
// a name of make.mjs: SOFT1.. SIDE1.. PUSH ENTER DEL 0..9 . +3 -5 wait3 TRIP OUTPUT
static void touch() { if (PanelScreen::where().hid) PanelScreen::key(5, 0, 1); }   // the frame was away: this only shows it
static void press(const std::string &k) {
  if (((k[0] == '+' || k[0] == '-') && k.size() > 1) || k == "PUSH") touch();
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
  if (const char *t = PanelScreen::overlap()) { printf("%s: '%s' over another text on %s\n", what, t, PanelScreen::page()); ok = false; }
  if (!ok) g_bad++; return ok;
}

static void run(const std::vector<std::string> &keys, void (*before)() = nullptr) {
  restart(); PanelScreen::begin(&ui, fence, "1.0.0", "0123456789ABCDEF"); if (before) before();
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
  {"61-graph-paused", {"SOFT2", "ENTER"}, nullptr}, {"62-stats-selection", {"SOFT2", "SIDE3", "SOFT3"}, nullptr}, {"63-graph-2s", {"SOFT2", "PUSH", "-1", "PUSH"}, nullptr}, {"64-graph-one-cursor", {"SOFT2", "SIDE1", "SIDE3"}, nullptr}, {"65-graph-power-cursor", {"SOFT2", "SIDE1", "SIDE1", "SIDE1", "SIDE3"}, nullptr}, {"66-graph-v-cursor", {"SOFT2", "SIDE1", "SIDE1", "SIDE3"}, nullptr}, {"67-graph-neg", {"SOFT2", "SIDE1"}, [] { core.load = "neg"; }}, {"68-graph-log", {"SOFT2", "SIDE2"}, nullptr}, {"69-graph-10min", {"SOFT2", "PUSH", "+1", "PUSH"}, nullptr},
  {"81-output-relays", {"SOFT5", "SOFT1", "+9"}, nullptr}, {"82-output-end", {"SOFT5", "SOFT1", "+9", "+3"}, nullptr}, {"83-discharge-ask", {"OUTPUT", "SOFT5", "SOFT1", "+9", "PUSH"}, nullptr},
  {"84-limits", {"SOFT5", "SOFT3", "+1"}, nullptr}, {"85-limits-end", {"SOFT5", "SOFT3", "+9"}, nullptr},
  {"86-meas", {"SOFT5", "SOFT5", "+1", "-9", "+1", "PUSH"}, nullptr}, {"87-meas-end", {"SOFT5", "SOFT5", "+1", "-9", "+1", "PUSH", "+8"}, nullptr}, {"88-display", {"SOFT5", "SOFT5", "+1", "-9", "+2", "PUSH"}, nullptr},
  {"89-panel", {"SOFT5", "SOFT5", "+1", "-9", "+3", "PUSH"}, nullptr}, {"90-panel-end", {"SOFT5", "SOFT5", "+1", "-9", "+3", "PUSH", "+10"}, nullptr}, {"91-network", {"SOFT5", "SOFT5", "+1", "-9", "+4", "PUSH"}, nullptr}, {"92-network-usb", {"SOFT5", "SOFT5", "+1", "-9", "+4", "PUSH"}, [] { core.usb = 2; }}, {"93-home-usb", {"wait1"}, [] { core.usb = 2; }}, {"94-home-usb2-off", {"OUTPUT", "wait1"}, [] { core.usb = 1; core.lan = false; }}, {"95-home-lan-off", {"OUTPUT", "wait1"}, nullptr},
  {"92-network-end", {"SOFT5", "SOFT5", "+1", "-9", "+4", "PUSH", "+8"}, nullptr}, {"93-unit", {"SOFT5", "SOFT5", "+1", "-9", "+5", "PUSH"}, nullptr}, {"94-restart-ask", {"SOFT5", "SOFT5", "+1", "-9", "+5", "PUSH", "+4", "PUSH"}, nullptr},
  {"95-system", {"SOFT5", "SOFT5"}, nullptr},
  {"b01-choice", {"SOFT5", "SOFT1", "+12", "PUSH"}, nullptr}, {"b02-choice-rows", {"SOFT5", "SOFT1", "+12", "PUSH", "+5"}, nullptr},
  {"b03-list", {"SOFT5", "SOFT1", "+12", "PUSH", "PUSH"}, nullptr}, {"b04-list-lead", {"SOFT5", "SOFT1", "+12", "PUSH", "PUSH", "-1"}, nullptr},
  {"b05-lipo-3s", {"SOFT5", "SOFT1", "+12", "PUSH", "3", "+1", "3", "ENTER"}, nullptr}, {"b06-cells-over", {"SOFT5", "SOFT1", "+12", "PUSH", "+1", "4", "ENTER"}, nullptr},
  {"b07-edit-charge", {"SOFT5", "SOFT1", "+12", "PUSH", "+2", "PUSH", "-25"}, nullptr},
  {"b08-start-question", {"SOFT5", "SOFT1", "+12", "PUSH", "SIDE1"}, nullptr},
  {"b09-run", {"SOFT5", "SOFT1", "+12", "PUSH", "SIDE1", "+1", "PUSH", "wait3"}, nullptr},
  {"b10-run-paused", {"SOFT5", "SOFT1", "+12", "PUSH", "SIDE1", "+1", "PUSH", "wait3", "SIDE2", "wait2"}, nullptr},
  {"b11-run-waits", {"SOFT5", "SOFT1", "+12", "PUSH", "SIDE1", "+1", "PUSH", "wait3", "OUTPUT", "wait2"}, nullptr},
  {"b12-run-empty", {"SOFT5", "SOFT1", "+12", "PUSH", "wait1"}, [] { fakeBatt(0, 1, 0); core.st.batt = kBattEmpty; core.st.battUah = 2000000; core.st.set.battEmpty = 1; core.output(true); }},
  {"b13-set-charge", {"SOFT5", "SOFT1", "+12", "PUSH", "SIDE1", "+1", "PUSH", "wait3", "PUSH", "+5"}, nullptr},
  {"b14-run-other-row", {"SOFT5", "SOFT1", "+12", "PUSH", "SIDE1", "+1", "PUSH", "wait3", "+1"}, nullptr},
  {"b15-other", {"SOFT5", "SOFT1", "+12", "PUSH", "SIDE1", "+1", "PUSH", "wait3", "+1", "PUSH"}, nullptr},
  {"b16-home-battery", {"SOFT5", "SOFT1", "+12", "PUSH", "SIDE1", "+1", "PUSH", "wait3", "SIDE3", "wait2"}, nullptr},
  {"b17-source-row", {"SOFT5", "SOFT1", "+12", "PUSH", "SIDE1", "+1", "PUSH", "wait3", "SIDE3", "SOFT5", "SOFT1", "+12"}, nullptr},
  {"b18-imported", {"SOFT5", "SOFT1", "+12", "PUSH"}, [] { Pick p = {}; for (int i = 0; i < 21; i++) p.mv[i] = (uint16_t)(3100 + 55 * i + (i % 3) * 7); p.capUah = 5000000; p.resUohm = 20000; p.cutMv = 3200; p.soc = 6000; core.hold(p); }},
  {"b19-no-card", {"SOFT5", "SOFT1", "+12", "PUSH"}, [] { g_cardWhy = BattFile::kNoCard; }}, {"b20-no-file", {"SOFT5", "SOFT1", "+12", "PUSH"}, [] { g_cardWhy = BattFile::kNoFile; }},
  {"b21-damaged", {"SOFT5", "SOFT1", "+12", "PUSH"}, [] { g_cardWhy = BattFile::kBad; }},
  {"r1-running", {"SOFT5", "SOFT1", "+12", "PUSH", "SIDE1", "+1", "PUSH", "wait6"}, [] { core.load = "r10"; fakeBatt(0, 1, 8000); }},
  {"r2-paused", {"SOFT5", "SOFT1", "+12", "PUSH", "SIDE1", "+1", "PUSH", "wait6", "SIDE2", "wait2"}, [] { core.load = "r10"; fakeBatt(0, 1, 8000); }},
  {"r3-empty", {"SOFT5", "SOFT1", "+12", "PUSH", "wait3"}, [] { fakeBatt(0, 1, 0); core.st.batt = kBattEmpty; core.st.battUah = 2500000; core.push(); }},
  {"r4-waits", {"SOFT5", "SOFT1", "+12", "PUSH", "SIDE1", "+1", "PUSH", "wait6", "OUTPUT", "wait3"}, [] { core.load = "r10"; fakeBatt(0, 1, 8000); }},
  {"r5-longest", {"SOFT5", "SOFT1", "+12", "PUSH", "SIDE1", "+1", "PUSH", "wait6", "OUTPUT", "wait3"}, [] { core.load = "r10"; fakeBatt(8, 7, 10000); core.st.set.battSpeed = 100; }},
  {"r6-longest-speed", {"SOFT5", "SOFT1", "+12", "PUSH", "SIDE1", "+1", "PUSH", "wait6"}, [] { core.load = "r1k"; fakeBatt(8, 7, 10000); core.st.set.battSpeed = 100; }},
  {"r7-imported", {"SOFT5", "SOFT1", "+12", "PUSH", "SIDE1", "+1", "PUSH", "wait6", "OUTPUT", "wait3"}, [] { Pick p = {}; for (int i = 0; i < 21; i++) p.mv[i] = (uint16_t)(3100 + 55 * i + (i % 3) * 7); p.capUah = 5000000; p.resUohm = 20000; p.cutMv = 3200; p.soc = 6000; core.hold(p); }},
  {"r8-set-charge", {"SOFT5", "SOFT1", "+12", "PUSH", "SIDE1", "+1", "PUSH", "wait6", "PUSH", "+5"}, [] { core.load = "r10"; fakeBatt(0, 1, 8000); }},
  {"m-lfp-100", {"SOFT5", "SOFT1", "+12", "PUSH", "SIDE1", "+1", "PUSH", "wait6"}, [] { core.load = "r10"; fakeBatt(3, 1, 10000); }},
  {"m-lfp-100-choice", {"SOFT5", "SOFT1", "+12", "PUSH"}, [] { fakeBatt(3, 1, 10000); }},
  {"m-lfp-5", {"SOFT5", "SOFT1", "+12", "PUSH", "SIDE1", "+1", "PUSH", "wait6"}, [] { core.load = "r10"; fakeBatt(3, 1, 500); }},
  {"m-lfp-5-choice", {"SOFT5", "SOFT1", "+12", "PUSH"}, [] { fakeBatt(3, 1, 500); }},
  {"m-lfp-0", {"SOFT5", "SOFT1", "+12", "PUSH", "wait3"}, [] { fakeBatt(3, 1, 0); core.st.batt = kBattEmpty; core.push(); }},
  {"m-lfp-0-choice", {"SOFT5", "SOFT1", "+12", "PUSH"}, [] { fakeBatt(3, 1, 0); }},
  {"m-lead-100", {"SOFT5", "SOFT1", "+12", "PUSH", "SIDE1", "+1", "PUSH", "wait6"}, [] { core.load = "r10"; fakeBatt(8, 1, 10000); }},
  {"m-lead-100-choice", {"SOFT5", "SOFT1", "+12", "PUSH"}, [] { fakeBatt(8, 1, 10000); }},
  {"m-lead-5", {"SOFT5", "SOFT1", "+12", "PUSH", "SIDE1", "+1", "PUSH", "wait6"}, [] { core.load = "r10"; fakeBatt(8, 1, 500); }},
  {"m-lead-5-choice", {"SOFT5", "SOFT1", "+12", "PUSH"}, [] { fakeBatt(8, 1, 500); }},
  {"m-lead-0", {"SOFT5", "SOFT1", "+12", "PUSH", "wait3"}, [] { fakeBatt(8, 1, 0); core.st.batt = kBattEmpty; core.push(); }},
  {"m-lead-0-choice", {"SOFT5", "SOFT1", "+12", "PUSH"}, [] { fakeBatt(8, 1, 0); }},
  {"b23-run-lfp-paused", {"SOFT5", "SOFT1", "+12", "PUSH", "4", "SIDE1", "+1", "PUSH", "wait3", "SIDE2", "wait2"}, nullptr},
  {"b22-refused", {"SOFT5", "SOFT1", "+12", "PUSH", "SIDE1", "+1", "PUSH"}, [] { core.st.set.ovpMv = 3000; }},
  {"24-focused-system", {"SOFT5", "SOFT5", "+7", "PUSH"}, f1}, {"25-safe-home", {}, [] { core.st.set.look = 2; }},
};

static bool is(const PanelText::Val &v, const char *s) { const std::string a = std::string(v.v.s) + " " + v.u; if (a == s) return true; printf("got '%s', want '%s'\n", a.c_str(), s); return false; }

static void numbers() {
  using namespace PanelText;
  CHECK(is(eng(0, 4, kA), "0.000 A")); CHECK(is(eng(4198123, 3, kA), "4.20 mA")); CHECK(is(eng(4198, 3, kA), "4.20 \xC2\xB5" "A")); CHECK(is(eng(999, 3, kA), "999 nA"));
  CHECK(is(eng(999499999, 3, kA), "999 mA")); CHECK(is(eng(999500000, 3, kA), "1.00 A")); CHECK(is(eng(9999600000ull, 4, kW), "10.00 W")); CHECK(is(eng(12, 3, kA), "12.0 nA"));
  const char *const UA = "\xC2\xB5" "A"; const auto micro = [&](const char *n) { static std::string s; s = std::string(n) + " " + UA; return s.c_str(); };
  CHECK(is(current(-22, 3), micro("-0.020"))); CHECK(is(current(994, 3), micro("0.995")));
  CHECK(is(current(4198, 4), micro("4.200"))); CHECK(is(current(9994, 4), micro("9.995"))); CHECK(is(current(9998, 4), micro("10.00"))); CHECK(is(current(-9998, 3), micro("-10.0"))); CHECK(is(current(12345, 4), micro("12.35"))); CHECK(is(current(4194996, 3), "4.19 mA")); CHECK(is(current(-1500000000ll, 4), "-1.500 A"));
  { const auto rg = [](int64_t n, uint8_t r, const char *v, const char *u, Unit q = kA) { const Val x = ranged(n, r, q); return !strcmp(x.v.s, v) && !strcmp(x.u, u); };
    CHECK(rg(-96000ll, 3, "-100", eng(12000, 3, kA).u)); CHECK(rg(-40000ll, 3, "-40", eng(12000, 3, kA).u)); CHECK(rg(-4000ll, 3, "0", eng(12000, 3, kA).u)); CHECK(rg(7000ll, 3, "10", eng(12000, 3, kA).u)); CHECK(rg(994000ll, 3, "990", eng(12000, 3, kA).u)); CHECK(rg(996000ll, 3, "1.00", eng(12000000, 3, kA).u)); CHECK(rg(26026000ll, 3, "26.03", eng(12000000, 3, kA).u)); CHECK(rg(999994000ll, 3, "999.99", eng(12000000, 3, kA).u)); CHECK(rg(999996000ll, 3, "1.0000", eng(12000000000ll, 3, kA).u)); CHECK(rg(2512340000ll, 3, "2.5123", eng(12000000000ll, 3, kA).u)); CHECK(rg(-500000000ll, 3, "-500.00", eng(12000000, 3, kA).u)); CHECK(rg(-39988840ll, 2, "-39.989", eng(12000000, 3, kA).u)); CHECK(rg(-131963000ll, 2, "-131.96", eng(12000000, 3, kW).u, kW)); CHECK(rg(0ll, 2, "0.0", eng(12000, 3, kA).u)); CHECK(rg(7000ll, 2, "7.0", eng(12000, 3, kA).u)); CHECK(rg(-40ll, 2, "0.0", eng(12000, 3, kA).u)); CHECK(rg(-400ll, 2, "-0.4", eng(12000, 3, kA).u)); CHECK(rg(512340ll, 2, "512.3", eng(12000, 3, kA).u)); CHECK(rg(999940ll, 2, "999.9", eng(12000, 3, kA).u)); CHECK(rg(999960ll, 2, "1.0000", eng(12000000, 3, kA).u)); CHECK(rg(26224440ll, 2, "26.2244", eng(12000000, 3, kA).u)); CHECK(rg(39999960ll, 2, "40.0000", eng(12000000, 3, kA).u)); CHECK(rg(0ll, 1, "0", eng(12, 3, kA).u)); CHECK(rg(2ll, 1, "0", eng(12, 3, kA).u)); CHECK(rg(-22ll, 1, "-20", eng(12, 3, kA).u)); CHECK(rg(422ll, 1, "420", eng(12, 3, kA).u)); CHECK(rg(994ll, 1, "995", eng(12, 3, kA).u)); CHECK(rg(998ll, 1, "1.000", eng(12000, 3, kA).u)); CHECK(rg(7123ll, 1, "7.125", eng(12000, 3, kA).u)); CHECK(rg(399994ll, 1, "399.995", eng(12000, 3, kA).u)); CHECK(rg(999998ll, 1, "1.000", eng(12000000, 3, kA).u)); CHECK(rg(111900000ll, 3, "111.90", eng(12000000, 3, kW).u, kW)); CHECK(rg(960000ll, 3, "960", eng(12000, 3, kW).u, kW)); CHECK(rg(30100ll, 2, "30", eng(12000, 3, kW).u, kW)); CHECK(rg(4224440ll, 2, "4.224", eng(12000000, 3, kW).u, kW)); CHECK(rg(4979080000ll, 3, "4.9791", eng(12000000000ll, 3, kW).u, kW)); }
  CHECK(is(reading(-22), micro("-0.020"))); CHECK(is(reading(4198), micro("4.200"))); CHECK(is(reading(118004), micro("118.005"))); CHECK(is(reading(999994), micro("999.995"))); CHECK(is(reading(999998), "1.000 mA")); CHECK(is(reading(-4194996), "-4.195 mA")); CHECK(is(reading(999999499), "999.999 mA")); CHECK(is(reading(999999500), "1.0000 A")); CHECK(is(reading(3000000000ll), "3.0000 A"));
  /* LOW in 5 nA steps (owner 12-30), both signs: the lane (current), the figure (reading), the big figure (ranged) */
  { struct S { int64_t na; const char *lane, *big, *bu; };
    static const S k[] = {{0, "0.000", "0", "nA"}, {2, "0.000", "0", "nA"}, {3, "0.005", "5", "nA"}, {5, "0.005", "5", "nA"}, {7, "0.005", "5", "nA"}, {8, "0.010", "10", "nA"}, {12, "0.010", "10", "nA"},
                          {995, "0.995", "995", "nA"}, {1000, "1.000", "1.000", UA}, {9995, "9.995", "9.995", UA}, {10000, "10.0", "10.000", UA}};
    for (const S &s : k) for (int sign : {1, -1}) {
      const std::string m = sign < 0 && strpbrk(s.big, "123456789") != nullptr ? "-" : "", lane = m + s.lane, big = m + s.big + " " + s.bu;
      const std::string read = m + (s.na >= 10000 ? "10.000" : s.lane);
      CHECK(is(current(sign * s.na, 3), micro(lane.c_str()))); CHECK(is(reading(sign * s.na), micro(read.c_str()))); CHECK(is(ranged(sign * s.na, 1, kA), big.c_str())); } }
  CHECK(is(ranged(118004, 1, kA), "118.005 \xC2\xB5" "A")); CHECK(is(ranged(-118004, 1, kA), "-118.00 \xC2\xB5" "A")); CHECK(is(reading(-118004), micro("-118.00")));
  CHECK(is(ranged(-99994, 1, kA), "-99.995 \xC2\xB5" "A")); CHECK(is(ranged(999995, 1, kA), "999.995 \xC2\xB5" "A")); CHECK(is(ranged(-999995, 1, kA), "-1.000 mA")); CHECK(is(reading(-999995), "-1.000 mA"));
  CHECK(is(current(3, 3, false), micro("0.00"))); CHECK(is(current(-5, 3, false), micro("-0.01"))); CHECK(is(current(9994, 4, false), micro("9.99"))); CHECK(is(current(9995, 4, false), micro("10.00")));   /* MID or HIGH fixed: 10 nA */
  CHECK(is(ranged(7000, 2, kA), "7.0 \xC2\xB5" "A")); CHECK(is(ranged(26026000, 3, kA), "26.03 mA"));   /* MID and HIGH as they were */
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
  for (uint8_t t = 0; t <= kRun; t++) { const Stat i = stat(t, kI), p = stat(t, kP); CHECK(i.mean <= -9 && i.mean >= -10 && i.lo == -20 && i.hi == 3); CHECK(p.mean == -33 && p.lo == -66 && p.hi == 10); }
  static const uint16_t kN[] = {2, 20, 100, 240};
  for (uint8_t w = 0; w < kWindows; w++) { const Point &p = at(w, (uint16_t)(count(w, false) - 1)); CHECK(count(w, false) == kN[w] && nano(p, kI, 1) == -20 && nano(p, kI, 2) == 3 && nano(p, kP, 0) == -33); }
  r.i[0] = r.i[1] = r.i[2] = 3000000000ll; add(r, true); CHECK(three(stat(0, kI).hi)); reset();
  add(r, false); CHECK(stat(0, kI).mean == PanelData::kNone && stat(kRun, kP).hi == PanelData::kNone && stat(0, kV).mean == 3300000000ll && nano(at(0, 0), kP, 0) == PanelData::kNone && nano(at(0, 0), kV, 0) == 3300000000ll);
  add(r, true); CHECK(three(stat(0, kI).mean) && three(stat(2, kI).mean)); reset();
}

static void type(const char *s) { for (; *s; s++) press(std::string(1, *s)); }

static void flow() {
  run({}); Set &s = core.st.set;
  press("SIDE1"); type("5.25"); CHECK(s.mv == 3300); press("ENTER"); CHECK(s.mv == 5250);
  press("SIDE2"); type("120"); press("ENTER"); CHECK(s.ua == 120000);
  press("+1"); CHECK(s.ua == 120000); press("-1");                          // a turn alone changes nothing (12-27)
  press("PUSH"); press("+1"); press("SIDE3"); CHECK(s.ua == 120000);        // the push starts an edit, CANCEL drops it
  press("PUSH"); press("+2"); press("ENTER"); CHECK(s.ua == 140000);
  press("SIDE1"); type("16"); press("ENTER"); CHECK(s.mv == 5250); press("SIDE3");   // too high: refused
  press("SIDE1"); type("1.23456"); press("ENTER"); CHECK(s.mv == 1235);     // five digits at most, then rounded to 1 mV
  press("SIDE1"); type("7"); press("DEL"); press("ENTER"); CHECK(s.mv == 1235);
  press("SIDE1"); press("PUSH"); press("PUSH"); press("+1"); press("ENTER"); CHECK(s.mv == 1245);   // the push sets, the next one is a digit finer
  press("SIDE1"); type("."); press("ENTER"); CHECK(s.mv == 1245);
  press("SIDE1"); type("3"); press("SIDE2"); press("ENTER"); CHECK(s.mv == 1245 && s.ua == 140000);
  core.dist = true; core.push(); press("wait3"); CHECK(show("disturbed reading")); press("ENTER"); CHECK(core.on()); press("wait1"); core.dist = false; core.push(); show("normal again");
  press("TRIP"); CHECK(core.trip); press("OUTPUT"); CHECK(!core.on()); press("ENTER"); CHECK(!core.trip); press("OUTPUT"); CHECK(core.on());
  press("SOFT5"); press("SOFT1"); press("+9"); press("+1"); press("PUSH"); press("+1"); press("ENTER"); CHECK(s.range == 1);
  run({"SOFT5", "SOFT5", "+2", "PUSH"}); CHECK(!strcmp(PanelScreen::page(), "front panel")); press("PUSH"); press("-1"); CHECK(core.st.set.backlight == 55); press("SIDE2"); CHECK(core.st.set.backlight == 60);
  for (int i = 0; i < 20; i++) { if (!i) press("PUSH"); press("-1"); } press("ENTER"); CHECK(core.st.set.backlight == CFG_UI_BL_MIN);
  press("+4"); press("PUSH"); press("+1"); press("ENTER"); CHECK(core.st.set.introOff == 1);
  press("+2"); press("PUSH"); press("-1"); press("ENTER"); CHECK(core.st.set.keyTheme == 11);
  press("SOFT5"); press("-1"); press("PUSH"); CHECK(!strcmp(PanelScreen::page(), "display")); press("PUSH"); press("+1"); press("ENTER"); CHECK(core.st.set.look == 1);
  press("SOFT5"); press("SIDE1"); CHECK(core.st.set.look == 1); press("SIDE1"); CHECK(core.st.set.look == 0 && core.st.set.introOff == 0);
  press("SIDE1"); press("wait4"); press("PUSH"); press("SIDE2");
  press("SOFT2"); press("OUTPUT"); press("SIDE1"); press("wait1"); CHECK(ui.sweepN == 4 && core.run >= 0); press("SIDE2"); CHECK(ui.sweepN == 4);
  press("wait15"); CHECK(core.run < 0 && !core.on());
  press("SIDE2"); press("PUSH"); press("+1"); press("ENTER"); type("2.5"); press("ENTER"); type("0.5"); press("ENTER"); press("SIDE1"); CHECK(ui.sweepN == 5);
  bool found = false; for (uint32_t k = 0; k < ui.sweepN; k++) found |= ui.sweep[k].mv == 2500 && ui.sweep[k].ms == 500 && ui.sweep[k].ramp == 1; CHECK(found);
  press("SIDE1"); CHECK(!core.on());
  // the averages: 0.1 s shows each reading, 2 s only every twentieth
  uint32_t st = core.st.n; CHECK(st > 0);
}

// The 1 ms steps the main core writes between two readings, as CapModel does. lo, hi: single readings this far under and over the mean
static void ms(uint32_t uv, int64_t na, bool none = false, uint32_t t = 1, int64_t lo = 0, int64_t hi = 0, uint32_t dip = 0, uint32_t top = 0) {
  const bool big = na > INT32_MAX;
  ui.ms[ui.msWr % kMsRing] = {uv / 4u | (none ? kMsNone : big ? kMsBig : 0u) | t << kMsShift, none ? 0 : (int32_t)(big ? na >> 10 : na), msVolt(uv - dip), msVolt(uv + top), msKey(none ? 0 : na - lo), msKey(none ? 0 : na + hi)}; ui.msWr = ui.msWr + 1u;
}
static Ms ms1(uint32_t v, int32_t i) { const uint16_t uv = msVolt((v & kMsV) * 4u), na = msKey((v & kMsBig) != 0u ? (int64_t)i * 1024 : i); return {v, i, uv, uv, na, na}; }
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
  // the lines' points: lowest, highest and mean of their own steps, their times, gaps, over 2.147 A, power. 1: the 2 s window
  PanelData::reset(); int64_t lo = 0, hi = 0, mid = 0; uint32_t ago = 0;
  const auto fine = [&](uint8_t w, uint16_t k, PanelData::Q q) { PanelData::Sample x{}; const bool ok = sampleAt(w, true, k, q, x); ago = x.ago; lo = PanelData::nano(x.lo, q); hi = PanelData::nano(x.hi, q); mid = PanelData::nano(x.mean, q); return ok; };
  for (int k = 0; k < 18; k++) PanelData::step(ms1((uint32_t)(3300000 + k * 256) / 4u | 1u << kMsShift, 1000 + (k == 10 ? 500000 : k)));
  CHECK(PanelData::count(0, true) == 18 && PanelData::count(1, true) == 3 && PanelData::count(2, true) == 1);
  CHECK(fine(1, 0, PanelData::kI) && ago == 14 && lo == 1000 && hi == 1007 && llabs(mid - 1003) <= 1);
  CHECK(fine(1, 1, PanelData::kI) && lo == 1008 && llabs(hi - 501000) <= 256 && llabs(mid - (7 * 1012 - 1010 + 1009 + 501000) / 8) <= 140);
  CHECK(fine(1, 2, PanelData::kI) && ago == 1 && lo == 1016 && hi == 1017);
  CHECK(fine(1, 1, PanelData::kP) && llabs(lo - 3330) <= 4 && llabs(hi - 1655000) <= 1700);
  CHECK(fine(1, 2, PanelData::kV) && llabs(lo - 3304096000ll) <= 256000 && llabs(hi - 3304352000ll) <= 256000);
  CHECK(fine(0, 17, PanelData::kI) && lo == 1017 && hi == 1017 && ago == 1);
  PanelData::gap(16); PanelData::step(ms1(825000u | kMsBig | 1u << kMsShift, 2929688)); PanelData::step(ms1(825000u | kMsNone | 32u << kMsShift, 0));
  CHECK(PanelData::count(1, true) == 9 && !fine(1, 3, PanelData::kI) && !fine(1, 3, PanelData::kV));
  CHECK(fine(1, 4, PanelData::kI) && llabs(lo - 3000000512ll) <= 1500000 && hi == lo);
  CHECK(!fine(1, 6, PanelData::kI) && fine(1, 6, PanelData::kV) && llabs(lo - 3300000000ll) <= 256000);
  // -20 mA and a voltage of 15 V come back
  PanelData::reset(); PanelData::step(ms1(3750000u | 1u << kMsShift, -20000000)); CHECK(fine(0, 0, PanelData::kI) && llabs(hi + 20000000) <= 10000); CHECK(fine(0, 0, PanelData::kV) && llabs(hi - 15000000000ll) <= 256000);

  // the trigger holds each line with its window, ENTER starts it empty
  { PanelData::reset(); Reading x{}; const auto part = [&](int n) { for (int k = 0; k < n; k++) { for (int j = 0; j < 100; j++) PanelData::step(ms1(825000u | 1u << kMsShift, 1000)); PanelData::add(x, true); } };
    part(300); PanelData::hold(20); CHECK(!PanelData::held(1)); part(16); CHECK(PanelData::held(0) && PanelData::held(1) && !PanelData::held(2)); part(143); CHECK(!PanelData::held(2)); part(1); CHECK(PanelData::held(2));
    fine(1, 0, PanelData::kI); const uint32_t was = ago; part(3); PanelData::step(ms1(825000u | 7u << kMsShift, 900000)); PanelData::gap(40);
    fine(1, 0, PanelData::kI); CHECK(ago == was && PanelData::count(1, true) == 250);
    PanelData::live(); CHECK(PanelData::count(1, true) == 0 && PanelData::count(2, false) == 0); part(1); CHECK(PanelData::count(0, true) == 100); PanelData::reset(); }

  // Pause: every window stands still; Live: what was before stays, the paused time is empty
  { PanelData::reset(); Reading x{}; x.i[0] = x.i[1] = x.i[2] = 5000; const auto part = [&](int n) { for (int k = 0; k < n; k++) { for (int j = 0; j < 100; j++) PanelData::step(ms1(825000u | 1u << kMsShift, 5000)); PanelData::add(x, true); } };
    part(3000); PanelData::pause(); CHECK(PanelData::held(0) && PanelData::held(1) && PanelData::held(2) && PanelData::held(3) && PanelData::mark(3) == -1);
    const uint16_t slow = PanelData::count(3, false); part(100); CHECK(PanelData::count(3, false) == slow && PanelData::count(2, false) == 100);
    PanelData::resume(10000); CHECK(!PanelData::held(2) && !PanelData::held(3) && PanelData::count(3, false) == slow + 4);
    CHECK(PanelData::nano(PanelData::at(3, 0), PanelData::kI, 0) == 5000 && PanelData::nano(PanelData::at(3, (uint16_t)(slow + 3)), PanelData::kV, 0) == PanelData::kNone);
    CHECK(PanelData::stat(3, PanelData::kI).mean == 5000 && PanelData::stat(2, PanelData::kI).mean == 5000);   // 100 of the 200 points are the pause
    uint32_t cover = 0; (void)PanelData::stat(2, PanelData::kI, &cover); CHECK(cover == 10000);
    part(2); CHECK(PanelData::count(2, false) == 100); PanelData::reset(); }

  // the graph moves with the panel's refresh, a partial redraw is a full one, the figures change with the readings only
  // on the 2 s window: the plot is pushed, one turn down from 20 s. There every frame has moved by 2 px
  struct { const char *kind; std::vector<std::string> keys; const char *name; int least; } const kRun[] = {
    {"pulses", {"SOFT2", "PUSH", "-1", "PUSH"}, "graph, all three, pulses", 612}, {"sensor", {"SOFT2", "PUSH", "-1", "PUSH"}, "graph, all three, sensor", 612}, {"sine", {"SOFT2", "PUSH", "-1", "PUSH"}, "graph, all three, sine", 612}, {"sine", {"SOFT2", "PUSH", "-1", "PUSH", "SIDE1"}, "graph, current, sine", 612},
    {"sine", {"SOFT2", "PUSH", "-1", "PUSH", "SIDE2"}, "graph, all three, sine, log", 612}, {"pulses", {"SOFT2", "PUSH", "-1", "PUSH", "SIDE1", "SIDE1"}, "graph, voltage, pulses", 612}, {"sine", {}, "home", 0}};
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
  for (uint8_t w = 2; w < kWindows; w++) { const int k = mark(w) * count(w, false) / 1000; CHECK(held(w) && count(w, false) == (w == 2 ? 100 : 240) && k == count(w, false) / 5); CHECK(at(w, (uint16_t)(k - 1)).v == 0 && at(w, (uint16_t)k).v >= 1000000u); }
  CHECK(mark(0) == -1 && mark(1) == -1 && count(1, false) == 20 && at(1, 3).v == 0 && at(1, 4).v >= 1000000u);   // the short ones: held around the event, no mark
  live(); CHECK(!held(2) && count(2, false) == 0 && count(3, false) == 0 && mark(2) == -1); add(x, true); add(x, true); CHECK(count(2, false) == 1);
  hold(100); add(x, true); add(x, true); CHECK(held(2) && mark(2) == 995); hold(0); CHECK(!held(2)); for (int k = 0; k < 200; k++) add(x, true); CHECK(held(2) && mark(2) == 5); reset(); CHECK(!held(2));
  auto armed = [] { return (core.st.flags & kArmed) != 0; };
  run({}); Set &s = core.st.set; press("SOFT5"); press("SOFT4"); press("SIDE1"); CHECK(armed()); show("armed"); press("SIDE1"); CHECK(!armed());
  press("ENTER"); CHECK(armed()); press("SIDE2"); CHECK(!armed()); press("SIDE1"); CHECK(armed() && (core.st.flags & kInputsOn)); press("SIDE1");
  press("+1"); press("PUSH"); press("+2"); press("ENTER"); CHECK(s.trigSrc == 5); press("+1"); press("PUSH"); press("+1"); press("ENTER"); CHECK(s.trigFall == 1);
  press("+1"); press("PUSH"); press("+2"); press("ENTER"); CHECK(s.trigPre > 20); press("SIDE1");
  for (int i = 0; i < 600 && armed(); i++) { ticks(1); } CHECK(!armed()); show("triggered"); CHECK(!held(2)); ticks(170); CHECK(held(0) && held(1) && held(2) && !held(3)); show("held"); CHECK(PanelScreen::find("Triggered") != nullptr);
  press("SIDE3"); press("SOFT2"); show("graph held"); press("SIDE1"); show("graph I held"); press("SIDE1"); show("graph V held"); press("SIDE1"); show("graph P held"); press("SIDE3"); show("graph cursor held"); press("SOFT3"); show("stats held"); press("SOFT4"); show("log"); press("SOFT2"); press("ENTER"); CHECK(!held(0)); show("graph live");
  // the saved sweep comes in once, a changed one goes out
  restart(); ui.sweepN = 2; ui.sweep[0] = {0, 0, 1000, 500}; ui.sweep[1] = {1, 0, 2000, 700}; PanelScreen::begin(&ui, fence, "1.0.0"); core.st.flags |= kSweepIn; ticks(2);
  press("SOFT5"); press("SOFT2"); press("SIDE2"); CHECK(core.kept.size() == 3 && core.kept[0].mv == 1000 && core.kept[2].mv == 2000 && core.kept[2].ramp == 1); press("DEL"); CHECK(core.kept.size() == 2);
  // the recording mark
  run({}); core.st.flags |= kRec; ticks(1); show("rec"); core.load = "short"; ticks(2); show("rec, short"); core.load = "r10"; core.st.set.ua = 100000; ticks(2); show("rec, CC");
}

// the graph and statistics pages against the app: windows, Pause and Live, cursors as a selection, the scale
static void app() {
  using namespace PanelData;
  const auto has = [](const char *s) { PanelScreen::refresh(false); return PanelScreen::find(s) != nullptr; };
  const auto say = [&](const char *s) { if (!has(s)) { printf("no '%s' on %s\n", s, PanelScreen::page()); return false; } return true; };
  run({"SOFT2"}); ticks(250); CHECK(say("-20 s") && say("Live") && say("0 s") && say("LOW") && say("Now") && !has("Paused"));
  // the knob chooses the app's four windows, and no other
  press("PUSH"); press("-9"); CHECK(say("-200 ms")); press("+1"); CHECK(say("-2 s")); press("+1"); CHECK(say("-20 s")); press("+9"); CHECK(say("-10 min")); press("-1"); press("ENTER");
  // ENTER with keys: Pause, again: Live. What was before stays
  press("SOFT2"); const uint16_t n = count(3, false);
  press("ENTER"); CHECK(held(0) && held(1) && held(2) && held(3) && say("Last") && say("ENTER: live") && !has("PAUSED")); ticks(50); CHECK(say("Last") && count(3, false) == n);
  press("ENTER"); CHECK(!held(2) && say("Now") && count(3, false) >= n + 1 && count(2, false) == 100);
  // a cursor pauses, and the part between the two is the app's selection: length, peak, charge
  run({"SOFT2"}); ticks(250); press("SIDE3"); CHECK(held(2) && say("10 s") && say("Peak ") && say("C"));
  press("SIDE3"); press("SIDE3"); CHECK(held(2) && !has("Peak "));   // OFF: still paused, as the app's view
  press("SIDE3"); press("SOFT3"); CHECK(say("A to B") && say("DURATION") && say("10 s") && say("MEAN"));
  press("SIDE2"); CHECK(!has("A to B") && say("Whole"));   // the app's Clear selection
  press("SOFT2"); press("ENTER"); CHECK(!held(2));
  // statistics: the run, then each window; the run shows the time of the totals
  press("SOFT3"); CHECK(say("Whole") && say("MEAN") && say("MIN") && say("MAX") && say("CHARGE") && say("ENERGY") && say("00:") && !has("P-P"));
  press("SIDE2"); CHECK(say("200 ms")); press("SIDE2"); CHECK(say("2 s")); press("SIDE2"); CHECK(say("20 s")); press("SIDE2"); CHECK(say("10 min")); press("SIDE2"); CHECK(say("Whole"));
  // a single short peak does not set the scale: it is cut and marked. A train of pulses does
  const auto feed = [&](int ms_, int every, int len) { for (int k = 0; k < ms_; k++) { ms(3300000, every != 0 && k % every < len ? 118000000 : 4200); PanelScreen::tick(1); if (k % 100 == 99) { core.tick(); show("feed"); } } };
  const auto linear = [&] { if (!has("LIN")) press("SIDE2"); };
  run({"SOFT2"}); linear(); core.load = "tiny"; feed(21000, 0, 0); ms(3300000, 118000000); ms(3300000, 118000000); PanelScreen::tick(2); feed(3300, 0, 0); show("one peak");
  CHECK(!has("0 mA") && say("\xC2\xB5" "A"));
  run({"SOFT2"}); linear(); feed(24000, 50, 10); show("pulses"); CHECK(say("mA"));
  // a current under 0 is drawn under 0, down to -20 mA
  run({"SOFT2", "SIDE1"}); core.load = "neg"; ticks(250); PanelScreen::refresh(true); full(g_panel); CHECK(say("-5.0"));
  // a power from under 0 to 30 W: the grid step is over 32 bits, the bottom line stays just under 0
  run({"SOFT2"}); core.load = "neg"; ticks(100); for (int k = 0; k < 60; k++) { core.load = k % 2 ? "neg" : "r1"; core.st.set.ua = 3000000; core.st.set.mv = 12000; ticks(1); show("30 W"); }
  CHECK(!has("-125") && !has("-100 W") && say("W"));
  // armed again with a cursor on a held picture: the picture goes, the cursor with it
  run({"SOFT5", "SOFT4", "SIDE1", "SIDE3", "SOFT2", "wait40"}); CHECK(held(2)); press("SIDE3"); CHECK(say("Peak ")); core.st.flags |= kArmed; core.push(); ticks(1); CHECK(!held(2) && !has("Peak ")); PanelScreen::refresh(true); full(g_panel); ticks(3); show("armed again");
}

// Every setup page with the longest value of every row, still and open.
static void longest() {
  run({}, [] { Set &s = core.st.set; s.mv = 15200; s.ua = 3300000; s.ovpMv = 16000; s.disMs = 10000; s.overUs = 1000000; s.battCapUah = 1000000000u; s.battResUohm = 200000000u; s.battCutMv = 15000; s.pulseDelayUs = s.pulseWidthUs = 100000; s.lowUa = 450; s.swNs = 1234500;
    s.mask = 0xFFFFFFFCu; s.lanLink = 3; s.usbIn = 0; s.atLimit = 2; s.limitMs = 900; s.relay = 2; s.backlight = s.keyLights = s.keyRest = s.volume = 100; s.fan = 55; s.keyTheme = 7; s.look = 1; s.hide = 7; core.st.battUah = 999999999; core.st.battSoc = 1000; });
  core.st.ip = 0xDFFFFEFEu; core.trip = 0;
  static const std::vector<std::string> kTo[] = {{"SOFT1"}, {"SOFT3"}, {"SOFT5", "+1", "-9", "+1", "PUSH"}, {"SOFT5", "+1", "-9", "+2", "PUSH"}, {"SOFT5", "+1", "-9", "+3", "PUSH"}, {"SOFT5", "+1", "-9", "+4", "PUSH"}, {"SOFT5", "+1", "-9", "+5", "PUSH"}, {"SOFT1", "+12", "PUSH"}};
  int seen = 0; press("SOFT5");
  for (const auto &to : kTo) { for (const auto &k : to) press(k); for (int i = 0; i < 13; i++) { show("longest"); press("PUSH"); show("longest, open"); press("+1"); show("longest, turned");
      if (PanelScreen::where().ed != 0) { PanelScreen::key(1, 8, 0); PanelScreen::key(3, 8, 0); PanelScreen::key(2, 8, 0); core.push(); press("+1"); } seen++; } press("SOFT1"); press("SOFT5"); press("SOFT5"); }
  CHECK(seen == 8 * 13);
}

static bool sees(const char *a);
// Home: the trips in the unit beside SET and LIMIT, over the long names. DIR: a picture of each
static void homeTrips(const char *dir) {
  struct T { const char *name; uint32_t ov; uint16_t oc; const char *a, *b, *l, *l2; std::vector<std::string> keys; void (*before)(); };
  static const T k[] = {
    {"set", 4500, 1000, "OVP 4.50", "OCP 1.00", "SET", "LIMIT", {}, nullptr}, {"not-set", 16000, 3300, "OVP 0", "OCP 0", "SET", "LIMIT", {}, nullptr},
    {"widest", 15990, 3290, "OVP 15.99", "OCP 3.29", "SET", "LIMIT", {}, nullptr}, {"small", 5200, 50, "OVP 5.20", "OCP 0.05", "SET", "LIMIT", {}, nullptr},
    {"3mA", 12000, 3, "OVP 12.00", "OCP 3mA", "SET", "LIMIT", {}, nullptr}, {"lowest", 500, 5, "OVP 0.50", "OCP 0.01", "SET", "LIMIT", {}, nullptr},
    {"edit-v", 15250, 2500, "OVP 15.25", "OCP 2.50", "SET", "LIMIT", {"SIDE1", "+3"}, nullptr}, {"edit-i", 15250, 2500, "OVP 15.25", "OCP 2.50", "SET", "LIMIT", {"SIDE2", "+3"}, nullptr},
    {"knob-v", 15990, 2500, "OVP 15.99", "OCP 2.50", "SET", "LIMIT", {"+1", "-1"}, nullptr}, {"knob-i", 15990, 2500, "OVP 15.99", "OCP 2.50", "SET", "LIMIT", {"+1"}, nullptr},
    {"battery", 15990, 3290, "OVP 15.99", "OCP 3.29", "BATTERY", "FOLD AT", {"wait1"}, [] { core.st.set.atLimit = 1; fakeBatt(0, 1, 8000); core.st.batt = kBattRuns; }},
    {"paused", 15990, 3290, "OVP 15.99", "OCP 3.29", "PAUSED", "OFF AT", {"wait1"}, [] { core.st.set.atLimit = 2; fakeBatt(0, 1, 8000); core.st.batt = kBattPaused; }},
    {"empty", 16000, 3300, "OVP 0", "OCP 0", "EMPTY", "LIMIT", {"wait1"}, [] { fakeBatt(0, 1, 0); core.st.batt = kBattEmpty; }},
    {"fold", 16000, 3300, "OVP 0", "OCP 0", "SET", "FOLD AT", {"SIDE2", "+3"}, [] { core.st.set.atLimit = 1; }},
    {"focused", 15990, 3290, "OVP 15.99", "OCP 3.29", "SET", "OFF AT", {"+1"}, [] { f1(); core.st.set.atLimit = 2; }}};
  static T now; int n = 0;
  for (const T &t : k) { now = t; run(t.keys, [] { if (now.before) now.before(); core.st.set.ovpMv = now.ov; core.st.set.overMa = now.oc; });
    CHECK(PanelScreen::where().page == 0); for (const char *w : {t.a, t.b, t.l, t.l2}) CHECK(sees(w)); if (PanelScreen::homeHit()) { g_bad++; printf("FAIL %s: '%s' touches another text\n", t.name, PanelScreen::homeHit()); }
    show(t.name); n++;
    if (dir) { full(g_full); std::vector<uint8_t> rgb(480 * 320 * 3); for (size_t i = 0; i < g_full.size(); i++) { const uint16_t c = g_full[i]; rgb[i * 3] = (uint8_t)((c >> 11) * 255 / 31); rgb[i * 3 + 1] = (uint8_t)(((c >> 5) & 63) * 255 / 63); rgb[i * 3 + 2] = (uint8_t)((c & 31) * 255 / 31); }
      CHECK(png_write_rgb((std::string(dir) + "/" + t.name + ".png").c_str(), 480, 320, rgb.data())); } }
  // a changed trip is drawn at once and alone, the same one again draws nothing
  run({"OUTPUT", "wait1"}); core.push(); show("still"); g_rects.clear(); PanelScreen::refresh(false); CHECK(g_rects.empty());
  core.st.set.ovpMv = 4250; core.push(); show("over-voltage changed"); CHECK(!g_rects.empty()); for (const Frame::Rect &r : g_rects) CHECK(r.x >= 290 && r.x + r.w <= 384 && r.y >= 28 && r.y + r.h <= 80);
  core.st.set.overMa = 1500; core.push(); show("over-current changed"); CHECK(!g_rects.empty()); for (const Frame::Rect &r : g_rects) CHECK(r.x >= 290 && r.x + r.w <= 384 && r.y >= 116 && r.y + r.h <= 168);
  core.push(); show("the same"); CHECK(g_rects.empty()); CHECK(sees("OVP 4.25") && sees("OCP 1.50"));
  printf("home, trips: %d cases\n", n);
}

static void monkey(uint32_t seed, int n) {
  restart(); srand(seed); PanelScreen::begin(&ui, fence, "1.0.0"); ticks(5); show("start");
  static const char *const K[] = {"SOFT1", "SOFT2", "SOFT3", "SOFT4", "SOFT5", "SOFT5", "SIDE1", "SIDE2", "SIDE3", "PUSH", "PUSH", "ENTER", "DEL", ".", "1", "5", "9", "0", "+1", "-1", "+4", "-3", "OUTPUT", "wait0.3", "wait2", "TRIP", "wait12"};
  static const char *const L[] = {"sensor", "r1k", "r10", "short"};
  for (int i = 0; i < n; i++) { const char *k = K[rand() % (sizeof(K) / sizeof(K[0]))]; if (!strcmp(k, "TRIP") && rand() % 4) k = "+1"; press(k); if (rand() % 40 == 0) core.st.flags ^= kRec; if (rand() % 50 == 0) core.load = L[rand() % 4]; if (rand() % 3 == 0) ticks(1);
    char w[64]; sprintf(w, "seed %u step %d %s", seed, i, k); if (!show(w) && g_bad > 10) return; }
}

// The rows of 12-27: shown as the unit has it, changed, limited, and the command that goes out.
static bool went(uint8_t op, uint32_t a, int n) { if (core.sent == n + 1 && core.op == op && core.arg == a) return true; printf("sent %d: op %u arg %u, want op %u arg %u\n", core.sent - n, core.op, core.arg, op, a); return false; }
static bool sees(const char *a) { show(a); PanelScreen::refresh(true); if (PanelScreen::shows(a)) return true; printf("not on screen: '%s'\n", a); return false; }
static void outputRows() {
  run({"SOFT5", "SOFT1"}); Set &s = core.st.set; core.push(); ticks(1);
  int n;
  // from the unit (the page, SCPI): every value is shown
  s.relay = 1; s.chargeFirst = 1; s.disRelay = 1; s.disMs = 3000; s.sense = 1; core.push(); press("+6");
  CHECK(sees("Output relay")); CHECK(sees("Open")); CHECK(sees("Charge first")); CHECK(sees("Closed"));
  press("+4"); CHECK(sees("3")); CHECK(sees("Running")); s.relay = 0; s.chargeFirst = 0; s.disRelay = 0; core.push();
  // output relay: Auto, Closed, Open
  run({"SOFT5", "SOFT1", "+4"}); n = core.sent; press("PUSH"); press("+1"); CHECK(core.sent == n); press("ENTER"); CHECK(went(kRelay, 2, n) && core.st.set.relay == 2); CHECK(sees("Closed"));
  n = core.sent; press("PUSH"); press("+1"); press("ENTER"); CHECK(went(kRelay, 1, n) && !core.on()); CHECK(sees("Open"));   // Open: the output goes off
  n = core.sent; press("PUSH"); press("-1"); press("ENTER"); CHECK(went(kRelay, 2, n) && core.st.set.relay == 1); CHECK(sees("Output is off")); ticks(30); CHECK(sees("Open"));   // refused: the unit's value stays
  n = core.sent; press("PUSH"); press("+1"); press("SIDE2"); CHECK(core.sent == n);                                     // cancelled: nothing goes out
  // charge first, discharge relay, discharge time
  run({"SOFT5", "SOFT1", "+5"}); n = core.sent; press("PUSH"); press("+1"); press("ENTER"); CHECK(went(kChargeFirst, 1, n)); CHECK(sees("On"));
  press("+1"); n = core.sent; press("PUSH"); press("+1"); press("ENTER"); CHECK(core.op == kDisRelay && core.st.set.disRelay == 0); CHECK(sees("Turn the output off first"));
  press("OUTPUT"); ticks(30); n = core.sent; press("PUSH"); press("+1"); press("ENTER"); CHECK(went(kDisRelay, 1, n) && core.st.set.disRelay == 1);
  n = core.sent; press("PUSH"); press("+1"); press("ENTER"); CHECK(went(kDisRelay, 0, n));
  press("+2"); n = core.sent; press("3"); CHECK(core.sent == n); press("ENTER"); CHECK(went(kDisTime, 3000000, n) && core.st.set.disMs == 3000); CHECK(sees("3"));
  n = core.sent; press("2"); press("."); press("5"); press("ENTER"); CHECK(went(kDisTime, 2500000, n)); CHECK(sees("2.5"));
  n = core.sent; press("1"); press("1"); press("ENTER"); CHECK(core.sent == n); CHECK(sees("Highest is 10 s")); press("SIDE2"); ticks(30);
  press("0"); press("ENTER"); CHECK(core.sent == n); CHECK(sees("Lowest is 1 s")); press("SIDE2"); ticks(30);
  // discharge now: asks, No is the start
  press("+1"); n = core.sent; press("ENTER"); CHECK(sees("Discharge now?")); press("ENTER"); CHECK(core.sent == n);
  press("ENTER"); press("+1"); press("ENTER"); CHECK(went(kDisRelay, 1, n) && core.st.set.disRelay == 1); CHECK(sees("Running"));
  press("OUTPUT"); ticks(30); n = core.sent; press("ENTER"); CHECK(core.sent == n && sees("Turn the output off first"));
}
static void coldBar() {   // just under 0 C: no "-0"
  run({"OUTPUT"}, [] { core.lan = false; });   // room for it
  for (const int d : {-14, -6, -4, -1, 0, 4, 5}) {
    UiShare::State st = core.st; st.tempDc = (int16_t)d; PanelScreen::update(st);
    char t[12]; snprintf(t, sizeof(t), "%d \xC2\xB0" "C", d < 0 ? -((-d + 5) / 10) : (d + 5) / 10); CHECK(sees(t));
  }
  core.lan = true;
}
static void protectRows() {
  run({"SOFT5", "SOFT3", "+1"}); Set &s = core.st.set; int n = core.sent;
  CHECK(sees("Over-current trip")); CHECK(sees("3300"));
  press("1"); press("5"); press("0"); press("0"); CHECK(core.sent == n); press("ENTER"); CHECK(went(kOverCurr, 1500000, n) && s.overMa == 1500); CHECK(sees("1500"));
  n = core.sent; press("3"); press("5"); press("0"); press("0"); press("ENTER"); CHECK(core.sent == n); CHECK(sees("Highest is 3300 mA")); press("SIDE2"); ticks(30);
  press("+1"); n = core.sent; press("2"); press("0"); press("ENTER"); CHECK(went(kOverDelay, 20000, n)); CHECK(sees("20"));
  n = core.sent; press("2"); press("0"); press("0"); press("0"); press("ENTER"); CHECK(core.sent == n); press("SIDE2"); ticks(30);
  n = core.sent; press("1"); press("."); press("5"); press("ENTER"); CHECK(went(kOverDelay, 1500, n)); CHECK(sees("1.5"));   // what is set is what stands there
  const uint32_t was = s.overUs; s.overUs = 400; core.push(); CHECK(sees("0.4")); CHECK(!sees("0")); s.overUs = was; core.push();
  press("+2"); CHECK(sees("LDO power limit"));
  press("+1"); n = core.sent; press("1"); press("2"); press("ENTER"); CHECK(went(kMaxMv, 12000000, n) && s.maxMv == 12000); CHECK(sees("12.000"));
  n = core.sent; press("2"); press("0"); press("ENTER"); CHECK(core.sent == n); CHECK(sees("Highest is 15.2 V")); press("SIDE2"); ticks(30);
  n = core.sent; press("1"); press("ENTER"); CHECK(went(kMaxMv, 1000000, n) && s.maxMv == 12000); CHECK(sees("Lower the voltage first")); ticks(30); CHECK(sees("12.000"));
  press("+1"); n = core.sent; press("2"); press("."); press("5"); press("ENTER"); CHECK(went(kMaxMa, 2500000, n)); CHECK(sees("2.500"));
  n = core.sent; press("4"); press("ENTER"); CHECK(core.sent == n); CHECK(sees("Highest is 3.3 A")); press("SIDE2"); ticks(30);
  // from the unit
  s.overMa = 250; s.overUs = 7000; s.maxMv = 5000; s.maxUa = 1000000; core.push(); press("-5"); CHECK(sees("250.0")); CHECK(sees("7")); press("+5"); CHECK(sees("5.000")); CHECK(sees("1.000"));
}

static void systemRows() {
  const auto page = [](const char *p) { const bool ok = !strcmp(PanelScreen::page(), p); if (!ok) printf("page %s, want %s\n", PanelScreen::page(), p); return ok; };
  Set *s = &core.st.set; int n;
  // the five pages, each opened from SYSTEM with its row, back with a long push to that row
  run({"SOFT5", "SOFT5"}); CHECK(page("system"));
  static const char *const kName[] = {"measurement", "display", "front panel", "network", "unit"};
  static const char *const kHead[] = {"MEASUREMENT", "DISPLAY", "FRONT PANEL", "NETWORK", "SYSTEM"};
  for (int k = 0; k < 5; k++) { press("SOFT5"); press("-9"); press(std::string("+") + std::to_string(k + 1)); press("PUSH"); CHECK(page(kName[k])); CHECK(sees(kHead[k]));
    PanelScreen::key(1, 8, 0); PanelScreen::key(3, 8, 0); PanelScreen::key(2, 8, 0); core.push(); CHECK(page("system")); CHECK(PanelScreen::where().i == k); }
  // measurement
  run({"SOFT5", "SOFT5", "+1", "-9", "+1"}); press("PUSH"); CHECK(page("measurement")); CHECK(PanelScreen::find("oftware") == nullptr && PanelScreen::find("ardware") == nullptr); CHECK(sees("400")); CHECK(sees("40"));
  press("+1"); n = core.sent; press("3"); press("0"); press("0"); press("ENTER"); CHECK(went(kRangeLow, 300, n) && s->lowUa == 300); CHECK(sees("300"));
  n = core.sent; press("5"); press("0"); press("0"); press("ENTER"); CHECK(core.sent == n); CHECK(sees("Highest is 450 \xC2\xB5" "A")); press("SIDE2"); ticks(30);
  press("+1"); n = core.sent; press("2"); press("5"); press("ENTER"); CHECK(went(kRangeMid, 25000, n) && s->midMa == 25); CHECK(sees("25"));
  n = core.sent; press("1"); press("9"); press("ENTER"); CHECK(core.sent == n); CHECK(sees("Lowest is 20 mA")); press("SIDE2"); ticks(30);
  press("+1"); CHECK(sees("13.0")); n = core.sent; press("PUSH"); CHECK(core.sent == n && sees("Read only")); ticks(30);
  press("+2"); n = core.sent; press("PUSH"); press("+1"); press("ENTER"); CHECK(went(kHide, 5, n)); CHECK(sees("50 ms"));
  press("+1"); CHECK(sees("Zero now")); press("PUSH"); n = core.sent; CHECK(sees("Zero the current")); press("PUSH"); CHECK(went(kZero, 0, n)); ticks(30);
  press("+1"); n = core.sent; press("PUSH"); press("+1"); press("ENTER"); CHECK(went(kStartZero, 0, n));
  // readings: the app's names
  press("-3"); press("PUSH"); press("+1"); press("ENTER"); CHECK(s->average == 1); CHECK(sees("5/s"));
  press("PUSH"); press("+1"); press("ENTER"); CHECK(s->average == 3); CHECK(sees("1/s")); press("PUSH"); press("+1"); press("ENTER"); CHECK(s->average == 0); CHECK(sees("10/s"));
  s->average = 4; core.push(); ticks(1); CHECK(sees("0.5/s")); n = core.sent; press("PUSH"); press("ENTER"); CHECK(core.sent == n);   // set before the app's steps: shown, left alone
  // LOW and MID refuse by the limits set, not by fixed ones
  run({"SOFT5", "SOFT5", "+1", "-9", "+1", "PUSH"}, [] { core.load = "midneg"; core.st.set.midMa = 50; }); core.load = "r1k"; core.st.set.lowUa = 200; ticks(5);
  n = core.sent; press("PUSH"); press("+1"); press("ENTER"); CHECK(core.sent == n && sees("Too much current for Low"));
  // front panel: logic port, trigger port, pulse
  run({"SOFT5", "SOFT5", "+1", "-9", "+3", "PUSH", "+7"}); CHECK(page("front panel")); CHECK(sees("Logic port"));
  n = core.sent; press("PUSH"); press("+1"); press("ENTER"); CHECK(went(kInputs, 0, n));
  press("+1"); n = core.sent; press("PUSH"); press("+1"); press("ENTER"); CHECK(went(kTrigPort, 2, n)); CHECK(sees("Out"));
  s->trigPort = 1; core.push(); ticks(1); CHECK(sees("In")); n = core.sent; press("PUSH"); press("ENTER"); CHECK(core.sent == n);   // set by a command: shown, left alone
  press("+1"); n = core.sent; press("5"); press("0"); press("ENTER"); CHECK(went(kPulseDelay, 50, n)); CHECK(sees("50"));
  press("+1"); n = core.sent; press("2"); press("ENTER"); CHECK(core.sent == n); CHECK(sees("Lowest is 3 \xC2\xB5" "s")); press("SIDE2"); ticks(30);
  press("2"); press("5"); press("0"); press("ENTER"); CHECK(went(kPulseWidth, 250, n));
  press("+1"); n = core.sent; press("PUSH"); CHECK(core.sent == n && sees("Set the trigger port to Out")); ticks(30);
  s->trigPort = 2; core.push(); ticks(1); n = core.sent; press("PUSH"); CHECK(went(kSendPulse, 0, n) && core.pulses == 1);
  // network
  run({"SOFT5", "SOFT5", "+1", "-9", "+4", "PUSH"}); CHECK(page("network")); CHECK(sees("100 Mbit, full")); CHECK(sees("DHCP")); CHECK(sees("192.168.1.50")); CHECK(sees("Ethernet"));
  core.usb = 2; ticks(1); CHECK(sees("USB 3.0, LAN")); CHECK(sees("10.77.0.1")); CHECK(sees("192.168.1.50")); core.usb = 1; ticks(1); CHECK(sees("USB 2.0, LAN")); core.lan = false; ticks(1); CHECK(sees("USB 2.0")); core.lan = true; core.usb = 0; ticks(1); CHECK(!sees("10.77.0.1"));
  press("+4"); n = core.sent; press("PUSH"); press("+1"); CHECK(core.sent == n); press("ENTER"); CHECK(went(kDhcp, 0, n)); CHECK(sees("Fixed")); press("+2"); CHECK(sees("255.255.255.0")); CHECK(sees("poweranalyzer-efaf.local"));
  press("+1"); CHECK(sees("SCPI")); CHECK(sees("5025")); press("+3"); CHECK(sees("5024"));
  // system: read only rows, restart and reset ask first
  run({"SOFT5", "SOFT5", "+1", "-9", "+5", "PUSH"}); CHECK(page("unit")); CHECK(sees("0123456789ABCDEF")); CHECK(sees("1.0.0")); { char at[16]; const uint32_t c = core.st.clockS; sprintf(at, "%02u:%02u:%02u", c / 3600 % 24, c / 60 % 60, c % 60); CHECK(sees(at)); } CHECK(sees("DC input, 23.60"));
  s->usbIn = 1; core.push(); ticks(1); CHECK(sees("USB-C, 23.60"));
  press("+4"); n = core.sent; press("PUSH"); CHECK(sees("Restart, output off?")); press("PUSH"); CHECK(core.sent == n && core.reboots == 0);
  press("PUSH"); press("+1"); press("PUSH"); CHECK(went(kReboot, 0, n) && core.reboots == 1);
  press("+1"); n = core.sent; press("PUSH"); CHECK(sees("Reset, output off?")); press("PUSH"); CHECK(core.facts == 0); press("PUSH"); press("+1"); press("PUSH"); CHECK(went(kFactory, 0, n) && core.facts == 1);
}

static const char *batt(const char *part) { show(part); PanelScreen::refresh(true); return PanelScreen::find(part); }
static void battPage(BattFile::Why why = BattFile::kOk) { g_cardWhy = why; run({"SOFT5", "SOFT1", "+12", "PUSH"}); CHECK(!strcmp(PanelScreen::page(), "battery")); }
static bool packIs(int t, int cells) {
  BattFile::Type all[BattFile::kMax]; BattFile::parse(g_card.data(), (uint32_t)g_card.size(), all, BattFile::kMax);
  bool ok = core.st.battSet == 1; for (int i = 0; i < 21; i++) ok &= core.st.battMv[i] == all[t].mv[i] * cells;
  ok &= core.st.set.battCapUah == all[t].capUah && core.st.set.battResUohm == all[t].resUohm * cells && core.st.set.battCutMv == all[t].cutMv * cells;
  if (!ok) printf("pack is not type %d x %d: cap %u res %u cut %u\n", t, cells, core.st.set.battCapUah, core.st.set.battResUohm, core.st.set.battCutMv);
  return ok;
}
// The file itself: good, short, every kind of damage
static void battFileRows() {
  BattFile::Type t[BattFile::kMax]; const std::vector<uint8_t> f = battMake(); const uint32_t n = (uint32_t)f.size();
  CHECK(n == 64 + 9 * 160 && BattFile::parse(f.data(), n, t, BattFile::kMax) == 9);
  CHECK(!strcmp(t[0].name, "NMC (NCM)") && !strcmp(t[8].name, "Lead-acid") && t[7].resUohm == 15000000 && t[0].mv[20] == 4200);
  CHECK(BattFile::parse(f.data(), n + 3, t, BattFile::kMax) == 9);              // padded behind, as SdFile hands it over
  CHECK(BattFile::parse(f.data(), n - 1, t, BattFile::kMax) == 0);              // cut short
  CHECK(BattFile::parse(f.data(), 10, t, BattFile::kMax) == 0);
  CHECK(BattFile::parse(f.data(), n, t, 4) == 4);                               // more than fit: the first ones
  std::vector<uint8_t> x = f; x[64] = 'n'; CHECK(BattFile::parse(x.data(), n, t, BattFile::kMax) == 0);   // one letter: the CRC
  x = f; x[7] = '2'; CHECK(BattFile::parse(x.data(), n, t, BattFile::kMax) == 0);                        // another version
  x = f; x[64 + 49 + 5 * 3] = '9'; battSeal(x); CHECK(BattFile::parse(x.data(), n, t, BattFile::kMax) == 0);   // a falling curve, rightly sealed
  x = f; x[64 + 30] = 'x'; battSeal(x); CHECK(BattFile::parse(x.data(), n, t, BattFile::kMax) == 0);
}
// No card, no file, damaged, unreadable: a few words, and everything else goes on
static void battNoCard() {
  struct { BattFile::Why why; const char *say; } const kW[] = {{BattFile::kNoCard, "No SD card"}, {BattFile::kNoFile, "No batteries on the card"}, {BattFile::kBad, "Battery file is damaged"}, {BattFile::kReadError, "SD card read failed"}};
  for (const auto &w : kW) {
    battPage(w.why); CHECK(sees(w.say)); const int n = core.sent;
    press("SIDE1"); CHECK(sees(w.say) && core.sent == n && core.st.batt == kBattOff);     // START
    press("PUSH"); press("5"); CHECK(core.sent == n && sees(w.say));                      // the Battery row, a number
    press("SIDE3"); CHECK(!strcmp(PanelScreen::page(), "home")); press("SIDE1"); press("+2"); press("ENTER"); CHECK(core.st.set.mv == 3500);
  }
  // a damaged file, rightly read: the parser says so itself
  std::vector<uint8_t> keep = g_card; g_card[100] ^= 1; battPage(); CHECK(sees("Battery file is damaged")); g_card = keep;
  // one that runs goes on with its curve when the card is gone
  g_cardWhy = BattFile::kNoCard; run({}); fakeBatt(3, 2, 7000); core.st.batt = kBattRuns; core.output(true); ticks(5);
  press("SOFT5"); press("SOFT1"); press("+12"); press("PUSH"); CHECK(sees("Battery")); CHECK(sees("Set charge")); CHECK(core.st.batt == kBattRuns && core.st.battMv[20] == 7060);
  press("SIDE2"); CHECK(core.st.batt == kBattPaused); press("SIDE2"); CHECK(core.st.batt == kBattRuns);
  press("SIDE1"); CHECK(core.st.batt == kBattOff && !core.on()); CHECK(sees("No SD card"));
  press("SIDE1"); press("+1"); press("PUSH"); CHECK(core.st.batt == kBattRuns && core.on());   // the unit's curve can start again
  // put back: the next opening reads it again
  g_cardWhy = BattFile::kOk; press("SIDE3"); ticks(3); press("PUSH"); CHECK(!strcmp(PanelScreen::page(), "battery"));
  battPage(); CHECK(sees("NMC"));
}
// The capacity: the longest number there is, typed and by the knob
static void capacityRow() {
  Set &s = core.st.set; const auto typed = [](const char *t) { type(t); press("ENTER"); ticks(1); };
  battPage(); press("1"); ticks(1); press("+3"); typed("2000"); CHECK(s.battCapUah == 2000000);
  int n = core.sent; typed("4294968"); CHECK(core.sent == n && s.battCapUah == 2000000 && sees("Highest is 1000000 mAh")); press("SIDE2"); ticks(30);   // 2^32 uAh and 704
  n = core.sent; typed("9999999"); CHECK(core.sent == n && s.battCapUah == 2000000); press("SIDE2"); ticks(30);
  typed("1234.567"); CHECK(s.battCapUah == 1234567);   // seven digits and the dot
  typed("1000000"); CHECK(s.battCapUah == 1000000000);
  // pushed again and again: each digit, then the coarsest the number has
  for (int k = 0; k < 4; k++) { press("PUSH"); if (k == 3) press("-1"); press("PUSH"); ticks(1); }
  printf("  1000000 mAh, coarsest digit one down: %u uAh\n", s.battCapUah); CHECK(s.battCapUah == 100 || s.battCapUah == 900000000);
  typed("1000000"); ticks(60); for (int k = 0; k < 3; k++) { press("PUSH"); press("PUSH"); ticks(1); } press("PUSH"); press("+12"); press("PUSH"); ticks(1);
  printf("  and up, fast: %u uAh\n", s.battCapUah); CHECK(s.battCapUah == 1000000000);
}
static void batteryRows() {
  battFileRows(); battNoCard();
  g_cardReads = 0; run({}); CHECK(g_cardReads == 0);                      // the card is left alone until the page
  battPage(); CHECK(g_cardReads == 1); Set &s = core.st.set; int n = core.sent;
  // the app's first choice: NMC, one cell, 80 %, its values. Nothing goes to the unit before a choice.
  CHECK(sees("NMC")); CHECK(sees("Cells in series")); CHECK(sees("Start charge")); CHECK(!batt("Typical")); CHECK(sees("Starts at")); CHECK(sees("Empty at")); CHECK(core.sent == n && core.st.battSet == 0);
  CHECK(sees("At 500.0 mA"));
  // every type, by the knob and by its number
  for (int t = 0; t < 9; t++) {
    battPage(); press("PUSH"); press("+" + std::to_string(t == 0 ? 9 : t)); CHECK(batt(kBattRows[8].name) != nullptr); press("PUSH");
    ticks(1); CHECK(packIs(t, 1)); CHECK(core.st.batt == kBattOff && core.st.battStart == 8000);
    battPage(); press(std::to_string(t + 1)); ticks(1); CHECK(packIs(t, 1));
    char name[20]; strcpy(name, kBattRows[t].name); if (char *p = strstr(name, " (")) *p = '\0'; CHECK(sees(name));
    press("PUSH"); CHECK(batt(" to ") != nullptr); press(std::to_string(t + 1)); ticks(1); CHECK(packIs(t, 1));   // in the list
  }
  // cancel leaves the battery
  battPage(); press("1"); ticks(1); press("PUSH"); press("+3"); n = core.sent; press("SIDE2"); CHECK(core.sent == n && packIs(0, 1));
  // cells: the pack; over 15 V is refused with the app's words
  press("+1"); press("3"); press("ENTER"); ticks(1); CHECK(packIs(0, 3)); CHECK(sees("11.880 V"));
  n = core.sent; press("4"); press("ENTER"); CHECK(core.sent == n && sees("Pack is over 15 V.")); press("SIDE2"); ticks(30);
  press("PUSH"); press("+9"); press("PUSH"); ticks(1); CHECK(packIs(0, 3));   // the knob stops at 3
  press("1"); press("7"); press("ENTER"); CHECK(sees("Highest is 16")); press("SIDE2"); ticks(30);
  press("1"); press("ENTER"); ticks(1); CHECK(packIs(0, 1));
  // a cut-off of 10 V: one cell only, the pack's stays in 15 V
  battPage(); press("+5"); press("1"); press("0"); press("ENTER"); ticks(1); CHECK(s.battCutMv == 10000);
  battPage(); fakeBatt(0, 1, 8000); { Pick p = {}; memcpy(p.mv, core.st.battMv, sizeof(p.mv)); p.cutMv = 10000; p.capUah = 2500000; p.resUohm = 30000; p.soc = 8000; core.hold(p); core.push(); ticks(1); }
  press("+1"); n = core.sent; press("2"); press("ENTER"); CHECK(core.sent == n && sees("Pack is over 15 V."));
  battPage(); press("1"); ticks(1); press("+1");
  // start charge, capacity, resistance, cut-off per cell, speed, empty
  capacityRow(); battPage(); press("1"); ticks(1); press("+1");
  press("+1"); press("6"); press("5"); press("ENTER"); ticks(1); CHECK(core.st.battStart == 6500 && core.st.battSoc == 6500);
  press("+1"); press("3"); press("0"); press("0"); press("0"); press("ENTER"); ticks(1); CHECK(s.battCapUah == 3000000); CHECK(sees("3000"));
  press("+1"); press("8"); press("0"); press("ENTER"); ticks(1); CHECK(s.battResUohm == 80000); CHECK(sees("80"));
  press("+1"); press("2"); press("."); press("7"); press("ENTER"); ticks(1); CHECK(s.battCutMv == 2700); CHECK(sees("2.70"));
  n = core.sent; press("1"); press("6"); press("ENTER"); CHECK(core.sent == n); CHECK(sees("Highest is 15 V")); press("SIDE2"); ticks(30);
  press("+1"); n = core.sent; press("PUSH"); press("+1"); press("ENTER"); CHECK(went(kBattSpeed, 10, n)); CHECK(sees("10x"));
  press("+1"); n = core.sent; press("PUSH"); press("+1"); press("ENTER"); CHECK(went(kBattHold, 1, n)); CHECK(sees("Hold"));
  s.battSpeed = 100; core.push(); ticks(1); CHECK(sees("100x")); s.battSpeed = 1; s.battEmpty = 0;
  // chosen by the app or a command: shown here
  fakeBatt(2, 3, 4200); core.push(); ticks(1); press("-7"); CHECK(sees("LiPo")); CHECK(sees("42.0")); press("+3"); CHECK(sees("740"));
  // START asks, No is the start
  battPage(); fakeBatt(0, 1, 8000); core.push(); ticks(1); n = core.sent; press("SIDE1"); CHECK(sees("Start the battery?")); press("PUSH"); CHECK(core.sent == n && core.st.batt == kBattOff);
  press("SIDE1"); press("+1"); press("PUSH"); ticks(3); CHECK(core.st.batt == kBattRuns && core.on() && core.st.battSoc == 8000);
  // while it runs: voltage, current, charge, time left, and nothing else (owner 12-28)
  core.load = "r10"; ticks(25); CHECK(batt("VOLTAGE") != nullptr && batt("CURRENT") != nullptr && batt("80.0 %") != nullptr && batt("5.0 h") != nullptr);
  CHECK(sees("Set charge")); CHECK(sees("Other battery")); CHECK(sees("NMC, 1 cell"));
  CHECK(!batt("mAh") && !batt("Charge used") && !batt("No-load") && !batt("Drop at") && !batt("Drain") && !batt("Fixed"));
  // pause, resume, output off, on
  press("SIDE2"); ticks(1); CHECK(core.st.batt == kBattPaused && sees("Paused") && sees("RESUME")); press("SIDE2"); ticks(1); show("resumed"); PanelScreen::refresh(true); CHECK(core.st.batt == kBattRuns && !PanelScreen::shows("Paused"));
  press("OUTPUT"); ticks(3); CHECK(sees("Output off, waits")); CHECK(batt("5.0 h") == nullptr); press("OUTPUT"); ticks(3); CHECK(core.st.batt == kBattRuns);
  // set charge: the row, or its number
  press("PUSH"); press("+5"); n = core.sent; press("PUSH"); CHECK(core.sent == n + 1 && core.op == kBattSoc); ticks(1);
  press("5"); press("0"); press("ENTER"); CHECK(core.op == kBattSoc && core.arg == 50000); ticks(3); CHECK(batt("50.0 %") != nullptr);
  press("+1"); press("7"); press("0"); press("ENTER"); CHECK(core.op == kBattSoc && core.arg == 70000);   // a number is the charge
  // Other battery: the running one goes on until START; CANCEL goes back
  press("+1"); CHECK(sees("Other battery")); press("PUSH"); CHECK(sees("Cells in series")); CHECK(sees("CANCEL"));
  n = core.sent; press("4"); ticks(2); CHECK(core.sent == n && core.st.batt == kBattRuns && packIs(0, 1)); CHECK(sees("LFP"));
  press("SIDE2"); CHECK(sees("Set charge"));
  press("PUSH"); press("+1"); CHECK(!strcmp(PanelScreen::page(), "battery"));
  press("ENTER"); press("+1"); press("PUSH"); press("4"); ticks(1); n = core.sent; press("SIDE1"); CHECK(sees("Start the battery?")); press("+1"); press("PUSH"); ticks(3);
  CHECK(core.st.batt == kBattRuns && core.on() && packIs(3, 1) && sees("LFP, 1 cell"));
  // empty
  core.st.batt = kBattEmpty; core.st.battSoc = 0; core.push(); ticks(1); CHECK(sees("Empty") && batt("0.0 %") != nullptr); n = core.sent; press("SIDE2"); CHECK(core.sent == n);
  // STOP: the battery ends, the output goes off (the app's Stop battery)
  press("SIDE1"); ticks(3); CHECK(core.st.batt == kBattOff && !core.on()); CHECK(sees("Start charge"));
  // charge 0: not started
  press("+2"); press("0"); press("ENTER"); ticks(30); n = core.sent; press("SIDE1"); CHECK(core.sent == n && sees("Charge is 0 %."));
  // refused because of a limit: the unit's words, nothing on
  battPage(); fakeBatt(0, 1, 8000); press("OUTPUT"); ticks(1); CHECK(!core.on()); s.ovpMv = 3000; core.push(); ticks(1); press("SIDE1"); press("+1"); press("PUSH"); ticks(3); CHECK(core.st.batt == kBattOff && !core.on() && sees("Over the over-voltage limit"));
  s.ovpMv = 16000; s.maxMv = 3000; core.push(); ticks(30); press("SIDE1"); press("+1"); press("PUSH"); ticks(3); CHECK(core.st.batt == kBattOff && !core.on() && sees("Over the voltage ceiling")); s.maxMv = 15200;
  CHECK(s.ovpMv == 16000 && s.ua == 500000);                                    // the owner's limits are never touched
  // the dip of a large current through a large resistance, past 32 bits on the way
  { battPage(); fakeBatt(0, 3, 8000); Pick p = {}; memcpy(p.mv, core.st.battMv, sizeof(p.mv)); p.cutMv = 9000; p.capUah = 2500000; p.resUohm = 200000000u; p.soc = 8000; core.hold(p); s.ua = 30000; core.push(); ticks(1);
    CHECK(sees("11.880 V")); CHECK(sees("At 30.0 mA")); CHECK(sees("5.880 V")); s.ua = 500000; core.push(); }
  // an imported curve from the app: shown
  { Pick p = {}; for (int i = 0; i < 21; i++) p.mv[i] = (uint16_t)(3100 + 55 * i + 7 * (i % 3)); p.capUah = 5000000; p.resUohm = 20000; p.cutMv = 3200; p.soc = 6000; battPage(); core.hold(p); core.push(); ticks(1);
    CHECK(sees("Imported curve")); press("+1"); n = core.sent; press("PUSH"); CHECK(core.sent == n && sees("Imported curve")); }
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
    for (const Shot &s : kShots) { g_cardWhy = BattFile::kOk; run(s.keys, s.before); save(s.name); }
    g_cardWhy = BattFile::kOk;
    // the graph from the 1 ms steps, 60 a second
    struct { const char *kind; std::vector<std::string> keys; const char *name; } const kLive[] = {{"sensor", {"SOFT2"}, "33-graph-live"}, {"sine", {"SOFT2"}, "34-graph-live-sine"}, {"sensor", {"SOFT2", "SIDE1"}, "35-graph-one-live"}};
    for (const auto &r : kLive) { run(r.keys); g_ms = 0; frames(700, r.kind, r.name); full(g_full); save(r.name); }
    return g_bad ? 1 : 0;
  }
  // both cables in: the top bar names both, whatever else stands in it
  { struct { const char *name; bool on; uint8_t zero; uint32_t fl; const char *load; } const kBar[] = {{"off", false, 0, 0, "sensor"}, {"zeroing", false, 45, 0, "sensor"}, {"on-cv", true, 0, 0, "sensor"}, {"on-cc", true, 0, 0, "r1"}, {"on-rec", true, 0, kRec, "sensor"}, {"off-zeroed", false, 0, kZeroed, "sensor"}, {"on-rec-zeroed", true, 0, kRec | kZeroed, "sensor"}, {"on-short", true, 0, 0, "folded"}};
    const uint8_t zp = core.st.zeroPct;
    for (const auto &b : kBar) { run({"SOFT1"}); core.usb = 2; core.lan = true; core.load = b.load; core.output(b.on); core.st.zeroPct = b.zero; core.st.flags = (core.st.flags & ~(uint32_t)(kRec | kZeroed)) | b.fl; ticks(2);
      const bool u = sees((b.fl & kRec) != 0u || !strcmp(b.load, "folded") ? "USB3" : "USB3+LAN"), l = sees("IN 23.60 V"); printf("bar %s: way %d, input %d\n", b.name, u, l); CHECK(u && l);
      if (argc >= 4 && !strcmp(argv[2], "bar")) { full(g_full); std::vector<uint8_t> rgb(480 * 40 * 3); for (size_t i = 0; i < 480 * 40; i++) { const uint16_t c = g_full[i]; rgb[i * 3] = (uint8_t)((c >> 11) * 255 / 31); rgb[i * 3 + 1] = (uint8_t)(((c >> 5) & 63) * 255 / 63); rgb[i * 3 + 2] = (uint8_t)((c & 31) * 255 / 31); } (void)png_write_rgb((std::string(argv[3]) + "/bar-" + b.name + ".png").c_str(), 480, 40, rgb.data()); }
      core.st.flags &= ~(uint32_t)(kRec | kZeroed); core.output(false); }
    core.usb = 0; core.st.zeroPct = zp; core.load = "sensor"; if (argc >= 3 && !strcmp(argv[2], "bar")) return g_bad ? 1 : 0; }
  homeTrips(argc >= 4 && !strcmp(argv[2], "trips") ? argv[3] : nullptr); if (argc >= 3 && !strcmp(argv[2], "trips")) return g_bad ? 1 : 0;
  zeroKey(); numbers(); outputRows(); coldBar(); protectRows(); systemRows(); batteryRows(); below(); atLimit(); flow(); trigger(); app(); longest(); moving();
  run({"SOFT2"}); g_px = 0; for (int i = 0; i < 100; i++) { ticks(1); show("graph"); } printf("graph, all three: %.0f %% of the screen per reading\n", (double)g_px / 100 / 1536);
  press("SOFT1"); show("home"); g_px = 0; for (int i = 0; i < 100; i++) { ticks(1); show("home"); } printf("home: %.0f %% of the screen per reading\n", (double)g_px / 100 / 1536);
  for (const char *l : {"wideu", "tiny", "widem", "tiny"}) { core.load = l; ticks(3); show("home, wide values"); }
  for (uint32_t s = 1; s <= 4; s++) monkey(s, 1500);
  printf(g_bad ? "panel_test: %d FAILED\n" : "panel_test: all pass\n", g_bad); return g_bad ? 1 : 0;
}
