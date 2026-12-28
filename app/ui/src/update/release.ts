// One release for everything: the web app on the unit's card, the main board, the front panel and the loader. It is found the
// way the web app's own update is (github.ts): GitHub's newest release, its files in the repository under `webapp-<tag>`.
// RELEASE.VER there lists what the release holds, any part may be missing. A release without it is an older one: the web app
// alone. Made by scripts/release-web.mjs. The unit has no internet: the page fetches and sends.
import { newer } from './state.ts';
import { parseManifest, type Manifest } from './manifest.ts';
export { parseManifest, type Manifest } from './manifest.ts';
import { download, getFrom, latest, rawFile, type Release } from './github.ts';
import { pushData, type Step } from './unit.ts';
import { sha256 } from './sha256.ts';
import { BOARD, readPafw, partOf } from './pafw.ts';
import { fwRun, install as installFw, LOADER, MAIN, PANEL, type FwStatus, type Way } from './firmware.ts';

/** What is newer than the unit's own, '' = nothing. */
export interface Due { page: string; main: string; panel: string; loader: string }
export const NONE: Due = { page: '', main: '', panel: '', loader: '' };
export const anyDue = (d: Due) => !!(d.page || d.main || d.panel || d.loader);
export const fwDue = (d: Due) => !!(d.main || d.panel || d.loader);

/** The newest release and its list. An older release: the web app, version = the tag. */
export async function newest(): Promise<{ rel: Release; man: Manifest }> {
  const rel = await latest();
  let r: Response;
  try { r = await getFrom(rawFile(rel.tag, 'RELEASE.VER'), 'Release list'); } catch (e) {
    if (/not found/.test(String(e))) return { rel, man: { app: 'PowerAnalyzerRelease', format: 1, version: rel.version, page: { version: rel.version, bytes: 0, sha256: '' } } };
    throw e;
  }
  let j: unknown;
  try { j = JSON.parse(await r.text()); } catch { throw new Error('Release damaged.'); }
  return { rel, man: parseManifest(j) };
}

const two = (v: string) => v.replace(/^v/, '').split(/[.+-]/).slice(0, 2).join('.');
/** What this release brings. page: null = none on the card, undefined = not read. fw: null = the unit takes no firmware updates.
 *  Only newer versions, never the same and never older. The front panel tells major.minor only, so only those count. */
export function due(m: Manifest | null, page: string | null | undefined, fw: FwStatus | null): Due {
  const f = m?.firmware, ok = !!f && !!fw && f.board === BOARD;
  return {
    page: m?.page && page !== undefined && (page === null || newer(m.page.version, page)) ? m.page.version : '',
    main: ok && f!.main && fw!.flash === 960 && newer(f!.main.version, fw!.fw) ? f!.main.version : '',
    panel: ok && f!.panel && fw!.panel && newer(...(fw!.panel.split('.').length > 2 ? [f!.panel.version, fw!.panel] : [two(f!.panel.version), two(fw!.panel)]) as [string, string]) ? f!.panel.version : '',
    loader: ok && f!.loader && fw!.flash === 960 && fw!.loader > 0 && Number(f!.loader.version) > fw!.loader ? f!.loader.version : '',
  };
}

export async function downloadFw(rel: Release, m: Manifest): Promise<ArrayBuffer> {
  const f = m.firmware;
  if (!f) throw new Error('No firmware in the newest release.');
  const b = await (await getFrom(rawFile(rel.tag, f.file), 'Firmware')).arrayBuffer().catch(() => { throw new Error('Download cut off. Nothing was changed.'); });
  if (b.byteLength !== f.bytes || await sha256(b) !== f.sha256) throw new Error('Firmware came damaged. Nothing was changed.');
  return b;
}

export type Work = (what: string, done: number, total: number) => void;
/** Install what is due. Everything is fetched and checked before the unit gets anything. Then the main board and the front panel
 *  (the unit does them in that order and finishes by itself), the web app last: a unit that falls back keeps its page. The
 *  loader only when no firmware was due, never in one go with it. Returns the page's version when it was changed. */
export async function installRelease(rel: Release, m: Manifest, d: Due, way: Way | null, work: Work): Promise<{ page: string }> {
  const what = (d.main ? MAIN : 0) | (d.panel ? PANEL : 0) || (d.loader ? LOADER : 0);
  let fw: ArrayBuffer | null = null, page: Awaited<ReturnType<typeof download>> | null = null;
  if (what) { work('Downloading the firmware', 0, 0); fw = await downloadFw(rel, m); }
  if (d.page) page = await download({ ...rel, version: d.page }, (f, n, all) => work(`Downloading ${f}`, n, all));
  if (what && fw) {
    if (!way) throw new Error('No instrument.');
    const f = await readPafw(fw);
    if ((d.main && partOf(f, 'main')?.version !== d.main) || (d.panel && partOf(f, 'panel')?.version !== d.panel) || (what === LOADER && partOf(f, 'loader')?.version !== d.loader)) throw new Error('Release damaged. Nothing was changed.');
    const stop = fwRun.subscribe(r => { if (r.busy) work(r.step, r.pct ?? 0, r.pct === null ? 0 : 100); });
    try { await installFw(way, fw, f, what); } finally { stop(); }
    if (fwRun.peek().err) throw new Error(fwRun.peek().err);
  }
  if (page) await pushData(page.text, page.data, (s: Step) => work(s.stage === 'commit' ? 'Writing the card' : `To the card: ${s.file}`, s.index, s.count));
  return { page: page ? d.page : '' };
}
