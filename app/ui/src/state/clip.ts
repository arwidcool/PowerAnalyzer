// Copy to the clipboard. The unit serves the web app over plain HTTP, where browsers give no navigator.clipboard:
// there the text is copied through a hidden text area, the way every browser still allows on a click.
import { showToast } from './ui';

/** Copies `text`. True when it was copied; on failure the error toast is already shown. */
export async function copyText(text: string): Promise<boolean> {
  if (window.isSecureContext && navigator.clipboard) {
    try { await navigator.clipboard.writeText(text); return true; } catch { /* the text area below */ }
  }
  const ta = document.createElement('textarea');
  ta.value = text;
  ta.setAttribute('readonly', '');
  ta.style.cssText = 'position:fixed;left:-9999px;top:0;opacity:0';
  const had = document.activeElement as HTMLElement | null;
  document.body.appendChild(ta);
  ta.select();
  let ok = false;
  try { ok = document.execCommand('copy'); } catch { ok = false; }
  ta.remove();
  had?.focus?.();
  if (!ok) showToast('Copy failed. Select the text and press Ctrl+C.', 5000, { kind: 'error' });
  return ok;
}
