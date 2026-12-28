/*
 * board/Settings.h - the user settings record (EEPROM, two copies, own CRC32): 'set show|save|load|default|<name> <n>'.
 * Only auto discharge acts today (Relay::setAutoDischarge, at boot and on every change). The others are stored for
 * the panel and the PC app. Output at power-up is never acted on by the firmware: the unit boots with the output off.
 */
#pragma once

#include <stdint.h>


namespace Settings {

struct Data {
    uint8_t autoDischarge;   /* 0 off, 1 on */
    uint8_t outAtPowerUp;    /* bit 0: stored only. kNoStartZero: no auto-zero at start */
    uint8_t senseOn;         /* stored only */
    uint8_t rangeMode;       /* 0 auto, 1 high, 2 mid, 3 low; stored only */
    uint8_t display;         /* front panel screens (v5f/PanelUi): 0 = the defaults */
    uint8_t hide;            /* no current reading for this long after a voltage change, x 10 ms; 0 = off, all shown */
    uint8_t limLow;          /* LOW up to this, x 10 uA; 0 = default */
    uint8_t limMid;          /* MID up to this, mA; 0 = default */
    uint32_t ip, mask;       /* fixed Ethernet address, host byte order; 0 = DHCP */
};

constexpr uint8_t kChargeFirst = 0x40u;   /* OUT+ up before the output relay closes; 0 in every older record: off */
constexpr uint8_t kNewParts = 0x20u;      /* R108 4.7 k and R107 220 R are fitted (board/Gates.h); 0 in every older record: 470 k, 220 k */
constexpr uint8_t kNoStartZero = 0x80u;   /* 0 in every record saved before it existed: auto-zero on */

typedef void (*DoneFn)();

bool        load(DoneFn done);   /* false = busy */
bool        done();              /* the first load has finished */
const char *state();             /* "ok", "blank", "bad", ... for the boot line */
bool        failed();            /* bad CRC or EEPROM error: defaults in use */
uint32_t    seq();
const Data &get();
bool        setRange(uint8_t low10Ua, uint8_t midMa);   /* and saves; false = busy */
bool        setDisplay(uint8_t bits);   /* and saves; false = busy */
bool        setHide(uint8_t t10ms);   /* and saves; false = busy */
bool        setAutoDis(bool on);   /* and saves, if it changed; false = busy */
bool        setNet(uint32_t ip, uint32_t mask);   /* and saves; false = busy */
bool        setChargeFirst(bool on);   /* and saves, if it changed; false = busy */
bool        newParts();
bool        setNewParts(bool on);   /* and saves, if it changed; false = busy */
bool        startZero();
bool        setStartZero(bool on);   /* and saves, if it changed; false = busy */
bool        factory();   /* every setting to its default but the fitted parts, and saves; false = busy */

void cmd(uint8_t argc, char **argv);   /* the 'set' command, registered in Cal::cmds */

}  // namespace Settings
