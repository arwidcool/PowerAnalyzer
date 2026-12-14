"""lowmid2.py R_ohm V_lo V_hi us_per_code - S8.3 low/mid trip, firmware `sweep` (one VSET code at a time, up and back).
Keithley on DCV across the posts. Streams posts V, I = V/R and HIGH_CMP level every read; prints each change of level.
Output off at the end."""
import asyncio, re, sys, time, serial
from pathlib import Path
sys.path.insert(0, "tools"); import labctl, websockets
R, VLO, VHI, US = float(sys.argv[1]), float(sys.argv[2]), float(sys.argv[3]), int(sys.argv[4])
ser = serial.Serial("COM17", 115200, timeout=0.02)
def cmd(c, w=0.3):
    ser.reset_input_buffer(); ser.write((c + "\r").encode()); time.sleep(w); return ser.read(16384).decode("ascii", "replace")
def hc():
    m = re.search(r"HIGH_CMP (high|low)", cmd("cmp", 0.15)); return m.group(1) if m else "?"

async def main():
    async with websockets.connect(labctl.URL, max_size=None) as ws:
        lab = labctl.Lab(ws); await lab.call("hello", key=Path(labctl.KEY).read_text().strip(), client="labctl")
        async def g(i, c): return (await lab.call("get", inst=i, cmd=c))["result"]
        await lab.call("set", inst="keithley_2000", cmd="function", value="VOLT:DC", confirmed=True); await asyncio.sleep(1.0)
        cmd("iset ma 20"); cmd("range auto"); cmd("hold off"); cmd(f"vout {VLO}", 0.5); cmd("k1 1", 1.5)
        print(f"start {VLO} V: HIGH_CMP {hc()}  posts {float(await g('keithley_2000', 'fetch')):.4f} V", flush=True)
        n = round((VHI - VLO) / 5.0 * 21171); est = 2 * n * US / 1e6
        print(f"sweep {VLO} -> {VHI} V and back, ~{n} codes each way, ~{est:.0f} s", flush=True)
        cmd("cmp clear", 0.2); print(cmd(f"sweep {VLO} {VHI} {US}", 0.3).strip().splitlines()[1:2], flush=True)
        try:
            t0 = time.time(); prev = None; vmax = 0
            while time.time() - t0 < est + 8:
                st = hc(); vp = float(await g("keithley_2000", "fetch")); vmax = max(vmax, vp)
                d = "up  " if vp >= vmax - 0.01 else "down"
                tag = "  <== CHANGE" if prev and st != prev else ""
                print(f"{time.time()-t0:5.1f} s {d} posts {vp:7.4f} V  I {vp / R * 1e3:6.4f} mA  HIGH_CMP {st:4s} ({'low' if st == 'high' else 'mid'}){tag}", flush=True)
                prev = st
            print("edge log:\n" + cmd("cmp", 0.5), flush=True)
            print("faults:", cmd("faults").strip().splitlines()[1:2], flush=True)
        finally:
            cmd("sweep stop"); cmd("vout 0", 0.5); cmd("k1 0", 0.5); cmd("hold on")
            print("output off, hold on", flush=True)

asyncio.run(main())
