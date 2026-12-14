"""park.py vout mA secs - S8.2 check: time each call type, then park the KP184 (CC) at mA for secs and count
MID_CMP / HIGH_CMP edges. Streams every line. Load always off at the end."""
import asyncio, re, sys, time, serial
from pathlib import Path
sys.path.insert(0, "tools"); import labctl, websockets
vout, ma, secs = float(sys.argv[1]), float(sys.argv[2]), float(sys.argv[3])
ser = serial.Serial("COM17", 115200, timeout=0.02)
def cmd(c, w=0.35):
    ser.reset_input_buffer(); ser.write((c + "\r").encode()); time.sleep(w); return ser.read(16384).decode("ascii", "replace")
def T(): return time.perf_counter()

async def main():
    async with websockets.connect(labctl.URL, max_size=None) as ws:
        lab = labctl.Lab(ws); await lab.call("hello", key=Path(labctl.KEY).read_text().strip(), client="labctl")
        async def g(c): return (await lab.call("get", inst="kunkin_kp184", cmd=c))["result"]
        async def ks(c, v): await lab.call("set", inst="kunkin_kp184", cmd=c, value=v, confirmed=True)
        k1 = cmd("k1"); print([l.strip() for l in k1.splitlines() if "K1" in l][:1], flush=True)
        if "closed" not in k1: print("K1 not closed, stop"); return
        cmd("iset ma 100"); cmd("range auto"); print(cmd(f"vout {vout}", 1.5).strip().splitlines()[1:2], flush=True)
        t = T(); await ks("mode", "CC"); print(f"time: KP set mode {T()-t:.2f} s", flush=True)
        t = T(); await ks("cc_set", ma / 1000); print(f"time: KP set cc {T()-t:.2f} s", flush=True)
        t = T(); i = await g("bulk_i"); print(f"time: KP get bulk_i {T()-t:.2f} s ({i})", flush=True)
        t = T(); cmd("range", 0.3); print(f"time: board range {T()-t:.2f} s", flush=True)
        t = T(); cmd("adc 2", 0.12); print(f"time: board adc {T()-t:.2f} s", flush=True)
        try:
            t = T(); await ks("load_on", True); print(f"time: KP load on {T()-t:.2f} s", flush=True)
            await asyncio.sleep(1.0); cmd("cmp clear")
            t0 = time.time()
            while time.time() - t0 < secs:
                await asyncio.sleep(2.0)
                r = cmd("cmp", 0.4).strip().splitlines()
                print(f"{time.time()-t0:4.1f} s  KP184 {(await g('bulk_i'))*1000:6.2f} mA  {r[1].strip() if len(r) > 1 else '?'} || {cmd('hold', 0.3).strip().splitlines()[-2].strip()}", flush=True)
            print("\n".join(l.rstrip() for l in cmd("cmp", 0.6).strip().splitlines()[1:14]), flush=True)
            print("\n".join(cmd("hold").strip().splitlines()[1:3]), flush=True)
            print("faults:", cmd("faults").strip().splitlines()[1:2], flush=True)
        finally:
            await ks("load_on", False); await asyncio.sleep(0.3); await ks("mode", "CR")
            print("load off:", await g("load_state"), cmd("iset ma 20").strip().splitlines()[1:2], flush=True)

asyncio.run(main())
