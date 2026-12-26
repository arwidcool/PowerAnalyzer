// RELEASE.VER, what a release holds. Read by the page (release.ts), written by scripts/release-web.mjs. No imports.
export interface Item { version: string; bytes: number; sha256: string }
export interface Manifest {
  app: 'PowerAnalyzerRelease'; format: 1; version: string;
  page?: Item;                 // PA.VER, which lists the page's files
  firmware?: Item & { board: string; file: string; main?: Item; panel?: Item; loader?: Item };
}
const item = (x: any) => typeof x?.version === 'string' && x.version.length < 40 && Number.isInteger(x.bytes) && x.bytes > 0 && /^[0-9a-f]{64}$/.test(x.sha256 ?? '');
export function parseManifest(j: any): Manifest {
  const f = j?.firmware;
  if (j?.app !== 'PowerAnalyzerRelease' || typeof j.version !== 'string') throw new Error('Release damaged.');
  if (j.format !== 1) throw new Error('Release too new. Update the web app by hand.');
  if ((j.page && !item(j.page)) || (f && (!item(f) || f.file !== 'FW.PAF' || typeof f.board !== 'string')) || [f?.main, f?.panel, f?.loader].some(x => x && !item(x))) throw new Error('Release damaged.');
  return j as Manifest;
}
