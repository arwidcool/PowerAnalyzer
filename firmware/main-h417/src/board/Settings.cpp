#include "board/Settings.h"

#include <stdlib.h>
#include <string.h>

#include "board/OutputSeq.h"
#include "board/RangeCmp.h"
#include "board/Relay.h"
#include "board/Store.h"
#include "system/Debug.h"

#include "board_config.h"
#include "pa_cold.h"

namespace {

Settings::Data  s_d;
Store::Rec      s_rec = {{CFG_SET_ADDR_A, CFG_SET_ADDR_B}, CFG_SET_MAGIC, CFG_SET_VER, sizeof(Settings::Data),
                         (uint8_t *)&s_d, 0u, 0u, Store::None};
Settings::DoneFn s_cb;
bool             s_done;

PA_COLD void apply()
{
    Relay::setAutoDischarge(s_d.autoDischarge != 0u);
    OutputSeq::setChargeFirst((s_d.outAtPowerUp & Settings::kChargeFirst) != 0u);
    RangeCmp::partsUse((s_d.outAtPowerUp & Settings::kNewParts) != 0u);
}

/* Every setting but the fitted parts */
PA_COLD void wipe()
{
    const uint8_t parts = s_d.outAtPowerUp & Settings::kNewParts;
    memset(&s_d, 0, sizeof(s_d));
    s_d.outAtPowerUp = parts;
}

void onLoad(Store::Rec &r)
{
    s_done = true;
    apply();
    if (s_cb) {
        s_cb();
    }
    (void)r;
}

void onSave(Store::Rec &r)
{
    if (r.res == Store::Ok) {
        Debug::printf("  saved #%lu\r\n", (unsigned long)r.seq);
    } else {
        Debug::print("  save FAILED\r\n");
    }
}

struct Field {
    const char *name;
    uint8_t    *p;
    uint8_t     max;
    uint8_t     keep;   /* bits of the byte that are another setting */
};
PA_COLD_DATA const Field kFields[] = {
    {"autodis", &s_d.autoDischarge, 1, 0},
    {"outon", &s_d.outAtPowerUp, 1, Settings::kNoStartZero | Settings::kChargeFirst | Settings::kNewParts},
    {"sense", &s_d.senseOn, 1, 0},
    {"range", &s_d.rangeMode, 3, 0},
    {"disp", &s_d.display, 255, 0},
    {"hide", &s_d.hide, CFG_HIDE_MAX_US / 10000u, 0},
    {"limlow", &s_d.limLow, CFG_RLIM_LOW_MAX_UA / 10, 0},
    {"limmid", &s_d.limMid, CFG_RLIM_MID_MAX_MA, 0},
};

}  // namespace

namespace Settings {

bool load(DoneFn done)
{
    s_cb = done;
    return Store::load(s_rec, onLoad);
}

bool        done() { return s_done; }
bool        failed() { return s_rec.res == Store::Bad || s_rec.res == Store::Fail; }
uint32_t    seq() { return s_rec.seq; }
const Data &get() { return s_d; }

PA_COLD bool setNet(uint32_t ip, uint32_t mask)
{
    if (Store::busy()) {
        return false;
    }
    s_d.ip   = ip;
    s_d.mask = mask;
    return Store::save(s_rec, onSave);
}

PA_COLD bool setDisplay(uint8_t bits)
{
    if (Store::busy()) {
        return false;
    }
    s_d.display = bits;
    return Store::save(s_rec, onSave);
}

PA_COLD bool setHide(uint8_t t10ms)
{
    if (Store::busy()) {
        return false;
    }
    s_d.hide = t10ms;
    return Store::save(s_rec, onSave);
}

PA_COLD bool setRange(uint8_t low10Ua, uint8_t midMa)
{
    if (Store::busy()) {
        return false;
    }
    s_d.limLow = low10Ua;
    s_d.limMid = midMa;
    return Store::save(s_rec, onSave);
}

PA_COLD bool setAutoDis(bool on)
{
    if (s_d.autoDischarge == (on ? 1u : 0u)) {
        apply();
        return true;
    }
    if (Store::busy()) {
        return false;
    }
    s_d.autoDischarge = on ? 1u : 0u;
    apply();
    return Store::save(s_rec, onSave);
}

PA_COLD bool setChargeFirst(bool on)
{
    const uint8_t v = (uint8_t)(on ? s_d.outAtPowerUp | kChargeFirst : s_d.outAtPowerUp & ~kChargeFirst);
    if (v == s_d.outAtPowerUp) {
        apply();
        return true;
    }
    if (Store::busy()) {
        return false;
    }
    s_d.outAtPowerUp = v;
    apply();
    return Store::save(s_rec, onSave);
}

PA_HOT bool newParts() { return (s_d.outAtPowerUp & kNewParts) != 0u; }

PA_COLD bool setNewParts(bool on)
{
    if (on == newParts()) {
        return true;
    }
    if (Store::busy()) {
        return false;
    }
    s_d.outAtPowerUp = (uint8_t)((s_d.outAtPowerUp & ~kNewParts) | (on ? kNewParts : 0u));
    return Store::save(s_rec, onSave);
}

PA_COLD bool startZero() { return (s_d.outAtPowerUp & kNoStartZero) == 0u; }

PA_COLD bool setStartZero(bool on)
{
    if (on == startZero()) {
        return true;
    }
    if (Store::busy()) {
        return false;
    }
    s_d.outAtPowerUp = (uint8_t)((s_d.outAtPowerUp & ~kNoStartZero) | (on ? 0u : kNoStartZero));
    return Store::save(s_rec, onSave);
}

PA_COLD bool factory()
{
    if (Store::busy()) {
        return false;
    }
    wipe();
    apply();
    return Store::save(s_rec, onSave);
}

PA_COLD const char *state()
{
    static const char *const k[] = {"?", "ok", "one copy", "blank", "BAD CRC", "I/O FAIL"};
    return k[s_rec.res];
}

PA_COLD void cmd(uint8_t argc, char **argv)
{
    if (argc >= 2 && strcmp(argv[1], "save") == 0) {
        if (!Store::save(s_rec, onSave)) {
            Debug::print("  busy\r\n");
        }
        return;
    }
    if (argc >= 2 && strcmp(argv[1], "load") == 0) {
        if (!Store::load(s_rec, onLoad)) {
            Debug::print("  busy\r\n");
        }
        return;
    }
    if (argc >= 2 && strcmp(argv[1], "default") == 0) {
        wipe();
        apply();
    } else if (argc >= 3) {
        for (uint8_t i = 0; i < sizeof(kFields) / sizeof(kFields[0]); i++) {
            if (strcmp(argv[1], kFields[i].name) == 0) {
                char *end = nullptr;
                const unsigned long v = strtoul(argv[2], &end, 0);
                if (*end != '\0' || v > kFields[i].max) {
                    Debug::printf("  0..%u\r\n", kFields[i].max);
                    return;
                }
                *kFields[i].p = (uint8_t)((*kFields[i].p & kFields[i].keep) | v);
                apply();
            }
        }
    }
    Debug::printf("  settings %s #%lu\r\n", state(), (unsigned long)s_rec.seq);
    for (uint8_t i = 0; i < sizeof(kFields) / sizeof(kFields[0]); i++) {
        Debug::printf("  %-8s %u\r\n", kFields[i].name, (unsigned)(*kFields[i].p & ~kFields[i].keep));
    }
}

}  // namespace Settings
