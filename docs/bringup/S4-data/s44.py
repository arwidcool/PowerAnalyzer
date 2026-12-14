import asyncio, sys, time, serial
from pathlib import Path
sys.path.insert(0, "tools")
import labctl, websockets
ser = serial.Serial("COM17", 115200, timeout=0.05)
def cmd(c):
    ser.reset_input_buffer(); ser.write((c + "\r").encode()); b, t0 = b"", time.time()
    while time.time() - t0 < 1.0:
        b += ser.read(512)
        if b.rstrip().endswith(b">") and len(b) > len(c) + 2: break
    return b.decode("ascii", "replace")
async def main():
    async with websockets.connect(labctl.URL, max_size=None) as ws:
        lab = labctl.Lab(ws)
        await lab.call("hello", key=Path(labctl.KEY).read_text().strip(), client="labctl")
        async def rd():
            await asyncio.sleep(0.6)
            r = await lab.call("get", inst="keithley_2000", cmd="fetch")
            return r["result"] if r["ok"] else float("nan")
        for c in ("en lmr 1", "iset ma 20", "en cos 1", "pump 1", "range high"): cmd(c)
        pts = []
        for k in range(31):
            v = k * 0.5
            cmd(f"vout {v:.1f}"); await asyncio.sleep(0.8)
            m = await rd(); pts.append((v, m)); print(f"{v:5.1f} {m:10.5f}", flush=True)
        n = len(pts) - 2; fit = pts[2:]   # fit 1.0-15 V; 0 and 0.5 V listed but outside the fit
        sx = sum(v for v, _ in fit); sy = sum(m for _, m in fit); sxx = sum(v*v for v, _ in fit); sxy = sum(v*m for v, m in fit)
        a = (n*sxy - sx*sy) / (n*sxx - sx*sx); b = (sy - a*sx) / n
        res = [m - (a*v + b) for v, m in fit]
        print(f"fit 1-15 V: gain {a:.6f}  offset {b*1000:.2f} mV  max residual {max(abs(r) for r in res)*1000:.2f} mV")
        cmd("vset raw 65535"); await asyncio.sleep(1.5); print(f"4.5 code 65535: {await rd():.4f} V", flush=True)
        cmd("vout 0"); await asyncio.sleep(3.0); print(f"4.6 vout 0: {await rd()*1000:.2f} mV", flush=True)
asyncio.run(main())
