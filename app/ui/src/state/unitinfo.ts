// What the unit's newer questions answer (firmware src/net/Scpi.cpp), as data. Pure, tests/unitinfo.test.mjs.

/** 9.91E+37 is the unit's "no value". */
const val = (s: string) => { const v = Number(s); return isFinite(v) && Math.abs(v) < 9e37 ? v : null; };
/** An answer as its fields: text in quotes may hold commas. */
const fields = (s: string) => (s.match(/"[^"]*"|[^,]+/g) ?? []).map(x => x.trim().replace(/^"|"$/g, ''));

/** SYST:POW:SOUR?: `DC,20.940` or `USB,20.940`. */
export function supplyText(s: string | undefined): string {
  const [src, v] = fields(s ?? ''), volts = val(v ?? '');
  const name = src === 'USB' ? 'USB-C' : src === 'DC' ? 'DC input' : '';
  return !name ? '-' : volts === null ? name : `${name}, ${volts.toFixed(2)} V`;
}

/** The same answer for the toolbar: volts to 2 decimals, and what is wrong with them. The unit works from 17 V
 *  (CFG_SUPPLY_LOW_MV) to 25.5 V (CFG_SUPPLY_HIGH_MV). Null: not known. */
export const SUPPLY_MIN = 17, SUPPLY_MAX = 25.5;
export interface Supply { src: string; volts: number | null; bad: string }
export function supplyNow(s: string | null | undefined): Supply | null {
  const [src, v] = fields(s ?? ''), volts = val(v ?? '');
  if (src !== 'USB' && src !== 'DC') return null;
  const bad = volts === null ? 'Input voltage not measured.' : volts < SUPPLY_MIN ? src === 'USB' ? 'Input too low. Use a 20 V 3 A USB-C charger.' : 'Input too low. Use 24 V.' : volts > SUPPLY_MAX ? 'Input too high. Unplug it.' : '';
  return { src: src === 'USB' ? 'USB-C' : 'DC input', volts, bad };
}

/** SYST:FAUL:LOG?: newest first, code, name, seconds ago and the value the unit kept with it. `ago` null: before the
 *  unit's last restart, no time is known. */
export interface PastFault { code: number; name: string; ago: number | null; value: number }
export function parseFaultLog(s: string | null): PastFault[] {
  const f = fields(s ?? ''), out: PastFault[] = [];
  for (let i = 0; i + 3 < f.length; i += 4) if (Number(f[i]) > 0) out.push({ code: Number(f[i]), name: f[i + 1], ago: val(f[i + 2]), value: Number(f[i + 3]) });
  return out;
}

/** OUTP:MODE:EVEN?: how often and how long the output was limited since the question before. */
export function parseLimits(s: string | null): { n: number; s: number } | null {
  const [n, t] = fields(s ?? '').map(Number);
  return isFinite(n) && isFinite(t) ? { n, s: t } : null;
}

/** SYST:STR?: frames the unit could not send, all and by reason. */
export const FRAME = 2048;
export const LOSS_WHY = ['PC not reading', 'No answer from the PC', 'Unit loop late', 'Unit buffer full'];
export function parseLoss(s: string | null): number[] | null {
  const f = fields(s ?? '').map(Number);
  return f.length >= 5 && f.slice(0, 5).every(x => Number.isInteger(x) && x >= 0) ? f.slice(0, 5) : null;
}
/** The counts of one connection: the first answer is where they start. Smaller counts: the unit started again. */
export interface LossRun { last: number[]; sum: number[] }
export function lossStep(r: LossRun | null, now: number[]): LossRun {
  if (!r) return { last: now, sum: now.map(() => 0) };
  const from = now.some((x, i) => x < r.last[i]) ? now.map(() => 0) : r.last;
  return { last: now, sum: r.sum.map((s, i) => s + now[i] - from[i]) };
}
/** Samples lost by reason, the largest first. */
export const lossList = (r: LossRun | null) => (!r ? [] : LOSS_WHY.map((why, i) => ({ why, n: r.sum[i + 1] * FRAME })).filter(x => x.n > 0).sort((a, b) => b.n - a.n));
export const lossText = (l: { why: string; n: number }[]) => l.map(x => `${x.why}: ${x.n.toLocaleString('en')}`).join(', ');

/** MMEM:CAT?: up to 20 files an answer, `"NAME.EXT",bytes,y-mm-dd`. `"",0,0`: none. */
export const PAGE = 20;
/** Files the unit runs from: MMEM:DEL refuses them (CardOps::unitFile, the types of WebStore::type83). */
export const unitFile = (name: string) => /\.(HTM|JS|CSS|WSM|WF2|TXT|VER|ICO)$|^(FONTS|PANEL)\.BIN$/i.test(name);

export interface UnitFile { name: string; bytes: number; date: string }
export function parseFiles(s: string): UnitFile[] {
  const f = fields(s.replace(/""/g, '"-"')), out: UnitFile[] = [];
  for (let i = 0; i + 2 < f.length; i += 3) if (f[i] !== '-') out.push({ name: f[i], bytes: Number(f[i + 1]), date: f[i + 2] });
  return out;
}
/** Every file, page after page. A page that is not full is the last. */
export async function allFiles(ask: (q: string) => Promise<string>, max = 500): Promise<UnitFile[]> {
  const out: UnitFile[] = [];
  while (out.length < max) {
    const p = parseFiles(await ask(out.length ? `MMEM:CAT? ${out.length}` : 'MMEM:CAT?'));
    out.push(...p);
    if (p.length < PAGE) break;
  }
  return out;
}
