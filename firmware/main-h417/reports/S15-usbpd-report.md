# S15 / F18: USB-C PD sink, 21 V 3 A only (`board/UsbPd`)

Branch `s15-work`, built 12-14. Not flashed, not run on hardware. `[V]` verified, `[I]` inferred, `[HW]` needs the board.

## 1. What it does

- **Attach.** The USBPD comparators on `USB_CC1` (PB3) and `USB_CC2` (PB4) are read once per ms in `task()`. One line
  above 0.22 V for 150 ms (tCCDebounce) = attached on that line; `CC_SEL` picks it. Internal Rd off: the board has
  5.1 k to ground on both lines (netlist), a second Rd would halve it.
- **Receive.** BMC by the PHY, DMA into a 512 B DTCM buffer. The USBPD interrupt (`RX_ACT`) copies the message to a
  4-slot queue, drops retries by MessageID, and arms TIM6. TIM6 fires 30 us later (tInterFrameGap >= 25 us) and
  sends GoodCRC (tTransmit <= 195 us). No waits.
- **Policy** in `task()`:
  - Source_Capabilities: a fixed 21 V PDO with >= 3 A first, else an SPR PPS APDO covering 21 V at >= 3 A
    (request 21.00 V, 3.00 A).
  - Anything else is **refused**: Request for PDO 1 (vSafe5V) with Capability Mismatch, 500 mA. Never another
    voltage. A sink must answer the caps, or the source hard-resets and cuts VBUS.
  - Accept, then PS_RDY: contract. `contractOk()` is true only for 21 V 3 A.
  - Wait: request again after 100 ms. Reject: no contract. Soft_Reset in: Accept, wait for caps.
  - Get_Sink_Cap: 5 V (Higher Capability) and 21 V 3 A. Other messages: Not_Supported (PD3) or Reject (PD2).
  - PPS: the same request every 8 s (tPPSTimeout 10 s). PD3: only on Rp 3.0 A (SinkTxOk), held at most 1.5 s.
  - Our messages: GoodCRC wait 1.1 ms (tReceive), 2 retries, then a reset.
  - Hard Reset in (`RX_RESET`): contract gone, IDs reset, wait 3 s for caps.
  - No caps in 620 ms, no Accept in 30 ms, no PS_RDY in 550 ms: Hard Reset when the 24 V input is present,
    **Soft_Reset on USB power alone** (a Hard Reset cuts VBUS, the only supply then). 2 tries, then `failed`.
  - Detach: CC low on the live line for 20 ms with a quiet bus.
- **Gate.** `UsbPd::sourceGate()` in `SourceEnable`'s EN_COS checks, one line:

  | Supply | EN_COS |
  |---|---|
  | `PSU_OK` high (24 V input, from about 15 V) | allowed, PD does not matter |
  | 21 V 3 A contract | allowed |
  | no USB-C attached and `PD_OK` low | allowed (input below the PSU_OK threshold) |
  | anything else | refused: "USB-C: no 21 V 3 A contract" |

  `task()` also watches it: if the gate closes while EN_COS is on, `SourceEnable::safe()` (EN_COS, then EN_LMR off)
  and fault 47.
- **Console** `pd`: state, CC line, Rp, PD revision, 24 V in, VBUS, the PDO list, the pick or why refused, contract
  V/I, output allowed or blocked, counters.

```
  PD ready, CC1, Rp 3.0 A, PD3, 24 V in no, VBUS yes
  1 fixed 5.00 V 3.00 A
  2 fixed 9.00 V 3.00 A
  3 fixed 20.00 V 3.25 A
  4 PPS 3.30-21.00 V 3.00 A
  pick 4 PPS
  contract 21.00 V 3.00 A OK, output allowed
  rx 3 tx 6 dup 0 drop 0 err 0
```
(layout only, not a capture)

- **Faults.** 46 `pd_refused` (Warn), 47 `pd_lost` (Error). Arg = reason: 1 no 21 V offer, 2 21 V under 3 A,
  3 no PD source, 4 rejected, 5 no answer, 6 send failed, 7 hard reset, 8 detached.

## 2. Files

| File | Change |
|---|---|
| `src/board/UsbPd.h`, `.cpp` | new |
| `include/board_config.h` | block `S15-PD`, `CFG_PD_*` |
| `include/board_faults.h`, `src/v5f/board_faults.cpp` | 46, 47. Rows 42-45 are placeholders for the merge |
| `src/board/SourceEnable.cpp` | one gate line + include |
| `src/v5f/App.cpp` | begin, task, `pd` in run and halt |
| `DATA/MEMORY_MAP.md` | S15 section |

Not a ladder rung: rung numbers are fault codes 0-31 and other agents append rungs now. `UsbPd::begin()` runs in
`App::begin()` after the ladder.

## 3. Register sources

| What | Source |
|---|---|
| USBPD registers, bits | RM V1.7 24.2.1-24.2.17; names from WCH `ch32h417_usbpd.h` |
| Base 0x40024400 | WCH `ch32h417.h` `USBPD_BASE` and the RM memory map row (SDMMC 0x40024000, USBPD +0x400). RM Table 24-1 says 0x40027000: taken as a typo [I] |
| `BMC_CLK_CNT` TX = HCLK/300k/2 - 1 = 166, RX = HCLK/300k x 3/4 - 1 = 249 | RM 24.2.3 (formula), WCH header (the -1, from its 120 MHz values 199/299) [I] |
| `PD_DMA_EN`, `PD_ALL_CLR`, `CC_SEL`, `PD_FILT_EN`, `IE_*` | RM 24.2.2 |
| `PD_TX_EN`, `BMC_START` | RM 24.2.6 |
| `TX_SEL` SOP / Hard Reset K-codes | RM 24.2.7, header `UPD_SOP0`, `UPD_HARD_RESET` |
| `IF_*` write 1 to clear, `BMC_AUX` SOP0 / reset | RM 24.2.12 |
| `BMC_BYTE_CNT` counts header + data + CRC | [I] from WCH's sink (`>= 6` for GoodCRC) |
| `CCx_CE` thresholds 0.22/0.66/1.23 V, `CCx_LVE`, `CCx_PD` (reset 1) | RM 24.2.15, 24.2.16 |
| DMA address 21 bits, 4-byte aligned | RM 24.2.17 |
| `PD_RST_EN` left 0 (1 would reset the chip on a Hard Reset) | RM 3.2 "USBPD Reset" |
| CC pins push-pull alternate | RM Table 9-10 |
| PB3 / PB4 AF4 | DS Table 2-2-17 |
| `USBPD_CC_HVT` | RM 9.3.2.1 AFIO_PCFR1 bit 20 |
| `USBPDEN` RCC_HBPCENR bit 19 | RM RCC, header `RCC_HBPeriph_USBPD` |
| TIM6 on HCLK | RM 3.3.1 Figure 3-2 (basic timers on HCLK, as TIM7 on V3F) |
| USBPD IRQ 54, TIM6 IRQ 100 | header `USBPD_IRQn`, `TIM6_IRQn` |

## 4. Constants (`CFG_PD_*`)

| Constant | Value | Source |
|---|---|---|
| `CFG_PD_MV`, `CFG_PD_MA` | 21000, 3000 | owner lock 2026-11-14 [V] |
| `CFG_PD_5V_MA` | 500 | refusal request, MCU only [I] |
| `CFG_PD_BIT_HZ` | 300 k | PD fBitRate 270-330 k [V spec] |
| `CFG_PD_IFG_US` | 30 | tInterFrameGap >= 25 us, WCH uses 30 [I] |
| `CFG_PD_GC_WAIT_US` | 1100 | tReceive 0.9-1.1 ms |
| `CFG_PD_RETRIES` | 2 | nRetryCount PD3 (PD2 is 3) |
| `CFG_PD_TX_MAX_US` | 5000 | no TX_END by then: PHY reset [I] |
| `CFG_PD_ATTACH_MS` / `DETACH_MS` | 150 / 20 | tCCDebounce, tPDDebounce |
| `CFG_PD_WAIT_CAPS_MS` | 620 | tTypeCSinkWaitCap |
| `CFG_PD_SENDER_RESP_MS` | 30 | tSenderResponse |
| `CFG_PD_PS_TRANS_MS` | 550 | tPSTransition (SPR) |
| `CFG_PD_SINK_REQ_MS` | 100 | tSinkRequest |
| `CFG_PD_HR_RECOVER_MS` | 3000 | Hard Reset: VBUS off, on, caps [I] |
| `CFG_PD_RESETS` | 2 | nHardResetCount |
| `CFG_PD_PPS_REFRESH_MS` | 8000 | tPPSTimeout 10 s |

Spec values are from the USB PD R3.1 timing tables as remembered, not checked against a copy here [I].

## 5. Does the board boot from 5 V USB? [HW]

Path from the netlist (2026-12-13): `VBUS_PD` -> F2 -> `IN_FUSED_PD` -> back-to-back Q6 / Q7 -> `PWR_S` -> `VIN_REG`
-> U5 (+5.3V buck) -> U9 (+3.3V LDO) -> MCU. Q6 / Q7 conduct when Q8 pulls `GATE_PD`, driven by `PD_DET`
(D8 + R18 4.7 k, R19 10 k, R23 1 M from `IN_FUSED_PD`).

- **D8 has no value in the netlist.** If it is a zener above about 3 V, `PD_DET` stays low at 5 V, Q6 / Q7 stay
  off and the board does not boot from USB alone. Then PD can only be negotiated with the 24 V input present.
- At 5 V in, U5 (5.3 V buck) runs in dropout, about 4.9 V; U9 still makes 3.3 V [I].
- The owner's note (2026-11-15) says the board boots on vSafe5V to negotiate. The netlist does not prove it.

Check at S15.3b. If it does not boot, say so to the owner: firmware cannot fix it.

## 6. Bench procedure (S15.3, S15.4)

Owner tells which charger first (TEST-PLAN C17: 21 V is usually only in a PPS range). Output off throughout
(`vout 0`, `k1 0`); no load on the posts. USB-C power meter between charger and board. Console on H1.

| Step | Do | Expect |
|---|---|---|
| 15.3a | 24 V on the terminal, boot. `pd` | `detached`, VBUS no, output allowed |
| 15.3b | 24 V off. Plug the PD charger through the meter | board boots on 5 V within 15 s (serial). If not: section 5, stop |
| 15.3c | `pd` | attached CC1 or CC2, Rp shown, PDO list matches the charger's label |
| 15.4a | `pd` with a charger offering 21 V 3 A (fixed or PPS) | `pick n`, `contract 21.00 V 3.00 A OK`; meter 21.0 V |
| 15.4b | `en lmr 1`, `iset raw` as usual, `en cos 1` | accepted (USB only, contract) |
| 15.4c | PPS charger: `pd` twice 10 s apart | tx count up by 2 per 8 s, meter stays 21.0 V for 1 min |
| 15.4d | flip the plug | same contract on the other CC line |
| 15.4e | **Refusal**: 20 V-only charger (no 21 V fixed, no PPS to 21 V) | `refused: no 21 V offer`, meter stays 5 V, `faults` shows `pd_refused`. `en lmr 1`, `iset`, `en cos 1`: "refused: USB-C: no 21 V 3 A contract" |
| 15.4f | 21 V charger rated under 3 A, if one exists | `refused: 21 V under 3 A` |
| 15.4g | 24 V on, USB-C in as well | output allowed either way; `pd` shows 24 V in yes |
| 15.4h | unplug USB-C with 24 V on | `PD: detached` within 20 ms |

After each step: `vout 0`, `k1 0`, `en lmr 0`.

## 7. Not verified

- Nothing ran on hardware. Every register path is [I] until 15.3c shows rx counts and a PDO list.
- USBPD DMA into DTCM [I]: if `pd` shows `rx 0` while attached and the meter shows caps traffic, move `s_rx` to
  shared SRAM (needs a V5F linker region).
- `BMC_CLK_CNT` values, CC pins in AF push-pull (RM) vs floating input (WCH's X035 code), `CC_LVE` for the 1.1 V
  swing, `USBPD_CC_HVT`.
- Comparator settle when the threshold moves (read 1 ms later) [I].
- Base address 0x40024400 vs RM Table 24-1's 0x40027000.
- `PSU_OK` / `PD_OK` read as digital inputs. If RailMon (F17) puts PE1 or PF14 in analog mode they read 0: then
  24 V-powered boards with USB-C attached but no contract are blocked. Merge check: gate on RailMon's readings.
- Fault 47 (contract lost with the output on) cannot be provoked safely on the bench: on USB alone, losing the
  contract means losing power.
- Spec timing values from memory of USB PD R3.1 [I].

## 8. Memory (V5F, this branch vs its base 6c19183)

| Region | Before | After | Added |
|---|---|---|---|
| ITCM | 67 664 B | 72 844 B | **+5 180 B** |
| DTCM | 107 348 B | 108 152 B | **+804 B** |
| V5F flash image | 68 344 B | 73 532 B | +5 188 B |

The V5F script has no flash text section, so cold code (policy, parsing, `pd`, init) is marked `PD_COLD` and stays
in ITCM (MEMORY_MAP rule 2: I-cache off). Hot: the two ISRs, `rxMode`, `phySend`, `onRx`, about 0.9 KB.

## 9. Merge notes

- TIM6 is new here (GoodCRC gap). No other module uses it on this base.
- Console tables: `pd` is the 18th of `CFG_CONSOLE_TABLES_MAX` 20. Other agents add tables too: raise it.
- board_faults.cpp rows 42-45 are placeholders.

STATUS: DONE
