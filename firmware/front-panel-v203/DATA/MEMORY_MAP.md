# Front panel memory map (CH32V203C8T6)

Read before adding code, a buffer, a table or saved data. Update in the same turn as any change here.

| Region | Address | Size | Use |
|---|---|---|---|
| Flash | 0x00000000 | 64 KB | code and const data, runs in place (zero wait-state area) |
| RAM | 0x20000000 | 20 KB | data, bss, DMA buffers, stack 2 KB at the top |
| BKP DATAR1 | backup domain | 16 bit | PWR_HOLD level kept over a software or watchdog reset |

Rules

- Fail over 92 % flash or RAM (`tools/size_budget.py`, every build).
- A const table over 1 KB needs `ALLOW` with a reason, a RAM buffer over 4 KB needs `ALLOW_RAM`.
- Saved settings (later): the last flash pages, whole erase pages. Not assigned yet.

Now (build 12-20 17:40, all modules but the update loader): flash 33.1 KB (50.5 %), RAM 7.8 KB (38.1 %) with the 2 KB stack. Biggest: debug TX ring 2 KB, buzzer DMA buffer 960 B, key LED frame 578 B + POWER LED 26 B, link TX ring 256 B + RX 64 B, NTC table 126 B (flash). Keys: event ring 64 B, per-key times 225 B.

Documents: `CH32V203DS0.md`, `CH32FV2x_V3xRM.md`, `QingKeV4_Processor_Manual.md` in this folder; checks in `V203-CHECK.md`.
