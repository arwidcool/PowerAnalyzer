// What the common multimeters want to hear. One command a line. Pure.
// {A} in the amps lines: the largest current to come, for a fixed range. A line with ? waits for its answer.
// No averaging filter in any of them: the app wants every reading as it is.
// volts, amps: set the function, direct current, the finest reading. read: one reading. No read: the meter sends by itself.
export type SetId = 'scpi' | 'k2000' | 'keithley' | 'rigol' | 'owon' | 'fluke45' | 'fluke287' | 'talks' | 'other';
export type Way = 'web' | 'serial' | 'net' | 'visa';
export type Eol = 'lf' | 'cr' | 'crlf';
export interface MeterCfg {
  way: Way; set: SetId; port: string; host: string; tcp: number; baud: number; frame: string; eol: Eol;
  init: string; volts: string; amps: string; read: string; end: string;
}
export interface MeterSet extends Pick<MeterCfg, 'init' | 'volts' | 'amps' | 'read' | 'end' | 'baud' | 'tcp' | 'eol'> { id: SetId; name: string; of: string }

export const SETS: MeterSet[] = [
  { id: 'scpi', name: 'SCPI bench meter', of: 'Keysight, Agilent, HP 34401A, Siglent SDM, Fluke 8845A', baud: 9600, tcp: 5025, eol: 'lf',
    init: '*CLS\nSYST:REM', volts: 'CONF:VOLT:DC\nVOLT:DC:NPLC 10', amps: 'CONF:CURR:DC\nCURR:DC:NPLC 10', read: 'READ?', end: 'SYST:LOC' },
  // Long commands in a row overrun its serial port: each waits for *OPC?.
  { id: 'k2000', name: 'Keithley 2000', of: 'RS-232', baud: 9600, tcp: 5025, eol: 'lf',
    init: '*CLS\nINIT:CONT OFF\nFORM:ELEM READ\n*OPC?',
    volts: "SENS:FUNC 'VOLT:DC'\nSENS:VOLT:DC:RANG:AUTO ON\n*OPC?\nSENS:VOLT:DC:NPLC 10\nSENS:VOLT:DC:AVER:STAT OFF\n*OPC?",
    amps: "SENS:FUNC 'CURR:DC'\nSENS:CURR:DC:RANG {A}\n*OPC?\nSENS:CURR:DC:NPLC 10\nSENS:CURR:DC:AVER:STAT OFF\n*OPC?", read: 'READ?', end: 'INIT:CONT ON' },
  { id: 'keithley', name: 'Keithley', of: 'DMM6500, DMM7510', baud: 9600, tcp: 5025, eol: 'lf',
    init: '*CLS',
    volts: 'SENS:FUNC "VOLT:DC"\nSENS:VOLT:DC:RANG:AUTO ON\nSENS:VOLT:DC:NPLC 10\nSENS:VOLT:DC:AVER:STAT OFF',
    amps: 'SENS:FUNC "CURR:DC"\nSENS:CURR:DC:RANG {A}\nSENS:CURR:DC:NPLC 10\nSENS:CURR:DC:AVER:STAT OFF', read: 'READ?', end: '' },
  { id: 'rigol', name: 'Rigol DM3000', of: 'DM3058, DM3068', baud: 9600, tcp: 5555, eol: 'lf',
    init: 'CMDSET AGILENT\nSYST:REM', volts: 'CONF:VOLT:DC\nVOLT:DC:NPLC 10', amps: 'CONF:CURR:DC\nCURR:DC:NPLC 10', read: 'READ?', end: 'SYST:LOC' },
  { id: 'owon', name: 'OWON XDM', of: 'XDM1041, XDM1241, XDM2041', baud: 115200, tcp: 3000, eol: 'lf',
    init: 'SYST:REM', volts: 'CONF:VOLT:DC AUTO\nRATE S', amps: 'CONF:CURR:DC AUTO\nRATE S', read: 'MEAS1?', end: 'SYST:LOC' },
  { id: 'fluke45', name: 'Fluke 45, 8808A', of: 'RS-232', baud: 9600, tcp: 5025, eol: 'crlf', init: 'REMS', volts: 'VDC\nAUTO\nRATE S', amps: 'ADC\nAUTO\nRATE S', read: 'MEAS1?', end: 'LOCS' },
  { id: 'fluke287', name: 'Fluke 287, 289', of: 'IR cable', baud: 115200, tcp: 5025, eol: 'cr', init: '', volts: '', amps: '', read: 'QM', end: '' },
  { id: 'talks', name: 'Sends by itself', of: 'Meters that send each reading as text', baud: 9600, tcp: 5025, eol: 'lf', init: '', volts: '', amps: '', read: '', end: '' },
  { id: 'other', name: 'Other', of: 'Your own commands', baud: 9600, tcp: 5025, eol: 'lf', init: '', volts: '', amps: '', read: 'READ?', end: '' },
];
export const setOf = (id: SetId) => SETS.find(s => s.id === id) ?? SETS[0];
export const BAUDS = [1200, 2400, 4800, 9600, 19200, 38400, 57600, 115200], FRAMES = ['8N1', '8N2', '7E1', '7O1', '8E1', '8O1'];

export const pickSet = (c: MeterCfg, id: SetId): MeterCfg => { const { init, volts, amps, read, end, baud, tcp, eol } = setOf(id); return { ...c, set: id, init, volts, amps, read, end, baud, tcp, eol }; };
export const FIRST: MeterCfg = pickSet({ way: 'serial', set: 'scpi', port: '', host: '', tcp: 5025, baud: 9600, frame: '8N1', eol: 'lf', init: '', volts: '', amps: '', read: '', end: '' }, 'scpi');
/** What was kept from the last time, less all that makes no sense. */
export function cleanCfg(o: unknown): MeterCfg {
  const x = (o && typeof o === 'object' ? o : {}) as Record<string, unknown>, id = SETS.some(s => s.id === x.set) ? x.set as SetId : FIRST.set, d = pickSet(FIRST, id);
  const text = (k: 'port' | 'host' | 'init' | 'volts' | 'amps' | 'read' | 'end') => (typeof x[k] === 'string' && (x[k] as string).length < 2000 ? x[k] as string : d[k]);
  const n = (k: 'tcp' | 'baud', hi: number) => (Number.isInteger(x[k]) && (x[k] as number) > 0 && (x[k] as number) <= hi ? x[k] as number : d[k]);
  return { set: id, way: (['web', 'serial', 'net', 'visa'] as const).find(w => w === x.way) ?? d.way, port: text('port'), host: text('host'), tcp: n('tcp', 65535), baud: n('baud', 4e6),
    frame: FRAMES.includes(x.frame as string) ? x.frame as string : d.frame, eol: (['lf', 'cr', 'crlf'] as const).find(e => e === x.eol) ?? d.eol, init: text('init'), volts: text('volts'), amps: text('amps'), read: text('read'), end: text('end') };
}
export const lines = (s: string) => s.split('\n').map(x => x.trim()).filter(Boolean);
/** The function is set by command. Else the user turns the dial. */
export const byCommand = (c: Pick<MeterCfg, 'volts' | 'amps'>) => lines(c.volts).length > 0 && lines(c.amps).length > 0;
