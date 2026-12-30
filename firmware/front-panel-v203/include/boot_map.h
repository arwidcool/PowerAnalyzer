/*
 * boot_map.h - the panel update loader (FIRMWARE-LIST item 18): flash layout, request flag, frame types.
 *
 * Read by src/loader, by the firmware (Update request) and by tools/loader_pack.py and tools/panel_update.py
 * (regex on "#define BOOT_x value"u). One place for every number.
 *
 * Flash (64 KB, fast pages of 256 B, RM 32.5.6): loader 0x0000-0x1EFF, record 0x1F00 (one page), firmware 0x2000-0xFFFF.
 * Erased flash reads 0xE339E339 (RM 32.5.7), never 0xFFFFFFFF.
 */
#pragma once

#define BOOT_LOADER_ADDR    0x00000000u
#define BOOT_LOADER_BYTES   0x00001F00u
#define BOOT_RECORD_ADDR    0x00001F00u
#define BOOT_APP_ADDR       0x00002000u
#define BOOT_APP_BYTES      0x0000E000u   /* 56 KB */
#define BOOT_PAGE_BYTES     256u
#define BOOT_FLASH_BUS      0x08000000u   /* erase and program address space (RM 32.4.5) */

/* Record: 4 words at BOOT_RECORD_ADDR, written last, after the firmware's CRC matched. */
#define BOOT_RECORD_MAGIC   0x31504E50u   /* "PNP1" */

/* Request: BKP DATAR3 (DATAR1 = PWR_HOLD and backlight, DATAR2 = RTC valid, DATAR4 to DATAR10 = resume_rule.h). The firmware sets it and resets; the loader clears it. */
#define BOOT_REQ_MAGIC      0x0000B007u

/* Trial, as the main board's (owner 12-30): firmware that has not said it is good starts under the watchdog, BOOT_TRIAL_STARTS times. Then the
 * loader keeps the panel and the H417 puts the old firmware back. Good = the H417 said STATE 1. Same register, low byte = starts so far.
 * Only firmware with BOOT_TRIAL_MARK as its last word (tools/loader_pack.py) knows this. */
#define BOOT_TRIAL_MARK     0x4C525431u
#define BOOT_TRIAL_NEW      0x0000C100u   /* just written: every start counts */
#define BOOT_TRIAL_ANY      0x0000C200u   /* register lost (no battery): only watchdog starts count */
#define BOOT_TRIAL_OK       0x0000600Du
#define BOOT_TRIAL_STARTS   3u
#define BOOT_TRIAL_LINK_MS  4000u         /* new firmware, unit on, H417 not heard this long: back to the loader by itself */

#define BOOT_IDLE_MS        30000u        /* update mode, valid firmware, no frame this long: start the firmware */
#define BOOT_LIGHT_MS       60000u        /* update mode, no frame this long: backlight off */
#define BOOT_HSE_MS         200u          /* HSE start budget; without it the console still works, the link does not */
#define BOOT_LOADER_VER     5u

/* Frames: the link framing (A5 len type payload crc16 CCITT over len..payload), both UARTs. Answer = type | 0x80. */
#define BOOT_DATA_BYTES     128u          /* firmware bytes per DATA frame, a multiple of 4 */
#define BOOT_T_UPDATE       0x08u         /* H417 to firmware: go to the loader (answer 0x88, then the reset) */
#define BOOT_T_READY        0x40u         /* loader to both ports at start (sent as 0xC0) */
#define BOOT_T_START        0x41u         /* u32 length, u32 CRC32 */
#define BOOT_T_DATA         0x42u         /* u32 offset, data */
#define BOOT_T_END          0x43u
#define BOOT_T_BOOT         0x44u
#define BOOT_T_INFO         0x45u

#define BOOT_ST_OK          0u
#define BOOT_ST_SEQ         1u            /* answer carries the offset the loader expects */
#define BOOT_ST_LEN         2u
#define BOOT_ST_FLASH       3u
#define BOOT_ST_CRC         4u
#define BOOT_ST_BUSY        5u
#define BOOT_ST_STATE       6u            /* no START yet, or no valid firmware to start */
