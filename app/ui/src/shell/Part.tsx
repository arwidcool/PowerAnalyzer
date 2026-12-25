// A part of a pane that is made in a task of its own. Until its turn it is an empty box as tall as it was last time,
// so nothing below it jumps and no value of another recording stands in it.
import type { ComponentChildren } from 'preact';
import { useLayoutEffect, useRef, useState } from 'preact/hooks';
import { inTurn } from '@/state/turns';
import { winOf } from '@/state/popout';

const tall = new Map<string, number>();

/** `of`: what the part shows. A new one empties the part until its turn. */
export function Part({ name, of, children }: { name: string; of: unknown; children: () => ComponentChildren }) {
  const [made, setMade] = useState<{ of: unknown } | null>(null), box = useRef<HTMLDivElement>(null);
  const ready = made?.of === of;
  useLayoutEffect(() => inTurn(() => setMade({ of })), [of]);
  useLayoutEffect(() => {
    if (!ready || !box.current) return;
    const o = new (winOf(box.current).ResizeObserver)(e => { const h = e[0].borderBoxSize[0].blockSize; if (h > 0) tall.set(name, h); });
    o.observe(box.current); return () => o.disconnect();
  }, [ready, name]);
  return <div ref={box} class="part" style={ready ? undefined : `height:${Math.round(tall.get(name) ?? 0)}px`}>{ready ? children() : null}</div>;
}
