// Host of the recording screens: History, Recording info, Downsample, Rename and Save project. Mounted once in App.
import { useEffect, useState } from 'preact/hooks';
import { entries, done, goTo } from '@/state/history';
import { tabs } from '@/state/capture';
import { infoFor, downFor, renameFor, histOpen, closeArc } from '@/state/arcui';
import { renameTab } from '@/state/recedit';
import { saveDlg, saveProjectAs, projName, holds, fmtBytes, cloudHint, showDirPicker, openProjectFile } from '@/state/project';
import { CLOUD_TEXT } from '@/state/cloudhint';
import { Dialog } from './Modal';
import { Pop } from './ArcPop';
import { RecInfo } from './RecInfo';
import { Downsample } from './Downsample';

const p2 = (n: number) => String(n).padStart(2, '0');

function History() {
  if (!histOpen.value) return null;
  const list = entries.value, n = done.value;
  const edit = [...document.querySelectorAll<HTMLElement>('.mbtn')].find(b => b.textContent?.trim() === 'Edit')?.getBoundingClientRect();
  const close = () => (histOpen.value = false);
  return (
    <Pop anchor={{ x: edit ? edit.left + 345 : 360, y: edit ? edit.bottom : 30 }} w={360} onClose={close} label="History" cls="hist">
      <div class="hd">History<span class="r">Click to go back</span></div>
      {list.length === 0 && <div class="arc-note"><span /><span class="mut">Nothing yet.</span><em /></div>}
      <div class="arc-hist">
        {list.map((e, i) => {
          const d = new Date(e.at);
          return (
            <button key={i} class={`arc-note ${i === n - 1 ? 'cur' : ''} ${i >= n ? 'undone' : ''}`} onClick={() => goTo(i + 1)}>
              <span class="mut">{i + 1}</span><span>{e.label}</span><em>{p2(d.getHours())}:{p2(d.getMinutes())}</em>
            </button>
          );
        })}
      </div>
    </Pop>
  );
}

function Rename() {
  const id = renameFor.value, tab = id === null ? null : tabs.value.find(t => t.id === id);
  const [v, setV] = useState('');
  useEffect(() => { if (tab) setV(tab.cap.name); }, [id]);
  if (!tab) return null;
  const ok = () => { renameTab(tab.id, v); closeArc(); };
  return (
    <div onKeyDownCapture={(e: KeyboardEvent) => { if (e.key === 'Escape') { e.stopPropagation(); closeArc(); } }}>
      <Dialog title="Rename recording" width={460} onClose={closeArc} foot={<><button class="btn2 sm" onClick={closeArc}>Cancel</button><button class="btn2 sm pri" data-primary onClick={ok}>Rename</button></>}>
        <div class="dlg-b"><span class="fld" style="width:100%"><input aria-label="Name" style="width:100%;text-align:left" value={v} onInput={e => setV((e.target as HTMLInputElement).value)} /></span></div>
      </Dialog>
    </div>
  );
}

function SaveProject() {
  const [name, setName] = useState(projName.value || 'project');
  const [dir, setDir] = useState<FileSystemDirectoryHandle | null>(null);
  const h = holds();
  const hint = cloudHint(dir?.name, name);
  const choose = async () => { try { setDir(await showDirPicker()!({ mode: 'readwrite' })); } catch { /* cancelled */ } };
  const save = async () => { const r = await saveProjectAs(name, dir); if (r) closeArc(); };
  const esc = (e: KeyboardEvent) => { if (e.key === 'Escape') { e.stopPropagation(); closeArc(); } };
  return (
    <div onKeyDownCapture={esc}>
      <Dialog title="Save project" width={620} onClose={closeArc} foot={<>
        <span class="fl">.paproj</span>
        <button class="btn2 sm" onClick={closeArc}>Cancel</button>
        <button class="btn2 sm" disabled={!showDirPicker()} title={showDirPicker() ? undefined : 'This browser asks for the folder when saving.'} onClick={() => void choose()}>Choose folder</button>
        <button class="btn2 sm pri" data-primary onClick={() => void save()}>Save</button></>}>
        <div class="dlg-b">
          <div class="arc-kv wide">
            <span>Name</span><b><span class="fld" style="width:100%"><input aria-label="Name" value={name} onInput={e => setName((e.target as HTMLInputElement).value)} /></span></b>
            <span>Folder</span><b><span class="fld" style="width:100%"><input aria-label="Folder" readOnly value={dir ? dir.name : ''} placeholder="Asked in the save dialog" /></span>
              {!dir && !hint && <div class="arc-sub">Save to a local drive.</div>}</b>
            <span>Holds</span><b>{h.text}</b>
            <span>Size</span><b>{fmtBytes(h.bytes)}</b>
          </div>
          {hint && <div class="arc-warn" role="alert">{CLOUD_TEXT}</div>}
        </div>
      </Dialog>
    </div>
  );
}

export function ArcRec() {
  return (
    <>
      <History /><RecInfo /><Downsample /><Rename />
      {saveDlg.value && <SaveProject />}
      <input id="pa-open-proj" type="file" accept=".paproj" style="display:none" onChange={e => { const el = e.target as HTMLInputElement; const f = el.files?.[0]; el.value = ''; if (f) void openProjectFile(f); }} />
    </>
  );
}
