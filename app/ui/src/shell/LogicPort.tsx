// The logic port as you see it on the front of the unit, between the trigger and sense terminals.
// The pins and their places: state/logicview.ts, PORT.
import { PORT_AT, pinAt, portPins } from '@/state/logicview';

const { x0, dx } = PORT_AT, L = x0 - 28, R = x0 + 4 * dx + 28;
/** The plastic body with its notches between the columns. */
const BODY = `M${L} 36l4 -5${[0, 1, 2, 3].map(i => `H${x0 + i * dx + dx / 2 - 5}l5 6l5 -6`).join('')}H${R - 4}l4 5V80l-4 5${[3, 2, 1, 0].map(i => `H${x0 + i * dx + dx / 2 + 5}l-5 -6l-5 6`).join('')}H${L + 4}l-4 -5Z`;
/** A lever terminal, seen from the front. */
const Term = ({ x, name }: { x: number; name: string }) => (
  <g class="pt-near">
    <rect x={x} y="31" width="34" height="54" />
    {[9, 25].map(c => <g key={c}><rect x={x + c - 4} y="36" width="8" height="18" /><circle cx={x + c} cy="68" r="6" /></g>)}
    <text x={x + 17} y="113">{name}</text>
  </g>
);

/** The drawing with where it is, over the view it helps with. */
export function PortHelp({ use, then, close }: { use: { pin: number; to: string }[]; then?: string; close?: () => void }) {
  return (
    <div class="lgconn"><div>
      <PortMap use={use} />
      <div class="lgw"><span>Front of the unit</span><span><b>VCC_EXT</b>, 3.3 to 5.5 V</span>{then && <span>{then}</span>}{close && <button class="mini-btn" onClick={close}>Close</button>}</div>
    </div></div>
  );
}

function PortMap({ use }: { use: { pin: number; to: string }[] }) {
  const pins = portPins(use);
  return (
    <svg class="lgport" viewBox="0 0 500 118" role="img"
      aria-label={`Logic port from the front. ${pins.filter(p => p.to).map(p => `${p.name} to ${p.to}, pin ${p.pin}, ${p.row} row`).join('. ')}.`}>
      <Term x={16} name="Trigger" />
      <path class="pt-body" d={BODY} />
      <text class="pt-one" x={L - 9} y={PORT_AT.lower + 4}>1</text>
      {pins.map(p => {
        const { x, y } = pinAt(p), up = p.row === 'upper';
        return (
          <g key={p.pin} class={p.to ? 'pt-pin on' : 'pt-pin'}>
            <rect x={x - 7} y={y - 7} width="14" height="14" />
            <text class="pt-name" x={x} y={up ? 24 : 99}>{p.name}</text>
            {p.to && <text class="pt-to" x={x} y={up ? 10 : 113}>to {p.to}</text>}
          </g>
        );
      })}
      <Term x={366} name="Sense" />
      <g class="pt-near">
        <circle cx="429" cy="58" r="17" /><circle cx="429" cy="58" r="7" />
        <g class="pt-red"><circle cx="473" cy="58" r="17" /><circle cx="473" cy="58" r="7" /></g>
        <text x="429" y="113">−</text><text x="473" y="113">+</text>
      </g>
    </svg>
  );
}
