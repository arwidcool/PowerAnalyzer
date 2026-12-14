import asyncio, sys, time, re, statistics as st, serial
from pathlib import Path
sys.path.insert(0, "tools")
import labctl, websockets
R = float(sys.argv[1]); CH = int(sys.argv[2]); TZ = float(sys.argv[3]); N = int(sys.argv[4])
ser = serial.Serial("COM17", 115200, timeout=0.02)
def cmd(c):
    ser.reset_input_buffer(); ser.write((c + "\r").encode()); t0=time.time(); b=b""
    while time.time()-t0 < 0.6:
        b += ser.read(256)
        if b.rstrip().endswith(b">") and len(b) > 8: break
    return b.decode("ascii","replace")
def rd(ch, n):
    v = [float(m.group(1)) for _ in range(n) if (m := re.search(rf"IN{ch} \S+\s+code\s+-?\d+\s+(-?[\d.]+) V", cmd(f"adc {ch}")))]
    return st.mean(v), st.stdev(v)/len(v)**0.5
async def main():
    async with websockets.connect(labctl.URL, max_size=None) as ws:
        lab = labctl.Lab(ws)
        await lab.call("hello", key=Path(labctl.KEY).read_text().strip(), client="labctl")
        cmd("k1 1"); await asyncio.sleep(0.8)
        vk = (await lab.call("get", inst="keithley_2000", cmd="fetch"))["result"]
        out = re.search(r"OUT\+ ([\d.]+)", cmd("k1")).group(1)
        print(f"posts (Keithley) {vk:.5f} V, OUT+ (board) {out} V, IN0 {rd(0,3)[0]*1000:.0f} mV", flush=True)
        res = {"1": [], "0": []}; se2 = 0
        for s in ("1", "0", "1", "0"):
            cmd(f"k1 {s}"); await asyncio.sleep(0.6)
            m, se = rd(CH, N); res[s].append(m); se2 += se*se
            print(f"K1 {'closed' if s=='1' else 'open  '}: IN{CH} {m*1000:8.3f} mV +-{se*1000:.3f}", flush=True)
        cmd("k1 1")
        d = st.mean(res["1"]) - st.mean(res["0"]); u = se2**0.5/2
        print(f"board {d/TZ*1e6:.2f} +-{u/TZ*1e6:.2f} uA   expected {vk/R*1e6:.2f} uA ({vk:.4f} V / {R:g} ohm)")
asyncio.run(main())
