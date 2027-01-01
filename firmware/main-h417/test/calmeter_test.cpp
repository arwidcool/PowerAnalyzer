/*
 * calmeter_test.cpp - the guided calibration with a meter (board/CalGuide.cpp, Cal::bend, gain, limits) on a unit with known errors:
 * error before and after between the points, every way to break off, every wrong value, the calibration as text, and what the two-point
 * calibration of CAL:POIN does to a unit that is right already.
 */
#include "calunit.h"

static int g_bad;
static void check(bool ok, const char *f, ...)
{
    va_list a;
    va_start(a, f);
    printf("%s  ", ok ? "PASS" : "FAIL");
    vprintf(f, a);
    puts("");
    fflush(stdout);
    va_end(a);
    g_bad += ok ? 0 : 1;
}
using CalGuide::Now;
using CalGuide::Note;
using CalGuide::Part;
using CalGuide::St;
using CGSet = CalGuide::Set;
static Now now() { CalGuide::touch(); Now n; CalGuide::now(n); return n; }
static const char *kSt[] = {"IDLE", "WIRE", "MOVE", "SET", "TEST", "READ", "RUN", "DONE", "SAVE"};
static const char *kNo[] = {"NONE", "OFF", "ON", "SHORT", "LOADON", "NOLOAD", "STRONG", "WEAK", "OPEN", "MOVED", "APPLIED", "SAVED", "RESTORED", "ABORTED", "LOST", "TURNEDOFF", "NOTSETTLED", "SAVEFAILED"};

static Meter  g_m;
static double g_ohm, g_watt, g_rTrue;   /* the resistor to use */
static bool   g_cable = true;
static bool   g_eload;
static uint32_t g_values, g_stuck;
static const char *g_why;

static const char *tell()   /* the meter's value now */
{
    const Now n = now();
    const bool amps = n.part >= CalGuide::Low;
    if (!amps) {
        const double v = g_m.show(g_v, false);
        return CalGuide::value((int64_t)llround(v * 1e6), 0, false, g_cable ? 0 : (int32_t)lround(g_m.last(g_v) * 1e6));
    }
    const double a = g_m.show(g_iLoad, true), v = g_m.show(g_v, false);
    return CalGuide::value((int64_t)llround(a * 1e9), (int32_t)lround(v * 1e6), true, 0);
}
/* plays a part as the app does, until it is done or something else comes */
static Now play(Part p, CGSet s, uint32_t most = 900000u)
{
    g_why = CalGuide::start(p, s, (uint32_t)lround(g_ohm * 1000.0), (uint32_t)lround(g_watt * 1000.0));
    if (g_why) return now();
    St  was = St::Idle;
    for (uint32_t t = 0u; t < most; t += 250u) {
        const Now n = now();
        if (n.st == St::Wire) {
            if (n.note != Note::Off && n.note != Note::On) return n;
            g_w.rLoad = n.note == Note::On && !g_eload ? g_rTrue : 0.0;
            g_w.cc    = -1.0;
            g_w.onAmps = p >= CalGuide::Low;   /* the dial, from the first wiring of the part on */
            g_w.burden = n.note == Note::On ? (p == CalGuide::Low ? 100.0 : p == CalGuide::Mid ? 2.0 : 0.05) : 0.0;
            if ((g_why = CalGuide::next()) != nullptr) return n;
        } else if (n.st == St::Set) {
            g_w.cc = n.ask * (p == CalGuide::High ? 1e-6 : 1e-9) * 1.03;
        } else if (n.st == St::Read || n.st == St::Test) {
            if (g_cable && was != n.st) (void)CalGuide::take();
            if (n.still >= (g_cable ? 3 : 4)) {
                const char *no = tell();
                if (no && !strcmp(no, "sure?")) no = tell();
                if (no && strcmp(no, "not still yet")) { g_why = no; return now(); }
                g_values += no == nullptr;
            }
        } else if (n.st == St::Done || n.st == St::Idle) {
            return n;
        }
        was = n.st;
        wait(250u);
    }
    g_stuck++;
    return now();
}
static bool part(Part p, CGSet s)
{
    const uint32_t t0 = g_ms;
    const Now n = play(p, s);
    if (n.st != St::Done) { printf("      part %u: %s, %s, %s\n", p, kSt[(int)n.st], kNo[(int)n.note], g_why ? g_why : ""); return false; }
    g_why = CalGuide::apply();
    printf("      part %u: %u points, %u left out, %u s\n", p, n.n, n.out, (g_ms - t0) / 1000u);
    return g_why == nullptr;
}
struct Worth { double slow, fast, dac, sense, cur[3]; };
static Worth worth()
{
    Worth w = {worst(eSlow), worst(eFast), worst(eDac), worst(eSense), {0, 0, 0}};
    for (double f = 0.05; f <= 1.0; f += 0.05) {
        w.cur[0] = fmax(w.cur[0], fabs(eCur(0u, 330e-6 * f, 7.3)) / 330e-6);
        w.cur[1] = fmax(w.cur[1], fabs(eCur(1u, 33e-3 * f, 7.3)) / 33e-3);
        w.cur[2] = fmax(w.cur[2], fabs(eCur(2u, 3.0 * f, 7.3)) / 3.0);
    }
    return w;
}
static void line(const char *what, const Worth &w)
{
    printf("      %-8s most off, mV: OUT+ slow %.3f, fast %.3f, set %.3f, SENSE+ %.3f; %% of range: LOW %.4f, MID %.4f, HIGH %.4f\n", what, w.slow * 1e3, w.fast * 1e3, w.dac * 1e3,
           w.sense * 1e3, w.cur[0] * 100, w.cur[1] * 100, w.cur[2] * 100);
}
static void user()
{
    CalGuide::abort();
    wait(500u);
    g_w = Wires{};
    g_ovp = CFG_OVP_DEFAULT_MV; g_over = CFG_ISET_MAX_MA; g_mode = false;
    (void)OutputSeq::setMaxMv(CFG_VOUT_MAX_MV);
    (void)OutputSeq::setMv(3600u);
    (void)OutputSeq::setUa(600000u);
    g_sense = true;
    g_limMode = {LimitLogic::Trip, 100u};
    g_top = 0.0;
    g_ohm = g_rTrue = 0.0; g_watt = 0.0; g_eload = false; g_cable = true;
    g_m = Meter{};
}
static bool users() { return OutputSeq::state() == OutputSeq::St::Off && OutputSeq::mv() == 3600u && OutputSeq::ua() == 600000u && g_sense && g_limMode.mode == LimitLogic::Trip && g_range == ChargePump::Range::Auto && !g_tie && !CurCal::busy(); }
static std::vector<uint8_t> image() { std::vector<uint8_t> v; for (uint32_t k = 0u; const uint8_t *b = Cal::image(k); k++) v.push_back(*b); return v; }

static void drifted()   /* the owner's unit some months on */
{
    g_u = Unit{};
    g_u.dac = {0.003, 4e-3, 6e-3, 0.3}; g_u.slow = {0.002, 1e-3, 3e-3, 1.1}; g_u.fast = {-0.004, -3e-3, 4e-3, 2.0};
    g_u.cur[0] = 0.004; g_u.cur[1] = -0.003; g_u.cur[2] = 0.006;
    g_u.iset = 0.01;
    benchTables();
    s_d.iset[0] = 10; s_d.iset[1] = 100; s_d.iset[2] = 1000; s_d.iset[3] = 10000; s_d.iset[4] = 30000; derive();
    toRom();
    g_u.dac.gain += 200e-6; g_u.slow.gain += 120e-6; g_u.slow.off += 0.3e-3; g_u.fast.gain -= 300e-6; g_u.sense = 300e-6;
    g_u.cur[0] += 0.0008; g_u.cur[1] -= 0.0006; g_u.cur[2] += 0.001;
}
static void raw()   /* never calibrated, parts at their tolerances */
{
    g_u = Unit{};
    g_u.dac = {0.008, 12e-3, 6e-3, 0.3}; g_u.slow = {-0.006, 5e-3, 2e-3, 1.1}; g_u.fast = {0.009, -11e-3, 4e-3, 2.0};
    g_u.sense = 0.001; g_u.cur[0] = 0.008; g_u.cur[1] = -0.007; g_u.cur[2] = 0.012; g_u.iset = 0.03;
    setDefaults();
    derive();
    toRom();
}
static bool all(CGSet s, bool eload)
{
    bool ok = part(CalGuide::Volt, s) && part(CalGuide::Fine, s);
    g_w.rIn = 0.0;   /* everything off the posts */
    ok = ok && part(CalGuide::Zero, s);
    g_w.rIn = 1e7;
    g_ohm = 10000.0; g_rTrue = 10080.0; g_watt = 0.25;
    ok = ok && part(CalGuide::Low, s);
    g_ohm = 330.0; g_rTrue = 327.0; g_watt = 1.0;
    ok = ok && part(CalGuide::Mid, s);
    g_eload = eload; g_ohm = eload ? 0.0 : 10.0; g_rTrue = 10.1; g_watt = eload ? 40.0 : 10.0;
    ok = ok && part(CalGuide::High, s);
    g_eload = false; g_ohm = 10.0; g_watt = 10.0;
    return ok && part(CalGuide::Lim, s);
}

static void accuracy()
{
    for (int k = 0; k < 5; k++) {
        user();
        k < 3 ? drifted() : raw();
        const CGSet s = k == 0 || k == 3 ? CGSet::Many : CGSet::Few;
        g_cable = s == CGSet::Many;
        g_m = k == 0 || k == 3 ? Meter{0.0, 1e-6, 1000000.0, 1.2} : k == 2 ? Meter{0.0, 2e-5, 1000.0, 2.0} : Meter{0.0, 1e-5, 10000.0, 2.0};   /* 6.5, 3.5, 4.5 digits */
        printf("---- %s, %s, a meter of %.0f counts a range\n", k < 3 ? "right once, drifted since" : "never calibrated", s == CGSet::Many ? "on a cable" : "typed", g_m.digits);
        const Worth b = worth();
        line("before", b);
        const uint32_t t0 = g_ms;
        const bool ok = all(s, k < 3);
        const Worth a = worth();
        line("after", a);
        check(ok, "every part done in %u min", (g_ms - t0) / 60000u);
        const double v = k == 0 ? 0.25e-3 : k == 1 ? 0.6e-3 : k == 2 ? 4.5e-3 : k == 3 ? 0.9e-3 : 4e-3, c = k == 2 ? 0.0015 : 0.0004;
        check(a.slow < v && a.fast < v * 1.6 && a.dac < v * 1.6 + 0.35e-3 && a.sense < v * 2, "volts within %.2f mV", v * 1e3);
        check(k == 2 || (a.slow < b.slow && a.fast < b.fast && a.dac < b.dac && a.sense < b.sense), "better than before everywhere");
        check(a.cur[0] < c && a.cur[1] < c && a.cur[2] < c, "amps within %.2f %% of the range", c * 100);
        double lim = 0.0;
        for (const uint32_t ua : {2000u, 50000u, 600000u, 1500000u}) { Setpoints::isetSetUa(ua, true); lim = fmax(lim, fabs(g_lim * 1e6 / ua - 1.0)); }
        check(lim < 0.003, "current limit within %.3f %%", lim * 100);
        /* between the points, the unit's own answer */
        g_ohm = 0.0; g_watt = 0.0; g_w = Wires{};
        const bool chk = part(CalGuide::Volt, CGSet::Check);
        double was = 0.0, is = 0.0;
        for (uint8_t n = 1u; n <= 5u; n++) { CalGuide::Point p; if (CalGuide::point(n, p) && p.st == 1u) { was = fmax(was, fabs((p.was - p.m) * 1e-3)); is = fmax(is, fabs((p.is - p.m) * 1e-3)); } }
        check(chk && is < v * 1e3 + g_m.last(15.0) * 1e3 && fabs(was - b.slow * 1e3) < b.slow * 1e3 * 0.6 + 1.0, "check between the points: %.3f mV before, %.3f mV now", was, is);
        check(CalGuide::save(20270101u) == nullptr, "save");
        wait(1500u);
        check(now().st == St::Idle && now().note == Note::Saved && users() && !Cal::unsaved(), "saved, the user's settings are back");
        const std::vector<uint8_t> is1 = image();
        (void)Cal::begin(); wait(1500u);
        check(image() == is1, "a restart reads the same");
    }
}

/* The meter's own error comes out as the unit's, and a V socket that is open on amps does no harm: the base run has the dial on amps too */
static void meters()
{
    puts("---- the meter");
    for (int k = 0; k < 2; k++) {
        user(); k == 0 ? drifted() : drifted(); (void)Cal::begin(); wait(1500u);
        g_m = Meter{k == 0 ? 100e-6 : 0.0, 1e-6, 1000000.0, 1.2};
        g_w.vOnly = k == 1;
        g_w.rIn = 1e6;   /* a meter that draws a lot */
        check(part(CalGuide::Volt, CGSet::Many) && part(CalGuide::Zero, CGSet::Many) == (k == 9), "volts; ZERO with a 1 MOhm meter still on: refused");
        g_w.rIn = 0.0; check(part(CalGuide::Zero, CGSet::Many), "ZERO to its end"); g_w.rIn = 1e6;
        g_ohm = 10000.0; g_rTrue = 10080.0; g_watt = 0.25;
        check(part(CalGuide::Low, CGSet::Many), "LOW after a drift of its gain, and ZERO");
        g_w.onAmps = false;
        const double at = 10.0, low = (eCur(0u, 300e-6, 2.5) - eCur(0u, 0.0, 2.5)) / 300e-6, v = eSlow(at) / at;
        check(fabs(v - g_m.gain) < 15e-6 && fabs(low - g_m.gain) < 120e-6, "meter %.0f ppm high, V socket %s: volts %.0f ppm, LOW %.0f ppm", g_m.gain * 1e6, k ? "open on amps" : "always there", v * 1e6, low * 1e6);
    }
}

/* What may never lead on */
static void doors()
{
    puts("---- round the test of the wires");
    for (int k = 0; k < 3; k++) {
        user(); drifted(); (void)Cal::begin(); wait(1500u);
        (void)CalGuide::start(CalGuide::High, CGSet::Few, 10000u, 10000u);
        g_w.rLoad = 10.0; g_w.shorted = k < 2; g_top = 0.0;
        double most = 0.0;
        (void)CalGuide::next();
        const char *no = k == 0 ? CalGuide::skip() : k == 1 ? CalGuide::back() : nullptr;
        for (int t = 0; t < 12000 && now().st != St::Wire && now().st != St::Test; t++) { ms1(); most = fmax(most, g_i); if (k == 0) (void)CalGuide::skip(); }
        if (k == 2) { no = CalGuide::next(); (void)CalGuide::skip(); wait(3000u); }
        check(no != nullptr && g_top < 0.7 && most < 0.2 && (k == 2 ? now().st == St::Test : now().note == Note::Short), "%s: %s, %s, %.2f V and %.3f A at the most", k == 0 ? "SKIP into a short" : k == 1 ? "BACK into a short" : "NEXT and SKIP in TEST", no ? no : "taken", kNo[(int)now().note], g_top, most);
    }
    user(); g_ovp = 4350u;
    (void)OutputSeq::on(); wait(3000u);
    const bool was = OutputSeq::state() == OutputSeq::St::On;
    const char *a = CalGuide::start(CalGuide::Zero, CGSet::Few, 0u, 0u), *b = CurCal::start(), *c = CalGuide::start(CalGuide::High, CGSet::Few, 1000000u, 1000u);
    check(was && a && !strcmp(a, "limits too low") && b && !strcmp(b, "limits too low") && c && !strcmp(c, "limits too low"), "over-voltage limit 4.35 V: ZERO and SENS:CURR:CAL refused, HIGH with 1 kOhm too");
    check(OutputSeq::state() == OutputSeq::St::On && OutputSeq::mv() == 3600u && g_sense && g_limMode.mode == LimitLogic::Trip && !CurCal::busy(), "... and nothing has changed: the output is on, the unit is free");
    OutputSeq::off(); user();
}

static void breaks()
{
    puts("---- broken off");
    user(); drifted();
    (void)Cal::begin(); wait(1500u);
    const std::vector<uint8_t> was = image();
    const char *how[] = {"ABOR", "OUTP OFF", "a protection", "no command for 90 s", "*RST"};
    for (int at = 0; at < 7; at++) for (int h = 0; h < 5; h++) {
        user();
        bool ok = true;
        if (at >= 4) { ok = part(CalGuide::Volt, CGSet::Few); }
        g_ohm = g_rTrue = 10000.0; g_watt = 0.25;
        g_w.rLoad = 0.0;
        /* where: WIRE, MOVE, READ, after some values, IDLE with a correction in force, LOW in TEST, ZERO */
        if (at < 4) ok = ok && CalGuide::start(CalGuide::Volt, CGSet::Few, 0u, 0u) == nullptr;
        if (at >= 1 && at < 4) { (void)CalGuide::next(); wait(at == 1 ? 1000u : 9000u); }
        if (at == 3) { for (int k = 0; k < 3; k++) { for (int t = 0; t < 80 && now().st != St::Read; t++) wait(250u); wait(3000u); ok = ok && tell() == nullptr; } wait(3000u); }
        if (at == 5) { ok = ok && CalGuide::start(CalGuide::Mid, CGSet::Few, 330000u, 1000u) == nullptr; g_w.rLoad = 330.0; (void)CalGuide::next(); for (int t = 0; t < 80 && now().st != St::Test; t++) wait(250u); ok = ok && now().st == St::Test; }
        if (at == 6) { ok = ok && CalGuide::start(CalGuide::Zero, CGSet::Few, 0u, 0u) == nullptr; g_w = Wires{}; g_w.rIn = 0.0; ok = ok && CalGuide::next() == nullptr; wait(20000u); }
        const bool on = OutputSeq::state() != OutputSeq::St::Off;
        if (h == 0) CalGuide::abort();
        if (h == 1) CurCal::stop();          /* ScpiDev::output(false) */
        if (h == 2) { if (!on) continue; g_trip = true; }
        if (h == 3) wait(91000u);
        if (h == 4) CurCal::stop();
        if (h != 3) wait(1500u); else wait(1500u);
        const Now n = now();
        const Note want = h == 2 ? Note::TurnedOff : h == 3 ? Note::Lost : Note::Aborted;
        check(ok && n.st == St::Idle && n.note == want && users() && image() == was && !Cal::unsaved(), "%s at %d: %s, old calibration, user's settings", how[h], at, kNo[(int)n.note]);
    }
    user();
    check(part(CalGuide::Volt, CGSet::Few), "a part done");
    Store::s_bad = true;
    (void)CalGuide::save(0u); wait(2000u);
    Store::s_bad = false;
    wait(2000u);
    check(now().note == Note::SaveFailed && users(), "save failed: said so");
    Cal::guideAbort(); wait(1000u);
    check(image() == was, "... and the old one is back");
}

static void wrong()
{
    puts("---- wires and wrong values");
    user(); drifted(); (void)Cal::begin(); wait(1500u);
    /* volts */
    const auto volt = [](const char *what, Note want) {
        (void)CalGuide::next();
        for (int t = 0; t < 120 && now().st != St::Wire && now().st != St::Read; t++) wait(250u);
        const Now n = now();
        check(n.st == St::Wire && n.note == want && OutputSeq::state() == OutputSeq::St::Off && g_top < 0.7, "VOLT, %s: %s, output off, %.2f V at the most", what, kNo[(int)n.note], g_top);
    };
    (void)CalGuide::start(CalGuide::Volt, CGSet::Few, 0u, 0u);
    g_w.shorted = true; volt("a lead in the A socket", Note::Short);
    g_w.shorted = false; g_w.extra = 330.0; volt("a resistor left on the posts", Note::LoadOn);
    g_w.extra = 10000.0; volt("10 kOhm left on the posts", Note::LoadOn);
    g_w.extra = 0.0;
    (void)CalGuide::next();
    for (int t = 0; t < 120 && now().st != St::Read; t++) wait(250u);
    wait(3000u);
    const int64_t v = (int64_t)(g_v * 1e6);
    const auto no = [](int64_t x, const char *want) { const char *w = CalGuide::value(x, 0, false, 0); check(w && !strcmp(w, want), "%lld uV: %s", (long long)x, w ? w : "taken"); };
    no(-v, "negative"); no(0, "nothing measured"); no(v * 1000, "a thousand times off"); no(v + 90000, "too far off");
    check(CalGuide::value(v, 0, false, 0) == nullptr && strcmp(CalGuide::value(v, 0, false, 0), "not still yet") == 0, "right: taken, and not twice");
    for (int k = 0; k < 3; k++) { for (int t = 0; t < 120 && now().st != St::Read; t++) wait(250u); wait(2500u); (void)tell(); }
    for (int t = 0; t < 120 && now().st != St::Read; t++) wait(250u);
    wait(2500u);
    const int64_t w = (int64_t)(g_v * 1e6);
    no(w / 1000, "a thousand times off"); no(w + 1000000, "too far off");
    no(w + 9000, "sure?");
    no(w + 12000, "sure?");
    check(CalGuide::value(w + 11900, 0, false, 0) == nullptr, "9 mV off: asked about, about the same once more is taken");
    for (int t = 0; t < 120 && now().st != St::Read; t++) wait(250u);
    const uint8_t k = now().k;
    check(CalGuide::back() == nullptr && now().k == k - 1, "BACK: the point before once more");
    for (int t = 0; t < 120 && now().st != St::Read; t++) wait(250u);
    wait(2500u);
    check(tell() == nullptr, "... now right");
    /* the user's limits */
    user();
    g_ovp = 4350u;
    (void)CalGuide::start(CalGuide::Volt, CGSet::Few, 0u, 0u);
    check(now().n == 10u && now().out == 7u, "over-voltage limit 4.35 V: %u of 10 points left out", now().out);
    g_top = 0.0;
    const Now lo = play(CalGuide::Volt, CGSet::Few);
    check(lo.st == St::Done && g_top < 4.35, "... %.3f V at the most", g_top);
    g_ovp = 1000u;
    g_why = CalGuide::start(CalGuide::Volt, CGSet::Few, 0u, 0u);
    check(g_why && !strcmp(g_why, "limits too low"), "over-voltage limit 1 V: %s", g_why ? g_why : "");
    g_ovp = CFG_OVP_DEFAULT_MV;
    g_mode = true;
    check(CalGuide::start(CalGuide::Volt, CGSet::Few, 0u, 0u) != nullptr, "a battery runs: refused");
    /* amps */
    struct Case { const char *what; Part p; double ohm, watt, real; int fault; Note want; };
    const Case c[] = {{"no load", CalGuide::Mid, 330, 1, 0, 0, Note::NoLoad},
                      {"the meter's fuse is blown", CalGuide::Mid, 330, 1, 330, 1, Note::NoLoad},
                      {"the posts shorted by a meter lead", CalGuide::Mid, 330, 1, 330, 2, Note::Short},
                      {"10 Ohm in place of 330", CalGuide::Mid, 330, 1, 10, 0, Note::Strong},
                      {"330 Ohm in place of 10 k", CalGuide::Low, 10000, 0.25, 330, 0, Note::Strong},
                      {"too many ohms for HIGH", CalGuide::High, 60, 5, 110, 0, Note::Weak}};
    for (const Case &x : c) {
        user();
        g_ohm = x.ohm; g_watt = x.watt; g_rTrue = x.real;
        const char *why = CalGuide::start(x.p, CGSet::Few, (uint32_t)(x.ohm * 1000), (uint32_t)(x.watt * 1000));
        for (int t = 0; t < 400 && !why; t++) {
            const Now n = now();
            if (n.st == St::Wire && n.note == Note::Off) { g_w = Wires{}; (void)CalGuide::next(); }
            else if (n.st == St::Wire && n.note == Note::On) { g_w.rLoad = x.real; g_w.burden = 1.0; g_w.fuse = x.fault != 1; g_w.shorted = x.fault == 2; g_top = 0.0; (void)CalGuide::next(); }
            else if (n.st == St::Wire || n.st == St::Test) break;
            wait(250u);
        }
        const Now n = now();
        check(!why && n.st == St::Wire && n.note == x.want && g_top < 0.7 && OutputSeq::state() == OutputSeq::St::Off, "%s: %s %s, %.2f V at the most", x.what, kSt[(int)n.st], kNo[(int)n.note], g_top);
    }
    user();
    g_ohm = g_rTrue = 330.0; g_watt = 1.0;
    (void)CalGuide::start(CalGuide::Mid, CGSet::Few, 330000u, 1000u);
    g_w.rLoad = 330.0; g_w.burden = 20.0;
    (void)CalGuide::next();
    for (int t = 0; t < 120 && now().st != St::Test; t++) wait(250u);
    const int64_t a = (int64_t)(g_iLoad * 1e9); const int32_t uv = (int32_t)(g_v * 1e6);
    const auto na = [](int64_t x, int32_t u, const char *want) { const char *w = CalGuide::value(x, u, true, 0); check(w && !strcmp(w, want), "%lld nA, %d uV: %s", (long long)x, u, w ? w : "taken"); };
    na(-a, uv, "negative"); na(a, -uv, "negative"); na(0, uv, "nothing measured"); na(a * 1000, uv, "a thousand times off"); na(a * 2, uv, "too far off"); na(a, 0, "volts too far off");
    check(CalGuide::value(a, uv, true, 0) == nullptr, "20 Ohm of burden in the meter: taken, amps and volts together");
    for (int t = 0; t < 120 && now().st != St::Read; t++) wait(250u);
    wait(3000u);
    g_w.dialOpens = true; wait(2000u);
    check(now().note == Note::Open && CalGuide::value((int64_t)(g_iLoad * 1e9), 0, false, 0) != nullptr, "the dial on V opens the A path: %s", kNo[(int)now().note]);
    g_w.dialOpens = false; wait(3500u);
    g_why = tell();
    check(g_why == nullptr, "back on A: goes on%s%s", g_why ? ", no: " : "", g_why ? g_why : "");
    /* the electronic load */
    user();
    (void)CalGuide::start(CalGuide::High, CGSet::Few, 0u, 40000u);
    g_w.cc = 0.5; (void)CalGuide::next(); wait(6000u);
    check(now().st == St::Wire && now().note == Note::Short, "electronic load on already: %s", kNo[(int)now().note]);
    g_w.cc = -1.0; (void)CalGuide::next(); wait(9000u);
    check(now().st == St::Set && now().ask == 1500000u, "asks for %.3f A", now().ask * 1e-6);
    g_w.cc = 3.0; wait(3000u);
    check(now().st == St::Set && now().note == Note::Strong, "set to 3 A: %s", kNo[(int)now().note]);
    g_w.cc = 1.5; wait(4500u);
    check(now().st == St::Read && tell() == nullptr, "1.5 A: taken");
    check(!strcmp(CalGuide::start(CalGuide::Low, CGSet::Few, 0u, 40000u), "use a resistor"), "LOW with a load: refused");
    CalGuide::abort(); wait(1000u);
}

static void text()
{
    puts("---- as text");
    user(); drifted(); (void)Cal::begin(); wait(1500u);
    const std::vector<uint8_t> a = image();
    const uint32_t crc = Cal::imageCrc();
    const auto send = [&a](int spoil) {
        const char *no = nullptr;
        uint16_t n = 0u;
        for (size_t at = 0u; at < a.size() && !no; at += CFG_CGUIDE_BLOCK) {
            char h[2u * CFG_CGUIDE_BLOCK + 1u]; size_t k = 0u;
            for (; k < CFG_CGUIDE_BLOCK && at + k < a.size(); k++) snprintf(h + 2u * k, 3u, "%02X", a[at + k] ^ ((int)(at + k) == spoil ? 1 : 0));
            no = CalGuide::dataIn(++n, h);
        }
        return no;
    };
    check(part(CalGuide::Volt, CGSet::Few) && CalGuide::save(0u) == nullptr, "another calibration saved"); wait(1500u);
    const std::vector<uint8_t> b = image();
    check(a != b, "%u bytes, crc %08X", (unsigned)a.size(), crc);
    check(send(700) == nullptr && CurCal::busy() && !strcmp(CalGuide::dataEnd(true, Cal::imageCrc() == crc), "damaged"), "one bit wrong: refused");
    CalGuide::abort(); wait(1500u);
    check(image() == b && !CurCal::busy(), "... the stored one is back");
    check(!strcmp(CalGuide::dataIn(3u, "00"), "order"), "not in order: refused");
    check(send(-1) == nullptr && !strcmp(CalGuide::dataEnd(false, true), "other firmware"), "another length: refused");
    CalGuide::abort(); wait(1500u);
    check(send(-1) == nullptr && CalGuide::dataEnd(true, Cal::imageCrc() == crc) == nullptr && image() == a && Cal::unsaved(), "whole: in force");
    check(CalGuide::save(0u) == nullptr, "saved"); wait(1500u);
    (void)Cal::begin(); wait(1500u);
    check(image() == a && users(), "after a restart too");
    check(!strcmp(CalGuide::dataIn(1u, "00000000"), "other firmware"), "tables of another layout, the same length: refused");
    CalGuide::abort(); wait(1500u);
    (void)send(-1);
    wait(95000u);
    check(image() == a && !CurCal::busy(), "broken off half way: the stored one after 90 s");
}

/* What POIN? says the unit shows now has to be what it shows, the lowest point too; and a slip at the first points, where there is no line yet */
static void low()
{
    puts("---- the lowest points");
    for (int k = 0; k < 3; k++) {
        user(); k < 2 ? drifted() : raw(); (void)Cal::begin(); wait(1500u);
        g_cable = k != 1;
        g_m = Meter{0.0, 1e-6, 1000000.0, 1.2};
        double off = 0.0, real = 0.0, at = 0.0;
        check(part(CalGuide::Volt, k == 1 ? CGSet::Few : CGSet::Many), "volts");
        for (uint8_t n = 1u; n <= (k == 1 ? 10u : 25u); n++) {
            CalGuide::Point p;
            if (!CalGuide::point(n, p) || p.st != 1u) continue;
            const double says = (p.is - p.m) * 1e-3, e = eSlow(p.m * 1e-6) * 1e3;
            if (fabs(says - e) > off) { off = fabs(says - e); at = p.setMv * 1e-3; }
            real = fmax(real, fabs(e));
        }
        check(off < 0.25 && real < 0.15, /* the table's steps are 0.26 V, the points at 13 V stand closer */ "%s: reads %.3f mV off at the points, POIN? is %.3f mV beside that (%.2f V)", k == 2 ? "never calibrated" : "drifted", real, off, at);
    }
    for (int k = 0; k < 3; k++) {
        user(); drifted(); (void)Cal::begin(); wait(1500u);
        (void)CalGuide::start(CalGuide::Volt, CGSet::Few, 0u, 0u);
        (void)CalGuide::next();
        for (int n = 0; n <= k; n++) {
            for (int t = 0; t < 120 && now().st != St::Read; t++) wait(250u);
            wait(3000u);
            const int32_t v = (int32_t)(g_v * 1e6), slip = n < k ? 0 : k == 2 ? 20000 : 10000;
            const char   *no = CalGuide::value(v + slip, 0, false, 10);
            if (n < k) check(no == nullptr, "%.2f V, right: %s", now().setMv * 1e-3, no ? no : "taken");
            else {
                check(no && !strcmp(no, "sure?"), "%.3f V told as %.3f: %s", v * 1e-6, (v + slip) * 1e-6, no ? no : "taken");
                check(CalGuide::value(v, 0, false, 10) == nullptr, "... the right value is taken");
            }
        }
    }
}

/* A table that gives no answer at the start is not there, and no save may put an empty one over it */
static void unread()
{
    puts("---- a table that could not be read");
    user(); drifted();
    for (const uint32_t m : {CFG_CAL_MAGIC, CFG_VTAB_MAGIC, CFG_ATAB_MAGIC, CFG_LTAB_MAGIC, CFG_ZTAB_MAGIC}) {
        const auto rom = Store::s_rom;
        Store::s_mute = m;
        (void)Cal::begin(); wait(1500u);
        Store::s_mute = 0u;
        Cal::gain(1u, 1000);
        const char *no = Cal::guideSave(0u);
        wait(1500u);
        check(no != nullptr && Store::s_rom == rom, "%08X silent: %s, what is stored stays", m, no ? no : "saved");
        check(Cal::guideAbort() == nullptr, "read once more"); wait(1500u);
        Cal::gain(1u, 1000);
        check(Cal::guideSave(0u) == nullptr, "... and now it saves"); wait(1500u);
        Store::s_rom = rom;
    }
    Store::s_half = CFG_ATAB_MAGIC;
    (void)Cal::begin(); wait(1500u);
    Cal::gain(1u, 1000);
    check(Cal::guideSave(0u) == nullptr, "one copy dead, the other good: saves"); wait(1500u);
    Store::s_half = 0u;
    (void)Cal::begin(); wait(1500u);
}

static void twoPoints()
{
    puts("---- CAL:POIN, two points, on a unit that is right");
    user();
    g_u = Unit{};
    g_u.dac = {0.003, 4e-3, 6e-3, 0.3}; g_u.slow = {0.002, 1e-3, 3e-3, 1.1}; g_u.fast = {-0.004, -3e-3, 4e-3, 2.0};
    g_u.cur[0] = 0.004; g_u.cur[1] = -0.003; g_u.cur[2] = 0.006;
    benchTables(); toRom();
    const Worth b = worth();
    line("before", b);
    g_w.rIn = 0.0;
    (void)OutputSeq::setMv(1000u); (void)OutputSeq::on(); wait(6000u);
    for (uint8_t n = 1u; n <= 2u; n++) { (void)Cal::guidePoint(0u, n); wait(3000u); (void)Cal::guideValue((uint32_t)(g_v * 1e6)); }
    for (uint8_t item = 1u; item <= 3u; item++) for (uint8_t n = 1u; n <= 2u; n++) {
        (void)OutputSeq::setMv(n == 1u ? 1000u : 14000u); wait(4000u);
        g_tie = item == 2u;
        (void)Cal::guidePoint(item, n); wait(3000u); (void)Cal::guideValue((uint32_t)(g_v * 1e6)); g_tie = false;
    }
    for (uint8_t r = 0u; r < 3u; r++) for (uint8_t n = 1u; n <= 2u; n++) {
        const double top[3] = {330e-6, 33e-3, 2.0};
        (void)OutputSeq::setMv(5000u); (void)OutputSeq::setUa(3300000u); g_w.rLoad = 5.0 / top[r] * (n == 1u ? 5.0 : 1.0); wait(4000u);
        (void)Cal::guidePoint((uint8_t)(4u + r), n); wait(3000u); (void)Cal::guideValue((uint32_t)(g_i * 1e9));
    }
    const Worth a = worth();
    line("after", a);
    check(a.dac < b.dac + 0.15e-3, "set voltage: %.3f mV off before, %.3f mV after", b.dac * 1e3, a.dac * 1e3);
    check(a.fast < b.fast + 0.15e-3, "fast reading: %.3f mV, %.3f mV", b.fast * 1e3, a.fast * 1e3);
    const double t = 5.0; g_v = t; const double single = Cal::adsUv(1u, (int32_t)(slowAt(1u, false) * 125000.0)) * 8e-6 - t;
    check(fabs(single) < 0.005, "single slow reading, what the self-test takes: %.1f mV off at 5 V", single * 1e3);
    check(a.cur[0] < 0.0005 && a.cur[1] < 0.0005 && a.cur[2] < 0.0005, "amps: %.4f, %.4f, %.4f %% of the range", a.cur[0] * 100, a.cur[1] * 100, a.cur[2] * 100);
    OutputSeq::off(); (void)Cal::guideAbort(); wait(1500u);
}

int main(int argc, char **)
{
    (void)Cal::begin();
    wait(1500u);
    g_say = argc > 1;
    twoPoints();
    accuracy();
    low();
    meters();
    doors();
    breaks();
    wrong();
    text();
    unread();
    check(g_stuck == 0u, "never stuck, %u values told", g_values);
    puts(g_bad ? "CALMETER FAIL" : "CALMETER PASS");
    return g_bad != 0;
}
