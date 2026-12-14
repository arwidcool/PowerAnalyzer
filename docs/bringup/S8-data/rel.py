"""rel.py - S8 hold release test A: 5 V, KP184 CC 30 mA until the High hold engages, then load off (DUT asleep).
Streams range/hold state and VLDO; load always off at the end."""
import asyncio, re, sys, time, serial
from pathlib import Path
sys.path.insert(0, "tools"); import labctl, websockets
ser = serial.Serial("COM17", 115200, timeout=0.02)
def cmd(c, w=0.3):
    ser.reset_input_buffer(); ser.write((c + "\r").encode()); time.sleep(w); return ser.read(16384).decode("ascii", "replace")
def state():
    r = [l.strip() for l in cmd("range", 0.25).splitlines() if "pump" in l]
    h = [l.strip() for l in cmd("hold", 0.25).splitlines() if "mid/high" in l]
    m = re.search(r"IN3 \S+\s+code\s+-?\d+\s+(-?[\d.]+) V", cmd("adc 3", 0.12))
    vl = float(m.group(1)) / 0.153976 if m else float("nan")
    rng = r[0].split("|")[-1].split(",")[0].strip() if r else "?"
    held = "HELD" if r and "held high" in r[0] else "auto"
    return f"VLDO {vl:.3f} V  {held}  {rng}  || {h[0] if h else '?'}"

async def main():
    async with websockets.connect(labctl.URL, max_size=None) as ws:
        lab = labctl.Lab(ws); await lab.call("hello", key=Path(labctl.KEY).read_text().strip(), client="labctl")
        async def g(i, c): return (await lab.call("get", inst=i, cmd=c))["result"]
        async def ks(c, v): await lab.call("set", inst="kunkin_kp184", cmd=c, value=v, confirmed=True)
        if "closed" not in cmd("k1"): print("K1 not closed, stop"); return
        cmd("iset ma 100"); print(f"start: posts {await g('keithley_2000', 'fetch'):.4f} V  {state()}", flush=True)
        await ks("mode", "CC"); await ks("cc_set", 0.030)
        try:
            await ks("load_on", True); t0 = time.time()
            while time.time() - t0 < 8:
                s = state(); print(f"30 mA {time.time()-t0:4.1f} s  {s}", flush=True)
                if "HELD" in s and time.time() - t0 > 2: break
            if "HELD" not in s: print("hold never engaged, stop"); return
            await ks("load_on", False); t1 = time.time(); print("load OFF (sleep)", flush=True)
            while time.time() - t1 < 3:
                print(f"off   {time.time()-t1:4.1f} s  {state()}", flush=True)
            print(f"end: posts {await g('keithley_2000', 'fetch'):.4f} V", flush=True)
            print("\n".join(cmd("hold").strip().splitlines()[1:3]), flush=True)
            print("faults:", cmd("faults").strip().splitlines()[1:2], flush=True)
        finally:
            await ks("load_on", False); await asyncio.sleep(0.3); await ks("mode", "CR")
            print("load off:", await g("kunkin_kp184", "load_state"), cmd("iset ma 20").strip().splitlines()[1:2], flush=True)

asyncio.run(main())
