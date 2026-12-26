// Agent access (screen 76): who may connect, how to add this app to an agent, who is connected, and what it asked.
import { useEffect, useState } from 'preact/hooks';
import { closeDialog, showToast } from '@/state/ui';
import { link } from '@/state/stream';
import { viewOnly } from '@/state/viewonly';
import { copyText } from '@/state/clip';
import { desk, isDesktop } from '@/link/desktop';
import { agent, agentMode, agentError, calls, dropAgent, setMode } from '@/state/agent';
import type { Mode } from '@/state/agentcalls';
import { Dialog } from './Modal';

const MODES: [Mode, string][] = [['off', 'Off'], ['read', 'Read only'], ['control', 'Control']];

export function AgentAccess() {
  const no = isDesktop() ? undefined : 'Desktop app only.', m = agentMode.value, a = agent.value;
  const [exe, setExe] = useState<string | null>(null), [err, setErr] = useState('');
  useEffect(() => { if (!no) void desk<{ exe?: string | null }>('app_info').then(i => (i?.exe ? setExe(i.exe) : setErr('Program not found.')), e => setErr((e as Error).message)); }, []);
  const cmd = exe ? `${/\s/.test(exe) ? `"${exe}"` : exe} mcp` : '';
  const noCtl = !link.value ? 'No instrument.' : viewOnly.value ? 'View only.' : undefined;
  return (
    <Dialog title="Agent access" width={720} cls="files agents" foot={<button class="btn2 pri" data-primary onClick={closeDialog}>Close</button>}>
      <div class="dlg-b">
        <div class="line"><b>Let agents on this PC connect</b>
          <div class="seg" role="group" aria-label="Agent access">{MODES.map(([k, l]) => {
            const why = no ?? (k === 'control' && m !== 'control' ? noCtl : undefined);
            return <button key={k} class={m === k ? 'on' : ''} aria-pressed={m === k} disabled={!!why} title={why} onClick={() => void setMode(k)}>{l}</button>;
          })}</div></div>
        <p class="mut">{no ?? 'Read only: agents can measure, record and compare. Control also sets voltage and limits.'}</p>
        {m === 'control' && <p class="mut">Control ends when the agent leaves or the app closes.</p>}
        {agentError.value && <p class="bad" role="alert">{agentError.value}</p>}
        <div class="lab">Add to your agent</div>
        <div class="cmd"><input class="input" readOnly value={cmd || (no ? 'poweranalyzer mcp' : err)} disabled={!cmd} aria-label="Command" title={cmd || no || err || undefined} onFocus={e => (e.target as HTMLInputElement).select()} />
          <button class="btn2" disabled={!cmd} title={no} onClick={() => void copyText(cmd).then(ok => ok && showToast('Copied.', 1500, { kind: 'ok' }))}>Copy</button></div>
        <div class="lab">Connected</div>
        <div class="who">{a ? <><span class="dot"></span>{a.name}<span class="mut">since {a.since.toTimeString().slice(0, 5)}</span><button class="btn2" onClick={dropAgent}>Disconnect</button></> : <span class="mut">Nobody.</span>}</div>
        <div class="lab">Last calls</div>
        <div class="calls">{calls.value.map((c, i) => <div key={calls.value.length - i} class={c.bad ? 'bad' : ''}><span class="mut">{c.t}</span>{c.text}</div>)}
          {!calls.value.length && <div class="mut">None yet.</div>}</div>
      </div>
    </Dialog>
  );
}
