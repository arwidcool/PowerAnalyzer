# Rework guide report

`rework-guide.html`: the final hardware set of 2026-12-15 (HW-1, 2, 3, 4, 12, 22, 23). Replaces the 10-change guide of 12-14 (in git history).
Rebuild: `python build.py`. Text in `doc.py`, pictures in `figs.py`, pads from `data/parts.json` (read live from EasyEDA 12-14).

- Nets and pads checked against `SMU/netlists/live/Netlist_MainBoard_V1.0_2026-12-15.tel`: match [V].
- LCSC numbers checked against the main board BOM of 2026-11-26: match [V].
- BAV99 upside down on Q13, wire routes and lengths: layout suggestion [I]. In-circuit meter values: [I].
- Figures from [HW-FINAL-report.md](../HW-FINAL-report.md).
