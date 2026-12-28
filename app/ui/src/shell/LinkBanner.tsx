// The bar over the plot while there is no link: why, and one button.
import { useState } from 'preact/hooks';
import { link, linkError, linkLost, start } from '@/state/stream';
import { refresh, startPoll } from '@/state/unit';
import { openDialog } from '@/state/ui';
import { linkWhy } from '@/state/linkwhy';
import { lastUnit } from './Dialogs';

export function LinkBanner() {
  const [busy, setBusy] = useState(false);
  const err = linkError.value, lost = linkLost.value;
  if (link.value || !err) return null;
  const where = lost ?? lastUnit() ?? null, w = linkWhy(err, where);
  const retry = async () => {
    setBusy(true);
    try { if (await start(where ?? undefined, true)) { await refresh(); startPoll(); } } finally { setBusy(false); }
  };
  return (
    <div class="banner err" role="alert"><b>{w.title}</b>{w.fix}
      <span class="br">{w.act === 'retry'
        ? <button class="mini-btn pri" disabled={busy} onClick={() => void retry()}>{busy ? 'Trying' : 'Try again'}</button>
        : <button class="mini-btn pri" onClick={() => openDialog('connect')}>Connect</button>}</span></div>
  );
}
