// A link that lives in the core: the demo and the unit's WebSockets. Its stream never passes through the window.
import type { Link } from './types';
import { openCore, closeCore, askScpi, sinks } from '@/engine/live/client';

export async function coreLink(kind: 'demo' | 'device', host = location.host, wait?: number): Promise<Link> {
  const { id, where, kept } = await openCore(kind, host, wait);
  return { kind, where, id, kept, takes: kind === 'demo' && /[?&]driver=raw\b/.test(location.search), scpi: line => askScpi(id, line), onStream: () => () => {}, onChange: cb => { sinks.changed = of => { if (of === id) cb(); }; }, close: () => closeCore(id) };
}
