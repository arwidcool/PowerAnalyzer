// The guide's text, map and pictures: assets/guide, written by manual/build.mjs. Loaded the first time they are asked
// for. All are .txt because the unit's firmware serves a short list of file types.
import guideUrl from '@/assets/guide/guide.txt?url';
import p1 from '@/assets/guide/gdpic1.txt?url';
import p2 from '@/assets/guide/gdpic2.txt?url';
import p3 from '@/assets/guide/gdpic3.txt?url';
import p4 from '@/assets/guide/gdpic4.txt?url';
import { makeLib, type GuideLib, type Raw } from './lib';

let lib: Promise<GuideLib> | null = null;
async function bytes(url: string): Promise<ArrayBuffer> {
  const r = await fetch(url);
  if (!r.ok) throw new Error(`error ${r.status}`);
  return r.arrayBuffer();
}
export function loadGuide(): Promise<GuideLib> {
  return lib ??= bytes(guideUrl).then(async b => {
    const text = await new Response(new Blob([b]).stream().pipeThrough(new DecompressionStream('deflate-raw'))).text();
    return makeLib(JSON.parse(text) as Raw);
  }).catch(e => { lib = null; throw e; });
}

const PACK = ['', p1, p2, p3, p4];
const packs = new Map<number, Promise<ArrayBuffer>>(), urls = new Map<string, string>();
/** A picture as an address for <img>. Its pack comes over the link once. */
export async function picture(l: GuideLib, name: string): Promise<string> {
  const have = urls.get(name); if (have) return have;
  const at = l.pics[name]; if (!at) throw new Error(name);
  let p = packs.get(at[0]);
  if (!p) { p = bytes(PACK[at[0]]).catch(e => { packs.delete(at[0]); throw e; }); packs.set(at[0], p); }
  const u = URL.createObjectURL(new Blob([(await p).slice(at[1], at[1] + at[2])], { type: 'image/webp' }));
  urls.set(name, u); return u;
}
