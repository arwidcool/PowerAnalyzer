# Front panel firmware tracker

Owner 12-20: make the list and work on all of them. One row per module from `FIRMWARE-LIST.md`. Update the same turn
a status changes. Status: To do, Coding, Built, On board, Verified (bench proof passed), Waiting (owner or hardware).

| # | Module | Status | Proof on the bench | Needs | Notes |
|---|---|---|---|---|---|
| 0 | Project, gates | Verified | clean build, fw_rules, size report | | |
| 1 | Clock | Verified | console at 115200, BOOT PASS | | 125 MHz from HSE |
| 2 | Pins + Boot | Verified | BOOT PASS, PWR_HOLD kept over reset | | |
| 3 | Debug console | Verified | console on COM7 | | |
| 7 | Matrix (keys) | On board | each key shows its id | owner presses keys | TIM1 + DMA, ROW1 held low |
| 8 | Encoder | On board | turn and push print detents | owner turns it | |
| 10 | Buzzer | On board | tones, jingles heard | owner picks jingle 5 or 6 | TIM2 + DMA burst |
| 11 | Backlight | To do | PB6 duty, display dims | display on FPC1 | TIM4 CH1 25 kHz, off until set |
| 9 | KeyLeds + POWER LED | To do | index 0-23 lights in turn | 5 V for the LEDs | TIM1 frame between scans, ch2 + ch6 |
| 4 | Sense | To do | IN_PSU_V vs DMM | input power | ADC injected, VREFINT |
| 5 | PowerKey on/off | To do | PWR_HOLD high on press, off at 4 s | input power | press detection already in Matrix |
| 6 | PowerLed colours | To do | colours at 5 / 12 / 24 V | items 4, 9 | |
| 14 | Rtc | To do | time holds over a power cycle | coin cell | LSE, BKP valid flag |
| 16 | Iwdg | To do | forced reset keeps PWR_HOLD | | |
| 17 | Settings | Dropped (owner 12-20) | | | settings live in the H417 EEPROM; the H417 sends them over the link at boot (item 15) |
| 15 | Link + CRC16 | To do | spec test vectors, USB-serial as the H417 | 1 Mbaud adapter on CN1 | USART1, DMA ch4/ch5; takes the settings from the H417 at boot |
| 12 | Fan | To do | rpm at 25 / 50 / 100 % | fan on H1 | TIM4 CH2, tach EXTI9 |
| 13 | Ntc | To do | room temperature | NTC on H2 | ADC injected |
| 18 | Update loader | To do | update over the link | Link done | last |
