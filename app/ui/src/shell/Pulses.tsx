// Pulse finder (screen 59): the dock tab. Pulses above a level in the part on screen, grouped by shape, with the rest
// between them. Previous and Next select one pulse on the plot, Overlay draws every pulse of a type on top of each other.
import { nSamples } from '@/state/samplecount';
import { useEffect, useRef, useState } from 'preact/hooks';
import { analysis, level, levelAuto, namesOf, renameGroup, pickedGroup, pulsesUsed, refreshAnalysis, type Analysis } from '@/state/analysis';
import { mainSel, originOf, toolSel } from '@/state/sel';
import { hold } from '@/state/view';
import { copyText } from '@/state/clip';
import { showToast } from '@/state/ui';
import { tableText } from '@/state/selmath';
import { eng, span, numIn } from './format';
import { fmtQ } from './Selections';
import { colorOf, SLEEP_COLOR, SHARE_TIP } from './Budget';
import { readPulses } from '@/state/pulseraw';
import { tracePoints } from '@/state/overlaytrace';
import { css } from './plot';
import { showSpan } from './SelTool';
import { countOf, type Pulse } from '@/state/pulses';
import { PulseList, savePulses } from './PulseList';
import { Seg } from './LogicParts';
import { meanOf } from '@/state/pulses';

const pct = (x: number) => (isFinite(x) ? `${Math.round(x * 100)} %` : '-');
const many = (n: number, word: string) => `${n} ${word}${n === 1 ? '' : 's'}`;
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
    setBad(false); if (txt === shown) return;
    levelAuto.value = false; level.value = v; refreshAnalysis(true);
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
  // The live view has moved on since the pulses were looked for: up to a tenth of it at the left
  const past = a.tab === 0 ? (a.t1 - a.t0) / 10 : 0;
  if (p.t0 < a.t0 + past || p.t1 > a.t1) showSpan(a.tab, p.t0 - (a.t1 - a.t0) / 2, p.t0 + (a.t1 - a.t0) / 2);
}

export function PulsesPanel({ side = false }: { side?: boolean }) {
  const a = analysis.value;
  const [edit, setEdit] = useState<number | null>(null);
  const [over, setOver] = useState<number | null>(null), [each, setEach] = useState(false);
  useEffect(() => { pulsesUsed.value = true; refreshAnalysis(true); }, []);
  const g = a?.grouped, nm = a ? namesOf(a) : [];
  const pick = Math.min(pickedGroup.value, Math.max(0, (g?.groups.length ?? 1) - 1));
  useEffect(() => { if (pick !== pickedGroup.value) pickedGroup.value = pick; }, [pick]);
  const msg = !a ? 'No data.' : a.why ?? (!g!.groups.length ? (countOf(a.found) ? 'No whole pulse in view.' : `No pulse above ${eng(level.value, 'A', 3)}.`) : null);
  const copy = () => {
    if (!a || !g) return;
    const rows = g.groups.map((x, i) => [nm[i], String(x.count), secs(x.every), secs(x.len), eng(meanOf(x.qEach, x.len), 'A', 3), eng(x.peak, 'A', 4), fmtQ(x.qEach), pct(x.share)]);
    if (g.cut.count) rows.push(['Cut at the edges', String(g.cut.count), '-', secs(g.cut.len), '-', '-', `${fmtQ(g.cut.q)} total`, pct(g.cut.share)]);
    rows.push(['Sleep between', '-', '-', secs(g.rest.t), eng(meanOf(g.rest.q, g.rest.t), 'A', 3), '-', `${fmtQ(g.rest.q)} total`, pct(g.rest.share)]);
    void copyText(tableText(['Pulse', 'Count', 'Every', 'Length', 'Mean', 'Peak', 'Charge each', 'Share'], rows)).then(ok => ok && showToast('Table copied.', 1500, { kind: 'ok' }));
  };
  const sw = (c: string) => <i class="sw3" style={`background:${c}`}></i>;
  if (side) {
    const bar = (v: number, c: string) => <div class="pshare" title={SHARE_TIP}><i><em style={`width:${Math.max(1, v * 100)}%;background:${c}`} /></i><b>{pct(v)}</b></div>, kv = (k: string, v: string) => <div><small>{k}</small><b>{v}</b></div>;
    const fine = a?.stats?.fine;
    return (
      <div class="pulses pside">
        <div class="phd"><Seg v={each ? 'e' : 'g'} label="Rows" opts={[['g', 'Types'], ['e', 'Each']]} set={v => setEach(v === 'e')} />
          <span class="r"><button class="btn2 sm" disabled={!!msg} title="Previous pulse" onClick={() => step(a!, -1)}>Previous</button><button class="btn2 sm" disabled={!!msg} title="Next pulse" onClick={() => step(a!, 1)}>Next</button></span></div>
        {each && a && !a.why && countOf(a.found) > 0 ? <PulseList a={a} onPick={p => goPulse(a, p)} /> : <div class="pcards">
          {msg && <div class="kcard mut">{msg}</div>}
          {!msg && g!.groups.map((x, i) => (
            <div key={i} role="button" tabIndex={0} class={`kcard pcard ${i === pick ? 'on' : ''}`} style={`--c:${colorOf(i)}`} onClick={() => (pickedGroup.value = i)}>
              <h4>{sw(colorOf(i))}{edit === i
                ? <input class="rn" ref={takeFocus} defaultValue={nm[i]} aria-label="Pulse name" onBlur={e => { renameGroup(a!, i, (e.target as HTMLInputElement).value); setEdit(null); }} onKeyDown={e => { if (e.key === 'Enter') (e.target as HTMLInputElement).blur(); if (e.key === 'Escape') setEdit(null); }} />
                : <b title="Double-click to rename" onDblClick={() => setEdit(i)}>{nm[i]}</b>}<span>{many(x.count, 'time')}{isFinite(x.every) ? `, every ${secs(x.every)}` : ''}{x.lost > 0 && <em class="lostmk"> {x.lost} lost</em>}</span></h4>
              {bar(x.share, colorOf(i))}
              <div class="pkv">{kv('Peak', eng(x.peak, 'A', 4, fine))}{kv('Mean', eng(meanOf(x.qEach, x.len), 'A', 3))}{kv('Length', secs(x.len))}{kv('Charge each', fmtQ(x.qEach))}</div>
            </div>))}
          {!msg && <div class="kcard pcard" style={`--c:${SLEEP_COLOR}`}><h4>{sw(SLEEP_COLOR)}<b>Sleep between</b><span>{secs(g!.rest.t)}</span></h4>{bar(g!.rest.share, SLEEP_COLOR)}<div class="pkv">{kv('Mean', eng(meanOf(g!.rest.q, g!.rest.t), 'A', 3))}{kv('Charge', fmtQ(g!.rest.q))}</div></div>}
          {!msg && g!.cut.count > 0 && <div class="kcard pcard cutc"><h4>{sw('var(--faint)')}<b>Cut at the edges</b><span>{g!.cut.count}, {fmtQ(g!.cut.q)}</span></h4></div>}
          {!msg && a!.found.lost > 0 && <div class="kcard bad">{nSamples(a!.found.lost)} lost in view.</div>}
        </div>}
        <div class="frow plev"><span>Pulses above</span><span class="r"><LevelFld /><button class={`btn2 sm ${levelAuto.value ? 'on' : ''}`} aria-pressed={levelAuto.value} title={levelAuto.value ? 'The level follows the signal' : 'Let the level follow the signal'} onClick={() => { levelAuto.value = !levelAuto.value; refreshAnalysis(true); }}>Auto</button></span></div>
        <div class="kbtns"><button class="btn2 sm" disabled={!!msg} title={msg ? undefined : `Every ${nm[pick]} on one graph`} onClick={() => setOver(pick)}>Overlay</button><button class="btn2 sm" disabled={!!msg} onClick={copy}>Copy</button><button class="btn2 sm" disabled={!a || !countOf(a.found)} onClick={() => void savePulses(a!)}>Export CSV</button></div>
        {over !== null && a && !msg && <Overlay a={a} group={over} name={nm[over] ?? ''} onClose={() => setOver(null)} />}
      </div>
    );
  }
  return (
    <div class="pulses">
      {each && a && !a.why && countOf(a.found) > 0 ? <PulseList a={a} onPick={p => goPulse(a, p)} /> : <div class="ptable">
        <table class="dtbl"><thead><tr><th>Pulse</th><th>Count</th><th>Every</th><th>Length</th><th>Mean</th><th>Peak</th><th>Charge each</th><th title={SHARE_TIP}>Share</th></tr></thead><tbody>
          {!msg && g!.groups.map((x, i) => (
            <tr key={i} class={i === pick ? 'on' : ''} onClick={() => (pickedGroup.value = i)}>
              <td>{sw(colorOf(i))}{edit === i
                ? <input class="rn" ref={takeFocus} defaultValue={nm[i]} aria-label="Pulse name" onBlur={e => { renameGroup(a!, i, (e.target as HTMLInputElement).value); setEdit(null); }}
                    onKeyDown={e => { if (e.key === 'Enter') (e.target as HTMLInputElement).blur(); if (e.key === 'Escape') setEdit(null); }} />
                : <span title="Double-click to rename" onDblClick={() => setEdit(i)}>{nm[i]}</span>}
                {x.lost > 0 && <em class="lostmk">{x.lost} lost</em>}</td>
              <td>{x.count}</td><td>{secs(x.every)}</td><td>{secs(x.len)}</td><td>{eng(meanOf(x.qEach, x.len), 'A', 3)}</td><td>{eng(x.peak, 'A', 4, a!.stats?.fine)}</td><td>{fmtQ(x.qEach)}</td><td>{pct(x.share)}</td>
            </tr>))}
          {!msg && g!.cut.count > 0 && <tr><td>{sw('var(--faint)')}Cut at the edges</td><td>{g!.cut.count}</td><td>-</td><td>{secs(g!.cut.len)}</td><td>-</td><td>-</td><td>{fmtQ(g!.cut.q)} total</td><td>{pct(g!.cut.share)}</td></tr>}
          {!msg && <tr><td>{sw(SLEEP_COLOR)}Sleep between</td><td>-</td><td>-</td><td>{secs(g!.rest.t)}</td><td>{eng(meanOf(g!.rest.q, g!.rest.t), 'A', 3)}</td><td>-</td><td>{fmtQ(g!.rest.q)} total</td><td>{pct(g!.rest.share)}</td></tr>}
          {msg && <tr><td colSpan={8} class="mut">{msg}</td></tr>}
          {!msg && a!.found.lost > 0 && <tr><td colSpan={8} class="bad">{nSamples(a!.found.lost)} lost in view.</td></tr>}
        </tbody></table>
      </div>}
      <div class="pfoot"><span class="mut">Pulses above</span><LevelFld />
        <button class={`btn2 sm ${levelAuto.value ? 'on' : ''}`} aria-pressed={levelAuto.value} title={levelAuto.value ? 'The level follows the signal' : 'Let the level follow the signal'} onClick={() => { levelAuto.value = !levelAuto.value; refreshAnalysis(true); }}>Auto</button>
        <button class="btn2 sm" disabled={!!msg} onClick={() => step(a!, -1)}>Previous</button>
        <button class="btn2 sm" disabled={!!msg} onClick={() => step(a!, 1)}>Next</button>
        <button class="btn2 sm" disabled={!!msg} onClick={() => setOver(pick)}>Overlay {msg ? '' : nm[pick]}</button>
        <button class="btn2 sm" disabled={!!msg} onClick={copy}>Copy</button>
        <button class="btn2 sm" disabled={!a || !countOf(a.found)} onClick={() => void savePulses(a!)}>Export CSV</button>
        <span class="r"><Seg v={each ? 'e' : 'g'} label="Rows" opts={[['g', 'Types'], ['e', 'Each']]} set={v => setEach(v === 'e')} /></span>
      </div>
      {over !== null && a && !msg && <Overlay a={a} group={over} name={nm[over] ?? ''} onClose={() => setOver(null)} />}
    </div>
  );
}

/** Every pulse of one type from its start, one line each, every raw sample of it. */
function Overlay({ a, group, name, onClose }: { a: Analysis; group: number; name: string; onClose: () => void }) {
  const ref = useRef<HTMLCanvasElement>(null);
  // the pulses as they are when it opens: a live view counts again twice a second
  const [at] = useState(() => ({ a, list: a.found.pulses.filter(p => p.group === group) })), list = at.list;
  const got = useRef(new Map<Pulse, Float64Array | null>()), [n, setN] = useState(0);
  useEffect(() => {
    let on = true, last = 0;
    void readPulses(at.a.tab, list, at.a.rowDur, at.a.level, (p, v) => { got.current.set(p, v); const now = performance.now(); if (now - last > 200 || got.current.size === list.length) { last = now; setN(got.current.size); } }, () => on);
    return () => { on = false; };
  }, []);
  // Without the raw samples of a pulse its rows stand for it.
  const gone = [...got.current.values()].filter(v => v === null).length;
  useEffect(() => {
    const cv = ref.current; if (!cv) return;
    const w = cv.clientWidth, h = cv.clientHeight, k = window.devicePixelRatio || 1;
    cv.width = w * k; cv.height = h * k;
    const c = cv.getContext('2d')!; c.setTransform(k, 0, 0, k, 0, 0);
    const L = 64, B = 22, T = 6, R = 10;
    const len = list.reduce((m, p) => Math.max(m, p.len), 0);
    let top = list.reduce((m, p) => Math.max(m, p.peak), 0), low = 0;
    for (const v of got.current.values()) if (v) for (const x of v) { if (x > top) top = x; if (x < low) low = x; }
    top *= 1.08; low *= 1.08;
    const py = (x: number) => T + (h - T - B) * (1 - (x - low) / (top - low || 1));
    c.font = '500 10px Barlow, sans-serif'; c.fillStyle = css('--muted'); c.strokeStyle = css('--rule'); c.lineWidth = 1;
    c.textAlign = 'right'; c.textBaseline = 'middle';
    for (let i = 0; i <= 4; i++) {
      const x = low + (top - low) * i / 4, y = py(x);
      c.beginPath(); c.moveTo(L, Math.round(y) + 0.5); c.lineTo(w - R, Math.round(y) + 0.5); c.stroke();
      c.fillText(eng(x, 'A', 3), L - 6, y);
    }
    c.textAlign = 'center';
    for (let i = 0; i <= 5; i++) c.fillText(span(len * i / 5), Math.min(w - R - 16, L + (w - L - R) * i / 5), h - B / 2);
    c.strokeStyle = colorOf(group); c.globalAlpha = list.length > 8 ? 0.35 : 0.7;
    const wide = w - L - R, total = Math.max(1, len * 400_000);
    for (const p of list) {
      const v = got.current.get(p);
      if (v === undefined) continue;
      c.beginPath();
      if (v) {
        let up = false;
        for (const [i, x] of tracePoints(v, total, wide * k)) {
          if (x !== x) { up = false; continue; }
          const px = L + i / total * wide;
          if (up) c.lineTo(px, py(x)); else c.moveTo(px, py(x));
          up = true;
        }
      } else {
        for (let i = p.i0; i <= p.i1; i++) {
          const x0 = L + (at.a.rows.t[i] - p.t0) / len * wide, y = py(at.a.rows.amax[i]);
          if (i === p.i0) c.moveTo(x0, y); else c.lineTo(x0, y);
          c.lineTo(x0 + at.a.rowDur / len * wide, y);
        }
      }
      c.stroke();
    }
    c.globalAlpha = 1;
  }, [n, group]);
  useEffect(() => {
    const key = (e: KeyboardEvent) => { if (e.key === 'Escape') { e.stopPropagation(); onClose(); } };
    addEventListener('keydown', key, true); return () => removeEventListener('keydown', key, true);
  }, []);
  return (
    <div class="povl" role="dialog" aria-label="Overlay">
      <div class="hd">{name}<span class="r">{n < list.length ? `${n} of ${list.length}` : many(list.length, 'pulse')}{gone > 0 ? `, ${gone} without raw samples` : ''}</span><button class="btn2 sm" onClick={onClose}>Close</button></div>
      <canvas ref={ref} data-raw={n - gone}></canvas>
    </div>
  );
}
