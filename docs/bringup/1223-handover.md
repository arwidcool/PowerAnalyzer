# Hand-over, 12-23 21:55 (H417 session)

On the unit: H417 build 22:24, copy `D:/pio-build/known-good/1223-2224` (21:26: `1223-2126`) (20:09: `1223-2009`), limit scale i1 to i5 -4.8, 4.2, 93.5, 996.1, 2990 mA. Tree = work copy `D:/pio-build/tmp/stage1b`. Nothing committed. Web page of 21:14.
Back to the old sample order: `known-good/1223-1751`, its files in `D:/pio-build/tmp/tree-1751`, and the old calibration (`zl-before-1223-195744.txt`, `zf-before-1223-203035.txt`, gains low +24357, mid -7071, high -7311 ppm, high offset 2120).

## Open, in this order
1. Holds of the main loop: fixed, 6.8 ms at most (26.632). Page: 0 lost in 60 s, 6 outside it; zoom at 1 ms with the output on drew 10 of 406 samples (26.633). Check: `node D:/pio-build/PowerAnalyzer-app/lead/pagecheck.mjs`.
2. Switch-on gap: fixed, 26.621.
3. DAC pauses while the voltage moves: mean 4.3 us, longest 12 us. The DAC write in exactly 2 slots is not coded.
4. Spikes at voltage steps: LOW to MID table is in the page, MID to HIGH and changes under 50 uA are not done.
5. CC at 3 V, 1 A, 0.1 V over the load swings 52 mA (26.624).
6. Gains of LOW, MID, HIGH and the 4.5 mA at 1 A from 5 to 14 V: need the Keithley (26.601, 26.610).
7. Rest current 5 nA and 15 nA with the output on: the load must be unplugged, it leaks 1.7 uA per V (26.611).
8. Range bounce at 36 mA, once in 3 runs (26.616), a rejected try in 26.617.
9. Code memory 91.7 %. Passes over 4 ms (26.590). The web page in the re-check script.

## Checks after any new build
All in one: `python -u tools/recheck/recheck.py` in main-h417, about 6 min. Single ones: `cct6.py` (CC), `rg2.py` (ranges), `iv3.py` (HIGH against raw), `acc2.py` (set voltage), `hold2.py`, `pl.py` (pauses, frames), `rate1.py`, `onoff.py`, `rdr.py`, in `D:/pio-build/tmp`. Let the zero sweep end first (about 65 s).
