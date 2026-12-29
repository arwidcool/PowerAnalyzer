// The one reset control of the app: the same small arrow beside every figure that counts.
import { link } from '@/state/stream';
import { activeTab, tabs } from '@/state/capture';
import { Ico } from './icons';

/** With a recording open the figures belong to it: no reset. */
export const recordingOpen = () => tabs.value.some(t => t.id === activeTab.value);
export const canReset = () => !!link.value && !recordingOpen();
/** "since 12:04:31", from when a figure counts. */
export const sinceText = (at: number) => `since ${new Date(at).toTimeString().slice(0, 8)}`;

export function ResetBtn({ tip = 'Reset', run }: { tip?: string; run: () => void }) {
  if (recordingOpen()) return null;
  return <button class="rs" disabled={!link.value} title={tip} aria-label={tip} onClick={e => { e.stopPropagation(); run(); }}><Ico n="reset" /></button>;
}
