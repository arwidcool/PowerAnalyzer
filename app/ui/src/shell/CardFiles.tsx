// Settings > Storage: the files on the unit's card (mockup 19). What the firmware has no command for is greyed.
import { useEffect, useState } from 'preact/hooks';
import { link } from '@/state/stream';
import { noSet, send, why } from '@/state/unit';
import { allFiles, unitFile, type UnitFile } from '@/state/unitinfo';
import { showToast } from '@/state/ui';
import { confirmBox } from './ConfirmBox';
import { saveBytes } from '@/link/desktop';
import { cardWhy, cardFiles, cardGet, cardPut } from '@/update/card';
import type { CardFile, PaVer } from '@/update/unit';
import { NO_FW } from './coreCommands';

const size = (n: number) => (n >= 1e6 ? `${(n / 1e6).toFixed(1)} MB` : n >= 1e3 ? `${(n / 1e3).toFixed(1)} kB` : `${n} B`);

export function CardFiles() {
  const no = cardWhy(), old = why('FILES'), noDel = noSet('FILES');
  const [list, setList] = useState<UnitFile[] | string>('Reading');
  const l = link.value;
  const read = async () => {
    if (!l || old) return;
    try { setList(await allFiles(q => l.scpi(q))); } catch (e) { setList(`Not read: ${(e as Error).message}`); }
  };
  useEffect(() => { void read(); }, [l, old]);
  const [ver, setVer] = useState<PaVer | null>(null);
  const [state, setState] = useState('Reading');
  const [busy, setBusy] = useState('');
  useEffect(() => {
    if (no) return;
    let on = true;
    cardFiles().then(v => { if (on) { setVer(v); setState(v ? '' : 'No web app on the card.'); } }, e => { if (on) setState(`Not read: ${(e as Error).message}`); });
    return () => { on = false; };
  }, [no]);
  const job = async (name: string, f: () => Promise<string | null>) => {
    setBusy(name);
    try { const t = await f(); if (t) showToast(t, 2500, { kind: 'ok' }); }
    catch (e) { showToast((e as Error).message, 6000, { kind: 'error' }); }
    setBusy('');
  };
  const down = (f: CardFile) => job(f.file, async () => {
    const n = await saveBytes(await cardGet(f), f.file, { name: 'Card file', ext: f.file.split('.')[1].toLowerCase() });
    return n && `Saved ${n.split(/[\\/]/).pop()}.`;
  });
  const up = (el: HTMLInputElement) => { const f = el.files?.[0]; el.value = ''; if (f) void job(f.name, async () => `${await cardPut(f)} is on the card.`).then(read); };
  const text = no ?? state;
  const own = new Set(text ? [] : ver!.files.map(f => f.file.toUpperCase()));
  const drop = (f: UnitFile) => (confirmBox.value = { title: `Delete ${f.name}?`, text: `${size(f.bytes)}. This cannot be undone.`, act: 'Delete', run: async () => {
    if (await send(`MMEM:DEL "${f.name}"`)) showToast(`${f.name} deleted.`, 2500, { kind: 'ok' });
    await read();
  } });
  return (<>
    <table class="dtbl cardtbl"><thead><tr><th>File</th><th>Size</th><th></th><th></th></tr></thead><tbody>
      {text ? (no && !old ? null : <tr><td colSpan={4} class="mut">{text}</td></tr>) : ver!.files.map(f => (
        <tr key={f.file}><td class="mono">/{f.file}</td><td>{size(f.bytes)}</td><td class="mut">Protected</td>
          <td><button class="mini-btn" disabled={!!busy} onClick={() => void down(f)}>{busy === f.file ? 'Reading' : 'Download'}</button></td></tr>
      ))}
      {old ? <tr><td class="mut">Logs, clips, fonts</td><td colSpan={3} class="mut">{old}</td></tr>
        : typeof list === 'string' ? <tr><td colSpan={4} class="mut">{list}</td></tr>
          : !list.length ? <tr><td colSpan={4} class="mut">No files.</td></tr>
            : list.filter(f => !own.has(f.name)).map(f => (
              <tr key={f.name}><td class="mono">/{f.name}</td><td>{size(f.bytes)}</td><td class="mut">{unitFile(f.name) ? 'Protected' : f.date}</td>
                <td>{!unitFile(f.name) && <button class="mini-btn" disabled={!!noDel} title={noDel} onClick={() => drop(f)}>Delete</button>}</td></tr>))}
    </tbody></table>
    <div class="cardbtns">
      <label class={`btn2 sm ${no || busy ? 'off' : ''}`} title={no ?? 'Clips only.'}>Upload<input type="file" accept=".pav" hidden disabled={!!no || !!busy} onChange={e => up(e.target as HTMLInputElement)} /></label>
      {['Eject', 'Format'].map(t => <button key={t} class="btn2 sm" disabled title={NO_FW}>{t}</button>)}
    </div>
  </>);
}
