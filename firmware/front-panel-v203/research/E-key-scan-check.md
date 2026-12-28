# E. Key scan checked against the documents (2026-12-27)

RM = `DATA/CH32FV2x_V3xRM.md` V2.5, DS = `DATA/CH32V203DS0.md` V3.0, QK = `DATA/QingKeV4_Processor_Manual.md`.
Read only: nothing built, flashed or measured. [calc] = worked out here from document numbers. "Not found" = not in these three documents.

## A. Only the SOFT row (ROW1 = PA11) misses

**Result: the documents show no fault in how PA11 is set up or driven. PA11 is not proven good either: tests A5 decide it.**

### A1. What makes PA11 different from PB1, PB3, PB4, PB8

| Point | Document | On this board | Verdict |
|---|---|---|---|
| USB pin | DS Table 3-1-1, pin 32 PA11: "USART1_CTS USBDM CAN1_RX TIM1_CH4". It is the USBD pin. USBFS is on PB6/PB7 (DS Table 3-1-1: PB6 "USBFS_DM") | no USB use | - |
| USBD takes the pin | RM 21.2.2: "Once the USBD module is enabled, the GPIO ports for UDP and UPM are automatically connected to the internal USB transceiver, and the port settings for its GPIO peripherals are disconnected." | RM RCC_APB1PCENR bit 23 USBDEN "0: USBD clock disabled", reset 0. No code sets it | RIGHT: off |
| USBD analog part | RM USBD_CNTR bit 1 PDWN "It is used to completely shut down the USB module", reset 1; FRES 1 by default (RM 21.2.2) | not touched | RIGHT: off |
| USB pull-up 1.5 k | RM 33.2.1 EXTEN_CTR bit 1 USBDPU "0: Disable", reset 0. Full speed puts it on UD+ (PA12), low speed on UD- (PA11), RM 33.1 item 4. Register reset value 0x00000A40: bits 0 and 1 are 0 | Clock.cpp only ORs in HSIPRE (bit 4) | RIGHT: off |
| USB pull-down | only described for USBFS/OTG (RM: RB_UD_PD_DIS, reset 1 = disabled), not for USBD | - | none by default |
| Pull-up / pull-down | DS Table 4-19: RPU 30/40/50 k, RPD 30/40/50 k, one row for all pins. No separate PA11 value | - | no difference documented |
| FT | DS Table 3-1-1: PA11, PB3, PB4, PB8 "FT". **PB1 is the odd one: not FT** ("-") | - | no difference to PB4, PB8 |
| Leakage | DS Table 4-19: "FT I/O port 3 uA" max, standard 1 uA max | - | same as PB4 |
| Speed | DS Table 4-21 note 3: "The USB interface I/O complies only with the parameter MODEx[1:0]=10b or 01b" | input mode, not used as output | no effect |
| ESD | DS Table 4-1: "USB pins (PA11, PA12) 3K V", others 4K V | the soft keys are touched | weaker pin: damage possible, not visible in the set-up |
| CAN1_RX | RM Table 10-35: CAN1_RM = 00 puts CAN1_RX on PA11, an input. RM APB1PCENR bit 25 reset 0 | CAN clock off | RIGHT |
| TIM1_CH4 | RM Table 10-15. RM 10.2.6: in input mode "the output driver is disconnected ... the alternate function and analog input are not connected" | CCER = 0x0401 (CC1E, CC3NE), PA11 is an input | RIGHT: cannot reach the pin |
| USART1_CTS | input, flow control bit off (Link.cpp CTLR3 = DMAT, DMAR) | - | RIGHT |
| Port clock | RM RCC_APB2PCENR bit 2 IOPAEN | on, with port B, in main() | RIGHT |
| Lock | RM 10.3.1.7 LCKR | no code writes it | RIGHT |

### A2. How ROW1 is driven

| Point | Document | Verdict |
|---|---|---|
| OC3 forced low, CC3 still asks for DMA | RM 14.3.3: "if OCxM is set to 100b or 101b by force, the comparison process ... will be still in progress, the corresponding flag bit will be still set, and interrupts and DMA request will still be generated" | RIGHT |
| CC3E off, CC3NE on | RM 14.4.9: output enables only. The DMA request is CC3DE (RM 14.4.4 bit 11) | RIGHT |
| CH3CVR = 1 taken at once | OC3PE = 0 is written before CH3CVR. RM 14.4.7: "0: ... the newly written value will take effect immediately" | RIGHT |
| Request goes to ch6 | RM Table 11-5 (CH32V20x_D6): TIM1_CH3 = channel 6 | RIGHT |
| Lost against ch2 | own channel, own request. RM 11.2.1: equal priority, "The lower number of channel shall have the higher priority": ch2, then ch6. Only a delay | RIGHT |
| In time | write asked at count 1, read at count 2184 three steps later: 71.8 us of room [calc] | RIGHT |
| Slip against ch2/ch3 | one step early would drop ROW1 before the read of look 1 and still show it in "all rows": the same sign as the 29 scans. But a slip stays for every scan, and a registered SOFT press shows contact in 90 to 100 % of them. slipped() also tests ch6 | ruled out, check: `keys`, "scans out of step" must stay still |

### A3. Is the first look worse by its position?

- Electrically no. ROW1 is already up when look 1 starts; the other rows get 25 us, with the column held at 0, to rise. ROW1 has the easier case.
- In the counting yes, a little. A contact that starts after look 1 is read and before "all rows" is read gives a scan with "all rows" only. The chance for each contact start is 5/6 on ROW1, 4/6 ROW2, 3/6 ROW3, 2/6 ROW4, 1/6 ROW5 [calc].
- So 29 such scans fit about 35 contact starts on the SOFT row. The 14 OUTPUT presses alone give about 5. **They are not proof of a PA11 fault.** They do say the contact makes and breaks often.
- Such a scan takes 1 off the press count (`key_logic.h`: +4 with contact, -1 without), though contact was seen. Small loss, on ROW1 most of all.

### A4. What the numbers say

- A 0 ohm contact registers in at most 3.4 us (50 pF a net) or 6.8 us (100 pF a net) [calc, item 2]. It cannot be missed at 15, 44 or 72 us.
- Longer charging caught more light presses (5, then 23). That only happens with a contact of about 0.2 to 1 MOhm, or one that comes and goes.
- PA11 and its pull-up are the same for a light and a hard press. A weak PA11 pull-up would also miss hard presses.
- The encoder push is a mechanical switch: clean there says nothing about pads. OUTPUT and ENTER are ring pads, SOFT keys are SPLIT pads (B-netlist 2.1). **SIDE1, SIDE2 (ROW2, PB1) and SIDE3 (ROW3, PB3) are also split pads, on port B.** They separate pad from pin.
- Netlist 11-26b read again: KEY_ROW1 = SW3.2 to SW7.2 and U9.32, nothing else. No part on any key net.

### A5. Tests

1. **No new firmware, 1 minute.** Light presses on SIDE1, SIDE2, SIDE3. They miss too: the pads. Clean: PA11 or the SOFT keys themselves.
2. **No new firmware.** `keys 200000`, press SOFT1 hard, then key 1 hard (same column, ROW4), read `keys`. The column has 14.3 us [calc]. Both near 100 %: PA11 pulls up as well as PB4. SOFT1 low, key 1 full: PA11 or its net. Then `keys 40000`.
3. **Pull-up and pull-down of PA11 against PB4, no key pressed.** Interrupts of ch3 to a test handler, TIM1 stopped, scan DMA off and drained as in scanMode():
   ```
   TIM1->CHCTLR1 = 0x0040; TIM1->CHCTLR2 = 0x0040;      LED pins stay low
   TIM1->ATRLR = 4999; CH1CVR = 1; CH3CVR = 1; CH2CVR = 1 + d; CNT = 0;     50 us a step
   tabB[2] = {0x011A7C00, 0x010A7C10};   PB4 down, PB4 up; other rows down, columns let go
   tabA[2] = {0x08000000, 0x00000800};   PA11 down, PA11 up
   ch2: PADDR = &GPIOB->BSHR, MADDR = tabB, CNTR = 2,  CFGR = 0x2AB1
   ch6: PADDR = &GPIOA->BSHR, MADDR = tabA, CNTR = 2,  CFGR = 0x2AB1
   ch3: PADDR = &GPIOA->INDR (PA11) or &GPIOB->INDR (PB4), MADDR = buf, CNTR = 64, CFGR = 0x2583
   TIM1->INTFR = 0; TIM1->DMAINTENR = 0x0E00; TIM1->CTLR1 = 1;
   ```
   - Transfer complete after 3.2 ms: even words are d counts (10 ns) after the pull-down, odd words d counts after the pull-up. The handler sets the next d: 10 to 1000 in tens, 0.65 s for both ports. No waiting. Then scanMode().
   - t_rise = first d with bit 11 (PA11) or bit 4 (PB4) = 1. t_fall = first d with it 0.
   - Expected t_rise = 0.68 x R x C: 1.0 to 1.7 us at 50 pF, 2.0 to 3.4 us at 100 pF [calc].
   - The net capacitance is not known, so compare **t_rise / t_fall**: it does not depend on it. The same ratio on both pins (within the 30 to 50 k spread) clears PA11's pull-up. No rise in 10 us: PA11 is bad.
4. **PA11 driven hard, SOFT keys pressed lightly.** `pinMode(PIN_KEY_ROW1, OUTPUT)` (push-pull, 2 MHz) and s_row1Tab: 0x08000000 in step 0 of every look, 0x00000800 in steps 1 to 3 of look 1 and of "all rows", else 0x08000000. ch2 lets the column go before ch6 raises PA11, so no hard high meets a hard low except for the edges. The pull-up of PA11 is out of the path. **SOFT still misses: PA11 is cleared, it is the contact.** `Pins::verify` will report ROW1's mode during this test.

## 1. GPIO: RIGHT, one RISKY

| Point | Document | Verdict |
|---|---|---|
| BSHR switches pull-up / pull-down | RM 10.3.1.5: BSy "will set the corresponding OUTDR bits", BRy "will clear" them. RM 10.3.1.4 OUTDR: "For input modes with pull-up and pull-down. 0: pull-down input. 1: pull-up input." | RIGHT |
| INDR in open-drain output mode | RM 10.2.7: "the TTL Schmitt trigger is activated, and the level appearing on the IO pin will be sampled to the input data register every PB2 clock" | RIGHT |
| A released column has no pull of its own | RM 10.2.7: "The pull-up and pull-down resistors of the input drive are disabled" | RIGHT, needed for this method |
| CNF/MODE nibbles | RM 10.3.1.1: 0x8 input with pull, 0x6 open-drain, 0x2 push-pull, 0xB alternate push-pull; MODE 10 = "maximum speed: 2MHz" | RIGHT |
| Set and reset of one bit in one word | RM 10.3.1.5: "If the BR and BS bits are set at the same time, the BS bit takes effect." The table never does it | RIGHT |
| 32-bit write to BSHR | RM 10.3.1: "must be operated in words". The bit text says "can only be accessed in form of 16 bits". The manual contradicts itself; the word form is the one that works for both halves | RIGHT |
| 16-bit read of INDR | RM 10.3.1.3: "can only be read in 16-bit form" | RIGHT |
| PB3, PB4 | DS Table 3-1-1: main function after reset PB3, PB4. SWD only PA13, PA14. USART4 CTS/RTS sit there in the default map, moved by AFIO_PCFR2 bit 16 = 1 (RM 10.3.2.7) | RIGHT |
| PB10, PB11 (TIM2 remap, I2C2, USART3), PB8 (TIM4_CH3, I2C1, CAN) | RM Tables 10-16, 10-34, 10-35. The firmware never writes AFIO_PCFR1 (reset 0). Pins are in GPIO modes, not alternate | RIGHT |
| PB12 BKIN, PB13 CH1N, PB14 CH2N | BDTR = MOE only, so BKE = 0 (RM 14.4.18 "Disable break input"); CC1NE, CC2NE off | RIGHT |
| Two keys of one column | selected pull-up against another row's pull-down: 1.22 to 2.03 V, 1.63 V typical [calc from DS RPU, RPD]. VIH is 1.61 V: reads either way | RISKY: both high counts as "stray", none high as "hidden", both keep their state. If only one reads high, the other held key is taken as released after 80 ms |

## 2. The numbers

DS Table 4-19: RPU and RPD 30 / 40 / 50 k. Pin capacitance 5 pF (typ). Leakage max 3 uA (FT), 1 uA (standard). Hysteresis 90 mV (FT), 150 mV (standard).
FT: VIH = 0.42 x (V - 1.8) + 1, VIL = 0.32 x (V - 1.8) + 0.55. Standard: VIH = 0.41 x (V - 1.8) + 1.3, VIL = 0.28 x (V - 1.8) + 0.6.
At 3.25 V: FT VIH 1.61 V, VIL 1.01 V. Standard VIH 1.89 V, VIL 1.01 V. All columns are FT.

Trace capacitance is not in the documents: 50 and 100 pF a net are assumed.

**0 ohm contact, time to VIH** (row and column net together, 50 k): 3.4 us at 50 pF a net, 6.8 us at 100 pF.
**So 15 us was long enough for a perfect contact.** It would need more than 220 pF a net to miss one.
Leakage cannot stop it: 3 uA on both pins leaves 2.95 V, over VIH.

**Highest contact resistance that registers** (50 k pull-up included):

| Read after | 50 pF, no leakage | 100 pF, no leakage | 50 pF, 1 uA | 50 pF, 3 uA (DS max) |
|---|---|---|---|---|
| 15 us | 0.39 M | 0.17 M | 0.31 M | 0.21 M |
| 44 us | 1.24 M | 0.59 M | 0.75 M | 0.37 M |
| 72 us | 2.05 M | 1.00 M | 1.00 M | 0.42 M |
| 144 us | 4.16 M | 2.05 M | 1.32 M | 0.45 M |

- The comment "about 1.5 MOhm still counts" holds only with low leakage. RISKY: with the DS maximum it is about 0.4 MOhm.
- The other way round: with no key, leakage lifts an open column over VIL in 72 us from 0.7 uA (50 pF) or 1.4 uA (100 pF). The DS allows 3 uA. RISKY by the document; no false keys at rest says the real leakage is far lower. Test: `keys 10000`, no key for a minute (287 us): "finger charge" must not climb.
- The old scheme (row low, column pull-up) needed a contact under 13.6 k (30 k pull-up), 18 k typical, however long it waited. A light press that failed there was not near 0 ohm, or not there when it was read.

## 3. TIM1: RIGHT

| Point | Document | Verdict |
|---|---|---|
| 40 kHz | PSC 0, ATRLR 2499, PCLK2 100 MHz. RM 14.4.11: input / (PSC+1) | RIGHT |
| New ATRLR and CHxCVR at once, no UG needed | ARPE = 0; OCxPE = 0, RM 14.4.7: "the newly written value will take effect immediately" | RIGHT |
| OC1, OC3 forced low (100), OC2 frozen (000) | RM 14.3.3 (quote in A2). Frozen: "has no effect on OC2REF" (14.4.7); the match still sets the flag and asks DMA (14.3.2) | RIGHT |
| CHxCVR = 1 | CNT starts at 0, match one count later. Flag "set by hardware when the counter value matches" (14.4.5) | RIGHT |
| CC1 and CC3 at one count | two flags, two DMA channels | RIGHT, none lost |
| CCDS = 0 | RM 14.4.2: "When CHxCVR occurs, a DMA request of CHxCVR is generated" | RIGHT |
| RPTCR 0, URS 0, UDIS 0 | no update request used | RIGHT |
| CH3N follows OC3REF with only CC3NE on | RM 14.3.6 only describes both outputs on | Not found in the RM. The working POWER LED says it does |

## 4. DMA1: RIGHT, two RISKY

| Point | Document | Verdict |
|---|---|---|
| ch2 = TIM1_CH1, ch3 = TIM1_CH2, ch6 = TIM1_CH3 | RM Table 11-5, for CH32V20x_D6 | RIGHT |
| CFGR bits | RM 11.3.3: HTIE 2, DIR 4, CIRC 5, MINC 7, PSIZE 8-9, MSIZE 10-11, PL 12-13 | RIGHT |
| Registers written with the channel off | RM 11.2.1 note: only "when the DMA channel is switched off" | RIGHT |
| Clearing | RM 11.3.2: CGIFx clears "TEIFx/HTIFx/TCIFx/GIFx" | RIGHT |
| Half flag | RM 11.2.1: "reduced to less than half". Taken literally that is one step later. Not a danger: that step goes to the other half | RIGHT |
| Other channels | link ch4/ch5 and console ch8 medium, console ch1 and buzzer ch7 low; key channels high | RIGHT |
| Order | flags cleared, channels on, INTFR = 0, DMAINTENR, CEN last | RIGHT |
| **Draining the old request** | only two register reads between switching the request on and stopping the channel. Transfer time: not found. A late transfer would start the rows one step early | RISKY, caught by slipped() |
| **slipped() itself** | see 5 | RISKY |

## 5. Does the read land in the right step: RIGHT, slipped() RISKY

- Rows are written at count 1 of step i, columns read at count 2184 of the same step, into word i. look k uses word 4k+3. Columns let go at step 4k+1: 71.8 us. RIGHT.
- First scan after an LED frame: both tables restart at entry 0, which sets every row and column. RIGHT.
- A half is overwritten from 25 us after its interrupt, one word a step; its last word after 600 us. The handler has time unless it is held off that long.
- **slipped() can call a good scan bad.** It means to judge only in the step that raised the interrupt, but its test (CNT past CH2CVR) is also true in the last eighth of any later step. By then the rows have moved on: false alarm, scan thrown away, scan restarted. Needs a handler that is 25 us or more late, then 1 chance in 8.
  Fix: also require `Dma::ch(kColCh)->CNTR % kSteps == 0u` before judging.

## 6. LED frame hand-over: RIGHT

- Start: CH1CVR = 0 is written while OC1PE = 0, so it counts at once; then PWM mode 1, where the output is high only "once the core counter is less than the value" (RM 14.4.7). Never with 0: no pulse. UG then loads the preload.
- End: the transfer that completes ch2 writes the second 0 while the first 0 is already in use, so no pulse is cut. Then forced low.
- Between frames PA8 is alternate push-pull, OC1REF "low by force" (14.3.3), MOE and CC1E on: driven low. 4.7 k to GND and a buffer behind it (B-netlist 3). Nothing in the scan writes PA8: ch6 writes bit 11 only.
- A clock failure event can also reach the break input (RM 14.3.7). BKE is 0. Then PA8 would only go low or open, and 4.7 k holds it low.
- Dark lights 3 to 13 with 0 to 2 still lit: data from PA8 passes light 0 first, so a pulse on PA8 would show from light 0. The cause is inside the chain: supply or data line at those lights, or static from the keys. **The SK6812 datasheet is not among the documents: not proven.**
- The scan resends the colours every 500 ms now. That hides the fault, it is not a fix. The cause is open.

## 7. ADC: trigger RIGHT, calibration order WRONG

- JEXTSEL 111 = "JSWSTART software trigger", JEXTTRIG = 1 (RM 12.3.3, Table 12-2). RIGHT.
- Clock 12.5 MHz, RM: "maximum input clock of 14MHz". Four conversions take 80 us [calc, RM TCONV = sampling + 11], one start a ms. RIGHT.
- **WRONG: TSVREFE is set before the calibration.** RM 12.3.2, BUFEN note 1: "When TKENABLE bit or TSVREFE position 1, buffer is on by default and cannot be turned off (So in these two cases, ADC calibration needs to be before TKENABLE bit or TSVREFE position 1 and buffer needs to be turned off)."
  Fix in Sense.cpp: begin() `ADC1->CTLR2 = 0u;`, and in Cal::Run once CAL reads 0: `CTLR2 = CTLR2 | ADC_TSVREFE | ADC_JEXTSEL | ADC_JEXTTRIG`. Touches the voltage and temperature readings, not the keys. VREFINT start-up time: not found (DS Table 4-5 gives only the sampling time, 17.1 us; the code samples 19.2 us).

## 8. Interrupts: RISKY

- No priority is set anywhere: all 0. QK 3.3: a handler is only interrupted by a higher preemption priority. So ch3 waits for any handler that is running, and for every masked section.
- Longest candidate: the buzzer refill (ch7). Its length is measured by the firmware (`s_fillUsMax`), not known here. Over 25 us it can trigger the false slip of 5, over 600 us it costs scans.
- V4B has 2 nesting levels (QK Table 1-1), "bit7 is the preempted bit" (QK, PFIC_IPRIOR). The startup sets 0x804 = 3: nesting on.
- Fix: keep DMA1 ch2 and ch3 at 0x00, set every other used interrupt to 0x80. ch2 and ch3 must stay on one level: they share TIM1. First check what they share with the others (millis, KeyLeds).
- Standby (WFI): RM 2.3.2 "all peripheral clocks are normal", SRAMEN reset 1. RM debug chapter: "In sleep mode ... HCLK is off". The manual contradicts itself on whether DMA runs. If it stands still, rows and columns can get out of step; slipped() repairs it. Standby only.

## 9. Recommended set-up

**The present set-up is right. No register setting makes a missing contact visible.** The touch-key unit cannot help: DS 2.5.13, its channels are the ADC inputs. Of the ten key nets only ROW2 (PB1, ADC_IN9) is one.

In this order:

1. Tests A5.1 and A5.2: pad or PA11.
2. `keys 20000` (ATRLR 4999, CH2CVR 4368, CH1CVR = CH3CVR = 1): read after 143.7 us. Contact limit 2.05 to 4.16 MOhm at 50 pF without leakage, 1.00 to 1.32 at 1 uA, nothing gained at 3 uA. A scan takes 1.2 ms, a press still 2.4 ms. Keep it only if more light SOFT presses register and "finger charge" stays still with no key pressed.
3. A scan with a column high only in "all rows": leave the press count of that column's keys as it is, not -1. The key is touched, only its row is not known.
4. The slipped() fix (5), then the interrupt levels (8).
5. Words 4k+1 and 4k+2 are already in the buffer: the same column after 21.8 and 46.8 us. Count them per press. High in all three: a good contact that comes and goes. High only in the last: a contact of about 1 MOhm. That tells which it is on the SOFT keys.

STATUS: DONE
