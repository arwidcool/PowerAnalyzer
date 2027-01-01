// Desktop app: the recordings it was started with, a double click on a .pacap file. A second start hands its files to the
// window that is open.
import { desk, isDesktop } from '@/link/desktop';
import { pieces } from '@/state/recstore';
import { busyNote, showToast } from '@/state/ui';
import { openRecordings } from './coreCommands';

async function take() {
  const files: File[] = [];
  for (const g of await desk<{ id: number; file: string; bytes: number }[]>('open_given')) {
    try {
      const b = await pieces(async (from, to) => new Uint8Array(await desk<ArrayBuffer>('given_read', { id: g.id, from, len: to - from })), g.bytes, s => { busyNote.value = `Opening ${g.file}, ${Math.round(s * 100)} %`; });
      files.push(new File([b], g.file));
    } catch (e) { showToast(`${g.file} not opened: ${(e as Error).message}`, 6000, { kind: 'error' }); } finally { busyNote.value = null; }
  }
  await openRecordings(files);
}
/** Once at start. One after the other: files of a second start wait for the first ones. */
export async function openGiven() {
  if (!isDesktop()) return;
  let turn = Promise.resolve();
  const next = () => (turn = turn.then(take, take));
  const { listen } = await import('@tauri-apps/api/event');
  await listen('given', () => void next());
  await next();
}
