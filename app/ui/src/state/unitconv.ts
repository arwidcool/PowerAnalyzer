// Charge and energy in the unit the user picked (Settings > Display): coulomb and joule, or ampere-hour and watt-hour.
// No imports: the tests load it as it is.
export type QUnit = 'C' | 'Ah';
export type EUnit = 'J' | 'Wh';
/** Charge in coulomb as a value and its base unit. 1 Ah = 3600 C. */
export const chargeIn = (q: number, ah: boolean): [number, QUnit] => (ah ? [q / 3600, 'Ah'] : [q, 'C']);
/** Energy in joule as a value and its base unit. 1 Wh = 3600 J. */
export const energyIn = (e: number, ah: boolean): [number, EUnit] => (ah ? [e / 3600, 'Wh'] : [e, 'J']);
