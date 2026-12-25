// Update firmware (mockup 09): the file is chosen and checked here. Sending stays off: the unit has no command for it.
import { useState } from 'preact/hooks';
import { Dialog } from './Modal';
import { closeDialog } from '@/state/ui';
import { link } from '@/state/stream';
import { unit } from '@/state/unit';
import { desk, isDesktop } from '@/link/desktop';
import { NO_FW } from './coreCommands';

interface Img { core: string; bytes: number; crc32: string }
interface Fw { file: string; build: string; images: Img[] }

export function Firmware() {
  const u = unit.value, l = link.value;
  const [fw, setFw] = useState<Fw | null>(null);
  const [bad, setBad] = useState('');
  const [busy, setBusy] = useState(false);
  const pick = async () => {
    setBusy(true);
    try { const f = await desk<Fw | null>('firmware_pick'); if (f) { setFw(f); setBad(''); } }
    catch (e) { setFw(null); setBad((e as Error).message); }
    setBusy(false);
  };
  const img = (c: string) => { const i = fw?.images.find(x => x.core === c); return i ? `${(i.bytes / 1024).toFixed(1)} KB, CRC ${i.crc32}` : '-'; };
  return (
    <Dialog title="Update firmware" width={760} foot={<>
      <span class="fl">Sending: {NO_FW}</span>
      <button class="btn2" onClick={closeDialog}>Cancel</button>
      <button class="btn2 pri" disabled title={NO_FW}>Update</button></>}>
      <div class="dlg-b">
        <table class="meas fwtbl"><thead><tr><th></th><th>On the unit</th><th>New</th></tr></thead><tbody>
          <tr><td class="mut">Build</td><td>{u.firmware || '-'}</td><td class="new">{fw?.build ?? '-'}</td></tr>
          <tr><td class="mut">Main core image</td><td title={NO_FW}>-</td><td>{img('main')}</td></tr>
          <tr><td class="mut">Display core image</td><td title={NO_FW}>-</td><td>{img('display')}</td></tr></tbody></table>
        <div class="kv fwkv"><span>File</span><b>{fw?.file ?? 'None'} <button class="mini-btn" data-primary disabled={busy || !isDesktop()} title={isDesktop() ? undefined : 'Needs the desktop app.'} onClick={() => void pick()}>Choose file</button></b>
          <span>Signed</span><b class={fw ? 'ok' : bad ? 'err' : ''}>{fw ? 'Yes' : bad || '-'}</b>
          <span>Link</span><b>{!l ? 'None' : l.kind === 'demo' ? 'Demo' : `Ethernet, ${l.where}`}</b>
          <span>Output</span><b>{u.output === null || !l ? '-' : u.output ? 'On' : 'Off'}</b></div>
        <p class="lead" style="margin:14px 0 0">Both cores are written together.</p>
      </div>
    </Dialog>
  );
}
