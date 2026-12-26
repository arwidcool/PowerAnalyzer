// Raw samples older than the last half minute, on the disk: IndexedDB, the only store a page served over plain HTTP
// has. Each block holds the stream's chunks end to end with where each starts and what time it covers, so a read gives
// exactly the bytes the memory gave. The pages open at the same time each have their own blocks; what a closed page
// left is removed when the next one starts.

/** `at`: byte each chunk starts at, `t0`, `t1`: its time. */
export interface Block { b: Uint8Array; at: Float64Array; t0: Float64Array; t1: Float64Array }
/** `put` may use up the block's bytes. */
export interface Store { put(n: number, b: Block): Promise<void>; get(n: number): Promise<Block | null>; drop(a: number, b: number): Promise<void> }

/** The bytes of the chunks for which `is` holds. They follow each other. */
export function pick(k: Block, is: (t0: number, t1: number) => boolean): Uint8Array {
  let a = -1, b = 0; const n = k.at.length;
  for (let i = 0; i < n; i++) if (is(k.t0[i], k.t1[i])) { if (a < 0) a = k.at[i]; b = i + 1 < n ? k.at[i + 1] : k.b.length; }
  return a < 0 ? k.b.subarray(0, 0) : k.b.subarray(a, b);
}
export function join(c: { b: Uint8Array; t0: number; t1: number }[]): Block {
  const k: Block = { b: new Uint8Array(c.reduce((s, x) => s + x.b.length, 0)), at: new Float64Array(c.length), t0: new Float64Array(c.length), t1: new Float64Array(c.length) };
  let o = 0; c.forEach((x, i) => { k.b.set(x.b, o); k.at[i] = o; k.t0[i] = x.t0; k.t1[i] = x.t1; o += x.b.length; });
  return k;
}

const DB = 'pa-raw', SEEN_MS = 15_000, ANSWER_MS = 5000, GONE_MS = 60_000;
const done = <T>(q: IDBRequest<T>) => new Promise<T>((res, rej) => { q.onsuccess = () => res(q.result); q.onerror = () => rej(q.error); });
const ended = (t: IDBTransaction) => new Promise<void>((res, rej) => { t.oncomplete = () => res(); t.onabort = t.onerror = () => rej(t.error ?? new Error('Disk refused.')); });
const span = (page: string, a = 0, b = Infinity) => IDBKeyRange.bound([page, a], [page, b]);

/** The store of this page. Rejects where there is no IndexedDB: the raw samples then stay in memory. */
export async function openStore(): Promise<Store> {
  const q = indexedDB.open(DB, 1);
  q.onupgradeneeded = () => { q.result.createObjectStore('b'); q.result.createObjectStore('page'); };
  const db = await done(q), me = `${Date.now().toString(36)}-${Math.random().toString(36).slice(2)}`;
  const on = (name: string, mode: IDBTransactionMode) => { const t = db.transaction(name, mode, { durability: 'relaxed' }); return { t, s: t.objectStore(name) }; };
  const seen = () => { try { on('page', 'readwrite').s.put(Date.now(), me); } catch { /* the store is closing */ } };
  seen(); setInterval(seen, SEEN_MS);
  const ch = new BroadcastChannel(DB), alive = new Set<string>([me]);
  ch.onmessage = e => { if (e.data === 'who') ch.postMessage(me); else alive.add(String(e.data)); };
  const sweep = async () => {
    alive.clear(); alive.add(me); ch.postMessage('who');
    await new Promise(r => setTimeout(r, ANSWER_MS));
    const { s } = on('page', 'readonly'), [keys, at] = await Promise.all([done(s.getAllKeys()), done(s.getAll())]);
    for (let i = 0; i < keys.length; i++) {
      const k = String(keys[i]); if (alive.has(k) || Date.now() - at[i] < GONE_MS) continue;
      const w = on('b', 'readwrite'); w.s.delete(span(k)); await ended(w.t);
      const p = on('page', 'readwrite'); p.s.delete(k); await ended(p.t);
    }
  };
  const tidy = () => void sweep().catch(e => console.warn('Old raw samples:', e));
  tidy(); setInterval(tidy, GONE_MS);
  return {
    async put(n, b) {
      const w = on('b', 'readwrite'); w.s.put(b, [me, n]); await ended(w.t);
      // Chrome held on to every block it had written: the memory grew by all of it.
      const c = new MessageChannel(); c.port1.postMessage(0, [b.b.buffer]); c.port1.close();
    },
    async get(n) { return (await done(on('b', 'readonly').s.get([me, n])) as Block | undefined) ?? null; },
    async drop(a, b) { const w = on('b', 'readwrite'); w.s.delete(span(me, a, b)); await ended(w.t); },
  };
}
