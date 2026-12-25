// Work that comes in parts: each part gets a task of its own, in the order asked, so input, the live stream and frames
// run in between. Used where a whole screen would be made in one go.
const nextTask = (f: () => void) => { const c = new MessageChannel(); c.port1.onmessage = () => { c.port1.close(); f(); }; c.port2.postMessage(0); };

let queue: { f: (() => void) | null }[] = [], running = false;
function turn() {
  let j = queue.shift();
  while (j && !j.f) j = queue.shift();
  try { j?.f!(); } finally { if (queue.length) nextTask(turn); else running = false; }
}
/** Runs `f` in a task of its own after the ones asked before, or before them. Returns what takes it back. */
export function inTurn(f: () => void, first = false): () => void {
  const j: { f: (() => void) | null } = { f };
  if (first) queue.unshift(j); else queue.push(j);
  if (!running) { running = true; nextTask(turn); }
  return () => { j.f = null; };
}
