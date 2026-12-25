// Takes the unit's stream off the network and passes it on, nothing else. The unit holds only about 0.1 s of samples:
// whatever keeps the reading thread busy longer loses some. So nothing else runs on this one.
import { silence } from '../../link/silence.ts';
import { unpack } from '../../link/unpack.ts';
import { PauseWatch, TICK_MS } from '../../state/losswatch.ts';
/** Frames that land together are passed on together, after this many ms: each one by itself woke the decoding thread 488
 *  times a second, which took the processor from this one, and on a busy PC the page fell seconds behind. */
const TOGETHER_MS = 4;
const net = self as unknown as { postMessage(m: unknown, t?: Transferable[]): void; onmessage: ((e: MessageEvent<string>) => void) | null };
net.onmessage = e => {
  const ws = new WebSocket(e.data);
  ws.binaryType = 'arraybuffer';
  let quiet: ReturnType<typeof silence> | null = null;
  ws.onopen = () => { quiet = silence(() => net.postMessage('lost')); net.postMessage('open'); };
  ws.onerror = () => net.postMessage('error');
  ws.onclose = () => { give(); quiet?.stop(); net.postMessage('lost'); };
  let got: ArrayBuffer[] = [];
  const give = () => { const g = got; got = []; if (g.length) net.postMessage(g, g); };
  const pauses = new PauseWatch(); setInterval(() => pauses.tick(performance.now()), TICK_MS);
  ws.onmessage = m => { quiet?.seen(); const w = pauses.data(performance.now()); if (w) net.postMessage(w); got.push(unpack(m.data as ArrayBuffer)); if (got.length === 1) setTimeout(give, TOGETHER_MS); };
  net.onmessage = () => { quiet?.stop(); ws.onclose = null; ws.close(); };
};
