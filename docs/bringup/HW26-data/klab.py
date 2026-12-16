# One open connection to the lab server: Keithley buffered batches.
import asyncio, json, time, websockets
from pathlib import Path
KEY = Path("C:/Users/CIA/Documents/Lab Interface/data/labpc/key.txt")
class Lab:
    async def open(self):
        self.ws = await websockets.connect("ws://127.0.0.1:18765", max_size=None); self.n = 0
        await self.call("hello", key=KEY.read_text().strip(), client="cal"); return self
    async def call(self, op, wait=60, **a):
        self.n += 1; i = self.n
        await self.ws.send(json.dumps({"id": i, "op": op, **a}))
        while True:
            m = json.loads(await asyncio.wait_for(self.ws.recv(), wait))
            if m.get("id") == i:
                if not m["ok"]: raise RuntimeError(f"{a}: {m['error']}")
                return m.get("result")
    async def get(self, c, i="keithley_2000"): return await self.call("get", inst=i, cmd=c)
    async def set(self, c, v, i="keithley_2000"): return await self.call("set", inst=i, cmd=c, value=v, confirmed=True)
    async def act(self, c, i="keithley_2000"):
        return await self.call("action", inst=i, cmd=c, confirmed=True)
    async def setup(self, rng, nplc, n, azero=False):
        for c, v in (("function", "DCV"), ("continuous", False), ("filter_dcv", False), ("range_dcv", rng), ("nplc_dcv", nplc), ("autozero", azero), ("trigger_source", "IMM"), ("trigger_count", "1"), ("trigger_delay", 0)):
            await self.set(c, v)
        await self.size(n)
    async def size(self, n):
        await self.act("buffer_clear"); await self.set("buffer_size", n); await self.set("sample_count", n); await self.set("buffer_feed", "SENS")
    async def start(self):
        await self.act("buffer_clear"); await self.set("buffer_control", "NEXT"); await self.act("initiate")
    async def normal(self):
        for c, v in (("abort", None), ("buffer_control", "NEV"), ("buffer_feed", "NONE"), ("buffer_clear", None), ("sample_count", 1), ("trigger_count", "INF"), ("autozero", True), ("nplc_dcv", 1), ("autorange_dcv", True), ("auto_delay", True), ("filter_dcv", False), ("continuous", True)):
            try: await (self.act(c) if v is None else self.set(c, v))
            except Exception as e: print("normal:", c, str(e)[:160], flush=True)
