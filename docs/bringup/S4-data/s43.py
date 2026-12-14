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
            m = await rd(); pts.append((v, m)); print(f"{v:5.1f}  VLDO-VPRE {m:9.4f} V", flush=True)
asyncio.run(main())
