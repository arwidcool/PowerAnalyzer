// The figures of a selection as a Markdown table, for a bug report. Figures only: no unit, file or people's names.
// Pure, tests/issue.test.mjs.
export function issueTable(rows: [string, string][]): string {
  const cell = (s: string) => s.replace(/\|/g, '\\|').replace(/\s+/g, ' ').trim();
  return ['| Figure | Value |', '|---|---|', ...rows.map(([k, v]) => `| ${cell(k)} | ${cell(v)} |`)].join('\n') + '\n';
}
