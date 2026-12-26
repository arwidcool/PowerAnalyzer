// Time between two drawings of the plot. 60 a second. Late data alone never slows it: over a network that stalls for a moment
// the plot fell to 5 a second for seconds, with the processor idle (owner 12-26). Only where the drawing itself takes the
// time the stream needs, on a busy PC, it gives way, to 30 a second at least. Pure, tests/pace.test.mjs.
export const PACE = 12, SLOWEST = 33, LATE_S = 0.04;
/** Share of the time the drawing may take while the data is late. */
const SHARE = 0.4;

/** `behind`: seconds the newest row is late. `cost`: ms a drawing takes. In ms. */
export const paceFor = (behind: number, cost: number) => (behind > LATE_S && cost > PACE * SHARE ? Math.min(SLOWEST, Math.max(PACE, cost / SHARE)) : PACE);
