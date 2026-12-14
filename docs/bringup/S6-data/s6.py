import asyncio, sys, time, serial
from pathlib import Path
sys.path.insert(0, "tools")
import labctl, websockets
ser = serial.Serial("COM17", 115200, timeout=0.05)
def cmd(c, wait=0.8):
    ser.reset_input_buffer(); ser.write((c + "\r").encode()); b, t0 = b"", time.time()
    while time.time() - t0 < wait: b += ser.read(1024)
    print(b.decode("ascii", "replace").replace("\r", "").rstrip(), flush=True)
async def main():
    async with websockets.connect(labctl.URL, max_size=None) as ws:
        lab = labctl.Lab(ws)
        await lab.call("hello", key=Path(labctl.KEY).read_text().strip(), client="labctl")
        async def k(tag):
            await asyncio.sleep(0.5)
            r = await lab.call("get", inst="keithley_2000", cmd="fetch")
            print(f"  KEITHLEY {tag}: {r['result'] if r['ok'] else r}", flush=True)
        for c in sys.argv[1:]:
            if c.startswith("K:"): await k(c[2:])
            else: cmd(c, 2.5 if c.startswith("en cos") else 1.0)
asyncio.run(main())
