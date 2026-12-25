// The unit names its faults in short code words. These are the words the user reads. Pure, tests/faultwords.test.mjs.
const WORDS: Record<string, string> = {
  v5f_lost: 'Main core lost', v3f_lost: 'Display core lost', ovp_trip: 'Over-voltage', ilim_trip: 'Over-current', selftest: 'Self-test', supply_drop: 'Supply drop', charge_pump: 'Charge pump',
  discharge_timeout: 'Discharge timeout', pd_refused: 'USB-C power refused', pd_lost: 'USB-C power lost', hse_lost: 'Clock lost',
  acq: 'Sampling', sense: 'Sense', rails: 'Supply rails', cal: 'Calibration', settings: 'Settings', usb: 'USB', usb_link: 'USB link',
  panel: 'Front panel', panel_update: 'Front panel update', trig: 'Trigger port', ethernet: 'Ethernet', logic: 'Logic port', fonts: 'Fonts',
};
/** A word not known here is shown as the unit sent it, with spaces. */
export const faultWords = (name: string) => WORDS[name] ?? (/^[a-z0-9]+(_[a-z0-9]+)*$/.test(name) ? name[0].toUpperCase() + name.slice(1).replace(/_/g, ' ') : name);

/** Codes with words of their own. */
export const DISTURBED = 56, LIMIT_OFF = 58, WATCHDOG = 59;
export const DISTURBED_TEXT = ['Disturbed.', 'Power off for 30 s.'];
export const faultName = (code: number, name: string) => (code === DISTURBED ? 'Disturbed reading' : code === LIMIT_OFF ? 'Off at the limit' : code === WATCHDOG ? 'Watchdog' : faultWords(name));
/** What is said of a new one: "Over-voltage trip", "Watchdog". One that leaves the output on is no trip. */
export const faultSaid = (code: number, name: string, off: boolean) => (!off || code === LIMIT_OFF || code === WATCHDOG ? name : `${name} trip`);

/** A refusal of the unit in words: without the standard's own name for a conflict. */
export function refusalWords(msg: string): string {
  if (/^Settings conflict[;:] *discharge on\b/i.test(msg)) return 'Discharge is running. Try again when it ends.';
  const m = /^Settings conflict[;:] *(.+)$/i.exec(msg);
  return m ? m[1][0].toUpperCase() + m[1].slice(1) : msg;
}
