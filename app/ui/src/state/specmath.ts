// Spectrum sums that need no samples: segment lengths and the peak list. Pure, for the node tests.

export const SPS = 400_000;
/** Longest segment for each range and the shortest that still shows something. All give round line distances. */
const LENS: Record<number, number[]> = {
  50: [1_600_000, 800_000, 400_000, 200_000, 100_000, 40_000],
  1000: [1_600_000, 800_000, 400_000, 200_000, 100_000, 40_000, 20_000, 8000, 4000, 2000],
  200_000: [20_000, 10_000, 4000, 2000, 1000],
};
/** A log axis up to 200 kHz starts at 1 Hz. */
const FINE = [400_000, 200_000, 100_000, 40_000];
const lens = (to: number, fine: boolean) => (fine && to > 1000 ? [...FINE, ...LENS[to]] : LENS[to]);
/** Line distances to choose from, in Hz. */
export const DFS = (to: number) => lens(to, true).map(l => SPS / l);
/** Segment lengths that fit in `n` samples, longest first. `df`: no line distance under this one, 0 when it is free. */
export const segments = (to: number, n: number, df = 0, fine = false) => lens(to, fine || df > 0).filter(l => l <= n && SPS / l >= df * 0.999);
/** Seconds the range asks for: one of its longest segments, or enough of the chosen ones for a mean of 7. */
export const wants = (to: number, df = 0, fine = false) => (df ? 4 / df : lens(to, fine)[0] / SPS);

/** Windows, in the order of pa-dsp spectrum.rs, with the same numbers. */
export const WINDOWS = [
  { name: 'Hann', c: [0.5, 0.5] }, { name: 'Flat top', c: [0.21557895, 0.41663158, 0.277263158, 0.083578947, 0.006947368] },
  { name: 'Blackman-Harris', c: [0.35875, 0.48829, 0.14128, 0.01168] }, { name: 'None', c: [1] },
];
/** What a sine reads `d` lines beside its own frequency, 1 on it. */
export function lobe(win: number, d: number): number {
  const c = WINDOWS[win].c, near = Math.round(d);
  if (Math.abs(d - near) < 1e-9) return near === 0 ? 1 : Math.abs(near) < c.length ? c[Math.abs(near)] / 2 / c[0] : 0;
  let s = c[0] / d;
  for (let m = 1; m < c.length; m++) s += (m % 2 ? -1 : 1) * c[m] / 2 * (1 / (d - m) + 1 / (d + m));
  return Math.abs(Math.sin(Math.PI * d) / Math.PI * s / c[0]);
}

export interface Peak { f: number; a: number; k: number }
/** Lines that stand out, by frequency. */
export const peaks = (rms: ArrayLike<number>, df: number, max: number, win = 0) => strongest(rms, df, max, win).sort((p, q) => p.f - q.f);
/** Lines that stand out, the `max` strongest first. Between two lines the window's own shape gives the frequency and
 *  the amplitude: exact for one steady sine. Where the lines beside it do not have that shape, several tones share the
 *  peak and it is given as the line it is. */
export function strongest(rms: ArrayLike<number>, df: number, max: number, win = 0): Peak[] {
  const n = rms.length, s = Float64Array.from(rms).sort(), floor = 4 * s[Math.floor(n / 4)];
  const all: Peak[] = [];
  for (let k = 1; k < n - 1; k++) {
    const a = rms[k];
    if (!(a > floor && a > 0 && a >= rms[k - 1] && a > rms[k + 1])) continue;
    const up = rms[k + 1] >= rms[k - 1], r = (up ? rms[k + 1] : rms[k - 1]) / a, d = beside(win, r);
    const side = (up ? rms[k - 1] : rms[k + 1]) / a, one = Math.abs(side - lobe(win, 1 + d) / lobe(win, d)) < 0.05;
    if (!one) { all.push({ k, f: k * df, a }); continue; }
    all.push({ k, f: (k + (up ? d : -d)) * df, a: a / lobe(win, d) });
  }
  return all.sort((p, q) => q.a - p.a).slice(0, max);
}
/** How far from its line a sine lies when the next line reads `r` of it: 0 to half a line. */
function beside(win: number, r: number): number {
  let a = 0, z = 0.5;
  for (let i = 0; i < 30; i++) { const d = (a + z) / 2; if (lobe(win, 1 - d) / lobe(win, d) < r) a = d; else z = d; }
  return a < 1e-8 ? 0 : (a + z) / 2;
}
/** Frequency text: three digits, more when the line distance supports them. */
export function hz(f: number, df: number): string {
  const [k, u] = f >= 1000 ? [1e3, 'kHz'] : [1, 'Hz'];
  return `${(f / k).toFixed(Math.max(0, 2 - Math.floor(Math.log10(f / k * 1.0005)), Math.ceil(-Math.log10(df / k))))} ${u}`;
}
