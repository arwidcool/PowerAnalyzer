// Tells when a stream has gone silent. It counts turns of its own thread without data, not time: a thread that stood
// still has its data waiting in line, and that is no silence of the unit.
const TURN_MS = 500, TURNS = 4, FIRST_TURNS = 8;

/** `seen()` on every piece of data. `lost` runs once, after about 2 s without any (4 s before the first). */
export function silence(lost: () => void) {
  let got = false, idle = TURNS - FIRST_TURNS;
  const stop = () => clearInterval(t);
  const t = setInterval(() => {
    if (got) { got = false; idle = 0; } else if (++idle >= TURNS) { stop(); lost(); }
  }, TURN_MS);
  return { seen() { got = true; }, stop };
}
