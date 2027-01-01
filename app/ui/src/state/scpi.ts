// SCPI as the firmware reads it (src/net/Scpi.cpp): long or short form in any case, optional [nodes], suffix 1,
// several commands on a line with ';' (each tried after the one before, then from the root), values with m/u/n/k
// and V/A/S, MIN/MAX/DEF. The limit check (limits.ts) and the demo unit both read lines with it. Pure.

/** Command key and the firmware pattern: capitals are the short form, [..] may be left out. */
const PATTERNS: [string, string][] = [
  ['*IDN', '*IDN'], ['*CLS', '*CLS'], ['*OPC', '*OPC'], ['*RST', '*RST'], ['*RCL', '*RCL'], ['*TRG', '*TRG'], ['*STB', '*STB'],
  ['*TST', '*TST'], ['*WAI', '*WAI'], ['*ESE', '*ESE'], ['*ESR', '*ESR'], ['*SRE', '*SRE'],
  ['APPL', '[SOURce]:APPLy'],
  ['SYST:ERR', 'SYSTem:ERRor[:NEXT]'], ['SYST:ERR:COUN', 'SYSTem:ERRor:COUNt'], ['SYST:ERR:ALL', 'SYSTem:ERRor:ALL'], ['SYST:VERS', 'SYSTem:VERSion'], ['SYST:CAP', 'SYSTem:CAPability'], ['SYST:SETT:COUN', 'SYSTem:SETTings:COUNt'],
  ['SYST:FAUL', 'SYSTem:FAULt[:LIST]'], ['SYST:FAUL:CLE', 'SYSTem:FAULt:CLEar'], ['SYST:FAUL:LOG', 'SYSTem:FAULt:LOG'], ['SYST:HARD', 'SYSTem:HARDware'],
  ['SYST:REB', 'SYSTem:REBoot'], ['SYST:FACT', 'SYSTem:FACTory'], ['SYST:POW:SOUR', 'SYSTem:POWer:SOURce'], ['SYST:STR', 'SYSTem:STReam'],
  ['SYST:REM', 'SYSTem:REMote'], ['SYST:LOC', 'SYSTem:LOCal'], ['SYST:RWL', 'SYSTem:RWLock'],
  ['SYST:REC', 'SYSTem:RECord'], ['SYST:PAN', 'SYSTem:PANel'], ['SYST:PAN:BRIG', 'SYSTem:PANel:BRIGhtness'], ['SYST:PAN:STAR', 'SYSTem:PANel:STARt'],
  ['SYST:TIME', 'SYSTem:TIME'], ['SYST:DATE', 'SYSTem:DATE'], ['SYST:PRES', 'SYSTem:PRESet'],
  ['SYST:COMM:LAN:ADDR', 'SYSTem:COMMunicate:LAN:ADDRess'], ['SYST:COMM:LAN:DHCP', 'SYSTem:COMMunicate:LAN:DHCP'],
  ['SYST:COMM:LAN:MASK', 'SYSTem:COMMunicate:LAN:MASK'], ['SYST:COMM:LAN:LINK', 'SYSTem:COMMunicate:LAN:LINK'], ['SYST:COMM:USB:LINK', 'SYSTem:COMMunicate:USB:LINK'], ['SYST:COMM:DRIV', 'SYSTem:COMMunicate:DRIVer'],
  ['SYST:RSEN', 'SYSTem:RSENse[:STATe]'],
  ['VOLT', '[SOURce]:VOLTage[:LEVel][:IMMediate][:AMPLitude]'],
  ['VOLT:PROT', '[SOURce]:VOLTage:PROTection[:LEVel]'], ['VOLT:MAX', '[SOURce]:VOLTage:MAXimum'],
  ['CURR', '[SOURce]:CURRent[:LEVel][:IMMediate][:AMPLitude]'], ['CURR', '[SOURce]:CURRent:LIMit[:AMPLitude]'],
  ['CURR:LIM:MODE', '[SOURce]:CURRent:LIMit:MODE'], ['CURR:LIM:DEL', '[SOURce]:CURRent:LIMit:DELay'], ['CURR:LIM:STAT', '[SOURce]:CURRent:LIMit:STATe'],
  ['CURR:MAX', '[SOURce]:CURRent:MAXimum'], ['CURR:PROT', '[SOURce]:CURRent:PROTection[:LEVel]'],
  ['CURR:PROT:DEL', '[SOURce]:CURRent:PROTection:DELay'], ['POW:LIM', '[SOURce]:POWer:LIMit'],
  ['OUTP', 'OUTPut[:STATe]'], ['OUTP:MODE', 'OUTPut:MODE'], ['OUTP:MODE:EVEN', 'OUTPut:MODE:EVENt'], ['OUTP:REL', 'OUTPut:RELay'], ['OUTP:REL:CHAR', 'OUTPut:RELay:CHARge'],
  ['OUTP:DISC', 'OUTPut:DISCharge[:STATe]'], ['OUTP:DISC:AUTO', 'OUTPut:DISCharge:AUTO'],
  ['OUTP:DISC:TIME', 'OUTPut:DISCharge:TIME'], ['OUTP:PROT:SHOR', 'OUTPut:PROTection:SHORt'],
  ['SOUR:BATT:CURV', '[SOURce]:BATTery:CURVe'], ['SOUR:BATT:CAP', '[SOURce]:BATTery:CAPacity'],
  ['SOUR:BATT:SOC', '[SOURce]:BATTery:SOC'], ['SOUR:BATT:RES', '[SOURce]:BATTery:RESistance'],
  ['SOUR:BATT:CUT', '[SOURce]:BATTery:CUToff'], ['SOUR:BATT:SPE', '[SOURce]:BATTery:SPEed'],
  ['SOUR:BATT:EMPT', '[SOURce]:BATTery:EMPTy'], ['SOUR:BATT:STAT', '[SOURce]:BATTery:STATe'],
  ['SOUR:BATT', '[SOURce]:BATTery'],
  ['SOUR:SEQ:CLE', '[SOURce]:SEQuence:CLEar'], ['SOUR:SEQ:ADD', '[SOURce]:SEQuence:ADD'],
  ['SOUR:SEQ:REP', '[SOURce]:SEQuence:REPeat'], ['SOUR:SEQ:STAT', '[SOURce]:SEQuence:STATe'],
  ['SOUR:SEQ', '[SOURce]:SEQuence'],
  ['CURR:RANG', '[SENSe]:CURRent[:DC]:RANGe[:UPPer]'], ['CURR:RANG:AUTO', '[SENSe]:CURRent[:DC]:RANGe:AUTO'],
  ['CURR:ZERO', '[SENSe]:CURRent[:DC]:ZERO[:IMMediate]'], ['CURR:ZERO:FULL', '[SENSe]:CURRent[:DC]:ZERO[:IMMediate]:FULL'], ['CURR:ZERO:CLE', '[SENSe]:CURRent[:DC]:ZERO:CLEar'], ['CURR:ZERO:SWE', '[SENSe]:CURRent[:DC]:ZERO:SWEep'], ['CURR:ZERO:STAT', '[SENSe]:CURRent[:DC]:ZERO:STATe'], ['CURR:ZERO:AUTO', '[SENSe]:CURRent[:DC]:ZERO:AUTO'], ['CURR:HIDE', '[SENSe]:CURRent[:DC]:HIDE'],
  ['CURR:RANG:MODE', '[SENSe]:CURRent[:DC]:RANGe:MODE'], ['CURR:RANG:LOW', '[SENSe]:CURRent[:DC]:RANGe:LOW'],
  ['CURR:RANG:MID', '[SENSe]:CURRent[:DC]:RANGe:MID'], ['CURR:RANG:TIME', '[SENSe]:CURRent[:DC]:RANGe:TIME'], ['CURR:RANG:STAT', '[SENSe]:CURRent[:DC]:RANGe:STATe'], ['CURR:CAL', '[SENSe]:CURRent[:DC]:CALibration[:IMMediate]'], ['CURR:CAL:STAT', '[SENSe]:CURRent[:DC]:CALibration:STATe'], ['CURR:CAL:ABOR', '[SENSe]:CURRent[:DC]:CALibration:ABORt'],
  ['APER', '[SENSe]:APERture'], ['MEAS', 'MEASure[:SCALar][:ALL]'], ['MEAS:VOLT', 'MEASure[:SCALar]:VOLTage[:DC]'],
  ['MEAS:CURR', 'MEASure[:SCALar]:CURRent[:DC]'], ['MEAS:POW', 'MEASure[:SCALar]:POWer[:DC]'], ['READ', 'READ[:ALL]'],
  ['ACQ', 'ACQuire[:STATe]'], ['ACQ:SRAT', 'ACQuire:SRATe'], ['ACQ:PORT', 'ACQuire:PORT'],
  ['STAT:OPER', 'STATus:OPERation[:EVENt]'], ['STAT:OPER:COND', 'STATus:OPERation:CONDition'], ['STAT:OPER:ENAB', 'STATus:OPERation:ENABle'],
  ['STAT:QUES', 'STATus:QUEStionable[:EVENt]'], ['STAT:QUES:COND', 'STATus:QUEStionable:CONDition'], ['STAT:QUES:ENAB', 'STATus:QUEStionable:ENABle'],
  ['STAT:PRES', 'STATus:PRESet'],
  ['CAL:STAT', 'CALibration:STATe'], ['CAL:POIN', 'CALibration:POINt'], ['CAL:SAVE', 'CALibration:SAVE'],
  ['CAL:ABOR', 'CALibration:ABORt'],
  ['CAL:GUID:STAR', 'CALibration:GUIDe:STARt'], ['CAL:GUID:NEXT', 'CALibration:GUIDe:NEXT'], ['CAL:GUID:TAKE', 'CALibration:GUIDe:TAKE'], ['CAL:GUID:VAL', 'CALibration:GUIDe:VALue'], ['CAL:GUID:SKIP', 'CALibration:GUIDe:SKIP'],
  ['CAL:GUID:BACK', 'CALibration:GUIDe:BACK'], ['CAL:GUID:POIN', 'CALibration:GUIDe:POINt'], ['CAL:GUID:APPL', 'CALibration:GUIDe:APPLy'], ['CAL:GUID:SAVE', 'CALibration:GUIDe:SAVE'], ['CAL:GUID:ABOR', 'CALibration:GUIDe:ABORt'],
  ['CAL:GUID:STAT', 'CALibration:GUIDe:STATe'], ['CAL:GUID:DATA', 'CALibration:GUIDe:DATA'],
  ['MMEM:CAT', 'MMEMory:CATalog'], ['MMEM:DEL', 'MMEMory:DELete'], ['MMEM:CARD', 'MMEMory:CARD'], ['MMEM:LOG', 'MMEMory:LOG[:STATe]'], ['MMEM:LOG:INT', 'MMEMory:LOG:INTerval'],
  ['TRIG:PORT', 'TRIGger:PORT'], ['TRIG:EDGE', 'TRIGger:EDGE'], ['TRIG:PULS', 'TRIGger:PULSe'], ['TRIG:ACT', 'TRIGger:ACTion'], ['TRIG:WHEN', 'TRIGger:WHEN'], ['TRIG:EVEN', 'TRIGger:EVENt'],
  ['DIG:LEV', 'DIGital:LEVel'], ['DIG:STAT', 'DIGital:STATe'], ['DIG:ENAB', 'DIGital:ENABle'],
  ['DIG:DIR', 'DIGital:DIRection'], ['DIG:OUTP', 'DIGital:OUTPut'], ['DIG:PULS', 'DIGital:PULSe'], ['DIG:MODE', 'DIGital:MODE'], ['DIG:LIST', 'DIGital:LISTen'],
  ['DIG:SPI:CONF', 'DIGital:SPI:CONFigure'], ['DIG:SPI:TRAN', 'DIGital:SPI:TRANsfer'],
  ['DIG:I2C:CONF', 'DIGital:I2C:CONFigure'], ['DIG:I2C:SCAN', 'DIGital:I2C:SCAN'], ['DIG:I2C:WRIT', 'DIGital:I2C:WRITe'],
  ['DIG:I2C:READ', 'DIGital:I2C:READ'], ['DIG:I2C:WRRD', 'DIGital:I2C:WRRD'], ['DIG:I2C:FREE', 'DIGital:I2C:FREE'],
  ['DIG:UART:CONF', 'DIGital:UART:CONFigure'], ['DIG:UART:WRIT', 'DIGital:UART:WRITe'], ['DIG:UART:READ', 'DIGital:UART:READ'],
];

interface Node { short: string; long: string; optional: boolean }
function compile(pattern: string): Node[] {
  return pattern.replace(/\[:/g, ':[').replace(/\]:/g, ']:').split(':').filter(Boolean).map(t => {
    const optional = t.startsWith('['), name = t.replace(/[[\]]/g, '');
    return { short: name.replace(/[a-z]/g, ''), long: name.toUpperCase(), optional };
  });
}
const COMPILED = PATTERNS.map(([key, p]) => ({ key, nodes: compile(p) }));

function match(nodes: Node[], parts: string[], i = 0, j = 0): boolean {
  if (i === nodes.length) return j === parts.length;
  const n = nodes[i], w = parts[j];
  if (w !== undefined && (w === n.short || w === n.long || w === `${n.short}1` || w === `${n.long}1`) && match(nodes, parts, i + 1, j + 1)) return true;
  return n.optional && match(nodes, parts, i + 1, j);
}
const find = (parts: string[]) => COMPILED.find(c => match(c.nodes, parts))?.key ?? null;

export interface Cmd {
  /** Command key from the table above, null when the unit would not know it. */
  key: string | null;
  /** Every key the header could mean (path of the command before, or from the root). */
  keys: string[];
  query: boolean;
  /** The argument text, trimmed. */
  args: string;
  /** The header as typed, for messages. */
  header: string;
}

export function splitLine(line: string): string[] {
  const out: string[] = []; let cur = '', q = '';
  for (const ch of line) {
    if (q) { if (ch === q) q = ''; cur += ch; continue; }
    if (ch === '"' || ch === "'") { q = ch; cur += ch; continue; }
    if (ch === ';') { out.push(cur); cur = ''; continue; }
    cur += ch;
  }
  out.push(cur);
  return out.map(s => s.trim()).filter(Boolean);
}

export function parseLine(line: string): Cmd[] {
  let path: string[] = [];
  return splitLine(line).map(unit => {
    const m = /^([^\s?]*)(\?)?\s*([\s\S]*)$/.exec(unit)!;
    const header = m[1], query = !!m[2], args = m[3].trim();
    const root = header.startsWith(':'), star = header.startsWith('*');
    const parts = header.toUpperCase().replace(/^:/, '').split(':');
    const tries = star || root || !path.length ? [parts] : [[...path, ...parts], parts];
    const keys: string[] = []; let used: string[] | null = null;
    for (const t of tries) { const k = find(t); if (k) { keys.push(k); used ??= t; } }
    if (!star) path = (used ?? parts).slice(0, -1);
    return { key: keys[0] ?? null, keys, query, args, header };
  });
}

const NUM = /^([+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:e[+-]?\d+)?)\s*([munk])?\s*([vas])?$/i;
const SCALE: Record<string, number> = { m: 1e-3, u: 1e-6, n: 1e-9, k: 1e3 };
/** A value as the unit reads it, or null when it would not. 'M' is milli. */
export function parseNum(s: string, min = 0, max = 0, def = min): number | null {
  const t = s.trim();
  if (/^MIN(IMUM)?$/i.test(t)) return min;
  if (/^MAX(IMUM)?$/i.test(t)) return max;
  if (/^DEF(AULT)?$/i.test(t)) return def;
  const m = NUM.exec(t); if (!m) return null;
  const v = Number(m[1]) * (m[2] ? SCALE[m[2].toLowerCase()] : 1);
  return isFinite(v) ? v : null;
}
export const parseBool = (s: string): boolean | null => {
  const t = s.trim();
  if (/^ON$/i.test(t)) return true;
  if (/^OFF$/i.test(t)) return false;
  const v = parseNum(t); return v === null ? null : v !== 0;
};
/** Split arguments at ',' outside quotes. */
export const argList = (s: string) => (s === '' ? [] : s.split(',').map(x => x.trim()));
