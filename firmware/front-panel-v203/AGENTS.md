# AGENTS - front panel firmware (CH32V203C8T6)

The repository rules in `../../AGENTS.md` apply here in full, the same as for main-h417. Read them first.

## MAIN RULE: hardware peripherals only (owner, 2026-12-13, restated for the panel 2026-12-20)

- **Zero blocking code.** No `delay()`, no busy-wait, no spin loop, no polling a flag in a loop.
- **Zero bit-banging and zero software timing.** Every bus, waveform, scan and count is done by a peripheral:
  timers, DMA, USART, SPI, ADC, EXTI. A GPIO is only a level set once (an enable, a relay, a power hold), never
  stepped by the CPU on a schedule.
- **The CPU never drives or samples a port on a tick.** No GPIO register access (`BSHR`, `BCR`, `OUTDR`, `INDR`)
  and no `digitalWrite`/`digitalRead` from an interrupt or a periodic callback. Scans and waveforms are a timer
  that triggers DMA into or out of the port registers. (12-20: the first key matrix stepped the rows from the
  SysTick interrupt; the owner rejected it.)
- **DMA for every multi-byte transfer and every stream.** The CPU acts only on the completion event.
- **Data is used the moment it lands.** Work runs in the DMA or peripheral interrupt, not on a check interval.
- **No stopgaps.** No "software version until the hardware one is written".

Enforced by `tools/fw_rules.py`: before every build (the build fails) and after every edit (hook
`SMU/tools/fw_rules_hook.py`). A waiver needs `fw-rules: allow(<rule>) <reason>` and the owner's OK.

## Peripheral and DMA plan

Read `FIRMWARE-LIST.md` (timers, DMA channels, pins never to enable) and `DATA/MEMORY_MAP.md` before adding a
module. A new DMA request or timer use is checked against the DMA1 request table (`DATA/CH32FV2x_V3xRM.md`, DMA
section) and written into FIRMWARE-LIST.md the same turn. One timer, one job unless the owner agrees: TIM2 is the
buzzer's alone; TIM1 is shared by the key scan and the LED frames by taking turns (owner 12-20).

## Update loader (item 18, 12-20)

`src/loader` sits at flash 0 and starts the firmware at 0x2000 (`include/boot_map.h`, `ldscripts/panel_app.ld`). Every
build packs loader + record + firmware into `panel_full.hex` (`tools/loader_pack.py`); the flash script programs that
file. Never upload the firmware image alone. Update over a serial port: `python -u tools/panel_update.py COMx` (console
`update`, or the link frame UPDATE from the H417). Debugger locked out ("waiting for busy to go low"):
`bash tools/panel_rescue.sh COMx` (flash erase through the RST pin, chip 0x05, then a normal flash).

## Bench

Flash only with the owner's OK: `bash tools/flash_run.sh build COMx`. Both WCH-LinkEs may stay plugged in (12-21):
the scripts pick the panel's by its USB serial (`../tools/wlink.sh`, `../tools/wlink_serials.txt`) and check the
core before writing. Never call OpenOCD or the WCH DLL scripts by hand with a guessed index. Results go into `docs/bringup/FP-run-log.md`, RESULTS.md, SMU/WORKLOG.md
and SMU/NUMBERS.md the same turn.
