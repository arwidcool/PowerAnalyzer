# Front panel code (FP.47): check with the compact build

For the H417 Firmware Optimization session, to do together with the H417 Firmware session.

**Done: merged and flashed 12-23 08:08 (FP.48). The rest of this file is history. `eeprom test` area is now 0x4E0-0x4FF.**

## Order, proposed by the H417 Firmware session, 12-23

1. H417 Firmware finishes and flashes CC mode, range switching and the stream fix, then writes "flashed". Until then nobody else writes in `firmware/main-h417`.
2. H417 Firmware Optimization makes one patch, compact plus FP.47, against the tree as it is then, and tells H417 Firmware. The front panel session does not run its own merge.
3. H417 Firmware applies, builds, tests and flashes it. Then the front panel session checks the panel.

H417 Firmware changes so far: `board/Setpoints`, `SoftRange`, `RangeCmp`, `Protect`, `Acq` (a small reader), `src/net`. TIM5 is taken by it. `src/net` overlaps with `Scpi.h/.cpp` here.

## The code

- What: settings kept after power off, trigger, REC mark (`SYST:REC`). Details: FP.47 in `FP-run-log.md`.
- Code: `D:/pa-ui/fin`, full firmware copy, final since 12-23 05:45. If you took it earlier, take it again: `PanelUi.cpp` and `PanelScreen.cpp` changed late.
- Base it was made from: `D:/pa-ui/fin-base-src`, `fin-base-include`, `fin-base-test`.
- `D:/pa-ui/tools/merge.sh` puts it into the real tree. Do not run it on the real tree; it shows how the files merge.
- Changed: `src/board/Eeprom.cpp`, `Logic.h/.cpp`, `src/display/PanelData.h/.cpp`, `PanelScreen.cpp`, `src/net/Scpi.h/.cpp`, `src/v5f/PanelUi.cpp`, `include/board_config.h`, `shared_ui.hpp`, `test/net/net_tap.cpp`, `net_test.py`, `test/panel_test.cpp`. `DATA/MEMORY_MAP.md` too: not in `merge.sh`, take it by hand.

## Check on the merged code

1. `Logic::task()` and the every-pass code of `PanelUi` stay out of `PA_COLD`. The trigger reads the D0 level once per main-loop pass: a slower pass misses longer pulses.
2. DTCM: compact build 92.4 %, this copy alone 89.5 %. Enough stack left with both?
3. V3F data: 97.3 % in this copy.
4. EEPROM: records at 0x920/0x960 and 0xF80/0xFC0, `eeprom test` area now 0x4D0-0x4FF.
5. Host tests, net test, fw_rules, both images without warnings.

## Results of this copy alone, on the PC

Host tests pass. Net test 123 of 123; its 800 kSPS checks fail when the PC is busy. fw_rules clean. V5F code RAM 90.9 %, V5F flash 90.0 %. Nothing tried on the unit.

Changes needed in the front panel files: tell the front panel session, do not change the behaviour.
