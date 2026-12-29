"""Makes board/RechargeTab.h from the web app's tables of the charge that flows after LOW to MID (app/crates/pa-dsp/src/swap.rs).
A straight line in LOW's current for every 2 us that lies under every row, the largest sum over the rows: never more than what was measured.
python tools/recharge_table.py"""
import itertools, os, re
H = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
s = open(os.path.join(H, "..", "..", "app", "crates", "pa-dsp", "src", "swap.rs"), encoding="utf-8").read()
def tab(n):
    m = re.search(r"const %s: \[\[f64; \d+\]; \d+\] = \[(.*?)\n\];" % n, s, re.S)
    return [[float(x) for x in re.findall(r"-?\d+\.?\d*", r)] for r in re.findall(r"\[(.*?)\]", m.group(1), re.S)]
def lows(n):
    return [float(x) for x in re.search(r"const %s: \[f64; \d+\] = \[(.*?)\]" % n, s).group(1).replace(" ", "").strip(",").rstrip(".").split(",")]
SMALL = 0.988   # UP_TALL: the size at 3.3 V, the least of all
few, up = tab("UPS_FEW"), tab("UPS")
rows = list(zip([0, 25, 75, 135], few)) + list(zip([200, 250, 310, 400, 520], up))
LOW, MID = 65536 * 4000 / 2.5e6, 65536 * 40 / 2.5e6   # codes a uA x 1e-0: LOW 104.86, MID 1.0486
out, worst = [], 0
for t in range(0, 48, 2):
    pts = [(l * LOW, r[t] * MID * SMALL) for l, r in rows]
    best = None
    for (x0, y0), (x1, y1) in itertools.combinations(pts, 2):
        b = (y1 - y0) / (x1 - x0); a = y0 - b * x0
        if all(a + b * x <= y + 1e-6 for x, y in pts):
            q = sum(y - a - b * x for x, y in pts)
            best = min(best or (1e99,), (q, a, b))
    _, a, b = best
    A, B = int(a // 1), int(b * 4096 // 1)
    worst = max(worst, max(y - A - B * x / 4096 for x, y in pts))
    out.append((A, B))
with open(os.path.join(H, "src", "board", "RechargeTab.h"), "w", encoding="utf-8", newline="\n") as f:
    f.write("/* Made by tools/recharge_table.py from the web app's tables, do not edit. For every 2 us: MID codes at 0 in LOW, and MID codes a LOW code x 4096.\n"
            " * Under the measured charge by %.2f mA at most, never over it. */\n#pragma once\n#include <stdint.h>\n\nnamespace Recharge {\n"
            "inline constexpr int16_t kTab[%d][2] = {\n    %s};\n}\n" % (worst / MID / 1000, len(out), ",\n    ".join(", ".join("{%d, %d}" % p for p in out[k:k+8]) for k in range(0, len(out), 8))))
print("under by at most %.2f mA" % (worst / MID / 1000), out)
