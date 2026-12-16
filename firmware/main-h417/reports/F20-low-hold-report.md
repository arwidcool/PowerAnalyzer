# F20: the finest range that fits, held by firmware

Written 12-16. Three variants build, no warnings, host tests PASS, not flashed. [V] measured, [M] BetterSPICE, [I] calculated, [HW] bench check open.
Replaces board changes HW-1, HW-3 and HW-4 (owner, 12-16: the current sensing is not rewired).

## What it does

- A settled load always sits in the finest range that fits. LOW and MID are both held. Ranges go in order: HIGH, MID, LOW.
- The load passes the limit: hardware gives the range back to the comparators. No code runs in between.
- The voltage setpoint changes: the hold ends in the call that changes it, before the output moves.

| | LOW | MID |
|---|---|---|
| Comparators alone leave at | 0.45 mA at 1.4 V, 0.175 mA at 15 V [M] | about 30 mA |
| Held up to | 0.40 mA, 0.36 mA at 15 V | 50 mA |
| Taken under | 90 % of that | 90 % of that |
| Burden at the limit | 90 mV at most, zero-load current included | 104 mV at most |
| Settled | 4 readings of 2 ms within 40 uA | 4 readings of 2 ms within 3 mA |
| Back after a load pulse | 8 ms | 8 ms |

A load that keeps pulsing: the rest between holds doubles from 10 ms to 250 ms at most.

## The release

| Step | Done by | Time [I] |
|---|---|---|
| Sample taken, every 2nd frame | ADC, SPI2, DMA1 | 2.5 us apart, 1.2 us to RAM |
| Sample to the TIM1 compare register | DMA2 ch5, asked by TIM12 CH1 | at the next frame start |
| Compare with the limit, pin low | TIM1 CH4 on `MCU_OVERWRITE_MOS` | under 0.05 us |
| Pin kept low | EXTI line 11 interrupt | after the fact |

Limit crossed to pin low: 4 us at most, about 2.5 us on average [I], [HW]. The ADC sample rate sets it.
The H417 comparator and analog watchdog cannot do it: no current signal reaches an H417 pin.

Blind for about 9 us around a `VSET` DAC write (the DAC shares SPI2) and 15 us after a hold starts.
Boot tests the compare on the real pin with the pump off. A failed test keeps the holds off; `range extend` says so.
No new reading for 10 ms ends a hold.

## Check intervals

Rule (owner, 12-16): data is used the moment it lands. `tools/fw_rules.py` now fails the build on a loop over data in a timer interrupt.

| Was | Now |
|---|---|
| F20 looked at new samples every 5 us | Hardware compare, every sample |
| OVP looked at one `OUT+` sample every 100 us | Every `OUT+` sample of the stream, 400 kSPS, on the pass after it lands |

| Interval kept | Physical reason |
|---|---|
| OVP 100 us, stream off | One ADC, shared with the current and 24 V reads |
| Current reading 2 ms | It is the mean of 800 samples, that is the resolution |
| Pump, supply, rail monitors 10 ms | Not streamed, one read each on the shared ADC or I2C |
| Remote sense | The sense tap settles |
| Panel, PD attach, EEPROM, Ethernet link | The other side sets the pace |

Model of the dips: being finished.

## Needs

- The zero-load tables of all three ranges: `cal step zl` (S14). Without them the holds stay off.
- The sample stream running (`acq start`).

`range extend` shows the state and both limits at the present voltage. `range extend 0` turns it off.

## Tests on the PC

- `finehold_test`: 5 voltages, every load from 10 uA to 60 mA, ramps, pulses, setpoint moves, a stalled stream. No range skipped, no flipping.
- `trip_test`: which sample the DMA copies first, at every count of the stream, 51750 cases.

## Bench checks, after S14

1. Boot: `range extend` does not report a failed trip test.
2. 100 k pot, 0.1 to 0.5 mA and back, at 1.4, 5 and 15 V: LOW up to the limit, then MID, no flipping. 25 to 60 mA: MID, then HIGH.
3. Scope on `MCU_OVERWRITE_MOS` and the load current: limit to pin low in 4 us.
4. 0.3 to 10 mA and 100 mA steps at 3.3 V and 15 V, scope on `OUT+`: compare with the table.
5. `acq stats`: no lost frames while held.
6. OVP trip with the stream running (S5 method).
