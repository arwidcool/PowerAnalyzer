// The web app upload to a unit, in the browser (the page the unit served: same origin). Same steps as pa-update
// `unit.rs` and docs/DEVICE-WEB.md "Updating the web app on the card": begin, one PUT per file, commit; abort on any
// failure after begin. The desktop app does the same from Rust (`webapp_push`).

import { sha256 } from './sha256.ts';

export interface CardFile { file: string; bytes: number; sha256: string }
export interface PaVer { app: string; version: string; built?: string; files: CardFile[] }
export type Step = { stage: 'file' | 'commit'; file: string; index: number; count: number };

const IS83 = /^[A-Z0-9]{1,8}\.[A-Z0-9]{1,3}$/;

export function parseVer(text: string): PaVer {
  let v: PaVer | null = null;
  try { v = JSON.parse(text) as PaVer; } catch { /* told below */ }
  if (v?.app !== 'PowerAnalyzer' || !v.version || !Array.isArray(v.files)) throw new Error('Not a PowerAnalyzer PA.VER.');
  for (const f of v.files) if (!IS83.test(f.file) || f.file === 'PA.VER') throw new Error(`Bad file name ${f.file}.`);
  return v;
}

/** The unit's PA.VER, null when the card has none. */
export async function unitVersion(base = ''): Promise<PaVer | null> {
  const r = await fetch(`${base}/PA.VER`, { cache: 'no-store' });
  if (r.status === 404) return null;
  if (!r.ok) throw new Error(`PA.VER: HTTP ${r.status}.`);
  return parseVer(await r.text());
}

async function call(url: string, init: RequestInit, what: string): Promise<any> {
  const r = await fetch(url, init);
  let j: any = null;
  try { j = await r.json(); } catch { /* answer below */ }
  if (j?.error === 'another client drives the unit') throw new Error('Another page drives the unit. Close it, then try again.');
  if (!r.ok || j?.ok !== true) throw new Error(`${what}: ${j?.error ?? `HTTP ${r.status}`}.`);
  return j;
}

/** Upload the picked files (PA.VER and every file it names) to the unit at `base` ('' = this page's unit). Every
 *  file is checked against PA.VER before anything is sent. Returns the version the unit reads back. */
export async function pushFiles(files: File[], onStep: (s: Step) => void, base = ''): Promise<string> {
  const byName = new Map(files.map(f => [f.name.toUpperCase(), f]));
  const verFile = byName.get('PA.VER');
  if (!verFile) throw new Error('PA.VER missing. Pick every file of the web app.');
  const verText = await verFile.text();
  const ver = parseVer(verText);
  const data = new Map<string, ArrayBuffer>();
  for (const f of ver.files) {
    const x = byName.get(f.file);
    if (!x) throw new Error(`${f.file} missing. Pick every file of the web app.`);
    const b = await x.arrayBuffer();
    if (b.byteLength !== f.bytes || await sha256(b) !== f.sha256) throw new Error(`${f.file} does not match PA.VER.`);
    data.set(f.file, b);
  }
  return pushData(verText, data, onStep, base);
}

/** The same with the files in memory, checked before. */
export async function pushData(verText: string, data: Map<string, ArrayBuffer>, onStep: (s: Step) => void, base = ''): Promise<string> {
  const ver = parseVer(verText);
  await call(`${base}/api/update/begin`, { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: verText }, 'Begin');
  try {
    let i = 0;
    for (const f of ver.files) {
      onStep({ stage: 'file', file: f.file, index: i++, count: ver.files.length });
      const j = await call(`${base}/api/update/file/${f.file}`, { method: 'PUT', body: data.get(f.file) }, f.file);
      if (String(j.sha256).toLowerCase() !== f.sha256 || j.size !== f.bytes) throw new Error(`${f.file}: the unit wrote something else.`);
    }
    onStep({ stage: 'commit', file: '', index: ver.files.length, count: ver.files.length });
    await call(`${base}/api/update/commit`, { method: 'POST' }, 'Commit');
  } catch (e) {
    let tail = ' The old web app stays.';
    try { await call(`${base}/api/update/abort`, { method: 'POST' }, 'Abort'); } catch (x) { tail = ` Abort failed too: ${(x as Error).message}`; }
    throw new Error((e as Error).message + tail);
  }
  const now = await unitVersion(base);
  if (now?.version !== ver.version) throw new Error(`The unit reads back ${now?.version ?? 'nothing'}, not ${ver.version}.`);
  return now.version;
}
