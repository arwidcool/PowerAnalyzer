# Front panel memory map (CH32V203C8T6)

Read before adding code, a buffer, a table or saved data. Update in the same turn as any change here.

| Region | Address | Size | Use |
|---|---|---|---|
| Flash 0x0000-0x1EFF | 0x00000000 | 7.75 KB | update loader (`src/loader`): 124 B start code in flash, the rest copied to RAM and run there; 4.8 KB used |
| Flash 0x1F00 | 0x00001F00 | 256 B | image record: magic, length, CRC32, ~magic; written last by the loader or by `loader_pack.py` |
| Flash 0x2000-0xFFFF | 0x00002000 | 56 KB | firmware (`ldscripts/panel_app.ld`), runs in place; the size gate counts against 56 KB |
| RAM | 0x20000000 | 20 KB | data, bss, DMA buffers from the bottom; stack 2 KB at the top (0x20004800-0x20004FFF) |
| RAM .noinit | 0x20004600 | 512 B | crash record, fault log, boot table (`src/board/Retain.cpp`): kept over a reset, not touched by the startup or the loader |
| BKP DATAR1 | backup domain | 16 bit | PWR_HOLD level kept over a software or watchdog reset (the loader restores it too) |
| BKP DATAR2 | backup domain | 16 bit | RTC valid flag |
| BKP DATAR3 | backup domain | 16 bit | update request 0xB007: firmware sets it and resets, the loader clears it. New firmware on trial and its starts so far (`include/boot_map.h`) |
| BKP DATAR4-10 | backup domain | 7 x 16 bit | on again after a USB-C power cut (`include/resume_rule.h`) |
| RAM while the loader runs | 0x20000000 | 7.5 KB | loader code 4.7 KB + buffers 2.7 KB; its stack grows down from 0x20005000. The firmware's startup takes all RAM back but .noinit |

Rules

- Fail over 92 % flash or RAM (`tools/size_budget.py`, every build).
- A const table over 1 KB needs `ALLOW` with a reason, a RAM buffer over 4 KB needs `ALLOW_RAM`.
- Saved settings: none on the panel (owner 12-20: the H417 EEPROM holds them).

Now (0.3.2): flash 50,912 B (88.8 % of 56 KB), RAM 9,236 B (45.1 %) with the 2 KB stack. Biggest: debug TX ring 2 KB, buzzer DMA buffer 960 B, key LED frame 578 B + POWER LED 26 B, link TX ring 256 B + RX 256 B (12-22, was 64), NTC table 126 B (flash). Keys: event ring 64 B, per-key times 225 B.
