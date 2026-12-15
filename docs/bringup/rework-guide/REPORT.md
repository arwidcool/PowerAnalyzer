# Rework guide report

`rework-guide.html`: the noise and range fix of 2026-12-15 (HW-26, 24, 1, 3, 4; optional 22, 23, 2). Rewritten 12-15 in plain steps with lettered solder points (owner: hard to understand).
Rebuild: `python build.py`. Text in `doc.py`, pictures in `figs.py`, pads from `data/parts.json` (read live from EasyEDA 12-14).

- Nets and pads checked against `SMU/netlists/live/Netlist_MainBoard_V1.0_2026-12-15.tel`: match [V].
- LCSC numbers checked against the main board BOM of 2026-11-26: match [V].
- BAV99 upside down on Q13, wire routes and lengths: layout suggestion [I]. In-circuit meter values: [I].
- Figures from [HW-26-noise-report.md](../HW-26-noise-report.md).
