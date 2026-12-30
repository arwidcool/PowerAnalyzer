/*
 * board/PanelLink.h - S17: the link to the front-panel V203 (USART2, PA2 TX / PA3 RX, 1 Mbaud). DATA/PANEL_LINK.md.
 *
 * RX: DMA2 ch3 fills a circular ring; the idle-line interrupt only marks "a frame ended". task() parses frames
 * (A5, len, type, payload, CRC16) from the ring. TX: one frame at a time on DMA2 ch2, built by task() from pending
 * flags, never queued bytes. Key, encoder and power-key events go to V3F through g_mailbox.keys.
 * Link v2: theme, LED brightness, buzzer and fan are kept in the EEPROM and sent on every panel HELLO; the panel's
 * STATUS (input voltage, fan, NTC) is kept for the console, SCPI and the display. update() sends PANEL.BIN from the SD
 * card with the panel loader's own frames, one at a time, each waiting for its answer in task().
 * Nothing waits. The panel stays optional: no panel = link down, the instrument works.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "system/Console.h"
#include "system/Ladder.h"

namespace PanelLink {

Ladder::Status begin();
Ladder::Status verify(char *detail, size_t n);
void           task();

bool up();   /* the panel answered our HELLO and is still talking */

/** Panel RTC as Unix seconds, from the last sync plus millis(). false = never synced. */
bool epochNow(uint32_t &epoch);
/** Set the panel RTC (from the PC later); the panel's answer re-syncs epochNow(). */
void setEpoch(uint32_t epoch);
void setBacklight(uint8_t percent);   /* now, not saved */
void saveBacklight(uint8_t percent);  /* now, and kept in the EEPROM */
uint8_t backlight();                  /* %, what the panel was told, or its own default */
void setLed(uint8_t idx, uint8_t mode, uint8_t colour);

/* Link v2: kept in the EEPROM, sent to the panel now and again on its every HELLO. */
struct Look {
    uint8_t theme, bright, volume, fan;
    uint8_t rest;   /* % */
};
Look look();                                                                       /* the values in force */
void setTheme(uint8_t id);                                                         /* 0 to 11 */
void setThemeCustom(uint8_t fx, uint32_t rgbA, uint32_t rgbB, uint16_t periodMs);  /* 0xRRGGBB, 200 to 60000 ms */
void setLedBright(uint8_t level);                                                  /* a pressed key, 0 to 255 */
void setLedRest(uint8_t percent);                                                  /* the others */
void setVolume(uint8_t volume);
void setFan(uint8_t mode);                                                         /* 0 to 100 %, CFG_PANEL_FAN_AUTO */
void sound(uint8_t kind, uint16_t n, uint16_t ms);   /* 0 tone (n = Hz), 1 jingle (n = number); not saved */

/** What the panel measures, from its STATUS frame (one a second). */
struct Status {
    uint16_t inMv, outMv, fanRpm;
    int16_t  ntcDc;    /* 0.1 C, CFG_PANEL_NTC_NONE = no sensor */
    uint8_t  fanPct;
    uint8_t  flags;    /* Mbox::PanelFlag bits 0-2 */
};
bool status(Status &s);   /* false = none since the link came up */

/** PANEL.BIN from the SD card to the panel through its loader. false = one is running. Progress on the console. */
bool update();
bool updating();
uint8_t updateState(const char *&why, uint8_t &pct);   /* FwUpdate::PanelNow */
void version(char out[8]);   /* the panel's firmware, "0.1"; "" while it is silent */
void factory();   /* the panel's saved settings to their defaults; saved by task() */
bool saving();    /* ... not handed to the store yet */
void swapSoon(bool on = true);   /* STATE 4: a firmware update, silent for the swap; false: over */
bool told();        /* it went out: a restart before that and the panel never knew [V] 12-28 */
void goingDown();   /* STATE 2 once: the panel may cut the power */
bool saved();     /* the last save went through */

/** Power delivery on USB power: a cut is coming, the panel is to switch us on again (frame RESUME, front panel
 *  include/resume_rule.h). Asked for: false = our own Hard Reset, true = the charger's. Our own waits for Armed. */
enum class Resume : uint8_t { Idle, Asked, Armed, TooSoon, Refused, NoAnswer };
void   resumeArm(bool chargers);
void   resumeForget();
Resume resume();

void keyTest(uint8_t kind, uint8_t id, int8_t val);   /* as if the panel had sent it ('ui key') */
extern const Console::Cmd cmds[];
extern const uint8_t      kCmdCount;

}  // namespace PanelLink
