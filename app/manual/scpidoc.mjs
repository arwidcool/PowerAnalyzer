// What the programming manual adds to the command list of gen.mjs: the answer of every question. The rest comes from the same list.
import { inline, tbl } from './lib.mjs';
import { SCPI, ERRORS, short } from './gen.mjs';

/** [answer as the unit sends it, what its values are]. By the short form. manual.test.mjs: every question has one. */
export const ANSWER = {
  'OUTP': ['1'], 'VOLT': ['3.300000', 'V'], 'CURR:LIM': ['0.100000', 'A. 0: not set'], 'CURR': ['0.100000', 'A'], 'CURR:LIM:MODE': ['HOLD'], 'CURR:LIM:DEL': ['0.100000', 's'],
  'CURR:LIM:STAT': ['NONE', 'LIM: at the limit, FOLD: folded back, TRIP: switched off'], 'OUTP:MODE': ['CV', 'CV, CC or OFF'], 'OUTP:MODE:EVEN': ['2,0.014200', 'Times at the limit, seconds in all, since this connection last asked'],
  'OUTP:REL': ['AUTO'], 'OUTP:REL:CHAR': ['1'], 'OUTP:DISC': ['0'], 'OUTP:DISC:AUTO': ['1'], 'OUTP:DISC:TIME': ['10.000000', 's'], 'SYST:RSEN': ['0'],
  'MEAS': ['3.300021,0.000004213,0.000013903', 'V, A, W'], 'MEAS:VOLT': ['3.300021', 'V'], 'MEAS:CURR': ['0.000004213', 'A'], 'MEAS:POW': ['0.000013903', 'W'], 'READ': ['3.300021,0.000004213,0.000013903', 'V, A, W'], 'APER': ['0.010000', 's'],
  'CURR:RANG': ['0.000600', 'A, the top of the range in use: 0.0006 Low, 0.06 Mid, 3.3 High'], 'CURR:RANG:AUTO': ['1'], 'CURR:RANG:LOW': ['0.000400', 'A'], 'CURR:RANG:MID': ['0.020000', 'A'], 'CURR:RANG:STAT': ['0'], 'CURR:RANG:TIME': ['0.000011250', 's. 0: none yet'],
  'CURR:RANG:MODE': ['SOFT'], 'CURR:RANG:PART': ['NEW'], 'CURR:HIDE': ['0.000000', 's. 0: off'], 'ACQ': ['1'], 'ACQ:SRAT': ['400000'], 'ACQ:PORT': ['5026'],
  'VOLT:PROT': ['16.000000', 'V'], 'CURR:PROT': ['3.300000', 'A'], 'CURR:PROT:DEL': ['0.005000', 's'], 'OUTP:PROT:SHOR': ['1'], 'POW:LIM': ['5.000000', 'W'], 'VOLT:MAX': ['15.200000', 'V'], 'CURR:MAX': ['3.300000', 'A'],
  'SYST:FAUL': ['0,"No fault"', 'Code and name, one pair for each fault'], 'SYST:FAUL:LOG': ['0,"No fault",0,0', 'Code, name, seconds ago, value, newest first. 9.91E+37 s: before the last restart'],
  'CURR:ZERO': ['0'], 'CURR:ZERO:STAT': ['0'], 'CURR:ZERO:SWE': ['0', 'Percent. 0: not running'], 'CURR:ZERO:AUTO': ['1'],
  'CURR:CAL:STAT': ['1,40,144,1,…', 'State, percent, seconds left, part, how far off Low, Mid and High were in A, current at the output in A, seconds since the start. State: 0 idle, 1 runs, 2 done, 3 a load is connected, 4 stopped'],
  'CAL:GUID:STAT': ['READ,VOLT,1,10,0,0.1,0,0.1003,0.0000000,0,2,0,NONE', 'State, part, point, points, points left out, set V, set A, V and A the unit reads, seconds left, seconds it stands still, 1 when not saved, note'],
  'CAL:GUID:POIN': ['1,5,0,4.99872,0,5.00021,4.99871', 'State, set V, set A, meter, volts of the meter, unit before, unit after. State: 0 to do, 1 taken, 2 skipped, 3 and more left out', '1'],
  'CAL:GUID:DATA': ['"PACAL1",1A2B3C4D5E6F7788,7,1663,9F01A2B3', 'Of 0: unit, blocks, bytes, checksum. Of 1 and up: a block in hex', '0'],
  'CAL:STAT': ['0,NONE,0,0.000000,0,20261217,61', 'State, item, point, reading, 1 when not saved, date of the calibration, zero points. State: 0 idle, 1 reads, 2 waits for the meter, 3 waits for the other point'],
  'BATT': ['1,80.000000,0.012400,…', 'State, charge in %, Ah drawn, voltage without load, voltage set now, largest drop since the last question. State: 0 off, 1 on, 2 paused, 3 empty'],
  'BATT:STAT': ['ON'], 'BATT:CURV': ['3.000000,3.300000,…', '21 values, V'], 'BATT:CAP': ['1.000000', 'Ah'], 'BATT:SOC': ['80.000000', '%'], 'BATT:RES': ['0.150000', 'Ω'], 'BATT:CUT': ['3.000000', 'V'], 'BATT:SPE': ['1'], 'BATT:EMPT': ['OFF'],
  'SEQ': ['1,2,1,0.3500', 'State, step, repeat, seconds. State: 0 off, 1 runs, 2 waits for the output'], 'SEQ:ADD': ['STEP,3.300000,…', 'With a number: that step, as it was added'], 'SEQ:REP': ['1'], 'SEQ:STAT': ['0'],
  'TRIG:PORT': ['OFF'], 'TRIG:EDGE': ['RISE'], 'TRIG:PULS': ['0.000000,0.000010', 's, delay and width'], 'TRIG:ACT': ['NONE'], 'TRIG:WHEN': ['BUS'], 'TRIG:EVEN': ['7,2,918400,102400', 'Run, how many, then the newest 16 as sample numbers of that run'],
  'DIG:ENAB': ['1'], 'DIG:LEV': ['5', 'D0 is bit 0. 5: D0 and D2 high'], 'DIG:STAT': ['5'], 'DIG:LIST': ['OFF'], 'DIG:DIR': ['0', 'One bit each, 1 is an output'], 'DIG:OUTP': ['0', 'The set levels'],
  'DIG:MODE': ['I2C'], 'DIG:UART:CONF': ['115207,8,N,1', 'The speed the unit really makes'], 'DIG:UART:READ': ['0,0,48690D0A', 'Lost, with errors, bytes in hex'], 'DIG:UART:TREA': ['0,0,7,1,4,918400,48690D0A', 'Lost, with errors, run, pieces, for each piece the count of its bytes and its sample number, then the bytes in hex'],
  'DIG:SPI:CONF': ['1562500,0,MSB,LOW', 'The clock the unit really makes'], 'DIG:SPI:TRAN': ['00EF4018', 'As many bytes as were sent'], 'DIG:I2C:CONF': ['400000', 'The clock the unit really makes'], 'DIG:I2C:SCAN': ['60,104', 'Decimal addresses, 7 bits'], 'DIG:I2C:READ': ['68', 'Bytes in hex'], 'DIG:I2C:WRRD': ['68', 'Bytes in hex'], 'DIG:I2C:FREE': ['0'],
  'DIG:TIME': ['7,1,918400,…', 'Run, transfers since the start, then four sample numbers for each: start, and for I2C first byte written, second start, first byte read. 0: none'],
  'SYST:ERR': ['0,"No error"'], 'SYST:ERR:COUN': ['0'], 'SYST:ERR:ALL': ['-113,"Undefined header",…'], 'SYST:VERS': ['1999.0'], 'SYST:CAP': ['BATT,SEQ,RELAY,…', 'Names, one for each function'],
  'SYST:HARD': ['1003143,23600,29810', 'Bits, input in mV, charge pump in mV. The bits are in the table below'], 'SYST:POW:SOUR': ['USB,20.940', 'USB or DC, and V'], 'SYST:TIME': ['14,5,30', 'Hours, minutes, seconds'], 'SYST:DATE': ['2026,12,29', 'Year, month, day'],
  'SYST:PAN': ['2,23600,3300,0,0,254,133', 'Link (0 none, 2 up, 3 updating), input mV, output mV, fan rpm, fan %, temperature in 0.1 °C (32767: none), bits'], 'SYST:PAN:BRIG': ['100', '%'], 'SYST:PAN:STAR': ['HOME'],
  'SYST:COMM:LAN:ADDR': ['"192.168.1.50"', 'The address in use now'], 'SYST:COMM:LAN:MASK': ['"255.255.255.0"'], 'SYST:COMM:LAN:DHCP': ['1'], 'SYST:COMM:LAN:LINK': ['100,FULL', 'Mbit/s and duplex. 0,DOWN: no cable'], 'SYST:COMM:USB:LINK': ['5000,"10.77.0.1"', 'Mbit/s and address. 0,"": no cable'],
  'SYST:COMM:DRIV': ['0', '0 nobody holds it, 1 this connection, 2 another one'], 'SYST:SETT:COUN': ['18'], 'SYST:STR': ['0,0,0,0,0', 'All, then by reason'], 'SYST:REC': ['0'], 'MMEM:CAT': ['"APP.JS",812034,2026-12-28', 'Name, bytes, date of each file, 20 at most. With a number: from that file on'],
  '*IDN': ['PowerAnalyzer,SMU V1.0,…,0.1.98', 'Maker, model, serial, firmware'], '*TST': ['0', 'Start checks that failed'], '*OPC': ['1', 'Comes when the output has settled'], '*ESE': ['0'], '*ESR': ['0', 'Reading clears it'], '*SRE': ['0'], '*STB': ['0'],
  'STAT:OPER': ['256', 'Reading clears it'], 'STAT:OPER:COND': ['768'], 'STAT:OPER:ENAB': ['0'], 'STAT:QUES': ['0', 'Reading clears it'], 'STAT:QUES:COND': ['0'], 'STAT:QUES:ENAB': ['0'],
};
const long = h => h.replace(/[[\]]/g, m => `<i class="opt">${m}</i>`);
/** Command with its full form, values, answer, what it does. */
const cmds = g => () => tbl(['Command', 'Values', 'Answer to a question', 'Does'], SCPI[g].map(([h, m, v, d]) => {
  const s = short(h), a = m.includes('?') ? ANSWER[s] : null;
  if (m.includes('?') && !a) throw new Error(`scpidoc.mjs has no answer for ${s}`);
  return [`<code class="anchor" data-id="cmd-${s.replace(/[^A-Za-z0-9]/g, '').toLowerCase()}" data-ix="${s}">${s}</code>${m === '?' ? '<code>?</code>' : m === '!?' ? ' <span class="dim">and ?</span>' : ''}<span class="full">${long(h)}</span>`, inline(v), a ? `<code>${a[0]}</code>${a[1] ? `<span class="ans">${inline(a[1])}</span>` : ''}` : '', inline(d)];
}), 'cmds');
/** Every command on one line, in the order of the alphabet. */
const all = () => tbl(['Command', 'Sets', 'Asks', 'Does'], Object.values(SCPI).flat().map(r => ({ s: short(r[0]), r })).sort((a, b) => a.s.localeCompare(b.s, 'en')).map(({ s, r }) => [`<a href="#cmd-${s.replace(/[^A-Za-z0-9]/g, '').toLowerCase()}"><code>${s}</code></a>`, r[1].includes('!') ? 'Yes' : '', r[1].includes('?') ? 'Yes' : '', inline(r[3])]), 'allc');
const URL = 'https://github.com/arwidcool/PowerAnalyzer/blob/main/docs/manuals/';
export const progGen = {
  ...Object.fromEntries(Object.keys(SCPI).map(g => [`cmds ${g}`, cmds(g)])), 'all commands': all,
  'scpi errors': () => tbl(['Number', 'Words', 'Means'], ERRORS.map(([n, w, d]) => [String(n), w, d])),
  manuals: () => `<p class="seealso"><span class="lbl">Other manuals</span><a class="xref" href="${URL}PowerAnalyzer-User-Manual.pdf">User Manual</a>: the app. <a class="xref" href="${URL}PowerAnalyzer-Hardware-Manual.pdf">Hardware Manual</a>: connectors, limits and care.</p>`,
};

export const FRONT = ['pgabout', 'pgfirst'];
export const PARTS = [
  { id: 'p1', roman: 'I', title: 'Connect', tab: 'Connect', blurb: 'Every way into the unit, the address and port of each, and the first line you send.', chapters: ['ways', 'visa'] },
  { id: 'p2', roman: 'II', title: 'The language', tab: 'SCPI', blurb: 'How a line is built, when an answer comes, and how to find out what went wrong.', chapters: ['lines', 'waiting', 'errors', 'statusreg'] },
  { id: 'p3', roman: 'III', title: 'Commands', tab: 'Commands', blurb: 'Every command with its values and its answer. The list of all of them in the order of the alphabet is the last chapter of this part.', chapters: ['c-output', 'c-measure', 'c-protect', 'c-source', 'c-trig', 'c-logic', 'c-bus', 'c-cal', 'c-system', 'c-common', 'c-all'] },
  { id: 'p4', roman: 'IV', title: 'Python', tab: 'Python', blurb: 'The package for the unit: control, recordings of every sample, and tests.', chapters: ['py-start', 'py-unit', 'py-rec', 'py-test'] },
  { id: 'p5', roman: 'V', title: 'Examples', tab: 'Examples', blurb: 'Programs to copy. Each does one job from start to end.', chapters: ['ex-measure', 'ex-source', 'ex-bus'] },
  { id: 'p6', roman: 'VI', title: 'Samples over the network', tab: 'Samples', blurb: 'The stream of raw samples on port 5026, byte by byte, for a reader of your own.', chapters: ['stream', 'convert'] },
  { id: 'p7', roman: 'VII', title: 'The desktop app', tab: 'Desktop', blurb: 'What the desktop app adds: a command line, tests with a report, its own Python library and access for agents.', chapters: ['cli', 'limitsfile', 'applib', 'mcp'] },
];
export const SEE = [
  ['LXI', 'VISA', 'visa'], ['PyVISA', 'VISA', 'visa'], ['telnet', 'Socket', 'ways#Ports'], ['LabVIEW', 'VISA', 'visa'], ['MATLAB', 'VISA', 'visa'], ['terminator', 'Lines', 'lines#Lines and answers'], ['timeout', 'Waiting', 'waiting'], ['SRQ', 'Service request', 'statusreg#Service request'],
  ['NaN', 'Special values', 'lines#Special values'], ['not a number', 'Special values', 'lines#Special values'], ['over range', 'Special values', 'lines#Special values'], ['numpy', 'Samples', 'py-rec#Samples'], ['CI', 'Reports', 'cli#Options of a test'], ['JUnit', 'Reports', 'cli#Options of a test'],
  ['coulomb', 'Charge', 'py-rec#Figures'], ['OVP', 'Over-voltage trip', 'c-protect'], ['OCP', 'Over-current trip', 'c-protect'], ['compliance', 'Current limit', 'c-output'], ['Kelvin', 'Remote sense', 'c-output'], ['list mode', 'Sequence', 'c-source#Sequence'], ['tare', 'Zero', 'c-cal'], ['WebSocket', 'Ports', 'ways#Ports'],
];
