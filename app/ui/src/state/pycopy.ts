// The SCPI lines typed in the Console as a Python script for clients/poweranalyzer.py. Pure, tests/pycopy.test.mjs.
export function pythonOf(sent: string[]): string {
  // a JSON string is a Python string
  const calls = sent.map(q => (q.includes('?') ? `print(pa.scpi(${JSON.stringify(q)}))` : `pa.scpi(${JSON.stringify(q)})`));
  const note = sent.some(q => q.split(';').some(c => !c.includes('?'))) ? ['# Settings need Allow control in the app.'] : [];
  return ['import poweranalyzer', '', ...note, 'with poweranalyzer.connect("console") as pa:', ...calls.map(c => `    ${c}`)].join('\n') + '\n';
}
