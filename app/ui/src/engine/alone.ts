// The load alone (pa-dsp load.rs): the current of the capacitors on OUT+ is taken off LOW and MID too. One setting for each
// thread: the window tells the live core and the lab.
/** What is connected on OUT+ beside the unit's own capacitor, F. Null: off. */
let more: number | null = null;
export const setAloneHere = (f: number | null) => { more = f; };
export const aloneHere = () => more;
/** An engine that reads raw samples for the user takes the setting before its first bytes. */
export function alone<T extends { setAlone(on: boolean, more: number): void }>(p: T, f = more): T { if (f !== null) p.setAlone(true, f); return p; }
