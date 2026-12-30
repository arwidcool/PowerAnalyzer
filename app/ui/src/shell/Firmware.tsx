// Update firmware (mockup 09): the file is chosen and checked here, sent to the unit's card and followed to the end
// (update/firmware.ts). The main board first, the front panel after it. The loader has a step of its own.
import { useEffect, useRef, useState } from 'preact/hooks';
import { Dialog } from './Modal';
import { closeDialog } from '@/state/ui';
import { link } from '@/state/stream';
import { unit, send } from '@/state/unit';
import { rec } from '@/state/record';
import { desk, isDesktop } from '@/link/desktop';
import { partOf, readPafw, type Pafw } from '@/update/pafw';
import { closeRun, deskWay, follow, fwRun, fwStatus, goBack, install, installUsb, LOADER, MAIN, pageWay, PANEL, readStatus, type UsbLoader, type Way } from '@/update/firmware';
import { downloadFw, newest } from '@/update/release';
import { noteOff } from '@/state/offcause';
import { linkName } from '@/link/name';

const Tick = ({ on, off, why, label, flip }: { on: boolean; off: boolean; why: string; label: string; flip: () => void }) =>
  <span class={`check ${on ? 'on' : ''} ${off ? 'off' : ''}`} role="checkbox" aria-label={label} aria-checked={on} aria-disabled={off} title={off ? why : undefined} tabIndex={off ? -1 : 0}
    onClick={() => { if (!off) flip(); }} onKeyDown={e => { if (!off && (e.key === ' ' || e.key === 'Enter')) { e.preventDefault(); flip(); } }} />;

export function Firmware() {
  const u = unit.value, l = link.value, st = fwStatus.value, run = fwRun.value;
  const [file, setFile] = useState<{ name: string; bytes: ArrayBuffer; fw: Pafw } | null>(null);
  const [bad, setBad] = useState('');
  const [looking, setLooking] = useState(false);
  const [main, setMain] = useState(true);
  const [panel, setPanel] = useState(true);
  const [usb, setUsb] = useState<UsbLoader | null>(null);   // the unit's loader on USB, when no instrument is connected
  const pick = useRef<HTMLInputElement>(null);
  const way: Way | null = __PA_DEVICE__ ? pageWay : l && l.kind !== 'demo' && isDesktop() ? deskWay(l.where, desk) : null;

  useEffect(() => {
    if (!way) { fwStatus.value = null; return; }
    let alive = true;
    const look = async () => {
      const s = await readStatus(way);
      // An update started before this page was opened, here or at another one
      if (alive && s && !fwRun.peek().busy && ['copy', 'restart', 'trial', 'panel'].includes(s.stage)) void follow(way, '');
    };
    void look();
    const t = setInterval(() => { if (!fwRun.peek().busy) void look(); }, 2000);
    return () => { alive = false; clearInterval(t); };
  }, [l?.where]);

  useEffect(() => {
    if (way || __PA_DEVICE__ || !isDesktop()) { setUsb(null); return; }
    let alive = true, asks = false;
    const t = setInterval(async () => {
      if (asks || fwRun.peek().busy) return;
      asks = true;
      try { const s = await desk<UsbLoader | null>('fw_usb'); if (alive) setUsb(s); } catch { if (alive) setUsb(null); }
      asks = false;
    }, 300);   // after a power-up the loader waits 2 s
    return () => { alive = false; clearInterval(t); };
  }, [l?.where]);

  const take = async (name: string, bytes: ArrayBuffer) => {
    try {
      const fw = await readPafw(bytes);
      void closeRun(way);   // the end of the last update is read: Update comes back
      setFile({ name, bytes, fw }); setBad('');
      setMain(!!partOf(fw, 'main') && partOf(fw, 'main')!.version !== fwStatus.peek()?.fw); setPanel(!!partOf(fw, 'panel') && !!fwStatus.peek()?.panel && partOf(fw, 'panel')!.version.split('+')[0] !== fwStatus.peek()!.panel);   // no panel, no tick: a standalone unit
    } catch (e) { setFile(null); setBad((e as Error).message); }
  };
  const fromGithub = async () => {
    setLooking(true); setBad('');
    try {
      const r = await newest();
      if (!r.man.firmware) setBad('No firmware in the newest release.');
      else await take(`FW.PAF ${r.rel.tag}`, await downloadFw(r.rel, r.man));
    } catch (e) { setBad((e as Error).message); }
    setLooking(false);
  };
  const close = () => { if (!run.busy) { void closeRun(way); closeDialog(); } };

  const fm = partOf(file?.fw ?? null, 'main'), fp = partOf(file?.fw ?? null, 'panel'), fl = partOf(file?.fw ?? null, 'loader');
  const what = (main && fm ? MAIN : 0) | (panel && fp && !usb ? PANEL : 0);   // USB reaches the main board only
  const hold = usb ? '' : !way ? (l?.kind === 'demo' ? 'The demo has no firmware.' : 'No instrument.') : rec.value ? 'Recording.' : !st ? 'The unit does not answer.' : st.hold;
  const newLoader = !!fl && !!(st || usb) && Number(fl.version) > (usb ?? st)!.loader;
  const start = (w: number) => {
    if (usb && file) void installUsb(desk, async cb => (await import('@tauri-apps/api/event')).listen<number>('fw://progress', e => cb(e.payload)), file.bytes, w === LOADER);
    else if (way && file) void install(way, file.bytes, file.fw, w);
  };
  const no = hold || (!file ? 'No file.' : '');
  const cls = (a: string, b?: string) => (b && a !== b ? 'new' : '');
  return (
    <Dialog title="Update firmware" width={760} busy={run.busy} onClose={close} foot={<>
      <span class="fl">{run.busy ? 'Do not switch off.' : run.done || run.err ? '' : hold && hold !== 'Output is on.' ? hold : ''}</span>
      <button class="btn2" disabled={run.busy} onClick={close}>{run.done ? 'Close' : 'Cancel'}</button>
      {!run.done && <button class="btn2 pri" disabled={run.busy || !!no || !what} title={no || (!what ? 'Nothing ticked.' : undefined)} onClick={() => start(what)}>{run.err ? 'Try again' : 'Update'}</button>}</>}>
      <div class="dlg-b">
        <table class="meas fwtbl"><thead><tr><th></th><th>On the unit</th><th>New</th></tr></thead><tbody>
          <tr><td class="mut"><Tick on={main && !!fm} off={!fm || run.busy} why={run.busy ? 'Updating.' : file ? 'Not in the file.' : 'No file.'} label="Main board" flip={() => setMain(!main)} />Main board</td><td>{usb ? usb.version || 'None' : st?.fw || u.firmware || '-'}</td><td class={cls(st?.fw ?? '', fm?.version)}>{fm?.version ?? '-'}</td></tr>
          <tr><td class="mut"><Tick on={panel && !!fp && !usb} off={!fp || run.busy || !!usb} why={run.busy ? 'Updating.' : usb ? 'Not over USB.' : file ? 'Not in the file.' : 'No file.'} label="Front panel" flip={() => setPanel(!panel)} />Front panel</td><td>{st?.panel || '-'}</td><td class={fp ? 'new' : ''}>{fp?.version ?? '-'}</td></tr>
          {newLoader && <tr><td class="mut fwin">Loader</td><td>{(usb ?? st)!.loader}</td><td class="new">{fl!.version} <button class="mini-btn" disabled={run.busy || !!hold} title={hold || undefined} onClick={() => start(LOADER)}>Update loader</button></td></tr>}
        </tbody></table>
        <div class="kv fwkv"><span>File</span><b class={bad ? 'err' : ''}>{bad || file?.name || 'None'} <button class="mini-btn" data-primary disabled={run.busy} onClick={() => pick.current?.click()}>Choose file</button> <button class="mini-btn" disabled={run.busy || looking} onClick={() => void fromGithub()}>{looking ? 'Looking' : 'GitHub'}</button></b>
          <span>Link</span><b>{usb ? 'USB, main board only' : !l && !__PA_DEVICE__ ? 'None' : l?.kind === 'demo' ? 'Demo' : `${linkName(__PA_DEVICE__ ? location.host : l!.where)}, ${__PA_DEVICE__ ? location.host : l!.where}`}</b>
          <span>Output</span><b>{hold === 'Output is on.' ? <>On <button class="mini-btn" disabled={run.busy} onClick={() => { noteOff('by you'); void send('OUTP OFF'); }}>Turn off</button></> : st ? 'Off' : '-'}</b>
          {st?.back && !run.busy && <><span>Firmware before</span><b>{st.back} <button class="mini-btn" disabled={!!hold} title={hold || undefined} onClick={() => way && void goBack(way, st.back)}>Go back</button></b></>}</div>
        {run.busy && <>
          <div class="fwstep"><span>{run.step}</span><span class="tab">{run.pct === null ? '' : `${run.pct} %`}</span></div>
          <div class={`update-bar ${run.pct === null ? 'indet' : ''}`}><i style={`width:${run.pct ?? 30}%`}></i></div></>}
        {run.done && <p class="lead fwend">{run.done}</p>}
        {run.err && <p class="update-err fwend">{run.err}</p>}
        <input ref={pick} type="file" accept=".pafw" style="display:none" onChange={e => {
          const t = e.target as HTMLInputElement, f = t.files?.[0]; t.value = '';
          if (f) void f.arrayBuffer().then(b => take(f.name, b)); }} />
      </div>
    </Dialog>
  );
}
