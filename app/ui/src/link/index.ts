import type { Link } from './types';
import { coreLink } from './live';
import { desktopLink, isDesktop } from './desktop';
import { guardLink } from './guard';

/** Pick the link for this build: the device build talks to its own unit or the one ?unit= names, the desktop to the chosen unit,
 *  a plain browser (dev server) to the demo unless ?unit=<host> names one. ?demo forces the demo in any build. */
async function pick(target?: string, wait?: number): Promise<Link> {
  if (target === 'demo') return coreLink('demo');
  if (target) return isDesktop() ? desktopLink(target) : coreLink('device', target, wait);
  const q = new URLSearchParams(location.search), unit = q.get('unit');
  if (q.has('demo')) return coreLink('demo');
  if (isDesktop()) return desktopLink(unit ?? 'poweranalyzer.local');
  if (__PA_DEVICE__) return coreLink('device', unit ?? location.host);
  if (unit) return coreLink('device', unit);
  return coreLink('demo');
}
/** Every link carries the device limit check. */
export const openLink = async (target?: string, wait?: number): Promise<Link> => guardLink(await pick(target, wait));
export type { Link } from './types';
