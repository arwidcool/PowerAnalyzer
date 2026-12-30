// Desktop link: Tauri commands into src-tauri (pa-link crate). Stream bytes are pulled once per screen frame over
// the palive scheme, never one invoke per block (an invoke costs about 5 ms in WebView2, BetterSPICE gotcha 4).
import { nextFrame } from '@/state/popout';
import type { Link } from './types';
import { openCore, closeCore } from '@/engine/live/client';

export function isDesktop(): boolean {
  return typeof window !== 'undefined' && !!(window as any).__TAURI_INTERNALS__;
}

async function invoke<T>(cmd: string, args?: Record<string, unknown>): Promise<T> {
  const { invoke } = await import('@tauri-apps/api/core');
  // Rust refuses with a plain text; every caller shows an Error's message.
  try { return await invoke<T>(cmd, args); } catch (e) { throw e instanceof Error ? e : new Error(String(e)); }
}

/** palive://localhost on macOS and Linux, http://palive.localhost on Windows (WebView2). */
function liveBase(): string {
  return navigator.userAgent.includes('Windows') ? 'http://palive.localhost' : 'palive://localhost';
}

/** True while the chunk being handed out was written to the recording file by Rust. */
let recChunk: boolean | 'fail' = false;
export const desktopRecChunk = () => recChunk;

export async function desktopLink(host: string): Promise<Link> {
  await invoke('connect', { host });
  const { id, kept } = await openCore('bytes', host);
  const subs = new Set<(b: Uint8Array) => void>();
  let run = true;
  const pull = async () => {
    while (run) {
      try {
        const r = await fetch(`${liveBase()}/pull`);
        const b = new Uint8Array(await r.arrayBuffer());
        const x = r.headers.get('X-Rec');
        recChunk = x === '1' ? true : x === 'fail' ? 'fail' : false;
        if (b.length) subs.forEach(cb => cb(b));
      } catch { /* link down: the status bar shows it from the connect state */ }
      // a hidden window has no frames: the timer keeps the stream coming
      await new Promise<void>(r => { const t = setTimeout(r, 250); nextFrame(() => { clearTimeout(t); r(); }); });
    }
  };
  pull();
  return {
    kind: 'desktop', id, kept, takes: true,
    where: host,
    scpi: line => invoke<string>('scpi', { line }),
    onStream(cb) { subs.add(cb); return () => subs.delete(cb); },
    close() { run = false; subs.clear(); closeCore(id); invoke('disconnect').catch(() => {}); },
  };
}

/** A command of the desktop app (src-tauri, docs/history/app/UPDATE-REPORT.md "Commands for the UI"). In the browser it fails with a
 *  sentence the caller shows as a toast. */
export async function desk<T>(cmd: string, args?: Record<string, unknown>): Promise<T> {
  if (!isDesktop()) throw new Error('Needs the desktop app.');
  return invoke<T>(cmd, args);
}

/** Save bytes: desktop asks where with its own dialog, the browser offers a save dialog or a download. Returns the
 *  name it was saved under, null when cancelled. */
export async function saveBytes(bytes: Uint8Array, name: string, filter: { name: string; ext: string }): Promise<string | null> {
  if (isDesktop()) {
    let s = ''; for (let i = 0; i < bytes.length; i += 0x8000) s += String.fromCharCode(...bytes.subarray(i, i + 0x8000));
    return desk<string | null>('save_bytes', { base64: btoa(s), suggestedName: name, filters: [{ name: filter.name, extensions: [filter.ext] }], title: `Save ${filter.name}` });
  }
  const blob = new Blob([bytes as Uint8Array<ArrayBuffer>]);
  const pick = (window as unknown as { showSaveFilePicker?: (o: unknown) => Promise<{ createWritable(): Promise<{ write(b: Blob): Promise<void>; close(): Promise<void> }>; name: string }> }).showSaveFilePicker;
  if (pick) {
    try {
      const h = await pick({ suggestedName: name, types: [{ description: filter.name, accept: { 'application/octet-stream': ['.' + filter.ext] } }] });
      const w = await h.createWritable(); await w.write(blob); await w.close(); return h.name;
    } catch (e) { if ((e as Error).name === 'AbortError') return null; throw e; }
  }
  const a = document.createElement('a'); a.href = URL.createObjectURL(blob); a.download = name; a.click();
  setTimeout(() => URL.revokeObjectURL(a.href), 10000);
  return name;
}

/** Text written in pieces: desktop streams it to the file through csv_begin / csv_append / csv_end, the browser
 *  gathers it and saves it at the end. */
export async function textWriter(name: string, header: string): Promise<{ append(t: string): Promise<void>; end(): Promise<string> } | null> {
  if (isDesktop()) {
    const r = await desk<{ id: number; path: string } | null>('csv_begin', { suggestedName: name, title: 'Export CSV', header });
    if (!r) return null;
    return { append: t => desk<void>('csv_append', { id: r.id, text: t }), end: () => desk<string>('csv_end', { id: r.id }) };
  }
  // bytes, not text: a text of more than 512 MB cannot be made
  const enc = new TextEncoder(), parts: Uint8Array[] = [enc.encode(header)];
  return {
    async append(t) { parts.push(enc.encode(t)); },
    async end() { const b = new Uint8Array(parts.reduce((k, p) => k + p.length, 0)); let at = 0; for (const p of parts) { b.set(p, at); at += p.length; } const n = await saveBytes(b, name, { name: 'CSV', ext: 'csv' }); return n ?? ''; },
  };
}
