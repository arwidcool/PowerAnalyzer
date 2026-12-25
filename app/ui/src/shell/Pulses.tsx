// Pulse finder (screen 59): the dock tab. Pulses above a level in the part on screen, grouped by shape, with the rest
// between them. Previous and Next select one pulse on the plot, Overlay draws every pulse of a type on top of each other.
import { useEffect, useRef, useState } from 'preact/hooks';
import { analysis, level, namesOf, renameGroup, pickedGroup, pulsesUsed, refreshAnalysis, type Analysis } from '@/state/analysis';
import { mainSel, originOf, toolSel } from '@/state/sel';
import { hold } from '@/state/view';
import { copyText } from '@/state/clip';
import { showToast } from '@/state/ui';
import { tableText } from '@/state/selmath';
import { eng, span, numIn } from './format';
import { fmtQ } from './Selections';
import { colorOf, SLEEP_COLOR } from './Budget';
import { css } from './plot';
import { showSpan } from './SelTool';
import type { Pulse } from '@/state/pulses';
import { PulseList, savePulses } from './PulseList';
import { Seg } from './LogicParts';

const pct = (x: number) => (isFinite(x) ? `${Math.round(x * 100)} %` : '-');
const secs = (v: number) => (isFinite(v) ? eng(v, 's', 4) : '-');

/** Focus a field as it appears (the autofocus attribute works once a page). */
const takeFocus = (e: HTMLInputElement | null) => { if (e && !e.dataset.had) { e.dataset.had = '1'; e.focus(); e.select(); } };

function LevelFld() {
  const shown = String(+(level.value * 1e6).toPrecision(4));
  const [txt, setTxt] = useState(shown), [bad, setBad] = useState(false);
  useEffect(() => setTxt(shown), [shown]);
  const keep = () => {
    const v = numIn(txt, 'µA') * 1e-6;
    if (!(v > 0)) { setBad(true); return; }
    setBad(false); level.value = v; refreshAnalysis(true);
  };
  return (
    <span class={`fld ${bad ? 'bad' : ''}`}><input value={txt} aria-label="Pulses above" onInput={e => { setTxt((e.target as HTMLInputElement).value); setBad(false); }}
      onBlur={keep} onKeyDown={e => { if (e.key === 'Enter') (e.target as HTMLInputElement).blur(); if (e.key === 'Escape') { setTxt(shown); setBad(false); } }} /><u>µA</u></span>
  );
}

/** Select the pulse of the picked type before or after the selected one. */
function step(a: Analysis, dir: 1 | -1) {
  const list = a.found.pulses.filter(p => p.group === pickedGroup.value);
  if (!list.length) return;
  const m = mainSel.value, at = m && m.tab === a.tab ? (m.t0 + m.t1) / 2 : dir > 0 ? -Infinity : Infinity;
  const p = dir > 0 ? list.find(x => (x.t0 + x.t1) / 2 > at + 1e-9) ?? list[0] : [...list].reverse().find(x => (x.t0 + x.t1) / 2 < at - 1e-9) ?? list[list.length - 1];
  goPulse(a, p);
}
function goPulse(a: Analysis, p: Pulse) {
  const pad = Math.max(p.len * 0.2, a.rowDur);
  if (a.tab === 0) hold.value = true;
  mainSel.value = { tab: a.tab, t0: p.t0 - pad, t1: p.t1 + pad, o: originOf(a.tab) };
  toolSel.value = 'main';
  if (p.t0 < a.t0 || p.t1 > a.t1) showSpan(a.tab, p.t0 - (a.t1 - a.t0) / 2, p.t0 + (a.t1 - a.t0) / 2);
}

export function PulsesPanel() {
  const a = analysis.value;
  const [edit, setEdit] = useState<number | null>(null);
  const [over, setOver] = useState<number | null>(null), [each, setEach] = useState(false);
  useEffect(() => { pulsesUsed.value = true; refreshAnalysis(true); }, []);
  const g = a?.grouped, nm = a ? namesOf(a) : [];
  const pick = Math.min(pickedGroup.value, Math.max(0, (g?.groups.length ?? 1) - 1));
  useEffect(() => { if (pick !== pickedGroup.value) pickedGroup.value = pick; }, [pick]);
  const msg = !a ? 'No data.' : a.why ?? (!g!.groups.length ? (a.found.pulses.length ? 'No whole pulse in view.' : `No pulse above ${eng(level.value, 'A', 3)}.`) : null);
  const copy = () => {
    if (!a || !g) return;
    const rows = g.groups.map((x, i) => [nm[i], String(x.count), secs(x.every), secs(x.len), eng(x.peak, 'A', 4), fmtQ(x.qEach), pct(x.share)]);
    if (g.cut.count) rows.push(['Cut at the edges', String(g.cut.count), '-', secs(g.cut.len), '-', `${fmtQ(g.cut.q)} total`, pct(a.found.q > 0 ? g.cut.q / a.found.q : NaN)]);
    rows.push(['Sleep between', '-', '-', secs(g.rest.t), '-', `${fmtQ(g.rest.q)} total`, pct(g.rest.share)]);
    void copyText(tableText(['Pulse', 'Count', 'Every', 'Length', 'Peak', 'Charge each', 'Share'], rows)).then(ok => ok && showToast('Table copied.', 1500, { kind: 'ok' }));
  };
  const sw = (c: string) => <i class="sw3" style={`background:${c}`}></i>;
  return (
    <div class="pulses">
      {each && a && !a.why && a.found.pulses.length > 0 ? <PulseList a={a} onPick={p => goPulse(a, p)} /> : <div class="ptable">
        <table class="dtbl"><thead><tr><th>Pulse</th><th>Count</th><th>Every</th><th>Length</th><th>Peak</th><th>Charge each</th><th>Share</th></tr></thead><tbody>
          {!msg && g!.groups.map((x, i) => (
            <tr key={i} class={i === pick ? 'on' : ''} onClick={() => (pickedGroup.value = i)}>
              <td>{sw(colorOf(i))}{edit === i
                ? <input class="rn" ref={takeFocus} defaultValue={nm[i]} aria-label="Pulse name" onBlur={e => { renameGroup(a!, i, (e.target as HTMLInputElement).value); setEdit(null); }}
                    onKeyDown={e => { if (e.key === 'Enter') (e.target as HTMLInputElement).blur(); if (e.key === 'Escape') setEdit(null); }} />
                : <span title="Double-click to rename" onDblClick={() => setEdit(i)}>{nm[i]}</span>}
                {x.lost > 0 && <em class="lostmk">{x.lost} lost</em>}</td>
              <td>{x.count}</td><td>{secs(x.every)}</td><td>{secs(x.len)}</td><td>{eng(x.peak, 'A', 4, a!.stats?.fine)}</td><td>{fmtQ(x.qEach)}</td><td>{pct(x.share)}</td>
            </tr>))}
          {!msg && g!.cut.count > 0 && <tr><td>{sw('var(--faint)')}Cut at the edges</td><td>{g!.cut.count}</td><td>-</td><td>{secs(g!.cut.len)}</td><td>-</td><td>{fmtQ(g!.cut.q)} total</td><td>{pct(g!.cut.q / a!.found.q)}</td></tr>}
          {!msg && <tr><td>{sw(SLEEP_COLOR)}Sleep between</td><td>-</td><td>-</td><td>{secs(g!.rest.t)}</td><td>-</td><td>{fmtQ(g!.rest.q)} total</td><td>{pct(g!.rest.share)}</td></tr>}
          {msg && <tr><td colSpan={7} class="mut">{msg}</td></tr>}
          {!msg && a!.found.lost > 0 && <tr><td colSpan={7} class="bad">{a!.found.lost} samples lost in view.</td></tr>}
        </tbody></table>
      </div>}
      <div class="pfoot"><span class="mut">Pulses above</span><LevelFld />
        <button class="btn2 sm" disabled={!!msg} onClick={() => step(a!, -1)}>Previous</button>
        <button class="btn2 sm" disabled={!!msg} onClick={() => step(a!, 1)}>Next</button>
        <button class="btn2 sm" disabled={!!msg} onClick={() => setOver(pick)}>Overlay all {msg ? '' : nm[pick].toLowerCase()} pulses</button>
        <button class="btn2 sm" disabled={!!msg} onClick={copy}>Copy</button>
        <button class="btn2 sm" disabled={!a?.found.pulses.length} onClick={() => void savePulses(a!)}>Export CSV</button>
        <span class="r"><Seg v={each ? 'e' : 'g'} label="Rows" opts={[['g', 'Types'], ['e', 'Each']]} set={v => setEach(v === 'e')} /></span>
      </div>
      {over !== null && a && !msg && <Overlay a={a} group={over} name={nm[over] ?? ''} onClose={() => setOver(null)} />}
    </div>
  );
}

/** Every pulse of one type from its start, one line each: the row maxima. */
function Overlay({ a, group, name, onClose }: { a: Analysis; group: number; name: string; onClose: () => void }) {
  const ref = useRef<HTMLCanvasElement>(null);
  const list = a.found.pulses.filter(p => p.group === group);
  useEffect(() => {
    const cv = ref.current; if (!cv) return;
    const w = cv.clientWidth, h = cv.clientHeight, k = window.devicePixelRatio || 1;
    cv.width = w * k; cv.height = h * k;
    const c = cv.getContext('2d')!; c.setTransform(k, 0, 0, k, 0, 0);
    const L = 64, B = 22, T = 6, R = 10;
    const len = list.reduce((n, p) => Math.max(n, p.len), 0), top = list.reduce((n, p) => Math.max(n, p.peak), 0) * 1.08;
    c.font = '500 10px Barlow, sans-serif'; c.fillStyle = css('--muted'); c.strokeStyle = css('--rule'); c.lineWidth = 1;
    c.textAlign = 'right'; c.textBaseline = 'middle';
    for (let i = 0; i <= 4; i++) {
      const y = T + (h - T - B) * (1 - i / 4);
      c.beginPath(); c.moveTo(L, Math.round(y) + 0.5); c.lineTo(w - R, Math.round(y) + 0.5); c.stroke();
      c.fillText(eng(top * i / 4, 'A', 3), L - 6, y);
    }
    c.textAlign = 'center';
    for (let i = 0; i <= 5; i++) c.fillText(span(len * i / 5), Math.min(w - R - 16, L + (w - L - R) * i / 5), h - B / 2);
    c.strokeStyle = colorOf(group); c.globalAlpha = list.length > 8 ? 0.35 : 0.7;
    for (const p of list) {
      c.beginPath();
      for (let i = p.i0; i <= p.i1; i++) {
        const x0 = L + (a.rows.t[i] - p.t0) / len * (w - L - R), x1 = L + (a.rows.t[i] - p.t0 + a.rowDur) / len * (w - L - R);
        const y = T + (h - T - B) * (1 - Math.max(0, a.rows.amax[i]) / top);
        if (i === p.i0) c.moveTo(x0, y); else c.lineTo(x0, y);
        c.lineTo(x1, y);
      }
      c.stroke();
    }
    c.globalAlpha = 1;
  }, [a, group]);
  useEffect(() => {
    const key = (e: KeyboardEvent) => { if (e.key === 'Escape') { e.stopPropagation(); onClose(); } };
    addEventListener('keydown', key, true); return () => removeEventListener('keydown', key, true);
  }, []);
  return (
    <div class="povl" role="dialog" aria-label="Overlay">
      <div class="hd">{name}<span class="r">{list.length} pulses</span><button class="btn2 sm" onClick={onClose}>Close</button></div>
      <canvas ref={ref}></canvas>
    </div>
  );
}
