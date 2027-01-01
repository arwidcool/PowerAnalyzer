// The drawings of the calibration window: the unit's front with its two posts, the meter with its sockets and dial, the
// load and the leads. What to do now is orange and carries the number of its line in the list.
import type { Socket, Trouble, Wires } from '@/state/calguide';
import { ohmText } from '@/state/calguide';

export type Dial = 'V' | 'mA' | 'A' | 'OFF';
export interface Scene {
  wires: Wires;
  /** The unit with display and keys, or the small one. */
  panel: boolean;
  /** A meter set by command: keys in place of the dial. */
  bench: boolean;
  dial: Dial;
  display?: string;
  /** What is orange, with the number of the line that says it. 0: no number. */
  hot: Partial<Record<'com' | 'v' | 'load' | 'sock' | 'dial' | 'fuse' | 'off', number>>;
  fault?: Trouble['show'];
  faultKind?: 'V' | 'A';
  /** The socket the load lead comes from. */
  from?: Socket | null;
  say: string;
}

const BLACK = [92, 72] as const, RED = [140, 72] as const, SOCK_Y = 338;
const SX = { '10A': 226, mA: 261, COM: 296, V: 331 };
const LOADX = 166, TOP = 166, BOT = 250;

const Lead = ({ d, c, hot, ghost }: { d: string; c: 'r' | 'b'; hot?: boolean; ghost?: boolean }) => (
  <g class={`ld ${c} ${ghost ? 'ghost' : ''}`}>{hot ? <path class="halo" d={d} /> : <path class="gap" d={d} />}<path class="edge" d={d} /><path class="core" d={d} /></g>
);
const Plug = ({ x, y, c, r = 7 }: { x: number; y: number; c: 'r' | 'b'; r?: number }) => <g class={`plug ${c}`}><circle cx={x} cy={y} r={r} /><circle class="in" cx={x} cy={y} r={r / 3} /></g>;
const Num = ({ x, y, n }: { x: number; y: number; n?: number }) => (n ? <g class="num"><circle cx={x} cy={y} r="9.5" /><text x={x} y={y + 4}>{n}</text></g> : null);
const Ring = ({ x, y, r }: { x: number; y: number; r: number }) => <circle class="ring" cx={x} cy={y} r={r} />;
/** From one point to the next in a low arc, with a head. */
function Arrow({ a, b, up = 20 }: { a: readonly [number, number]; b: readonly [number, number]; up?: number }) {
  const s = Math.sign(b[0] - a[0]) || 1;
  return <g class="arrow"><path d={`M${a[0]} ${a[1]}C${a[0]} ${a[1] - up} ${b[0]} ${b[1] - up} ${b[0]} ${b[1]}`} /><path d={`M${b[0] - 5 - s} ${b[1] - 7}L${b[0]} ${b[1]}L${b[0] + 5 - s} ${b[1] - 7}`} /></g>;
}
/** Down from a post, along the bottom, up into a socket, with round corners. */
const run = (x0: number, y0: number, floor: number, x1: number) => `M${x0} ${y0}V${floor - 10}Q${x0} ${floor} ${x0 + 10} ${floor}H${x1 - 10}Q${x1} ${floor} ${x1} ${floor - 10}V${SOCK_Y}`;

function Terminal({ x }: { x: number }) {
  return <g><rect x={x} y="54" width="16" height="36" rx="1.5" /><path d={`M${x + 3} 58h4v8h-4zM${x + 9} 58h4v8h-4z`} /><circle cx={x + 5} cy="74" r="2.2" /><circle cx={x + 11} cy="74" r="2.2" /></g>;
}
function Unit({ panel }: { panel: boolean }) {
  return (
    <g class="ln">
      {panel
        ? <><path class="body" d="M8 4V100Q8 110 18 110H342Q352 110 352 100V4" /><path class="cut" d="M8 4H352" />
          <path class="key" d="M16 14Q16 12 18 12H92Q106 12 106 26V28Q106 34 100 34H22Q16 34 16 28Z" /><text x="61" y="27">ENTER</text>
          <rect class="key" x="116" y="8" width="58" height="27" rx="5" /><text x="145" y="27">OUTPUT</text><path d="M128 14H162" />
          <circle class="key" cx="212" cy="22" r="15" /><path d="M206.500 18A7 7 0 1 0 217.500 18M212 13V21" /></>
        : <><path class="body" d="M24 4H336Q352 4 352 20V94Q352 110 336 110H24Q8 110 8 94V20Q8 4 24 4Z" />
          {[176, 190, 262, 276, 290, 304, 318].map(x => <path key={x} d={`M${x} 14l5 16M${x} 86l5 14`} />)}{[20, 34, 48, 62].map(x => <path key={x} d={`M${x} 14l5 22`} />)}
          <rect x="196" y="42" width="44" height="40" rx="6" /><path d="M204 74V66h5v8zM213 74V54h5v20zM222 74V60h5v14z" />
          <circle cx="290" cy="60" r="13" /><circle cx="290" cy="60" r="5" /></>}
      <Terminal x={14} /><rect x="34" y="70" width="20" height="14" rx="1.5" />{[0, 1, 2, 3].map(i => <path key={i} d={`M${37.500 + i * 4.500} 74v.1M${37.500 + i * 4.500} 79v.1`} />)}<Terminal x={58} />
      <circle class="post b" cx={BLACK[0]} cy={BLACK[1]} r="14" /><circle class="post r" cx={RED[0]} cy={RED[1]} r="14" />
      <text x={BLACK[0]} y="51" class="name">Black</text><text x={RED[0]} y="51" class="name">Red</text>
    </g>
  );
}
function MeterBody({ s }: { s: Scene }) {
  const turn = { OFF: -130, V: -50, mA: 40, A: 85 }[s.dial], on = (d: Dial) => (s.dial === d ? 'on' : '');
  return (
    <g class="ln">
      <rect class="body" x="206" y="122" width="146" height="238" rx="12" />
      <rect class="lcd" x="218" y="134" width="122" height="34" rx="2" />
      <text x="332" y="157" class="val">{s.display ?? ''}</text>
      {s.bench
        ? <>{([['V', 'DC V', 222], ['mA', 'DC A', 284]] as const).map(([d, t, x]) => { const sel = d === 'V' ? s.dial === 'V' : s.dial !== 'V' && s.dial !== 'OFF'; return <g key={d} class={`bk ${sel ? 'on' : ''}`}><rect class="key" x={x} y="186" width="52" height="26" rx="3" /><text x={x + 26} y="203">{t}</text></g>; })}
          {[222, 253, 284, 315].map(x => <rect key={x} x={x} y="224" width="21" height="16" rx="3" />)}</>
        : <><circle class="key" cx="279" cy="222" r="29" /><path class={`hand ${s.hot.dial !== undefined ? 'hot' : ''}`} d="M279 218V197" transform={`rotate(${turn} 279 222)`} /><circle cx="279" cy="222" r="5" />
          <text x="238" y="197" class={on('V')}>V</text><text x="320" y="196" class={on('mA')}>mA</text><text x="329" y="226" class={on('A')}>A</text><text x="235" y="256" class={on('OFF')}>OFF</text></>}
      {(['10A', 'mA', 'COM', 'V'] as const).map(k => <g key={k}><circle class="sk" cx={SX[k]} cy={SOCK_Y} r="11" /><circle class="hole" cx={SX[k]} cy={SOCK_Y} r="4.500" /><text x={SX[k]} y="318" class="name">{k === '10A' ? '10 A' : k}</text></g>)}
    </g>
  );
}

export function Wiring({ s }: { s: Scene }) {
  const { wires: w, hot, fault } = s, l = w.load, is = (k: keyof Scene['hot']) => hot[k] !== undefined;
  const sock = w.socket ?? 'mA', shortV = fault === 'short', swapV = fault === 'swap' && s.faultKind !== 'A', swapA = fault === 'swap' && s.faultKind === 'A';
  const comX = swapA ? SX[sock] : SX.COM, loadTo = swapA ? SX.COM : SX[sock], vTo = shortV ? SX.mA : SX.V;
  const red = [RED[0] - 5, RED[1]] as const, blackAt = swapV ? red[0] : BLACK[0], redAt = swapV ? BLACK[0] : red[0];
  const free = is('off') && !w.meter, ghost = fault === 'loadon' || (is('off') && w.meter), body = l ?? (ghost ? { ohm: 1, watt: 0 } : null);
  const jog = `M${RED[0] + 5} ${RED[1]}V128Q${RED[0] + 5} 138 ${RED[0] + 15} 138H${LOADX - 4}Q${LOADX} 138 ${LOADX} 146V${TOP}`;
  return (
    <svg class="caldraw" viewBox="0 0 360 416" role="img" aria-label={s.say}>
      <Unit panel={s.panel} /><MeterBody s={s} />
      {w.meter && <>
        <Lead d={run(blackAt, BLACK[1], swapV ? 392 : 408, comX)} c="b" hot={is('com')} />
        <Lead d={run(redAt, RED[1], swapV ? 408 : 392, vTo)} c="r" hot={is('v')} />
      </>}
      {body && <g class={ghost ? 'ghosted' : ''}>
        <Lead d={jog} c="r" hot={is('load')} ghost={ghost} />
        <Lead d={run(LOADX, BOT, 376, loadTo)} c="r" hot={is('sock')} ghost={ghost} />
        <g class={`ln box ${is('load') ? 'hot' : ''}`}>
          <rect class="body" x={LOADX - 21} y={TOP} width="42" height={BOT - TOP} rx={body.ohm ? 8 : 3} />
          {ghost && !l ? <text x={LOADX} y={(TOP + BOT) / 2 + 4}>Load</text> : body.ohm
            ? <><path class="band" d={`M${LOADX - 21} ${TOP + 13}h42M${LOADX - 21} ${BOT - 13}h42`} /><text x={LOADX} y="206" class="name">{ohmText(body.ohm)}</text><text x={LOADX} y="221">{body.watt} W</text></>
            : <><rect class="lcd" x={LOADX - 16} y={TOP + 8} width="32" height="18" rx="1.500" /><text x={LOADX} y={TOP + 21}>CC</text><circle cx={LOADX} cy={TOP + 42} r="9" /><path d={`M${LOADX} ${TOP + 42}V${TOP + 34}`} /><text x={LOADX} y={BOT - 10}>Load</text></>}
        </g>
      </g>}
      {w.meter && <><Plug x={blackAt} y={BLACK[1]} c="b" /><Plug x={redAt} y={RED[1]} c="r" /><Plug x={comX} y={SOCK_Y} c="b" /><Plug x={vTo} y={SOCK_Y} c="r" /></>}
      {body && <><Plug x={RED[0] + 5} y={RED[1]} c="r" />{!ghost && <Plug x={loadTo} y={SOCK_Y} c="r" />}</>}

      {is('com') && !swapV && !swapA && <><Ring x={BLACK[0]} y={BLACK[1]} r={18} /><Ring x={SX.COM} y={SOCK_Y} r={14} /></>}
      {is('v') && !swapV && !shortV && <><Ring x={RED[0]} y={RED[1]} r={18} /><Ring x={SX.V} y={SOCK_Y} r={14} /></>}
      {is('load') && !is('v') && <Ring x={RED[0]} y={RED[1]} r={18} />}
      {is('sock') && !swapA && <Ring x={SX[sock]} y={SOCK_Y} r={14} />}
      {shortV && <><Ring x={SX.V} y={SOCK_Y} r={14} /><Arrow a={[SX.mA, 305]} b={[SX.V, 305]} up={34} /></>}
      {is('sock') && s.from && s.from !== sock && <Arrow a={[SX[s.from], 305]} b={[SX[sock], 305]} up={30} />}
      {swapV && <><Ring x={BLACK[0]} y={BLACK[1]} r={18} /><Ring x={RED[0]} y={RED[1]} r={18} /><g class="arrow"><path d="M99 170H128M105 164L99 170L105 176M122 164L128 170L122 176" /></g></>}
      {swapA && <><Ring x={SX[sock]} y={SOCK_Y} r={14} /><Ring x={SX.COM} y={SOCK_Y} r={14} /><Arrow a={[SX[sock], 305]} b={[SX.COM, 305]} up={30} /><Arrow a={[SX.COM, 305]} b={[SX[sock], 305]} up={30} /></>}
      {free && <><Ring x={BLACK[0]} y={BLACK[1]} r={18} /><Ring x={RED[0]} y={RED[1]} r={18} /></>}
      {ghost && <><Ring x={RED[0]} y={RED[1]} r={18} /><g class="arrow"><path d="M164 72H190M184 66L190 72L184 78" /></g></>}
      {is('fuse') && <g class="fuse"><rect x={SX[sock] - 12} y="276" width="24" height="10" rx="2" /><path d={`M${SX[sock] - 19} 281h7M${SX[sock] + 12} 281h7M${SX[sock] - 9} 281q4.500 -5 9 0t9 0`} /></g>}
      {is('dial') && !s.bench && <circle class="ring" cx="279" cy="222" r="34" />}

      <Num x={BLACK[0]} y={236} n={hot.com} /><Num x={RED[0] - 5} y={318} n={hot.v} />
      <Num x={LOADX + 24} y={TOP + 2} n={hot.load} /><Num x={SX[sock]} y={368} n={hot.sock} />
      <Num x={319} y={250} n={hot.dial} /><Num x={SX[sock] + 30} y={281} n={hot.fuse} /><Num x={RED[0] + 26} y={96} n={hot.off} />
    </svg>
  );
}

/* ---------- What is needed ---------- */
export type Need = 'meter' | 'leads' | 'res' | 'warm';
export function NeedPic({ k }: { k: Need }) {
  return (
    <svg class="caldraw need" viewBox="0 0 72 56" aria-hidden="true">
      <g class="ln">
        {k === 'meter' && <><rect class="body" x="20" y="3" width="32" height="50" rx="5" /><rect class="lcd" x="25" y="8" width="22" height="10" rx="1" /><circle cx="36" cy="29" r="7" /><path d="M36 29L32 24" />{[26, 32.700, 39.300, 46].map(x => <circle key={x} cx={x} cy="46" r="2" />)}</>}
        {k === 'res' && [12, 28, 44].map((y, i) => <g key={y}><path d={`M6 ${y}h16M50 ${y}h16`} /><rect class="body" x="22" y={y - 5 - i} width="28" height={10 + i * 2} rx="3" /><path d={`M28 ${y - 5 - i}v${10 + i * 2}M34 ${y - 5 - i}v${10 + i * 2}M44 ${y - 5 - i}v${10 + i * 2}`} /></g>)}
        {k === 'warm' && <><circle class="body" cx="36" cy="28" r="21" /><path d="M36 15V28L45 33" /><path d="M36 7v3M36 46v3M15 28h3M54 28h3" /></>}
      </g>
      {k === 'leads' && <><g class="ld b"><path class="edge" d="M10 8C10 40 58 14 58 46" /><path class="core" d="M10 8C10 40 58 14 58 46" /></g><g class="ld r"><path class="gap" d="M58 8C58 40 12 14 12 46" /><path class="core" d="M58 8C58 40 12 14 12 46" /></g>
        <Plug x={10} y={8} c="b" r={4.500} /><Plug x={58} y={46} c="b" r={4.500} /><Plug x={58} y={8} c="r" r={4.500} /><Plug x={12} y={46} c="r" r={4.500} /></>}
    </svg>
  );
}
