// Writes one browser recording straight into its file. A stream writer keeps a hidden copy and puts it in place only
// when it is closed, so a crash lost the whole recording. Here every chunk is in the file at once.
interface Handle { write(b: Uint8Array, o: { at: number }): number; flush(): void; close(): void; truncate(n: number): void }
const me = self as unknown as { postMessage(m: unknown): void; onmessage: ((e: MessageEvent) => void) | null };
let h: Handle | null = null, at = 0, flushed = 0;
const text = (e: unknown) => (e as Error)?.message || String(e);

async function open(name: string) {
  const d = await (await navigator.storage.getDirectory()).getDirectoryHandle('recordings', { create: true });
  const f = await d.getFileHandle(name, { create: true });
  h = await (f as unknown as { createSyncAccessHandle(): Promise<Handle> }).createSyncAccessHandle();
  h.truncate(0);
}
me.onmessage = async e => {
  const m = e.data as { k: 'open'; name: string } | { k: 'write'; b: Uint8Array } | { k: 'close' };
  try {
    if (m.k === 'open') { await open(m.name); me.postMessage({ k: 'opened' }); }
    else if (m.k === 'write') {
      if (!h) return;
      const n = h.write(m.b, { at });
      at += n;
      if (n !== m.b.length) throw new Error('Disk full.');
      if (performance.now() - flushed > 1000) { h.flush(); flushed = performance.now(); }
    } else { h?.flush(); h?.close(); h = null; me.postMessage({ k: 'closed' }); }
  } catch (x) { me.postMessage({ k: 'failed', error: text(x) }); }
};
