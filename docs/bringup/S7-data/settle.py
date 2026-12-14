import asyncio, sys, time, serial
from pathlib import Path
sys.path.insert(0, "tools")
import labctl, websockets
ser = serial.Serial("COM17", 115200, timeout=0.05)
def cmd(c): ser.write((c + "\r").encode()); time.sleep(0.3); ser.read(2048)
async def main():
    async with websockets.connect(labctl.URL, max_size=None) as ws:
        lab = labctl.Lab(ws)
        await lab.call("hello", key=Path(labctl.KEY).read_text().strip(), client="labctl")
        for rng in ("low", "high"):
            cmd(f"range {rng}"); t0 = time.time()
            for _ in range(6):
                await asyncio.sleep(0.5)
                v = (await lab.call("get", inst="keithley_2000", cmd="fetch"))["result"]
                print(f"{rng:4s} t {time.time()-t0:3.1f} s  {v*1000:9.3f} mV", flush=True)
asyncio.run(main())
