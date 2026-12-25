// View > Interface size. Desktop: the webview zoom (sharp canvases, the device pixel ratio follows). Browser and the
// unit's page: the browser's own zoom does the same, so the app points there.
import { uiSize, showToast } from '@/state/ui';
import { isDesktop } from '@/link/desktop';

async function zoom(z: number) {
  const { getCurrentWebview } = await import('@tauri-apps/api/webview');
  await getCurrentWebview().setZoom(z);
}

export async function setUiSize(z: number) {
  if (!isDesktop()) { showToast('Use the browser zoom: Ctrl+plus or Ctrl+minus.', 4000); return; }
  try { await zoom(z); uiSize.value = z; }
  catch (e) { showToast(`Interface size failed: ${(e as Error)?.message ?? e}. Update the app.`, 6000, { kind: 'error' }); }
}

/** At start, the size kept from last time. */
export function applyUiSize() {
  if (isDesktop() && uiSize.value !== 1) zoom(uiSize.value).catch(() => { uiSize.value = 1; });
}
