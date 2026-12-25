// Voltage against charge left (mockups 65 and 66): full on the left, the marker at the charge and its voltage.
import { ocvAt } from '@/state/battmath';

/** Four or so round volt lines inside lo..hi. */
function lines(lo: number, hi: number) {
  const span = hi - lo, step = [0.1, 0.2, 0.4, 0.5, 1, 2, 4, 5].find(s => span / s <= 4.5) ?? 5;
  const out: number[] = [];
  for (let v = Math.ceil(lo / step - 1e-9) * step; v <= hi + 1e-9; v += step) out.push(+v.toFixed(2));
  // Mockup: 3.0, 3.4, 3.8, 4.2 on a 4.4 top.
  return out;
}

export function BattChart({ curve, soc, w, h }: { curve: number[]; soc: number; w: number; h: number }) {
  const min = Math.min(...curve), max = Math.max(...curve), pad = Math.max(0.05, (max - min) * 0.15);
  const lo = min - pad, hi = max + pad, px = 44, py = 10, cw = w - px - 12, ch = h - py - 26;
  const x = (s: number) => px + ((100 - s) / 100) * cw, y = (v: number) => py + ch * (1 - (v - lo) / (hi - lo));
  const d = curve.map((v, i) => `${i ? 'L' : 'M'}${x((i / (curve.length - 1)) * 100).toFixed(1)} ${y(v).toFixed(1)}`).join('');
  const volts = ocvAt(curve, soc), left = x(soc) > w - 80;
  return (
    <svg class="battchart" width={w} height={h} role="img" aria-label="Voltage against charge left">
      {lines(lo, hi).map(v => <g key={v}><line class="g" x1={px} x2={px + cw} y1={y(v)} y2={y(v)} /><text x={px - 7} y={y(v) + 4} text-anchor="end">{v.toFixed(1)} V</text></g>)}
      {[100, 75, 50, 25, 0].map(s => <text key={s} x={x(s)} y={h - 6} text-anchor="middle">{s}{s === 100 ? ' %' : ''}</text>)}
      <path d={d} />
      <line class="m" x1={x(soc)} x2={x(soc)} y1={py} y2={py + ch} />
      <circle cx={x(soc)} cy={y(volts)} r="6" />
      <text class="val" x={x(soc) + (left ? -12 : 12)} y={Math.max(14, y(volts) - 9)} text-anchor={left ? 'end' : 'start'}>{volts.toFixed(3)} V</text>
    </svg>
  );
}

/** The little curve in the list of types. */
export function MiniCurve({ curve }: { curve: number[] }) {
  const min = Math.min(...curve), max = Math.max(...curve);
  const d = curve.map((v, i) => `${i ? 'L' : 'M'}${(1 + (1 - i / (curve.length - 1)) * 42).toFixed(1)} ${(2 + 20 * (1 - (v - min) / (max - min || 1))).toFixed(1)}`).join('');
  return <svg class="mini" width="44" height="24" aria-hidden="true"><path d={d} /></svg>;
}
