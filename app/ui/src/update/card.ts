// Files on the unit's SD card (mockup 19, docs/DEVICE-WEB.md): the web app's own files from PA.VER, read only, and
// clips the user puts on it. The desktop goes through Rust, the unit's own page through its own address.
import { link } from '@/state/stream';
import { desk, isDesktop } from '@/link/desktop';
import { unitVersion, type PaVer, type CardFile } from './unit';
import { sha256 } from './sha256';

/** Why the card cannot be read here, null when it can. */
export function cardWhy(): string | null {
  if (__PA_DEVICE__) return null;
  const l = link.value;
  if (!l) return 'No instrument.';
  if (l.kind === 'demo') return 'The demo has no card files.';
  return isDesktop() ? null : 'Needs the desktop app.';
}
const host = () => link.peek()?.where ?? '';
export const cardFiles = (): Promise<PaVer | null> => (__PA_DEVICE__ ? unitVersion() : desk<PaVer | null>('card_files', { host: host() }));

export async function cardGet(f: CardFile): Promise<Uint8Array> {
  if (!__PA_DEVICE__) {
    const s = atob(await desk<string>('card_get', { host: host(), name: f.file }));
    return Uint8Array.from(s, c => c.charCodeAt(0));
  }
  const r = await fetch(`/${f.file}`, { cache: 'no-store' });
  if (!r.ok) throw new Error(`${f.file}: HTTP ${r.status}.`);
  const b = await r.arrayBuffer();
  if (b.byteLength !== f.bytes || await sha256(b) !== f.sha256.toLowerCase()) throw new Error(`${f.file} does not match PA.VER.`);
  return new Uint8Array(b);
}
export async function cardPut(file: File): Promise<string> {
  const name = file.name.toUpperCase();
  if (!/^[A-Z0-9]{1,8}\.PAV$/.test(name)) throw new Error('Clips only: 8 letters or digits, then .PAV.');
  const b = await file.arrayBuffer();
  if (!__PA_DEVICE__) {
    const u = new Uint8Array(b); let s = '';
    for (let i = 0; i < u.length; i += 0x8000) s += String.fromCharCode(...u.subarray(i, i + 0x8000));
    await desk<void>('card_put', { host: host(), name, base64: btoa(s) });
    return name;
  }
  const r = await fetch(`/api/file/${name}`, { method: 'PUT', body: b });
  if (r.status === 409) throw new Error('Another page drives the unit. Close it, then try again.');
  let j: { ok?: boolean; error?: string; size?: number; sha256?: string } | null = null;
  try { j = await r.json(); } catch { /* told below */ }
  if (!r.ok || j?.ok !== true) throw new Error(`${name}: ${j?.error ?? `HTTP ${r.status}`}.`);
  if (j.size !== b.byteLength || String(j.sha256).toLowerCase() !== await sha256(b)) throw new Error(`${name}: the unit wrote something else.`);
  return name;
}
