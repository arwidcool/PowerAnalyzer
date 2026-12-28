// The arrow beside Record: the ways to start a recording.
import { useRef, useState } from 'preact/hooks';
import { openMenu } from '@/state/ui';
import { winOf } from '@/state/popout';
import { getCommand, type Command } from './commands';
import { MenuItems } from './MenuBar';

export function RecMore() {
  const btn = useRef<HTMLButtonElement>(null);
  const [at, setAt] = useState<{ right: number; top: number } | null>(null);
  const open = openMenu.value === '__rec' && at;
  const toggle = () => {
    if (open) { openMenu.value = null; return; }
    const b = btn.current!.getBoundingClientRect();
    setAt({ right: winOf(btn.current).innerWidth - b.right, top: b.bottom + 4 });
    openMenu.value = '__rec';
  };
  return (
    <>
      <button ref={btn} class="recmore" aria-label="More ways to record" title="More ways to record" aria-haspopup="menu" aria-expanded={!!open} onClick={toggle}>▾</button>
      {open && (
        <div class="drop ctxmenu" role="menu" aria-label="Record" style={`position:fixed;z-index:60;right:${at.right}px;top:${at.top}px`}>
          <MenuItems cmds={['rec.toggle', 'rec.powerOn'].map(getCommand).filter((c): c is Command => !!c)} onDone={() => { openMenu.value = null; }} />
        </div>)}
    </>
  );
}
