// "Reopen your work?" (screen 74).
import { useLayoutEffect, useState } from 'preact/hooks';
import { left, reopen, discard, deletes } from '@/state/reopen';
import { lengthText, sizeText, type Row } from '@/state/crashlist';
import { closeDialog } from '@/state/ui';
import { isDesktop } from '@/link/desktop';
import { Dialog } from './Modal';
import { resetLayout } from './Dock';

export function Reopen() {
  const rows = left.value;
  const [off, setOff] = useState<Set<string>>(() => new Set(rows.filter(r => !r.on).map(r => r.file)));
  const [rest, setRest] = useState(true);
  const [ask, setAsk] = useState(false);
  const [busy, setBusy] = useState(false);
  const on = rows.filter(r => !off.has(r.file));
  const flip = (r: Row) => setOff(o => { const n = new Set(o); if (!n.delete(r.file)) n.add(r.file); return n; });
  const go = async () => { setBusy(true); closeDialog(); await reopen(on, rest, resetLayout); };
  const gone = deletes(on), bytes = gone.reduce((n, r) => n + r.bytes, 0);
  const drop = async () => { setBusy(true); await discard(on); setBusy(false); setAsk(false); if (!left.value.length) closeDialog(); };
  // Esc at the question goes back to the list: the app's own Esc would close both. At once, not after the next frame.
  useLayoutEffect(() => {
    if (!ask) return;
    const key = (e: KeyboardEvent) => { if (e.key !== 'Escape') return; e.preventDefault(); e.stopPropagation(); if (!busy) setAsk(false); };
    addEventListener('keydown', key, true); return () => removeEventListener('keydown', key, true);
  }, [ask, busy]);
  if (ask) return (
    <Dialog title={gone.length === 1 ? 'Delete the recording?' : `Delete ${gone.length} recordings?`} width={560} cls="files" busy={busy} onClose={() => setAsk(false)} foot={<>
      <span class="fl"></span><button class="btn2" disabled={busy} onClick={() => setAsk(false)}>Keep</button><button class="btn2 danger" disabled={busy} onClick={() => void drop()}>Delete</button></>}>
      <div class="dlg-b"><p class="say">{gone.length === 1 ? `${gone[0].name}, ` : ''}{sizeText(bytes)}. This cannot be undone.</p>
        {!isDesktop() && gone.some(r => r.saved) && <p class="mut say">Copies in Downloads stay.</p>}</div>
    </Dialog>
  );
  return (
    <Dialog title="Reopen your work?" width={560} cls="files reopen" busy={busy} foot={<>
      <span class="fl"></span>
      <button class="btn2" disabled={!on.length} onClick={() => (gone.length ? setAsk(true) : void drop())}>Discard</button>
      <button class="btn2 pri" data-primary disabled={!on.length} onClick={() => void go()}>Reopen</button></>}>
      <div class="dlg-b">
        <p class="say">{rows.some(r => r.unfinished) ? 'PowerAnalyzer closed while recording.' : 'PowerAnalyzer closed with recordings open.'}</p>
        <div class="tickrows">
          {rows.map(r => <label key={r.file}><input type="checkbox" checked={!off.has(r.file)} onChange={() => flip(r)} /><span>{r.name}</span><b>{lengthText(r.seconds)}, {sizeText(r.bytes)}</b></label>)}
          <label><input type="checkbox" checked={rest} onChange={() => setRest(!rest)} /><span>Selections, checks and layout</span><b></b></label>
        </div>
      </div>
    </Dialog>
  );
}
