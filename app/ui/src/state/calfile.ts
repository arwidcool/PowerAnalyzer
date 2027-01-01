// The unit's calibration as a file: CAL:GUID:DATA? out, and back in. Pure, for the tests.
// The file: the answer to DATA? 0 in the first line, then the blocks in hex, one a line.

export function crc32(hex: string): string {
  let c = 0xffffffff;
  for (let i = 0; i < hex.length; i += 2) {
    c ^= parseInt(hex.slice(i, i + 2), 16);
    for (let k = 0; k < 8; k++) c = (c >>> 1) ^ (c & 1 ? 0xedb88320 : 0);
  }
  return ((c ^ 0xffffffff) >>> 0).toString(16).toUpperCase().padStart(8, '0');
}
export interface CalFile { unit: string; blocks: string[]; bytes: number; crc: string }
const HEAD = /^"?PACAL1"?\s*,\s*([0-9A-F]+)\s*,\s*(\d+)\s*,\s*(\d+)\s*,\s*([0-9A-F]{8})$/i;

/** Reads a file, or says what is wrong with it. */
export function parseCalFile(text: string): CalFile | string {
  const l = text.replace(/^\uFEFF/, '').split(/\r?\n/).map(s => s.trim()).filter(Boolean), m = HEAD.exec(l[0] ?? '');
  if (!m) return 'This is not a calibration file.';
  const blocks = l.slice(1).map(s => s.replace(/"/g, '')), all = blocks.join('');
  if (blocks.length !== +m[2] || all.length !== +m[3] * 2 || !/^[0-9A-F]*$/i.test(all)) return 'The file is not complete.';
  if (crc32(all) !== m[4].toUpperCase()) return 'The file is damaged.';
  return { unit: m[1], blocks, bytes: +m[3], crc: m[4].toUpperCase() };
}
export const calText = (head: string, blocks: string[]) => [head, ...blocks].join('\n') + '\n';

type Ask = (line: string) => Promise<string>;
/** The calibration the unit holds now, as the text of the file. Checked before it is given. */
export async function readCal(ask: Ask): Promise<string> {
  const head = (await ask('CAL:GUID:DATA? 0')).trim(), n = Number(HEAD.exec(head)?.[2] ?? 0), blocks: string[] = [];
  for (let i = 1; i <= n; i++) blocks.push((await ask(`CAL:GUID:DATA? ${i}`)).trim().replace(/"/g, ''));
  const text = calText(head, blocks), f = parseCalFile(text);
  if (typeof f === 'string') throw new Error('The unit did not send its calibration.');
  return text;
}
/** Puts a file back and keeps it. Nothing is kept when one line is refused. */
export async function writeCal(ask: Ask, text: string): Promise<void> {
  const f = parseCalFile(text);
  if (typeof f === 'string') throw new Error(f);
  for (let i = 0; i < f.blocks.length; i++) await ask(`CAL:GUID:DATA ${i + 1},${f.blocks[i]}`);
  await ask(`CAL:GUID:DATA 0,${f.unit},${f.bytes},${f.crc}`);
  await ask('CAL:GUID:SAVE');
}
