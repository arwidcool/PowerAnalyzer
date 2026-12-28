// The rows of a pulse search go to the worker and back without a copy.
import type { PulseRows } from './pulses';
export const buffersOf = (rows: Omit<PulseRows, 'cov'>, cover: ArrayLike<number>): Transferable[] =>
  [...Object.values(rows), cover].flatMap(x => (ArrayBuffer.isView(x) ? [x.buffer as ArrayBuffer] : []));
