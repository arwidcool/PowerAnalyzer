// The browser's own disk space for recordings, as slow as a real one. No writer in place: the plain one of record.ts.
export const wait = () => new Promise(r => setTimeout(r, 30));
export function disk(close = () => {}) {
  const files = [];
  const dir = { async getDirectoryHandle() { return dir; }, async getFileHandle(name) { await wait(); files.push({ name, open: true, size: 0 }); const f = files.at(-1);
    return { async createWritable() { await wait(); return { async write(b) { f.size += b.length; }, async close() { await close(); f.open = false; } }; }, async getFile() { return new Blob(['x']); } }; }, async *values() {}, async *entries() {}, async removeEntry() {} };
  Object.defineProperty(globalThis.navigator, 'storage', { configurable: true, value: { getDirectory: async () => dir, estimate: async () => ({}), persist: async () => true } });
  return files;
}
