// Updates: the desktop app and the web app on the unit's SD card, in one dialog (frame and style of mockup screen
// 09-update, with a web app row). Opened from Help > Check for updates. Desktop: the app checks the update server
// (Rust, pa-update), installs the patch, restarts, then puts its web app on the connected unit. On the unit's own
// page: the newest release on GitHub (release.ts: web app, main board, front panel, loader), installed with one click, or
// files picked by hand. Asked quietly at every start and every hour.
import { useEffect, useRef, useState } from 'preact/hooks';
import { signal } from '@preact/signals';
import { updateOpen, newer } from './state';
import { pushFiles, unitVersion } from './unit';
import { due as timeDue, type Release } from './github';
import { anyDue, due, fwDue, installRelease, newest, NONE, type Manifest } from './release';
import { closeRun, deskWay, fwRun, pageWay, readStatus, type FwStatus, type Way } from './firmware';
import { desk as call } from '@/link/desktop';
import { rec } from '@/state/record';

const desktop = () => typeof window !== 'undefined' && '__TAURI_INTERNALS__' in window;

async function invoke<T>(cmd: string, args?: Record<string, unknown>): Promise<T> {
  const { invoke } = await import('@tauri-apps/api/core');
  return invoke<T>(cmd, args);
}
async function listen<T>(ev: string, cb: (p: T) => void): Promise<() => void> {
  const { listen } = await import('@tauri-apps/api/event');
  return listen<T>(ev, e => cb(e.payload));
}

interface Status { version: string; server: boolean; webapp: { version?: string; files?: number; error?: string; missing?: boolean }; recovered: any }
interface Check { ok: boolean; latest: string; webapp: string; error: string; update: null | { version: string; notes: string; webapp: string; package: null | { kind: string; size: number } } }
type Work = { what: string; done: number; total: number } | null;

/** Something worth a word outside the dialog: a newer app or an older web app on the unit. Set by the quiet checks. */
const notice = signal<string | null>(null);

const mb = (n: number) => `${(n / 1e6).toFixed(1)} MB`;
const sentence = (e: unknown) => { const s = String((e as Error)?.message ?? e).trim(); return /[.!?]$/.test(s) ? s : `${s}.`; };

/** An update that was cut off: what is back (pa-update patch.rs, Recovered). */
const cutText = (r: { rolled_back?: string | null; start_again?: boolean; not_put_back?: { version: string; files: string[] } }) => {
  const n = r.not_put_back?.files.length ?? 0;
  return r.not_put_back ? `Update to ${r.not_put_back.version} was cut off. ${n} ${n === 1 ? 'file is' : 'files are'} not back. Start the app again.`
    : `Update to ${r.rolled_back} was cut off. The old version was put back.${r.start_again ? ' Start the app again.' : ''}`;
};

/** The update pill on the menu bar (BetterSPICE): shown while there is a notice, click opens the dialog. */
export function UpdatePill() {
  if (!notice.value || updateOpen.value) return null;
  return <button class="update-pill" onClick={() => (updateOpen.value = true)}>{notice.value}</button>;
}

export function UpdatePanel() {
  const open = updateOpen.value;
  const [st, setSt] = useState<Status | null>(null);
  const [chk, setChk] = useState<Check | null>(null);
  const [host, setHost] = useState<string | null>(null);
  const [onUnit, setOnUnit] = useState<string | null | undefined>(undefined); // undefined: not read, null: none
  const [work, setWork] = useState<Work>(null);
  const [msg, setMsg] = useState<string | null>(null);
  const [err, setErr] = useState<string | null>(null);
  const [cut, setCut] = useState<string | null>(null);   // told once by Rust: it stays, whatever is checked after it
  const [restart, setRestart] = useState(false);
  const [rel, setRel] = useState<Release | null>(null);
  const [man, setMan] = useState<Manifest | null>(null);
  const [fw, setFw] = useState<FwStatus | null>(null);   // null: the unit takes no firmware updates, or is not there
  const [reload, setReload] = useState(false);
  const pick = useRef<HTMLInputElement>(null);
  const isDesk = desktop();
  const busy = !!work;

  const readUnit = async (h: string | null) => {
    if (!h) { setOnUnit(undefined); return; }
    try { const v = await invoke<{ version: string } | null>('webapp_unit', { host: h }); setOnUnit(v ? v.version : null); }
    catch (e) { setOnUnit(undefined); setErr(sentence(e)); }
  };

  // Quiet checks a few seconds after start (desktop): at most one server request a day (Rust schedule), and the
  // connected unit's web app against the one this app carries.
  useEffect(() => {
    if (!isDesk) return;
    let alive = true;
    const t = setTimeout(async () => {
      try {
        const s = await invoke<Status>('update_status'); if (!alive) return; setSt(s);
        const r = s.recovered;
        if (r?.finished) setMsg(`Updated to ${r.finished.version}.`);
        else if (r?.rolled_back || r?.not_put_back) { setCut(cutText(r)); notice.value = 'Update cut off'; }
        if (s.server) {
          const c = await invoke<Check>('update_check', { quiet: true }); if (!alive) return; setChk(c);
          if (c.update) notice.value = 'Update available';
        }
      } catch (e) { setErr(sentence(e)); }
    }, 2000);
    const poll = setInterval(async () => {
      try {
        const h = await invoke<string | null>('unit_host'); setHost(h);
        if (!h) return;
        const [u, s] = await Promise.all([invoke<{ version: string } | null>('webapp_unit', { host: h }), invoke<Status>('update_status')]);
        setOnUnit(u ? u.version : null);
        const mine = s.webapp.version;
        if (mine && (!u || newer(mine, u.version)) && !notice.value) notice.value = `Unit web app ${u?.version ?? 'missing'}`;
      } catch { /* no unit answering: the dialog shows it when opened */ }
    }, 15000);
    return () => { alive = false; clearTimeout(t); clearInterval(poll); };
  }, []);

  // GitHub's newest release against the unit, a few seconds after every start and every hour: its web app (the unit's
  // own page only, the desktop app carries one) and its firmware.
  const wayTo = (h: string | null): Way | null => (__PA_DEVICE__ ? pageWay : isDesk && h ? deskWay(h, call) : null);
  const checkRel = async (quiet: boolean, h: string | null = host) => {
    const way = wayTo(h), st = way ? await readStatus(way) : null; setFw(st);
    let v: string | null | undefined;
    if (!isDesk) { const p = await unitVersion(); v = p ? p.version : null; setOnUnit(v); }
    const r = await newest(); setRel(r.rel); setMan(r.man);
    try { localStorage.setItem('pa.updateAsked', String(Date.now())); } catch { /* asked again next time */ }
    const d = due(r.man, v, st), n = anyDue(d);
    if (n || !isDesk) notice.value = n ? 'Update available' : null;
    if (!quiet && !n && !isDesk) setMsg('Everything is up to date.');
  };
  useEffect(() => {
    if (!__PA_DEVICE__ && !isDesk) return;
    let again = 0;
    const ask = async (start: boolean) => {
      let last = 0; try { last = Number(localStorage.getItem('pa.updateAsked')); } catch { /* ask */ }
      if ((!start && !timeDue(last, Date.now())) || busyRef.current || fwRun.peek().busy) return;
      try { await checkRel(true, isDesk ? await invoke<string | null>('unit_host') : null); } catch { if (start) again = window.setTimeout(() => void ask(true), 60_000); /* no internet: the dialog says so */ }
    };
    const t = setTimeout(() => void ask(true), 8000), i = setInterval(() => void ask(false), 600_000);
    return () => { clearTimeout(t); clearTimeout(again); clearInterval(i); };
  }, []);
  // Why the unit takes no firmware now: looked at again while the dialog is open
  useEffect(() => {
    if (!open) return;
    const i = setInterval(() => { const w = wayTo(host); if (w && fw && !busyRef.current) void readStatus(w).then(s => { if (s) setFw(s); }); }, 2000);
    return () => clearInterval(i);
  }, [open, host, !!fw]);

  // On open: fresh status, unit and (desktop) a check that always asks.
  useEffect(() => {
    if (!open) return;
    setErr(null);
    (async () => {
      if (!isDesk) {
        setMsg(null); setWork({ what: 'Checking', done: 0, total: 0 });
        try { await checkRel(false); } catch (e) { setErr(sentence(e)); } finally { setWork(null); }
        return;
      }
      try {
        const s = await invoke<Status>('update_status'); setSt(s);
        const h = await invoke<string | null>('unit_host'); setHost(h); await readUnit(h);
        if (h) try { await checkRel(false, h); } catch (e) { setErr(sentence(e)); }
        if (!s.server) { setErr('No update server yet.'); return; }
        setWork({ what: 'Checking', done: 0, total: 0 });
        const c = await invoke<Check>('update_check', { quiet: false }); setChk(c);
        if (!c.ok) setErr(sentence(c.error));
      } catch (e) { setErr(sentence(e)); } finally { setWork(null); }
    })();
    const k = (e: KeyboardEvent) => { if (e.key === 'Escape' && !busyRef.current) updateOpen.value = false; };
    addEventListener('keydown', k); return () => removeEventListener('keydown', k);
  }, [open]);
  const busyRef = useRef(false); busyRef.current = busy;

  const installApp = async () => {
    setErr(null); setMsg(null);
    const un = await listen<{ stage: string; done: number; total: number }>('update://progress', p =>
      setWork({ what: p.stage === 'download' ? 'Downloading' : 'Installing', done: p.done, total: p.total }));
    try {
      setWork({ what: 'Downloading', done: 0, total: 0 });
      const r = await invoke<{ restart: boolean; message: string }>('update_install');
      setMsg(r.message); setRestart(r.restart);
      notice.value = null;
    } catch (e) { setErr(sentence(e)); } finally { un(); setWork(null); }
  };

  const pushUnit = async () => {
    if (!host) return;
    setErr(null); setMsg(null);
    const n = st?.webapp.files ?? 0;
    let i = 0;
    const un = await listen<{ stage: string; file: string; done: number; total: number }>('update://webapp', p => {
      if (p.stage === 'commit') setWork({ what: 'Writing the card', done: n, total: n });
      else if (p.done === 0) setWork({ what: p.file, done: i++, total: n });
    });
    try {
      setWork({ what: 'Starting', done: 0, total: n });
      const r = await invoke<{ version: string }>('webapp_push', { host });
      setOnUnit(r.version); setMsg(`Unit web app is ${r.version}.`); notice.value = null;
    } catch (e) { setErr(sentence(e)); } finally { un(); setWork(null); }
  };

  /** The web app or the firmware, each on its own: what is left stays offered. */
  const installNew = async (part: 'app' | 'fw') => {
    if (!rel || !man) return;
    const app = part === 'app', now = app ? { ...NONE, page: news.page } : { ...news, page: '' }, left = app ? { ...news, page: '' } : { ...NONE, page: news.page };
    setErr(null); setMsg(null); setWork({ what: 'Downloading', done: 0, total: 0 });
    try {
      const r = await installRelease(rel, man, now, wayTo(host), (what, done, total) => setWork({ what, done, total }));
      if (r.page) { setOnUnit(r.page); setReload(true); }
      setMsg(app ? `App updated to ${now.page}. Reload the page.` : 'Firmware updated.'); notice.value = anyDue(left) ? 'Update available' : null;
    } catch (e) { setErr(sentence(e)); }
    const w = wayTo(host);
    if (!app && w && fw) { await closeRun(w); setFw(await readStatus(w)); }
    setWork(null);
  };

  const pushPicked = async (files: File[]) => {
    setErr(null); setMsg(null);
    try {
      const v = await pushFiles(files, s => setWork({ what: s.stage === 'commit' ? 'Writing the card' : s.file, done: s.index, total: s.count }));
      setOnUnit(v); setMsg(`Web app ${v} is on the unit. Reload the page to use it.`); setReload(true); notice.value = null;
    } catch (e) { setErr(sentence(e)); } finally { setWork(null); }
  };

  const cancel = () => { if (isDesk) void invoke('update_cancel'); };

  if (!open) return null;

  const upd = chk?.update ?? null;
  const appNew = upd?.version ?? (chk?.ok ? chk.latest : '');
  const carried = isDesk ? st?.webapp.version : undefined;
  const unitOld = isDesk && !!host && !!carried && (onUnit === null || (typeof onUnit === 'string' && newer(carried, onUnit)));
  const news = man ? due(man, isDesk ? undefined : onUnit, fw) : NONE;
  const hold = fwDue(news) && fw ? fw.hold : '';   // the unit's own reason; it refuses too
  const pct = work && work.total > 0 ? Math.min(99, Math.floor((work.done * 100) / work.total)) : 0;
  const nf = (v: string | null | undefined, none: string) => (v === undefined ? none : v === null ? 'None' : v);

  return (
    <div class="back" onPointerDown={e => { if (e.target === e.currentTarget && !busy) updateOpen.value = false; }}>
      <div class="dlg" style="width:760px" role="dialog" aria-label="Updates">
        <div class="dlg-h"><h2>Updates</h2><span class="esc">Esc to close</span></div>
        <div class="dlg-b">
          <table class="meas"><tbody>
            <tr><th></th><th>Installed</th><th>New</th></tr>
            {isDesk && <tr><td class="mut">Desktop app</td><td>{isDesk ? (st?.version ?? '-') : '-'}</td>
              <td style={upd ? 'color:var(--accent-text)' : ''}>{isDesk ? (appNew || '-') : '-'}</td></tr>}
            <tr><td class="mut">Web app on the unit</td><td>{nf(onUnit, isDesk && !host ? 'No unit' : '-')}</td>
              <td style={unitOld || anyDue(news) ? 'color:var(--accent-text)' : ''}>{isDesk ? (carried ?? '-') : (man?.page?.version ?? '-')}</td></tr>
            {fw && <tr><td class="mut">Main board</td><td>{fw.fw}</td><td style={news.main ? 'color:var(--accent-text)' : ''}>{man?.firmware?.main?.version ?? '-'}</td></tr>}
            {fw && <tr><td class="mut">Front panel</td><td>{fw.panel || '-'}</td><td style={news.panel ? 'color:var(--accent-text)' : ''}>{man?.firmware?.panel?.version ?? '-'}</td></tr>}
            {fw && news.loader && <tr><td class="mut">Loader</td><td>{fw.loader}</td><td style="color:var(--accent-text)">{news.loader}</td></tr>}
          </tbody></table>
          <div style="margin-top:16px" class="kv">
            {isDesk && <><span>Update server</span><b class={st?.server ? 'ok' : 'warn'}>{st ? (st.server ? 'Set' : 'Not set') : '-'}</b></>}
            {isDesk && <><span>Signed</span><b class={chk?.ok ? 'ok' : ''}>{chk?.ok ? 'Yes' : '-'}</b></>}
            {isDesk && upd?.package && <><span>Download</span><b>{upd.package.kind === 'patch' ? 'Patch' : 'Setup'}, {mb(upd.package.size)}</b></>}
            <span>Unit</span><b>{isDesk ? (host ?? 'Not connected') : location.host}</b>
          </div>
          {(upd?.notes || (anyDue(news) && rel!.notes)) && <ul class="update-notes">{(upd?.notes || rel!.notes).split('\n').filter(Boolean).map(l => <li>{l.replace(/^[-*]\s*/, '')}</li>)}</ul>}
          {work && <>
            <div style="margin-top:18px;display:flex;justify-content:space-between;font-size:12px;color:var(--muted)">
              <span>{work.what}</span><span class="tab">{work.total > 0 ? (work.total === 100 ? `${work.done} %` : work.total > 1e5 ? `${mb(work.done)} of ${mb(work.total)}` : `${work.done} of ${work.total}`) : ''}</span></div>
            <div class={`update-bar ${work.total > 0 ? '' : 'indet'}`}><i style={`width:${work.total > 0 ? pct : 30}%`}></i></div>
          </>}
          {msg && <p class="lead" style="margin-top:14px;margin-bottom:0">{msg}</p>}
          {cut && <p class="update-err" style="margin-top:14px;margin-bottom:0">{cut}</p>}
          {err && <p class="update-err" style="margin-top:14px;margin-bottom:0">{err}</p>}
          {!isDesk && <input ref={pick} type="file" multiple style="display:none"
            onChange={e => { const f = [...((e.target as HTMLInputElement).files ?? [])]; (e.target as HTMLInputElement).value = ''; if (f.length) void pushPicked(f); }} />}
        </div>
        <div class="dlg-f">
          <span class="fl">{busy ? 'Do not switch off the unit.' : hold ? `Firmware waits. ${hold}` : isDesk ? 'The app checks once a day.' : 'Checked at every start.'}</span>
          {busy ? <button class="btn2" onClick={cancel} disabled={!isDesk}>Cancel</button> : <button class="btn2" onClick={() => (updateOpen.value = false)}>Close</button>}
          {isDesk && restart && <button class="btn2 pri" disabled={busy} onClick={() => void invoke('update_restart')}>Restart</button>}
          {isDesk && !restart && upd?.package && <button class="btn2 pri" disabled={busy} onClick={installApp}>Update app</button>}
          {isDesk && !restart && <button class={`btn2 ${unitOld ? 'pri' : ''}`} disabled={busy || !host || !carried} title={!host ? 'No unit.' : !carried ? 'No web app in this install.' : ''} onClick={pushUnit}>Update unit</button>}
          {!isDesk && !busy && <button class="btn2" title="Every file of a web app, from this PC" onClick={() => pick.current?.click()}>Pick files</button>}
          {!isDesk && reload && <button class="btn2 pri" disabled={busy || !!rec.value} title={rec.value ? 'Recording.' : undefined} onClick={() => location.reload()}>Reload</button>}
          {!isDesk && (!!news.page || !anyDue(news)) && !reload && <button class="btn2 pri" disabled={busy || !news.page || !!rec.value} title={rec.value ? 'Recording.' : news.page ? undefined : 'No update.'} onClick={() => void installNew('app')}>Update app</button>}
          {fwDue(news) && <button class="btn2 pri" disabled={busy || !!hold || !!rec.value} title={rec.value ? 'Recording.' : hold || undefined} onClick={() => void installNew('fw')}>Update firmware</button>}
        </div>
      </div>
    </div>
  );
}
