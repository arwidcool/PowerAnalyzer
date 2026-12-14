import asyncio, sys, time, re, serial
from pathlib import Path
sys.path.insert(0, "tools")
import labctl, websockets
ser = serial.Serial("COM17", 115200, timeout=0.02)
def cmd(c, w=0.5):
    ser.reset_input_buffer(); ser.write((c + "\r").encode()); time.sleep(w)
    return ser.read(2048).decode("ascii","replace").replace("\r","").strip()
async def main():
    async with websockets.connect(labctl.URL, max_size=None) as ws:
        lab = labctl.Lab(ws)
        await lab.call("hello", key=Path(labctl.KEY).read_text().strip(), client="labctl")
        async def k(): return (await lab.call("get", inst="keithley_2000", cmd="fetch"))["result"]
        print("before:", f"{await k():.4f} V at the posts", flush=True)
        t0 = time.time(); print(cmd("vout 0").splitlines()[1].strip(), flush=True)
        for _ in range(12):
            v = await k(); print(f"  t {time.time()-t0:4.1f} s  posts {v*1000:8.2f} mV", flush=True)
            if v < 0.1: break
            await asyncio.sleep(0.3)
        print(cmd("k1").splitlines()[1].strip(), flush=True)
        print(cmd("k1 0").splitlines()[-2].strip() if False else cmd("k1 0") .splitlines()[-1], flush=True)
        await asyncio.sleep(0.6)
        print(cmd("k1").splitlines()[1].strip(), flush=True)
        print(f"after k1 0: posts {await k()*1000:.2f} mV", flush=True)
asyncio.run(main())
