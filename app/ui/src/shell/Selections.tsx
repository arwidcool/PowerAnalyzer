// Otii ideas 1 to 3 (mockup screens 40 to 42): the Selections panel with its Recordings mode and overlay, the bands and
// tags drawn over the plot, and the Battery life panel. Values come from the engine's statistics over every raw sample
// of the span (state/sel.ts statsFor), never from what is drawn.
import { noneTip } from '@/state/missing';
import { LossMarks } from './LossMarks';
import { useMemo, useState } from 'preact/hooks';
import { frameTick } from '@/state/stream';
import { tabs } from '@/state/capture';
import { copyText } from '@/state/clip';
import { showToast } from '@/state/ui';
import {
  sels, mainSel, activeSel, selMode, selCols, unitsAh, saveMain, removeSel, renameSel, statsFor, wholeOf, wholeName, viewOf, tabName, activeSpan, spanIn,
  ovPick, batt, logMark, toolSel, type Sel,
} from '@/state/sel';
import { alignDrag, addRef, removeRef, moveRef, showRef, refOf, refList, refsFull, triggerOffset, markOf } from '@/state/refs';
import { BudgetPanel } from './Budget';
import { BattCurve, cutPct, endText } from './BattCurve';
import { SelCard, dragEdge, spotOf, showSpan } from './SelTool';
import { COLS, DEFAULT_COLS, rowOf, changePct, pctText, tableText, batteryLife, type ColDef, type ColId, type SelRow, type SpanStats } from '@/state/selmath';
import { eng, engParts, span, num } from './format';
import { paneGeo, L as PL, R as PR } from './plot';
import { Fold } from './Fold';
import { analysis, useAnalysis } from '@/state/analysis';
import { manualOpen } from '@/state/battmath';
import { layout, fly } from './Dock';
import { bring, inColumn } from './Arrange';
import { pickSec, pickSide } from './SideTabs';
import { outs } from '@/state/popout';
import { prevRec } from '@/state/recname';

/** One value of the table, as text. */
export function cell(c: ColDef, r: SelRow, ah: boolean): string {
  const v = r[c.id];
  if (!isFinite(v)) return '-';
  if (c.unit === 's') return span(v);
  if (c.unit === 'Q') return ah ? eng(v / 3600, 'Ah', c.digits) : eng(v, 'C', c.digits);
  if (c.unit === 'E') return ah ? eng(v / 3600, 'Wh', c.digits) : eng(v, 'J', c.digits);
  return eng(v, c.unit, c.digits, r.fine);
}
/** Charge in the unit the monitor and Totals use. */
export const fmtQ = (q: number, d = 4) => (unitsAh.value ? eng(q / 3600, 'Ah', d) : eng(q, 'C', d));
export const fmtE = (e: number, d = 4) => (unitsAh.value ? eng(e / 3600, 'Wh', d) : eng(e, 'J', d));
export const partsQ = (q: number, d = 4) => (unitsAh.value ? engParts(q / 3600, 'Ah', d) : engParts(q, 'C', d));
export const partsE = (e: number, d = 4) => (unitsAh.value ? engParts(e / 3600, 'Wh', d) : engParts(e, 'J', d));

/** Focus and select a rename field once, when it appears. */
const focusIn = (el: HTMLInputElement | null) => { if (el && document.activeElement !== el) { el.focus(); el.select(); } };

const REC_COLORS = ['#4FA3FF', '#3DDC97', '#B07CFF', '#FFD23F', '#FF5A8A', '#FF6B00'];

interface Line { key: string; id: number | 'main' | null; name: string; color: string; row: SelRow; st: SpanStats | null; sel?: Sel }

/** A picked selection that is off the plot comes into view, with room around it. */
function bringIn(id: number | 'main') {
  const s = spotOf(id), v = s && viewOf(s.tab); if (!s || !v || (s.t1 > v[0] && s.t0 < v[1])) return;
  const w = Math.max(v[1] - v[0], (s.t1 - s.t0) * 1.4), m = (s.t0 + s.t1) / 2;
  showSpan(s.tab, m - w / 2, m + w / 2);
}

/** Selections panel, top of the Readings pane. `shown` is the recording on screen (0 is Live). */
export function SelPanel({ shown }: { shown: number }) {
  const mode = selMode.value, ah = unitsAh.value;
  const q = Math.floor(frameTick.value / 15);
  const cols = COLS.filter(c => selCols.value.includes(c.id));
  const all = sels.value, main = mainSel.value, act = activeSel.value, openTabs = tabs.value;
  const [pickCols, setPickCols] = useState(false);
  const [edit, setEdit] = useState<number | null>(null);
  const sp = activeSpan(shown);

  const lines = useMemo<Line[]>(() => {
    const rowAt = (t: [number, number] | null) => { const st = t ? statsFor(shown, t[0], t[1]) : null; return { row: rowOf(st), st }; };
    const out: Line[] = [
      { key: 'whole', id: null, name: wholeName(shown), color: '#666', ...rowAt(wholeOf(shown)) },
      { key: 'view', id: null, name: 'View', color: '#999', ...rowAt(viewOf(shown)) },
    ];
    if (main && main.tab === shown) out.push({ key: 'main', id: 'main', name: 'Selection', color: 'var(--accent)', ...rowAt([main.t0, main.t1]) });
    for (const s of all) if (s.tab === shown) out.push({ key: `s${s.id}`, id: s.id, name: s.name, color: s.color, ...rowAt([s.t0, s.t1]), sel: s });
    return out;
  }, [q, shown, all, main, openTabs]);

  const recs = useMemo(() => {
    if (mode !== 'rec' || !sp) return [];
    const ids = [0, ...openTabs.map(t => t.id)];
    return ids.map((id, i) => {
      const w = wholeOf(id), [a, b] = spanIn(sp, id), eps = 1e-9;
      const inside = !!w && a >= w[0] - eps && b <= w[1] + eps;
      const st = inside ? statsFor(id, a, b) : null;
      return { id, name: tabName(id), color: id === 0 ? 'var(--tr2)' : REC_COLORS[(i - 1) % REC_COLORS.length], row: rowOf(st), st, short: !!w && !inside };
    });
  }, [q, mode, sp?.tab, sp?.t0, sp?.t1, shown, openTabs, all]);

  const saveIt = () => { const s = saveMain(); if (s) showToast(`${s.name} saved.`, 1500, { kind: 'ok' }); };
  const copy = () => {
    const txt = mode === 'sel'
      ? tableText(['Name', ...cols.map(c => c.label)], lines.map(l => [l.name, ...cols.map(c => cell(c, l.row, ah))]))
      : tableText(['Recording', 'Mean I', 'Max I', 'Charge', 'Change'], recs.map(r => [r.name, ...recCells(r, recs, shown, ah)]));
    void copyText(txt).then(ok => ok && showToast('Table copied.', 1500, { kind: 'ok' }));
  };
  const hasMain = !!main && main.tab === shown;

  return (
    <>
    <div class="panel selp"><h2>Selections<span class="r"><span class="seg sm" role="tablist">
      <button class={mode === 'sel' ? 'on' : ''} onClick={() => (selMode.value = 'sel')}>Selections</button>
      <button class={mode === 'rec' ? 'on' : ''} onClick={() => (selMode.value = 'rec')}>Recordings</button></span></span></h2>
      {mode === 'sel' ? (
        <div class="selscroll"><table class="seltbl"><thead><tr><th>Name</th>{cols.map(c => <th key={c.id}>{c.label}</th>)}</tr></thead><tbody>
          {lines.map(l => (
            <tr key={l.key} title={noneTip(l.st)} class={sp && l.id !== null && sp.id === l.id ? 'act' : ''} onClick={() => { if (l.id !== null) { activeSel.value = l.id; toolSel.value = l.id; bringIn(l.id); } }}>
              <td class="nm"><i class="sw" style={`background:${l.color}`}></i>
                {edit === l.sel?.id && l.sel
                  ? <input class="rn" ref={focusIn} defaultValue={l.sel.name} onClick={e => e.stopPropagation()}
                      onBlur={e => { renameSel(l.sel!.id, (e.target as HTMLInputElement).value); setEdit(null); }}
                      onKeyDown={e => { if (e.key === 'Enter') (e.target as HTMLInputElement).blur(); if (e.key === 'Escape') setEdit(null); }} />
                  : <span title={l.sel ? 'Double-click to rename' : undefined} onDblClick={() => l.sel && setEdit(l.sel.id)}>{l.name}</span>}
                <LossMarks s={l.st} />
                {l.id !== null && <button class="selx" title="Delete" aria-label={`Delete ${l.name}`} onClick={e => { e.stopPropagation(); removeSel(l.id!); }}>×</button>}
              </td>
              {cols.map(c => <td key={c.id}>{cell(c, l.row, ah)}</td>)}
            </tr>))}
        </tbody></table></div>
      ) : (
        <>
          <div class="reccap">{sp ? `${sp.name} in each recording` : 'No span.'}</div>
          <div class="recbox"><table class="seltbl"><thead><tr><th>Recording</th><th>Mean I</th><th>Max I</th><th>Charge</th><th title="Charge against the recording on screen">Change</th></tr></thead><tbody>
            {recs.map(r => {
              const ref = recs.find(x => x.id === shown), pct = r.id === shown || !ref ? NaN : changePct(r.row.charge, ref.row.charge);
              const pick = (ovPick.value ?? prevRec(recs.map(x => x.id).filter(x => x), shown)) === r.id && r.id !== shown;
              return (
                <tr key={r.id} title={r.short ? 'Too short for this span.' : noneTip(r.st)} class={`${r.id === shown ? 'act' : ''} ${pick ? 'pick' : ''}`} onClick={() => { if (r.id !== shown) ovPick.value = r.id; }}>
                  <td class="nm"><i class="sw" style={`background:${r.color}`}></i><span>{r.name}</span><LossMarks s={r.st} /></td>
                  {recCells(r, recs, shown, ah).map((t, i) => <td key={i} class={i === 3 ? (Math.round(pct * 10) > 0 ? 'worse' : Math.round(pct * 10) < 0 ? 'better' : '') : ''}>{t}</td>)}
                </tr>);
            })}
          </tbody></table></div>
          <OverlayBtns shown={shown} recs={recs} />
        </>
      )}
      {mode === 'sel' && (
        <div class="selbtns">
          <button class="btn2 sm" disabled={!hasMain} title={hasMain ? 'Save the selection' : 'Drag on the plot first.'} onClick={saveIt}>+ Save selection</button>
          <span class="colwrap"><button class="btn2 sm" onClick={() => setPickCols(!pickCols)}>Columns</button>
            {pickCols && <ColPicker onClose={() => setPickCols(false)} />}</span>
          <button class="btn2 sm" onClick={copy}>Copy</button>
        </div>)}
      {mode === 'rec' && <div class="selbtns"><button class="btn2 sm" onClick={copy}>Copy</button></div>}
    </div>
    </>
  );
}

function recCells(r: { id: number; row: SelRow }, recs: { id: number; row: SelRow }[], shown: number, ah: boolean): string[] {
  const ref = recs.find(x => x.id === shown);
  const pct = r.id === shown || !ref ? NaN : changePct(r.row.charge, ref.row.charge);
  const C = (id: ColId) => cell(COLS.find(c => c.id === id)!, r.row, ah);
  return [C('meanI'), C('maxI'), C('charge'), pctText(pct)];
}

function ColPicker({ onClose }: { onClose: () => void }) {
  const on = selCols.value;
  const flip = (id: ColId) => {
    const next = on.includes(id) ? on.filter(x => x !== id) : [...on, id];
    if (next.length) selCols.value = next;
  };
  // Over everything, above its button: the panel it stands in is often low and cuts what it holds.
  const place = (e: HTMLDivElement | null) => {
    const b = e?.previousElementSibling?.getBoundingClientRect(), h = e?.ownerDocument.defaultView?.innerHeight;
    if (e && b && h) { e.style.left = `${b.left}px`; e.style.bottom = `${h - b.top + 4}px`; }
  };
  return (
    <div class="colpick" ref={place} onMouseLeave={onClose}>
      {COLS.map(c => <label key={c.id} class="chk"><i class={on.includes(c.id) ? 'on' : ''}>{on.includes(c.id) ? '✓' : ''}</i>
        <input type="checkbox" checked={on.includes(c.id)} onChange={() => flip(c.id)} />{c.label}</label>)}
      <button class="btn2 xs" onClick={() => { selCols.value = DEFAULT_COLS; }}>Default</button>
    </div>
  );
}

/** Overlay, Align by drag, Align on trigger. */
function OverlayBtns({ shown, recs }: { shown: number; recs: { id: number; name: string }[] }) {
  const src = ovPick.value !== null && ovPick.value !== shown && recs.some(r => r.id === ovPick.value) ? ovPick.value : prevRec(recs.map(r => r.id).filter(x => x), shown) ?? recs.find(r => r.id !== shown)?.id ?? null;
  const none = src === null || !recs.some(r => r.id === src), o = none ? undefined : refOf(src!), full = !o && refsFull();
  const trg = none ? null : triggerOffset(shown, src!);
  const no = none ? 'Open another recording.' : full ? 'Five references at most.' : '';
  const why = no || (markOf(shown) === null ? `No trigger point in ${tabName(shown)}.` : markOf(src!) === null ? `No trigger point in ${tabName(src!)}.` : '');
  const put = () => { ovPick.value = src; addRef(src!); showRef(src!, true); };
  return (
    <div class="selbtns">
      <button class={`btn2 sm ${o ? 'on' : ''}`} disabled={!!no} title={no || (o ? 'Overlay off' : 'Overlay on the plot')}
        onClick={() => { if (o) { removeRef(src!); if (!refList.value.length) alignDrag.value = false; } else put(); }}>Overlay</button>
      <button class={`btn2 sm ${alignDrag.value ? 'on' : ''}`} disabled={!!no} title={no || 'Drag on the plot to move the overlay'}
        onClick={() => { put(); alignDrag.value = !alignDrag.value; }}>Align by drag</button>
      <button class="btn2 sm" disabled={!!no || trg === null} title={no || trg === null ? why : 'First trigger points line up'}
        onClick={() => { put(); moveRef(src!, trg!); alignDrag.value = false; }}>Align on trigger</button>
    </div>
  );
}

/* ---------- bands and tags over the plot ---------- */

/** Saved selections and the main one as bands over a plot, a tag on every track, a strip along the top, and the log marker.
 *  `cv` is the plot's canvas (its pane tops place the tags). */
export function SelLayer({ cv, tab, t0, t1 }: { cv: HTMLCanvasElement | null; tab: number; t0: number; t1: number }) {
  const [edit, setEdit] = useState<number | null>(null);
  if (!cv || !(t1 > t0)) return null;
  const pw = cv.clientWidth - PL - PR;
  if (!(pw > 10)) return null;
  const geo = paneGeo(cv), x = (t: number) => PL + (t - t0) / (t1 - t0) * pw;
  const main = mainSel.value, mark = logMark.value;
  const items = [
    ...sels.value.filter(s => s.tab === tab).map(s => ({ id: s.id as number | 'main', name: s.name, color: s.color, t0: s.t0, t1: s.t1 })),
    ...(main && main.tab === tab ? [{ id: 'main' as const, name: 'Selection', color: 'var(--accent)', t0: main.t0, t1: main.t1 }] : []),
  ].filter(i => i.t1 > t0 && i.t0 < t1);
  if (!items.length && !(mark && mark.tab === tab)) return null;
  const tags = geo.length ? geo.map(g => g.top + 3) : [6];
  const grip = geo.length ? geo[0].top + geo[0].ph / 2 - 17 : 40, tool = toolSel.value;
  return (
    <>
    <div class="selayer">
      {items.length > 0 && <div class="selstrip">{items.map(i => { const a = Math.max(PL, x(i.t0)), b = Math.min(PL + pw, x(i.t1)); return <i key={i.id} style={`left:${a}px;width:${Math.max(1, b - a)}px;background:${i.color}`}></i>; })}</div>}
      {items.map(i => {
        const a = Math.max(PL, x(i.t0)), b = Math.min(PL + pw, x(i.t1));
        return (
          <div key={i.id} class={`selband ${i.id === 'main' ? 'main' : ''}`} style={`left:${a}px;width:${Math.max(1, b - a)}px;--c:${i.color}`}>
            {!(i.id === 'main' && tool === 'main') && tags.map((top, k) => (
              <span key={k} class="seltag" style={`top:${top}px`} onPointerDown={e => { e.stopPropagation(); toolSel.value = i.id; if (i.id !== 'main') activeSel.value = i.id; }} onDblClick={e => { e.stopPropagation(); if (i.id !== 'main') setEdit(i.id as number); }}>
                {edit === i.id && k === 0
                  ? <input class="rn" ref={focusIn} defaultValue={i.name} onBlur={e => { renameSel(i.id as number, (e.target as HTMLInputElement).value); setEdit(null); }}
                      onKeyDown={e => { if (e.key === 'Enter') (e.target as HTMLInputElement).blur(); if (e.key === 'Escape') setEdit(null); }} />
                  : <b>{i.name}</b>}
                {k === 0 && <span class="x" title="Delete" onClick={e => { e.stopPropagation(); removeSel(i.id); }}>x</span>}
              </span>))}
            {[0, 1].map(side => {
              const t = side ? i.t1 : i.t0;
              return t >= t0 && t <= t1 && (
                <span key={`e${side}`} class={`edge ${side ? 'r' : 'l'}`} data-side={side} onPointerDown={e => dragEdge(e as unknown as PointerEvent, cv, i.id, side as 0 | 1, t0, t1)}>
                  {tool === i.id && <span class="grip" style={`top:${grip}px`}></span>}
                </span>);
            })}
          </div>);
      })}
      {mark && mark.tab === tab && mark.t >= t0 && mark.t <= t1 && (
        <div class="logmark" style={`left:${x(mark.t)}px`}><span class="seltag">{mark.text}</span></div>)}
    </div>
    <SelCard cv={cv} tab={tab} t0={t0} t1={t1} />
    </>
  );
}

/* ---------- battery life ---------- */

const mean3 = (v: number) => String(+v.toPrecision(4));

/** Battery life: capacity, what the pulses on screen say, and the typed Active and Sleep parts. */
export function BatteryPanel({ shown, hand }: { shown: number; hand?: boolean }) {
  useAnalysis();
  const an = analysis.value, pulses = !!an && an.tab === shown && !an.why && an.grouped.groups.length > 0;
  const b = batt.value;
  const set = (p: Partial<typeof b>) => (batt.value = { ...b, ...p });
  const res = batteryLife({
    capacity: num(b.capacity), selfPct: num(b.selfPct), marginPct: num(b.margin),
    activeA: num(b.activeA) * 1e-3, activeS: num(b.activeT) * 1e-3, sleepA: num(b.sleepA) * 1e-6, sleepS: num(b.sleepT),
    cutPct: cutPct(Math.max(num(b.activeA) * 1e-3, num(b.sleepA) * 1e-6)),
  });
  const from = (part: 'active' | 'sleep') => {
    const sp = activeSpan(shown), st = sp ? statsFor(sp.tab, sp.t0, sp.t1) : null, r = rowOf(st);
    if (!sp || !isFinite(r.meanI) || !(r.dur > 0)) { showToast('No selection with data. Drag on the plot first.', 3000); return; }
    if (part === 'active') set({ activeA: mean3(r.charge / r.dur * 1e3), activeT: mean3(r.dur * 1e3) });
    else set({ sleepA: mean3(r.charge / r.dur * 1e6), sleepT: mean3(r.dur) });
  };
  const fld = (label: string, key: keyof typeof b, u: string) => (
    <div class="frow"><span>{label}</span><span class="fld"><input aria-label={label} value={b[key]} inputMode="decimal" onInput={e => set({ [key]: (e.target as HTMLInputElement).value } as Partial<typeof b>)} /><u>{u}</u></span></div>);
  const days = !res ? '-' : res.capped ? '>100' : res.days >= 10 ? String(Math.round(res.days)) : String(+res.days.toFixed(1));
  const act = res ? Math.round(res.activeShare * 100) : 0;
  if (hand) return (
    <div class="panel battp"><h2>Battery life</h2>
      <div class="kcard"><h4>Battery life<span>{b.capacity} mAh</span></h4>
        <div class="kbig">{days}<u>{res ? res.capped ? 'years' : days === '1' ? 'day' : 'days' : ''}</u></div>{res?.byCut && <div class="cutnote">{endText(res)}</div>}
        <div class="sharebar"><i style={`width:${res ? act : 0}%;background:var(--tr3)`}></i><i style={`width:${res ? 100 - act : 0}%;background:#B07CFF`}></i></div>
        <div class="sharelab"><span>Active {res ? `${act} %` : '-'}</span><span>Sleep {res ? `${100 - act} %` : '-'}</span></div>
        <div class="kv" style="margin-top:8px"><span>Mean</span><b>{res ? eng(res.meanA, 'A', 4) : '-'}</b><span>Per day</span><b>{res ? eng(res.perDay / 1000, 'Ah', 3) : '-'}</b></div></div>
      <h4 class="bsubh">Active<button class="btn2 sm" title="Mean current and time of the active selection" onClick={() => from('active')}>From selection</button></h4>
      {fld('Mean current', 'activeA', 'mA')}{fld('Time', 'activeT', 'ms')}
      <h4 class="bsubh">Sleep<button class="btn2 sm" title="Mean current and time of the active selection" onClick={() => from('sleep')}>From selection</button></h4>
      {fld('Mean current', 'sleepA', 'µA')}{fld('Time', 'sleepT', 's')}
    </div>
  );
  return (
    <div class="panel battp"><h2>Battery life</h2>
      <BudgetPanel shown={shown} mid={<><h4 class="bsubh">Battery</h4>{fld('Capacity', 'capacity', 'mAh')}{fld('Self discharge', 'selfPct', '%/mo')}{fld('Margin', 'margin', '%')}<BattCurve /></>} />
    </div>
  );
}

/** Command "Battery life": the panel where the layout has it, slid out from its edge, or brought back when it is hidden. */
export function showBattery() {
  if (inColumn('battlife', 'right') && layout.value.side.p === 'rail' && !outs.value.side) { pickSide('Battery'); fly.value = { k: 'side', sec: 'Battery' }; return; }
  bring('battlife'); pickSide('Battery');
  setTimeout(() => { for (const d of [document, ...Object.values(outs.value).map(w => w?.document)]) d?.querySelector('.battp')?.scrollIntoView({ block: 'start' }); }, 60);
}
