# Baseline correction for the ripple run: real rms = sqrt(meas^2 - base^2), per voltage and timebase.
# Usage: python -u ripple_sub.py ripple_base.txt ripple_load.txt   (Vpp shown raw; "floor" when under 2x baseline)
import re, sys, math
pat = re.compile(r"^\s*([\d.]+) V\s+([\d.]+) A .*?(\d+) us/div .*?VAVG (-?[\d.]+) V.*?VPP ([\d.]+) mV\s+VRMS (?:[\d.]+|none)(?: mV)?\s+ACRMS ([\d.]+|none)")
def load(fn):
    out = []
    for l in open(fn, encoding="utf-8"):
        m = pat.search(l)
        if m:
            v, a, tb, avg, pp, rms = m.groups()
            # ACRMS from scope_meas.py: sqrt(VRMS^2 - VAVG^2) at full precision, mV
            ac = None if rms == "none" else float(rms)
            out.append((float(v), float(a), tb, float(pp), ac))
    return out
base = {(v, tb): (pp, rms) for v, a, tb, pp, rms in load(sys.argv[1])}
print("V      A    tb_us  Vpp_mV  base_pp  Vrms_mV  base_rms  real_rms_mV", flush=True)
for v, a, tb, pp, rms in load(sys.argv[2]):
    bpp, brms = base.get((v, tb), (None, None))
    real = "n/a"
    if rms is not None and brms is not None:
        real = f"{math.sqrt(rms*rms - brms*brms):.2f}" if rms > brms else "floor"
    flag = "  floor" if bpp and pp < 2 * bpp else ""
    print(f"{v:5.2f}  {a:3.1f}  {tb:>5}  {pp:6.1f}  {bpp if bpp else '-':>7}  {f"{rms:.2f}" if rms is not None else "-":>7}  {f"{brms:.2f}" if brms is not None else "-":>8}  {real:>8}{flag}", flush=True)
