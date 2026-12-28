# Front panel firmware tracker

Owner 12-20: make the list and work on all of them. One row per module from `FIRMWARE-LIST.md`. Update the same turn
a status changes. Status: To do, Coding, Built, On board, Verified (bench proof passed), Waiting (owner or hardware).

| # | Module | Status | Proof on the bench | Needs | Notes |
|---|---|---|---|---|---|
| 0 | Project, gates | Verified | clean build, fw_rules, size report | | |
| 1 | Clock | Verified | console at 115200, BOOT PASS | | 100 MHz from HSE 25 x4 (12-20 17:10: ADC 12.5 MHz, 1 Mbaud exact) |
| 2 | Pins + Boot | Verified | BOOT PASS, PWR_HOLD kept over reset | | |
| 3 | Debug console | Verified | console on COM7 | | |
| 7 | Matrix (keys) | On board | each key shows its id | owner presses keys | 12-28: every contact proved by a look, `keytest` shows its quality; built, not flashed |
| 8 | Encoder | On board | turn and push print detents | owner turns it | |
| 10 | Buzzer | On board | tones, jingles heard | owner picks jingle 5 or 6 | TIM2 + DMA burst |
| 11 | Backlight | On board | `bl 50` = duty 1000 of 4000 [V]; display dims | display on FPC1 | TIM4 CH1 25 kHz, squared curve |
| 9 | KeyLeds + POWER LED | Verified | 30.0 frames/s; 12-20 fix: frames ended after 1 us (stale DMA flag), now 722 us, POWER LED 26 of 26 bytes [V]; owner 12-20: pattern all lit (colours, walk, POWER LED) [V]. Themes 12-20: 12 themes, 7 effects, default brand orange FF6B00, render 121-165 us a frame [V] | owner picks favourites; H417 sets the theme (link v2) | TIM1 frame between scans, ch2 + ch6; `led walk` lights index 0-23 in turn |
| 4 | Sense | On board | 2.7 k groups/s, VDDA 3240 mV [V]; IN_PSU_V vs DMM open | input power, DMM | ADC injected on TIM1 CC4 (needs CC4E), VREFINT |
| 5 | PowerKey on/off | Built | PWR_HOLD high on press, off at 4 s | input power, owner presses | short press needs input 19.5-25.5 V or 4.5-5.5 V |
| 6 | PowerLed colours | On board | red with the panel's 2.46 V input reading [V]; colours at 5 / 24 V open | input power | yellow, pulsing yellow, red, blue, green |
| 14 | Rtc | Verified (no cell test) | set by console and link, counts, kept over a watchdog reset [V] | coin cell, power cycle | LSE, BKP DATAR2 valid flag, never a backup reset |
| 16 | Iwdg | Verified | `wdt hang`: WATCHDOG reset, boot PASS, RTC kept [V]; PWR_HOLD kept: needs it on | | 0.5 s; not debug-stopped (CSR 0x7C0 write silenced the board), flash resets into halt |
| 17 | Settings | Dropped (owner 12-20) | | | settings live in the H417 EEPROM; the H417 sends them over the link at boot (item 15) |
| 15 | Link + CRC16 | On board | console inject: HELLO answer byte-exact to the spec, LED/BACKLIGHT/STATE/RTC applied, RTC_GET and PONG CRC good, junk + bad CRC resynced [V] | H417 on CN1; v2 panel side written 12-21 (THEME 0x09, LED_BRIGHT 0x0A, BUZZER 0x0B, SOUND 0x0C, FAN 0x0D, STATUS 0x86, `main-h417/PANEL-H417-BRIEF.md`), PASS by console inject 12-21 (FP.15b) | USART1 DMA ch4/ch5, 3 s link watchdog; settings from the H417 are its LED/BACKLIGHT frames |
| 12 | Fan | Built | rpm at 25 / 50 / 100 % | fan on H1, instrument on | TIM4 CH2, 200 ms kick, tach EXTI9 median of 4; tach input counts noise while unpowered (296 edges) |
| 13 | Ntc | Waiting (hardware) | 73 k was the op-amp unpowered; with `+5V` up it reads open: no NTC on H2 [I] | NTC fitted on H2 | table 10 k B3950, AUTO 35-60 C |
| 18 | Update loader | On board | console: update A to B and back 8.0 s for 33 KB, cut + reset stays, wrong CRC refused, UPDATE link frame enters it, 30 s idle exit; link USART1 registers match the firmware (BRR 100, PA9/PA10, DMA ch4/ch5), TX held low until the H417 is heard [V] | H417 side (sends the frames on the link), link on real wire | `src/loader`, `tools/panel_update.py`, rescue `tools/panel_rescue.sh` |
