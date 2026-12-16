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
    uint8_t outAtPowerUp;    /* stored only */
    uint8_t senseOn;         /* stored only */
    uint8_t rangeMode;       /* 0 auto, 1 high, 2 mid, 3 low; stored only */
    uint8_t display;         /* stored only */
    uint8_t logging;         /* stored only */
    uint8_t limLow;          /* LOW up to this, x 10 uA; 0 = default */
    uint8_t limMid;          /* MID up to this, mA; 0 = default */
    uint32_t ip, mask;       /* fixed Ethernet address, host byte order; 0 = DHCP */
};

typedef void (*DoneFn)();

bool        load(DoneFn done);   /* false = busy */
bool        done();              /* the first load has finished */
const char *state();             /* "ok", "blank", "bad", ... for the boot line */
bool        failed();            /* bad CRC or EEPROM error: defaults in use */
uint32_t    seq();
const Data &get();
bool        setRange(uint8_t low10Ua, uint8_t midMa);   /* and saves; false = busy */
bool        setNet(uint32_t ip, uint32_t mask);   /* and saves; false = busy */

void cmd(uint8_t argc, char **argv);   /* the 'set' command, registered in Cal::cmds */

}  // namespace Settings
