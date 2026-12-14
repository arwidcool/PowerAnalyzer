# Rework guide report

Output: `rework-guide.html` (self-contained, 3.8 MB). Sources: `index.src.html`, `doc.py`, `figs.py`, `gfig.py`, `build.py`, `img/`, `data/`.
Rebuild: `python build.py`. Netlist: fresh Allegro export of the live PCB project (`data/nl_fresh.tel`), pads read live from EasyEDA (`data/parts.json`). EasyEDA was read only.

## Result
No mismatch between the reports and the live board. Every net, pin and part below was read as stated. [V] verified on netlist and PCB.

## Evidence per change
1. R128: footprint R0402, 649 R. Pad 1 = GND. Pad 2 = `$3N19780` (also R126.1, R127.2, U34.3). New 634 R C853505 [V value from report; part not on live BOM, LCSC unconfirmed].
2. R127 (845 k): pad 1 = HIGH_CMP (also U19.79, U33.13, U34.1). Pad 2 = `$3N19780`. Stack 20 k C705630 on pad 1, 470 nF C5448876 on pad 2.
3. U30 INA240A1DR SOIC-8: pad 1 = OUT+, 2 GND, 3 INA_REF, 5 INA_200R_OUT, 6 +3.3V, 7 INA_REF, 8 = 2R_OUT. R42 R0402 0 R: pad 1 = OUT+_BUF (also R142.1, R151.2, R159.2, U40.1, U40.4), pad 2 = `$5N24170` (R45.2). Wire about 25 mm. R159.2 is nearer by 2.6 mm than R42.1, report's R42 kept.
4. U29: pad 1 = 2R_OUT, 2 GND, 3 INA_REF, 4 NC, 5 INA_2R_OUT, 6 +3.3V, 7 INA_REF, 8 = 20mR_OUT. 4.02 R C830255 [not on live BOM, unconfirmed].
5. R72 100 R: pad 1 = INA_REF, pad 2 = `$5N24144`. New 1.00 k C106235.
6. C45 470 nF C0402: pad 1 = fold node `$5N24142` (also D15.1, Q12.3, Q13.1, R71.1), pad 2 = GND. New 220 nF C50767368.
7. Q13 MMBT3904 SOT-23-3_L2.9-W1.6-P1.90: pad 1 = `$5N24142`, pad 2 = `$5N24144` (also R72.2), pad 3 = CC_REF (also R65.2, R66.1, R67.2). New 2N7002K C3008053 (W1.3 body on a W1.6 footprint: legs reach, check by eye).
8. 1 M C138033 from pad 1 eastward, gate leg on the free end.
9. QH dead-bug at park zone P2 near (3682,-2548) mil. D12 BAT54C: pad 2 = CV_OUT (with U15.1) at (3173.7,-1994.5). Q12 pad 2 = GND (3840.3,-2489.1), pad 3 = fold node (3802.9,-2391.8), pad 1 = `$5N24131` (also R70.1).
10. QP dead-bug at park zone P1 near (3860,-2610) mil. R70 100 k: pad 1 = `$5N24131`, pad 2 = VLDO. 22 R C2929994 on R70 pad 2.

## Not confirmed
- LCSC C830255 (4.02 R) and C853505 (634 R) are from the reports, not on the live BOM.
- Park zones, dead-bug placement, wire routes and lengths are my layout suggestions [I]. Check the zones are free on the real board.
- Meter values in circuit are resistor-only model estimates [I]. Blank "Read" column is for the owner.
- C45 and Q13 designators and footprints are as read today and may drift.

## Pictures
The EasyEDA canvas capture was unusable (99 px pane). Pictures are 3D top-view re-renders of `board.blend` (2026-11-25 design) with a calibrated top-down mapping (4 mounting holes, residual about 2 mil), crops at full resolution, overlays from live pad data. Overlays sat on the parts of U28-U30, Q12, Q13, R70-R72, C45, D15 in every crop. No part differed from the live board in these areas. Flat EasyEDA PDF crops are insets. The back render was not needed: all parts are on the top layer.

## Review fixes (main session, 12-14)
Applied in `doc.py` and `figs.py`, guide rebuilt: change 1 text (LOW to MID trip, `HIGH_CMP`); change 2 renamed Kick RC with new text; change 4 label and text; change 9 and 10 text corrected (QH holds the G node low while `CV_OUT` is HIGH; QP pulls `VLDO` to GND through 22 R, gate on the fold node); scope ground rule replaced (no scope, or clip on the output negative post, never an 0402 pad); change 8 now an upright 1 M on Q13 pad 1 with the gate leg on its top end, new overlay, D15/C45 look-check; change 7 orientation note (pin 3 down, pin 1 top right); QH/QP orientation matches the generic dead-bug note, no extra note; parts table 4.02 R "1 + 1 spare", wire 30 AWG insulated (Kynar wire-wrap); change 3 check "not under 1 k". Change 8 page re-shot and looked at.

STATUS: DONE
