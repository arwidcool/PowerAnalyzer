// "Copy for issue": the selection's figures on the clipboard, then the plot as a picture. The picture has the traces and
// the selection, never the names of recordings, selections or marks.
import { issueTable } from '@/state/issue';
import { copyText } from '@/state/clip';
import { showToast } from '@/state/ui';
import { saveBytes } from '@/link/desktop';
import { L, R, staticImage, css } from './plot';

function picture(cv: HTMLCanvasElement, t0: number, t1: number, a: number, b: number): HTMLCanvasElement {
  const img = staticImage(cv) ?? cv, k = img.width / Math.max(1, cv.clientWidth), head = Math.round(26 * k);
  const out = document.createElement('canvas'); out.width = img.width; out.height = img.height + head;
  const g = out.getContext('2d')!;
  g.fillStyle = css('--scope-bg'); g.fillRect(0, 0, out.width, out.height);
  g.drawImage(img, 0, head);
  g.setTransform(k, 0, 0, k, 0, 0);
  const pw = cv.clientWidth - L - R, x = (t: number) => L + Math.min(1, Math.max(0, (t - t0) / (t1 - t0))) * pw;
  g.globalAlpha = 0.16; g.fillStyle = css('--accent'); g.fillRect(x(a), 26, Math.max(1, x(b) - x(a)), img.height / k - 22); g.globalAlpha = 1;
  g.font = '600 12px Barlow, sans-serif'; g.textBaseline = 'middle';
  let at = L;
  for (const [c, n] of [['--tr2', 'Current'], ['--tr1', 'Voltage'], ['--tr3', 'Power']]) {
    g.fillStyle = css(c); g.fillRect(at, 12, 14, 2); g.fillStyle = css('--text'); g.fillText(n, at + 20, 13); at += 20 + g.measureText(n).width + 18;
  }
  return out;
}

const blob = (c: HTMLCanvasElement) => new Promise<Blob>((ok, no) => c.toBlob(b => (b ? ok(b) : no(new Error('No picture'))), 'image/png'));

/** `cv`, `t0`, `t1`: the plot on screen. `a` to `b`: the selection. */
export async function copyForIssue(rows: [string, string][], cv: HTMLCanvasElement, t0: number, t1: number, a: number, b: number) {
  // the picture as it is at the click
  const pic = picture(cv, t0, t1, a, b);
  if (!await copyText(issueTable(rows))) return;
  // the unit's page is plain HTTP: no picture on the clipboard there, a file instead
  const clip = window.isSecureContext && !!navigator.clipboard?.write && typeof ClipboardItem !== 'undefined';
  const image = async () => {
    try {
      if (clip) { await navigator.clipboard.write([new ClipboardItem({ 'image/png': await blob(pic) })]); showToast('Picture copied.', 2000, { kind: 'ok' }); }
      else { const n = await saveBytes(new Uint8Array(await (await blob(pic)).arrayBuffer()), 'plot.png', { name: 'PNG image', ext: 'png' }); if (n) showToast(`Saved ${n.split(/[\\/]/).pop()}.`, 2500, { kind: 'ok' }); }
    } catch (e) { showToast(`Picture not ${clip ? 'copied' : 'saved'}: ${(e as Error).message}`, 5000, { kind: 'error' }); }
  };
  showToast('Table copied.', 9000, { kind: 'ok', action: { label: clip ? 'Copy picture' : 'Save picture', run: () => void image() } });
}
