// New web app from the project's GitHub releases, for the page the unit serves. A browser may not read the files attached to
// a release, so the built files lie in the repository under a tag of their own, `webapp-` and the release's tag
// (scripts/release-web.mjs). They are checked against their PA.VER before the unit gets anything.
import { newer } from './state.ts';
import { parseVer, pushData, type Step } from './unit.ts';
import { sha256 } from './sha256.ts';

export const REPO = 'arwidcool/PowerAnalyzer';
const API = `https://api.github.com/repos/${REPO}/releases/latest`;
const raw = (tag: string, file: string) => `https://raw.githubusercontent.com/${REPO}/webapp-${encodeURIComponent(tag)}/${file}`;
const WAIT_MS = 20_000;

export interface Release { version: string; tag: string; notes: string }

/** The release GitHub's answer tells of. */
export function parseRelease(j: any): Release {
  const tag = String(j?.tag_name ?? '');
  if (!/^v?\d+(\.\d+){1,3}(-[\w.]+)?$/.test(tag)) throw new Error('Release without a version.');
  return { version: tag.replace(/^v/, ''), tag, notes: String(j.body ?? '').slice(0, 4000) };
}

async function get(url: string, what: string): Promise<Response> {
  const c = new AbortController(), t = setTimeout(() => c.abort(), WAIT_MS);
  let r: Response;
  try { r = await fetch(url, { signal: c.signal, cache: 'no-store', credentials: 'omit', referrerPolicy: 'no-referrer' }); }
  catch { throw new Error('GitHub not reachable.'); } finally { clearTimeout(t); }
  if (r.status === 403 || r.status === 429) throw new Error('GitHub asks to wait. Try again in an hour.');
  if (r.status === 404) throw new Error(`${what} not found on GitHub.`);
  if (!r.ok) throw new Error(`${what}: GitHub answered ${r.status}.`);
  return r;
}

export { get as getFrom, raw as rawFile };
/** What the newest release is, as a file in the repository (scripts/release-web.mjs writes it). GitHub's own answer is allowed
 *  60 times an hour for a whole network: only when the file cannot be read. */
const NEWEST = `https://raw.githubusercontent.com/${REPO}/main/app/latest.json`;
/** The newest release. */
export const latest = async (): Promise<Release> => {
  try { return parseRelease(await (await get(NEWEST, 'Release')).json()); } catch { /* ask GitHub itself */ }
  return parseRelease(await (await get(API, 'Release')).json());
};
export const isNew = (r: Release, installed: string | null) => installed === null || newer(r.version, installed);

/** Every file of a release, checked. Nothing is sent to the unit here. */
export async function download(r: Release, onFile: (file: string, done: number, total: number) => void): Promise<{ text: string; data: Map<string, ArrayBuffer> }> {
  const text = await (await get(raw(r.tag, 'PA.VER'), 'Web app')).text(), ver = parseVer(text);
  if (ver.version !== r.version) throw new Error(`The release holds ${ver.version}, not ${r.version}.`);
  const data = new Map<string, ArrayBuffer>();
  for (const f of ver.files) {
    onFile(f.file, data.size, ver.files.length);
    const b = await (await get(raw(r.tag, f.file), f.file)).arrayBuffer();
    if (b.byteLength !== f.bytes || await sha256(b) !== f.sha256) throw new Error(`${f.file} came damaged. Nothing was changed.`);
    data.set(f.file, b);
  }
  return { text, data };
}
export async function install(r: Release, onFile: (file: string, done: number, total: number) => void, onStep: (s: Step) => void): Promise<string> {
  const { text, data } = await download(r, onFile);
  return pushData(text, data, onStep);
}

/** The quiet check: at most one question to GitHub in this time. */
export const EVERY_MS = 3600_000;
export const due = (last: number, now: number) => !(last > 0) || now - last >= EVERY_MS || last > now;
