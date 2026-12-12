# PowerAnalyzer

A low-cost precision source-measure unit and power analyzer: 0 V to 15 V, up to 3 A, with a CH32H417 main MCU and a CH32V203 front panel.

## What is here

| Folder | Contents |
|---|---|
| `firmware/main-h417` | Main board firmware, CH32H417QEU6, two cores (V3F and V5F). PlatformIO |
| `firmware/front-panel-v203` | Front panel firmware, CH32V203. Not started |
| `docs/bringup` | Bring-up manual, stage by stage, with its figures |
| `hardware` | Schematics, BOM and board files. To come |

## Build the main board firmware

Open `PowerAnalyzer.code-workspace` in VS Code with PlatformIO, or:

```
cd firmware/main-h417
pio run
```

That builds both cores. Flash both: V3F boots first and wakes V5F.

## Status

| Milestone | What | State |
|---|---|---|
| M1 | V3F boot, HSE 25 MHz, VIO18, safe pins, console on USART7 | builds, not flashed |
| M2 | V5F wake and heartbeat | builds, not flashed |
| M3 to M10 | see `docs/bringup` chapter 13 | not started |
