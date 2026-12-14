import asyncio, json, sys
from pathlib import Path
sys.path.insert(0, "tools")
import labctl, websockets
async def main():
    key = Path(labctl.KEY).read_text().strip()
    async with websockets.connect(labctl.URL, max_size=None) as ws:
        lab = labctl.Lab(ws)
        await lab.call("hello", key=key, client="labctl")
        r = await lab.call("link_update", inst="keithley_2000", link={"port": "COM11"})
        print("link_update", r.get("result") if r["ok"] else r["error"])
        r = await lab.call("connect", inst="keithley_2000")
        print("connect", "ok" if r["ok"] else r["error"])
asyncio.run(main())
