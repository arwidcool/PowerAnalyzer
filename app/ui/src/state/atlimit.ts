// "At the limit": what the output does when the current reaches the limit. The unit's own setting (group ATLIMIT).
import { computed } from '@preact/signals';
import { ext, extNum, has } from './unit';

export type AtLimit = 'HOLD' | 'FOLD' | 'TRIP';
export const AT_LIMIT: Record<string, AtLimit> = { 'Hold current': 'HOLD', 'Fold back': 'FOLD', 'Turn off': 'TRIP' };
/** The unit's choice. Null: this firmware has none. */
export const atLimit = computed<AtLimit | null>(() => {
  const m = has('ATLIMIT') ? ext.value['CURR:LIM:MODE'] : null;
  return m === 'HOLD' || m === 'FOLD' || m === 'TRIP' ? m : null;
});
export const limitDelay = computed(() => (has('ATLIMIT') ? extNum('CURR:LIM:DEL') : null));
/** The word before the current limit: "Limit 500 mA", "Fold at 500 mA", "Off at 500 mA". */
export const limitWord = computed(() => (atLimit.value === 'FOLD' ? 'Fold at' : atLimit.value === 'TRIP' ? 'Off at' : 'Limit'));
/** The unit keeps one figure, 1 ms to 10 s. */
export const nearDelay = (s: number) => Math.min(10, Math.max(0.001, +s.toPrecision(1)));
export const delayText = (s: number) => (s < 0.9995 ? `${Math.round(s * 1000)} ms` : `${+s.toFixed(1)} s`);
