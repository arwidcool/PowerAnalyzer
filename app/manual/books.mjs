// The books build.mjs makes. USER is the user manual with its in-app guide. The two hardware manuals share the folder content-hw:
// (PROG in scpidoc.mjs is the programming manual, folder content-prog.) A line "%full" or "%solo" opens a part for one of them, "%end" closes it, [[full:...]] and [[solo:...]] do the same inside a line.
import { PARTS, FRONT, SEE } from './structure.mjs';
import { gen, GLOSSARY } from './gen.mjs';
import { full, solo } from './structure-hw.mjs';
import * as PROG from './scpidoc.mjs';

const HEAD = 'content:"PowerAnalyzer  ·  User manual"';
const only = tag => s => {
  const other = tag === 'full' ? 'solo' : 'full', out = []; let skip = false, open = false;
  for (const l of s.replace(/\r/g, '').split('\n')) {
    if (l === '%full' || l === '%solo') { if (open) throw new Error(`${l} inside another part`); open = true; skip = l !== '%' + tag; continue; }
    if (l === '%end') { if (!open) throw new Error('%end without a start'); open = skip = false; continue; }
    if (!skip) out.push(l);
  }
  if (open) throw new Error('a %full or %solo part has no %end');
  return out.join('\n').replace(new RegExp(`\\[\\[${other}:(.*?)\\]\\]`, 'g'), '').replace(new RegExp(`\\[\\[${tag}:(.*?)\\]\\]`, 'g'), '$1');
};

export const USER = { PARTS, FRONT, SEE, gen, GLOSSARY, dir: 'content', guide: true, name: 'User manual', title: 'PowerAnalyzer User Manual', file: 'PowerAnalyzer-User-Manual.pdf', head: HEAD,
  tag: 'Source, measure, stream', cover: ['cover', 'The PowerAnalyzer app with a demo signal'], foot: 'Bench supply and current analyzer, 0 to 15 V, up to 3 A',
  indexNote: 'Sections, tasks, words on screen and the words other instruments use.' };

const hw = { GLOSSARY: [], dir: 'content-hw', tag: 'Source, measure, stream', foot: 'Source-measure unit, 0 to 15 V, up to 3 A', indexNote: "Sections, parts, connectors and the words other instruments use.",
  coverStyle: ' style="border:none"', css: `
.covshot img { width:auto; max-width:100%; max-height:128mm; margin:0 auto; }
figure.vec svg { display:block; width:100%; height:auto; font-family:Barlow, sans-serif; }
ol.steps > li { min-height:5.7mm; margin-bottom:1.9mm; } /* the number box never splits at the end of a page */
table.pins td:first-child { width:14mm; } table.fill td { height:8.4mm; } table.fill td:last-child, table.fill td:nth-last-child(2) { border-left:.5pt solid var(--rule); padding-left:2mm; }
table.co { font-size:8.7pt; line-height:11.8pt; } table.co td { padding:.9mm 3mm .9mm 0; } table.co td:first-child { width:9mm; } table.co td:nth-child(2) { width:36mm; }
` };
export const BOOKS = {
  hardware: { ...hw, ...full, pre: only('full'), name: 'Hardware manual', title: 'PowerAnalyzer Hardware Manual', file: 'PowerAnalyzer-Hardware-Manual.pdf', head: HEAD.replace('User', 'Hardware'), cover: ['hw-cover-full', 'Render of the full instrument'] },
  programming: { PARTS: PROG.PARTS, FRONT: PROG.FRONT, SEE: PROG.SEE, gen: PROG.progGen, GLOSSARY: [], dir: 'content-prog', name: 'Programming manual', title: 'PowerAnalyzer Programming Manual', file: 'PowerAnalyzer-Programming-Manual.pdf', head: HEAD.replace('User', 'Programming'),
    tag: 'SCPI, Python and the sample stream', cover: ['hw-cover-full', 'Render of the full instrument'], coverStyle: ' style="border:none"', foot: 'Source-measure unit, 0 to 15 V, up to 3 A', indexNote: 'Commands, calls and the words other instruments use.', css: `
.covshot img { width:auto; max-width:100%; max-height:128mm; margin:0 auto; }
figure.vec svg { display:block; width:100%; height:auto; font-family:Barlow, sans-serif; }
ol.steps > li { min-height:5.7mm; margin-bottom:1.9mm; }
table.cmds { font-size:8.3pt; line-height:11.2pt; table-layout:fixed; } table.cmds td, table.cmds td:nth-child(n), table.cmds th, table.cmds td code { white-space:normal !important; overflow-wrap:anywhere; } table.cmds th:nth-child(1) { width:31%; } table.cmds th:nth-child(2) { width:20%; } table.cmds th:nth-child(3) { width:26%; }
table.cmds .full { display:block; font:6.6pt/8.6pt 'JetBrains Mono', monospace; color:var(--muted); } table.cmds .opt { font-style:normal; opacity:.6; } table.cmds .ans { display:block; color:var(--muted); font-size:7.8pt; line-height:10pt; }
table.allc { font-size:8.3pt; line-height:11pt; } table.allc td { padding-top:.7mm; padding-bottom:.7mm; } table.allc th:nth-child(1) { width:44mm; } table.allc th:nth-child(2), table.allc th:nth-child(3) { width:14mm; }
pre.code { font-size:7.9pt; }
.toc a.t2 { line-height:10.4pt; padding:.25mm 0; } .toc .tpart { margin:2.5mm 0 .4mm; padding-bottom:.7mm; }
` },
  standalone: { ...hw, ...solo, pre: only('solo'), name: 'Standalone hardware manual', title: 'PowerAnalyzer Standalone Hardware Manual', file: 'PowerAnalyzer-Standalone-Hardware-Manual.pdf', head: HEAD.replace('User', 'Standalone hardware'), cover: ['hw-cover-solo', 'Render of the standalone'] },
};
