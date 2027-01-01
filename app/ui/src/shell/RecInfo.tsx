// Recording info (mockup screen 51): what the recording's header and counters hold, and an editable note.
// A row the header does not hold shows "-" (see the gaps list in docs/history/app/ARC-REC-REPORT.md).
import { samplesOf } from '../state/samplecount';
import { useState } from 'preact/hooks';
import { tabs } from '@/state/capture';
import { SPS } from '@/state/stream';
import { copyText } from '@/state/clip';
import { setNote } from '@/state/recedit';
import { infoFor, renameFor } from '@/state/arcui';
import { showToast } from '@/state/ui';
import { eng } from './format';
import { calText, rangeText } from '@/state/rechead';
import { startedOf } from '@/state/clocktext';
import { Pop, anchorOf } from './ArcPop';

const p2 = (n: number) => String(n).padStart(2, '0');
export function when(iso: string | undefined): string {
  const d = iso ? new Date(iso) : null;
  return d && !isNaN(+d) ? `${d.getFullYear()}-${p2(d.getMonth() + 1)}-${p2(d.getDate())} ${p2(d.getHours())}:${p2(d.getMinutes())}:${p2(d.getSeconds())}` : '-';
}
export function longSpan(s: number): string {
  if (!isFinite(s) || s < 0) return '-';
  if (s < 1) return `${+(s * 1e3).toPrecision(3)} ms`;
  if (s < 60) return `${+s.toFixed(2)} s`;
  const n = Math.round(s), h = Math.floor(n / 3600), m = Math.floor((n % 3600) / 60), r = n % 60;
  return h ? `${h} h ${m} min ${r} s` : `${m} min ${r} s`;
}
export const rateText = (r: number) => (r >= 1000 ? `${+(r / 1000).toPrecision(4)} kSPS` : `${r} SPS`);
/** A recording that holds its raw samples is at the unit's rate, whatever its rows are. */
export const sampleRate = (c: { source: unknown; rate: number }) => (c.source || c.rate >= SPS ? SPS : c.rate);
const mb = (b: number) => (b >= 1e9 ? `${(b / 1e9).toFixed(2)} GB` : `${(b / 1e6).toFixed(b < 1e7 ? 1 : 0)} MB`);

export function RecInfo() {
  const id = infoFor.value;
  const tab = id === null ? null : tabs.value.find(t => t.id === id);
  const [, bump] = useState(0);
  if (!tab) return null;
  const c = tab.cap, h = c.header;
  const lost = c.counters[4], skip = c.counters[8];
  const files = h?.parts ?? 1, size = (c.source ?? c.rowFile)?.size ?? null;
  const out = h && h.setV !== null && h.setV !== undefined ? `${eng(h.setV, 'V', 5)}${h.mode ? `, ${h.mode}` : ''}${h.limitA ? `, limit ${eng(h.limitA, 'A', 3)}` : ''}` : '-';
  const rows: [string, string, string?][] = [
    ['Started', when(startedOf(h))],
    ['Length', longSpan(c.t1 - c.t0)],
    ['Sample rate', c.means ? `${rateText(c.means.rate)}, mean, min and max, no raw samples` : rateText(sampleRate(c)) + (!c.source && c.rate < SPS ? ' (steps of mean, min, max)' : '')],
    ['Samples', samplesOf(c)],
    ['Lost', isFinite(lost) ? String(lost) : '-', lost ? 'err' : 'ok'],
    ['Skipped', isFinite(skip) ? String(skip) : '-', skip ? 'warn' : 'ok'],
    ['Not measured', isFinite(c.counters[9]) ? String(c.counters[9]) : '-'],
    ['Parts', size === null ? '-' : `${files} file${files === 1 ? '' : 's'}, ${mb(size)}`],
    ['Unit', h?.unit || '-'],
    ['Firmware', h?.firmware ?? '-'],
    ['Calibration', calText(h)],
    ['Output', out],
    ['Range', rangeText(h)],
    ['Readings', c.uncorrected ? 'Uncorrected' : 'Corrected', c.uncorrected ? 'err' : 'ok'],
  ];
  const copy = () => void copyText(`${c.name}\n${rows.map(([k, v]) => `${k}\t${v}`).join('\n')}\nNote\t${c.note}`).then(ok => ok && showToast('Info copied.', 1800, { kind: 'ok' }));
  return (
    <Pop anchor={anchorOf(tab.id)} w={460} onClose={() => (infoFor.value = null)} label="Recording info">
      <div class="hd">{c.name}<span class="r"><button class="btn2 sm" onClick={() => { renameFor.value = tab.id; infoFor.value = null; }}>Rename</button><button class="btn2 sm" onClick={copy}>Copy</button></span></div>
      <div class="arc-kv">
        {rows.map(([k, v, cls]) => <><span>{k}</span><b class={cls ?? ''}>{v}</b></>)}
        <span>Note</span>
        <b><span class="fld" style="width:100%"><input aria-label="Note" value={c.note} placeholder="Add a note" maxLength={300}
          onInput={e => { setNote(tab.id, (e.target as HTMLInputElement).value); bump(n => n + 1); }}
          onKeyDown={e => { if (e.key === 'Enter') (e.target as HTMLInputElement).blur(); }} /></span></b>
      </div>
    </Pop>
  );
}
