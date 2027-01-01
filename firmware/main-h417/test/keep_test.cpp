// keep_test.cpp - host test: a unit's saved settings survive this firmware (board/Settings, board/Store), and the fault
// log (system/Fault). kSaved holds the EEPROM bytes the firmware of 2026-12-23 04:14 wrote for the settings below, two
// saves; made with KEEP_WRITE and that firmware's own Settings.cpp and Store.cpp. Build: test/host_tests.bat.
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "board/RangeCmp.h"
#include "board/Eeprom.h"
#include "board/Relay.h"
#include "board/Settings.h"
#include "board/Store.h"
#include "board_config.h"
#include "system/Debug.h"
#include "system/Fault.h"
#include "system/Hal.h"

static int g_bad;
#define CHECK(c, ...) do { if (!(c)) { g_bad++; printf("  FAIL "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint8_t  g_ee[4096];
static bool     g_fail;
static uint16_t g_failAt = 0xFFFFu;   /* one read from here gets no answer */
static int      g_failNext;           /* so many reads from now on get none */
static uint32_t g_ms;
static bool     g_autoDis;

namespace Eeprom {
bool read(uint16_t a, uint8_t *b, uint16_t n, DoneFn d, void *c) { const bool miss = a == g_failAt || g_failNext > 0; g_failNext -= g_failNext > 0; if (miss && a == g_failAt) g_failAt = 0xFFFFu; if (!miss) memcpy(b, g_ee + a, n); d(!g_fail && !miss, c); return true; }
bool write(uint16_t a, const uint8_t *b, uint16_t n, DoneFn d, void *c) { if (!g_fail) memcpy(g_ee + a, b, n); d(!g_fail, c); return true; }
}  // namespace Eeprom
void Relay::setAutoDischarge(bool on) { g_autoDis = on; }
namespace OutputSeq { void setChargeFirst(bool) {} }
static int g_newParts = -1;
void RangeCmp::partsUse(bool fast) { g_newParts = fast ? 1 : 0; }
void Debug::print(const char *) {}
void Debug::printf(const char *, ...) {}
void Debug::nl() {}
namespace Hal { uint32_t millis() { return g_ms; } }
const char *Ladder::rungName(uint8_t) { return "rung"; }

static void settle() { for (int i = 0; i < 20; i++) Store::task(); }
static void set(const char *n, const char *v)
{
    char a[8] = "set", b[12], c[12];
    strcpy(b, n);
    strcpy(c, v);
    char *av[3] = {a, b, c};
    Settings::cmd(3, av);
}

#ifdef KEEP_WRITE
int main()
{
    memset(g_ee, 0xFF, sizeof g_ee);
    Settings::load(nullptr);
    settle();
    set("autodis", "1"); set("outon", "1"); set("sense", "1"); set("range", "2"); set("disp", "165"); set("hide", "7");
    set("limlow", "35"); set("limmid", "33");
    Settings::setNet(0xC0A80137u, 0xFFFFFF00u);
    settle();
    Settings::setHide(9);
    settle();
    for (int c = 0; c < 2; c++) {
        const uint8_t *p = g_ee + (c ? CFG_SET_ADDR_B : CFG_SET_ADDR_A);
        printf("    {");
        for (int i = 0; i < 32; i++) printf("0x%02X,%s", p[i], i == 15 ? "\n     " : i == 31 ? "" : " ");
        printf("},\n");
    }
    return 0;
}
#else
static const uint8_t kSaved[2][32] = {
#include "keep_saved.inc"
};

static const uint16_t kCopy[2] = {CFG_SET_ADDR_A, CFG_SET_ADDR_B};

static bool same(uint8_t hide)
{
    const Settings::Data &d = Settings::get();
    return d.autoDischarge == 1u && (d.outAtPowerUp & 1u) == 1u && d.senseOn == 1u && d.rangeMode == 2u && d.display == 165u && d.hide == hide &&
           d.limLow == 35u && d.limMid == 33u && d.ip == 0xC0A80137u && d.mask == 0xFFFFFF00u;
}

int main()
{
    // the calibration records' places: a changed address or version would lose them
    CHECK(CFG_CAL_ADDR_A == 0x100u && CFG_CAL_ADDR_B == 0x500u && CFG_CAL_VER == 1u && CFG_SET_ADDR_A == 0x980u && CFG_SET_VER == 2u &&
          CFG_VTAB_VER == 1u && CFG_PSET_VER == 1u && sizeof(Settings::Data) == 16u, "record places");
    memset(g_ee, 0x5A, sizeof g_ee);   /* every other byte must stay */
    memcpy(g_ee + CFG_SET_ADDR_A, kSaved[0], 32);
    memcpy(g_ee + CFG_SET_ADDR_B, kSaved[1], 32);
    uint8_t was[4096];
    memcpy(was, g_ee, sizeof was);
    Settings::load(nullptr);
    settle();
    CHECK(Settings::done() && !Settings::failed() && strcmp(Settings::state(), "ok") == 0, "loads: %s", Settings::state());
    CHECK(same(9), "every saved setting is back");
    CHECK(g_autoDis, "auto discharge in force");
    CHECK(Settings::startZero(), "auto-zero at start is on for a record from before");
    CHECK(memcmp(was, g_ee, sizeof was) == 0, "loading writes nothing");

    CHECK(Settings::setStartZero(true) && !Store::busy(), "no change: no save");
    CHECK(Settings::setStartZero(false) && Store::busy() && !Settings::setStartZero(true), "saves; busy meanwhile");
    settle();
    set("outon", "0");
    CHECK(!Settings::startZero(), "'set outon' leaves it alone");
    set("outon", "1");
    CHECK(!Settings::startZero() && same(9), "the others are as they were");
    char s[4] = "set", l[8] = "load";
    char *av[2] = {s, l};
    Settings::cmd(2, av);
    settle();
    CHECK(!Settings::startZero() && same(9), "off after a restart");
    CHECK(Settings::setStartZero(true), "on again");
    settle();
    CHECK(Settings::startZero() && Settings::get().outAtPowerUp == 1u, "the byte is what it was");

    // neither copy answers at a start: no number is known. What is saved then must beat both copies, or be told as failed
    for (int reads = 2; reads <= 4; reads++) {   /* 2: answers again at the save. 3, 4: one or both copies still not */
        Settings::Data now = Settings::get(), next = {};
        Store::Rec     a = {{CFG_SET_ADDR_A, CFG_SET_ADDR_B}, CFG_SET_MAGIC, CFG_SET_VER, sizeof now, (uint8_t *)&now, 0u, 0u, Store::None}, b = a;
        b.data     = (uint8_t *)&next;
        uint8_t was2[4096];
        memcpy(was2, g_ee, sizeof was2);
        g_failNext = reads;
        Store::load(a, nullptr);
        settle();
        CHECK(a.res == Store::Fail, "both copies silent");
        now.hide = 34u;
        CHECK(Store::save(a, nullptr), "save starts");
        settle();
        const bool told = a.res == Store::Ok;
        g_failNext = 0;
        Store::load(b, nullptr);
        settle();
        CHECK(told ? next.hide == 34u : memcmp(was2, g_ee, sizeof was2) == 0, "%d reads without an answer: save said %s, next start has %u", reads, told ? "ok" : "failed", next.hide);
        CHECK(now.hide == 34u, "the settings in use stay");
        CHECK(reads == 2 ? told : true, "saves when it answers again");
        CHECK(Store::save(a, nullptr), "once more");
        settle();
        Store::load(b, nullptr);
        settle();
        CHECK(a.res == Store::Ok && next.hide == 34u, "%d reads: the next save is the one at the next start, %u", reads, next.hide);
        Settings::cmd(2, av);
        settle();
        CHECK(Settings::setHide(9u), "back");
        settle();
    }

    // a console 'set' while a save is under way: that save is good, and it holds what was set before it
    CHECK(Settings::setHide(10u), "saves");
    Store::task();
    set("limlow", "34");
    settle();
    CHECK(!Settings::failed(), "set while saving: %s", Settings::state());
    Settings::cmd(2, av);
    settle();
    CHECK(same(10u), "the save is the one asked for");
    CHECK(Settings::setHide(9u), "back");
    settle();

    // one read of a copy without an answer at the start: the other copy is used, and what is set then is kept
    for (const uint16_t at : kCopy) {
        for (uint8_t hide = 10u; hide < 12u; hide++) {   /* each copy the newer one in turn */
            CHECK(Settings::setHide(hide), "saves");
            settle();
            g_failAt = at;
            Settings::cmd(2, av);
            settle();
            CHECK(!Settings::failed() && (same(hide) || same((uint8_t)(hide == 10u ? (at == CFG_SET_ADDR_A ? 9u : 20u) : 10u))), "read of %X missed: %s, hide %u", at, Settings::state(), Settings::get().hide);
            CHECK(Settings::setHide(20u), "saves");
            settle();
            Settings::cmd(2, av);
            settle();
            CHECK(same(20u), "read of %X missed, set after it, next start: hide %u", at, Settings::get().hide);
        }
    }
    // the same from a real start, where no number is known: a save after it must beat both copies
    for (const uint16_t at : kCopy) {
        Settings::Data now = {}, next = {};
        Store::Rec     a = {{CFG_SET_ADDR_A, CFG_SET_ADDR_B}, CFG_SET_MAGIC, CFG_SET_VER, sizeof now, (uint8_t *)&now, 0u, 0u, Store::None}, b = a;
        b.data   = (uint8_t *)&next;
        g_failAt = at;
        Store::load(a, nullptr);
        settle();
        now.hide = 33u;
        Store::save(a, nullptr);
        settle();
        Store::load(b, nullptr);
        settle();
        CHECK(next.hide == 33u, "read of %X missed at a start, saved after it: %u at the next start", at, next.hide);
        Settings::cmd(2, av);
        settle();
        CHECK(Settings::setHide(20u), "back");
        settle();
    }
    CHECK(Settings::setHide(9u), "back");
    settle();

    CHECK(!Settings::newParts() && g_newParts == 0, "gate parts: old for a record from before");
    CHECK(Settings::setNewParts(true), "new parts set");
    settle();
    set("outon", "0");
    set("outon", "1");
    Settings::cmd(2, av);
    settle();
    CHECK(Settings::newParts() && g_newParts == 1 && same(9), "new after a restart, the others as they were");
    CHECK(Settings::factory(), "factory with new parts");
    settle();
    CHECK(Settings::newParts() && Settings::get().limLow == 0u && Settings::get().outAtPowerUp == Settings::kNewParts, "the fitted parts stay after a factory reset, nothing else");
    CHECK(Settings::setNewParts(false), "old again");
    settle();
    CHECK(!Settings::newParts() && Settings::get().outAtPowerUp == 0u, "the byte is what it was");
    CHECK(Settings::factory(), "factory");
    settle();
    static const Settings::Data zero = {};
    CHECK(!Settings::failed() && memcmp(&Settings::get(), &zero, sizeof zero) == 0 && !g_autoDis, "all defaults, saved");
    for (int i = 0; i < 4096; i++) {
        if (!((i >= (int)CFG_SET_ADDR_A && i < (int)CFG_SET_ADDR_A + 32) || (i >= (int)CFG_SET_ADDR_B && i < (int)CFG_SET_ADDR_B + 32))) {
            CHECK(g_ee[i] == 0x5A, "byte %X outside the settings was written", i);
        }
    }
    g_fail = true;
    CHECK(Settings::factory(), "starts");
    settle();
    CHECK(Settings::failed(), "a save that does not reach the EEPROM is told");

    // the fault log: newest first, and which entries are from before the restart
    static Fault::Store fs;
    Fault::Entry e;
    bool         before;
    Fault::begin(&fs, true);
    CHECK(!Fault::logAt(0, e, before), "empty log");
    for (uint16_t i = 0; i < 20u; i++) {
        g_ms = i * 1000u;
        Fault::raise(33, i);
    }
    for (uint8_t i = 0; i < CFG_FAULT_LOG_ENTRIES; i++) {
        CHECK(Fault::logAt(i, e, before) && e.arg == 19u - i && e.t == 19u - i && !before, "entry %u", i);
    }
    CHECK(!Fault::logAt(CFG_FAULT_LOG_ENTRIES, e, before), "no more than the ring");
    Fault::clearAll();
    CHECK(!Fault::logAt(0, e, before), "cleared");
    Fault::raise(34, 7);
    CHECK(Fault::logAt(0, e, before) && !before && e.arg == 7u, "one after the clear");
    printf(g_bad ? "KEEP TEST FAIL\n" : "KEEP TEST PASS\n");
    return g_bad ? 1 : 0;
}
#endif
