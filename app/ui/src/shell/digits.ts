/** Digits behind the point that show a typed value whole, at least `min`: 0.005 mA is not 0.01 mA. */
export function digitsOf(v: number, min: number): number {
  if (!isFinite(v) || v === 0) return min;
  const [m, e] = v.toExponential(5).split('e'), used = m.replace('-', '').replace(/\.?0+$/, '').replace('.', '').length - 1 - +e;
  return Math.min(12, Math.max(min, used));
}
