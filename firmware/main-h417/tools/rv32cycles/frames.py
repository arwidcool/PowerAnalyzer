"""Frame times from an rv32cycles bench log (light glue). Two band buffers: band i is drawn while band i-1 goes out
on the bus. Draw time per band = its cycles / f_cpu; bus time = bytes x ns per byte.
python -u tools/rv32cycles/frames.py LOG"""
import sys
NAMES = {9: "anim (full redraw)", 10: "fill (full redraw)", 11: "home (full redraw)", 100: "live V+I (dirty parts)"}
def pipeline(bands, mhz, ns, model):
    de = [0.0] * len(bands); se = [0.0] * len(bands)
    for i, (cyc, nbytes) in enumerate(bands):
        c = cyc[model] / mhz                                   # us
        start = de[i - 1] if i else 0.0
        if i >= 2: start = max(start, se[i - 2])               # buffer of band i-2 must be sent
        de[i] = start + c
        ss = max(de[i], se[i - 1] if i else 0.0)
        se[i] = ss + nbytes * ns / 1000.0
    return se[-1] / 1000.0, sum(b[0][model] for b in bands) / mhz / 1000.0
rows = [l.split() for l in open(sys.argv[1]) if l.startswith("MARK")]
bp = None; prev = None; bands = []
print("band rows | scene                  | draw ms 100 MHz | frame ms 100 MHz, 50 ns | 200 MHz, 50 ns | 200 MHz, 35 ns")
for r in rows:
    mid, val, lo, hi = int(r[1]), int(r[2]), int(r[4]), int(r[5])
    if mid in (3, 4):
        if mid == 3: bp = val
        prev = (lo, hi); bands = []; continue
    if mid == 1:
        bands.append(((lo - prev[0], hi - prev[1]), val)); prev = (lo, hi); continue
    if mid == 2:
        tail = (lo - prev[0], hi - prev[1])
        if bands: bands[-1] = ((bands[-1][0][0] + tail[0], bands[-1][0][1] + tail[1]), bands[-1][1])
        out = []
        for mhz, ns in ((100, 50), (200, 50), (200, 35)):
            f_lo, _ = pipeline(bands, mhz, ns, 0); f_hi, _ = pipeline(bands, mhz, ns, 1)
            out.append("%5.1f - %5.1f" % (f_lo, f_hi))
        d_lo = sum(b[0][0] for b in bands) / 1e5; d_hi = sum(b[0][1] for b in bands) / 1e5
        print("%9d | %-22s | %5.1f - %5.1f   | %s" % (bp // 320, NAMES.get(val, val), d_lo, d_hi, " | ".join(out)), flush=True)
        prev = (lo, hi); bands = []
