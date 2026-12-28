// The note in the middle of the window while something long runs: a spinner, or a bar with Cancel.
import { busyNote } from '@/state/ui';
import { job } from '@/state/job';

export function BusyNote() {
  const j = job.value;
  if (!j) return busyNote.value ? <div class="busy-note" role="status" aria-live="polite"><i class="busy-spin" aria-hidden="true" />{busyNote.value}</div> : null;
  const pct = j.share === null ? null : Math.round(j.share * 100);
  return (
    <div class="busy-note job" role="status" aria-live="polite">
      <i class="busy-spin" aria-hidden="true" />
      <div class="busy-job"><span>{j.asked ? 'Cancelling' : j.text}</span>
        <div class="calbar" role="progressbar" aria-label={j.text} aria-valuemin={0} aria-valuemax={100} aria-valuenow={pct ?? undefined}><i style={`width:${pct ?? 0}%`}></i></div></div>
      <b class="busy-pct">{pct === null ? '' : `${pct} %`}</b>
      <button class="btn2 sm" disabled={j.asked} onClick={j.cancel}>Cancel</button>
    </div>
  );
}
