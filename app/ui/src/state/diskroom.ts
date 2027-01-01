// Free space for recordings and the time it holds (mockup 21). Desktop: the disk of the recordings folder. Browser: what
// the browser gives this page. tests/diskroom.test.mjs.

/** Stream bytes per second of a recording: 1,000,000 samples of 3 bytes, and the frames' heads. */
export const REC_BPS = 3_050_000;
export function lastsText(bytes: number): string {
  const s = bytes / REC_BPS;
  if (!(s >= 1)) return 'no time';
  if (s < 90) return `${Math.floor(s)} s`;
  if (s < 5400) return `${Math.floor(s / 60)} min`;
  return s < 100 * 3600 ? `${Math.floor(s / 3600)} h` : `${Math.floor(s / 86400)} days`;
}
/** "412 GB free, about 37 h". */
export function roomText(bytes: number): string {
  const gb = bytes / 1e9;
  return `${gb >= 100 ? Math.floor(gb) : gb >= 1 ? gb.toFixed(1) : `${Math.floor(bytes / 1e6)}`} ${gb >= 1 ? 'GB' : 'MB'} free, about ${lastsText(bytes)}`;
}
export async function diskRoom(): Promise<number> {
  const { desk, isDesktop } = await import('@/link/desktop');
  if (isDesktop()) return desk<number>('disk_free');
  // On plain HTTP the browser keeps no files: a recording is saved in parts and only Downloads limits it.
  const e = await navigator.storage?.estimate?.();
  if (!e || e.quota === undefined || e.usage === undefined) throw new Error('The browser does not say.');
  return e.quota - e.usage;
}
