// SHA-256 that also works on a page over plain HTTP, where the browser has no crypto.subtle: the unit's own page.
// It gives the page a turn every 256 KB. tests/sha256.test.mjs.
const K = new Uint32Array(64);
{ // first 32 bits of the fractional parts of the cube roots of the first 64 primes
  let n = 0;
  for (let p = 2; n < 64; p++) {
    let prime = true;
    for (let d = 2; d * d <= p; d++) if (p % d === 0) { prime = false; break; }
    if (prime) { const c = Math.cbrt(p); K[n++] = Math.floor((c - Math.floor(c)) * 2 ** 32); }
  }
}
const W = new Uint32Array(64);
const rot = (x: number, n: number) => (x >>> n) | (x << (32 - n));
function block(h: Uint32Array, d: DataView, at: number) {
  for (let i = 0; i < 16; i++) W[i] = d.getUint32(at + 4 * i);
  for (let i = 16; i < 64; i++) {
    const a = W[i - 15], b = W[i - 2];
    W[i] = W[i - 16] + (rot(a, 7) ^ rot(a, 18) ^ (a >>> 3)) + W[i - 7] + (rot(b, 17) ^ rot(b, 19) ^ (b >>> 10));
  }
  let [a, b, c, e0, e, f, g, k] = h;
  for (let i = 0; i < 64; i++) {
    const t1 = (k + (rot(e, 6) ^ rot(e, 11) ^ rot(e, 25)) + ((e & f) ^ (~e & g)) + K[i] + W[i]) | 0;
    const t2 = ((rot(a, 2) ^ rot(a, 13) ^ rot(a, 22)) + ((a & b) ^ (a & c) ^ (b & c))) | 0;
    k = g; g = f; f = e; e = (e0 + t1) | 0; e0 = c; c = b; b = a; a = (t1 + t2) | 0;
  }
  h[0] += a; h[1] += b; h[2] += c; h[3] += e0; h[4] += e; h[5] += f; h[6] += g; h[7] += k;
}
const hex = (b: Uint8Array) => [...b].map(x => x.toString(16).padStart(2, '0')).join('');

export async function sha256Plain(data: ArrayBuffer): Promise<string> {
  const h = new Uint32Array([0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19]);
  const n = data.byteLength, d = new DataView(data), whole = n - (n % 64);
  for (let i = 0; i < whole; i += 64) {
    block(h, d, i);
    if (i > 0 && i % 262144 === 0) await new Promise(r => setTimeout(r));
  }
  const end = new Uint8Array(n - whole < 56 ? 64 : 128), e = new DataView(end.buffer);
  end.set(new Uint8Array(data, whole)); end[n - whole] = 0x80;
  e.setUint32(end.length - 8, Math.floor(n / 2 ** 29)); e.setUint32(end.length - 4, (n * 8) >>> 0);
  for (let i = 0; i < end.length; i += 64) block(h, e, i);
  const out = new DataView(new ArrayBuffer(32));
  h.forEach((x, i) => out.setUint32(4 * i, x));
  return hex(new Uint8Array(out.buffer));
}
export const sha256 = async (b: ArrayBuffer): Promise<string> =>
  (globalThis.crypto?.subtle ? hex(new Uint8Array(await crypto.subtle.digest('SHA-256', b))) : sha256Plain(b));
