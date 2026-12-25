// The worker that runs the live core.
import { LiveCore } from './core';
import type { ToCore } from './protocol';

const me = self as unknown as { postMessage(m: unknown, t?: Transferable[]): void; onmessage: ((e: MessageEvent<ToCore>) => void) | null };
const core = new LiveCore((m, t = []) => me.postMessage(m, t));
me.onmessage = e => core.handle(e.data);
