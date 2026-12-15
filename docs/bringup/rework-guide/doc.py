"""Writes index.src.html. Run: python doc.py (build.py runs it)"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gfig import *
import gfig, figs
F = figs.all_figs()

def fig(k, cap):
    return f'<figure>{F[k].svg()}<figcaption>{cap}</figcaption></figure>'
def pair(a, b):
    return f'<div class="two">{a}{b}</div>'
def where(box, cap):
    return f'<figure class="ovw">{overview(box, cap)}<figcaption>{cap}</figcaption></figure>'
def tbl(head, rows, cls=''):
    return f'<div class="scroll"><table class="{cls}"><tr>' + ''.join(f'<th>{h}</th>' for h in head) + '</tr>' + ''.join(
        '<tr>' + ''.join(f'<td>{c}</td>' for c in r) + '</tr>' for r in rows) + '</table></div>'

def change(n, title, tag, what, box, pics, st, chk):
    return (f'<section id="c{n}"><h3>Change {n}: {title} <span class="tag">{tag}</span></h3><p>{what}</p>'
            + where(box, 'Where on the board. Top side, top edge up.') + pics
            + '<h4>Steps</h4>' + steps(n, st) + '<h4>Check, board unpowered</h4>' + meter(chk) + '</section>')

body = [
change(1, 'Kick network across R127', 'HW-2', '20 k and 470 nF in series from <code>HIGH_CMP</code> to the threshold node. Stops the range chatter.', 'A',
 pair(fig('A_before', 'Before.'), fig('A_c2', 'After. The free ends meet over R127.')),
 ['Tin both pads of R127.', 'Solder one end of the 20 k to R127 pad 1 (<code>HIGH_CMP</code>).', 'Solder one end of the 470 nF to R127 pad 2 (threshold node).', 'Solder the two free ends together. Keep them off R127 and R128.'],
 [('R127 stays', 'R127 pad 1 and pad 2', 'about 845 k [I]'), ('20 k', 'R127 pad 1 and the joint', 'about 20 k'), ('No short', 'the joint and GND', 'open')]),
change(2, '5.1 k on top of R128', 'HW-1', '649 R becomes 576 R, threshold node to <code>GND</code>. Sets the LOW to MID trip to 0.27 mA.', 'A',
 fig('A_c1', 'After. R128 stays in place.'),
 ['Lay the 5.1 k on R128.', 'Solder both ends.'],
 [('R128 with the 5.1 k', 'R128 pad 1 and pad 2', '565 to 580 R [I]')]),
change(3, 'U30 pin 1 to OUT+_BUF', 'HW-3', 'The 200 R current amp reads <code>OUT+_BUF</code> instead of <code>OUT+</code>. The trip and the LOW zero stop moving with voltage.', 'B1',
 pair(fig('B1_before', 'Before.'), fig('B1_after', 'After. Kapton under the lifted foot.')) + pair(fig('R42_before', 'R42 pad 1 is OUT+_BUF.'), fig('R42_after', 'Wire end on R42 pad 1.')) + fig('Bw', 'Wire route, about 25 mm.'),
 ['Heat U30 pin 1 and lift it 0.5 mm with a needle.', 'Slide kapton under the foot.', 'Cut 35 mm of 30 AWG wire. Tin 1 mm at each end.', 'Solder one end to the lifted foot.', 'Solder the other end to R42 pad 1 (<code>OUT+_BUF</code>).', 'Tape the wire down.'],
 [('Wire', 'lifted foot and R42 pad 1', 'under 1 R'), ('Foot is free', 'lifted foot and U30 pad 1 (<code>OUT+</code>)', 'not under 1 k'), ('No short', 'lifted foot and U30 pin 2 (<code>GND</code>)', 'open')]),
change(4, '4.07 R at U29 pin 8', 'HW-4', '10 R, 10 R and 22 R in parallel, between <code>20mR_OUT</code> and the lifted pin. The trip and the MID zero stop moving with voltage.', 'B2',
 pair(fig('B2_before', 'Before.'), fig('B2_after', 'After. Bundle from the pad to the foot.')),
 ['Stack the two 10 R (0603). Solder both ends together.', 'Lay the 22 R (0402) on top. Bridge its ends to the stack with solder.', 'Measure the bundle: 4.0 to 4.2 R.', 'Heat U29 pin 8 and lift it 0.5 mm. Slide kapton under it.', 'Solder one end of the bundle to pad 8 (<code>20mR_OUT</code>).', 'Solder the lifted foot to the other end.'],
 [('Bundle fitted', 'pad 8 and lifted foot', '4.0 to 4.2 R plus leads'), ('No short', 'lifted foot and U29 pin 7 (<code>INA_REF</code>)', 'open')]),
change(5, 'BAV99 in series with Q13 pin 3', 'HW-22', 'The diode stops the foldback from pulling <code>CC_REF</code> to zero. The current limit then holds in a short.', 'C1',
 pair(fig('C1_before', 'Before. Q13 pin 3 is at the bottom.'), fig('C1_diode', 'After. BAV99 glued upside down on Q13, legs up.')),
 ['Heat Q13 pin 3 and lift it 0.5 mm. Slide kapton under it.', 'Flip the BAV99 top to bottom, legs up. Glue it on Q13 with pin 3 towards the lifted pin.', 'Solder BAV99 pin 3 to the lifted Q13 pin 3.', 'Wire BAV99 pin 1 to Q13 pad 3 (<code>CC_REF</code>), about 5 mm.', 'Leave BAV99 pin 2 open.'],
 [('Diode forward', 'red on pad 3 (<code>CC_REF</code>), black on the lifted pin', '0.5 to 0.8 V, diode range'), ('Pin is free', 'pad 3 and lifted pin', 'not under 1 k'), ('Pin 2 open', 'BAV99 pin 2 and <code>CC_REF</code>', 'no short')]),
change(6, 'R71 to 470 k and C45 to 100 nF', 'HW-23', 'Both on the fold node. The diode then holds low limits too, with the fold as fast as today.', 'C1',
 fig('C1_vals', 'After. Same footprints.'),
 ['Remove R71 (100 k). Fit 470 k.', 'Remove C45 (470 nF). Fit 100 nF.'],
 [('No short', 'C45 pad 1 and pad 2', 'not under 1 k'), ('C45 ground', 'C45 pad 2 and <code>GND</code>', 'under 1 R')]),
]

def bench(sid, title, rows):
    return f'<h3 class="nb">{title}</h3>' + tbl(['Test', 'Setup', 'Today', 'Pass'], rows)

head = open(os.path.join(HERE, 'head.html'), encoding='utf-8').read()
doc = [head]
doc.append('''<h1>Final hardware changes, main board V1.0</h1>
<p class="sub">15 December 2026. Every open item simulated as one set in BetterSPICE. Nothing is fitted yet.</p>
<div class="lead"><p><b>Do 6 board changes: 9 small parts, 2 wires, 3 lifted pins. Add a heatsink.</b> No IC is swapped. Every soldered part is on the main board BOM.</p>
<p>They fix the range chatter, a trip point that moves with voltage, and the current limit that collapses in a short.</p></div>
<nav class="links"><a href="#list">Change list</a><a href="#parts">Parts</a><a href="#gain">What you get</a><a href="#cost">What it costs</a><a href="#not">Not fixable</a><a href="#heat">Your decision: heat</a><a href="#bench1">Bench first</a><a href="#steps">Steps</a><a href="#bench2">Bench after</a></nav>''')
doc.append('<h2 id="list">Change list</h2>' + tbl(['#', 'Where', 'Change', 'Fixes'], [
 ['1', 'Across R127, <code>HIGH_CMP</code> to threshold node', 'Add 20 k + 470 nF in series', 'Range chatter: 50 range changes become 2'],
 ['2', 'R128, threshold node to <code>GND</code>', 'Stack 5.1 k on the 649 R', 'Puts the LOW to MID trip at 0.27 mA'],
 ['3', 'U30 pin 1', 'Lift it, wire to <code>OUT+_BUF</code> at R42 pad 1', 'Trip and LOW zero stop moving with voltage'],
 ['4', 'U29 pin 8', 'Lift it, 10 R + 10 R + 22 R in parallel to its pad', 'Trip and MID zero stop moving with voltage'],
 ['5', 'Q13 pin 3', 'Lift it, BAV99 in series to <code>CC_REF</code>', 'Current limit collapses to about 67 mA in a short'],
 ['6', 'R71 and C45, fold node', '100 k to 470 k, 470 nF to 100 nF', 'Low limits hold in a short'],
 ['7', 'Under the board at the LDO (U13)', 'Fixed heatsink', '96 C in 40 s without one [V]'],
]) + '<p>Leave the 100 nF on <code>HIGH_CMP</code> (C101) as it is. It works the same as 47 nF with change 1.</p>')
doc.append('<h2 id="parts">Parts to pull</h2>' + partsline([
 ('20 k', '0402, change 1', 'C705630', 1), ('470 nF', '0402, change 1. The one removed from C45 fits', 'C5448876', 1), ('5.1 k', '0402, change 2', 'C54920691', 1),
 ('10 R', '0603, change 4', 'C22859', 2), ('22 R', '0402, change 4', 'C2929994', 1), ('BAV99', 'SOT-23, change 5', 'C7420336', 1),
 ('470 k', '0402, change 6', 'C2906944', 1), ('100 nF', '0402, change 6', 'C960916', 1),
 ('100 pF', '0402, only if bench test 1 fails', 'C48891836', 1), ('10 nF', '0402, only if bench test 2 fails', 'C696856', 1),
 ('Heatsink', 'change 7, not on the BOM', '', 1), ('Wire 30 AWG, kapton, glue', 'changes 3, 4 and 5', '', '')])
 + '<p>The BAV99 is a diode, so it is outside "resistors, capacitors and FETs". It is already on this board twice. Nothing else tested held the limit as well.</p>')
doc.append('<h2 id="gain">What you get</h2><p>All simulated unless marked [V], measured on the bench.</p>' + tbl(['', 'Today', 'After'], [
 ['Range changes, slow sweep at 1.4 V with 1000 uF', '50', '2'],
 ['LOW to MID trip at 1.4 V / 5 V / 15 V', '0.45 / 0.23 mA / never returns to LOW', '0.26 / 0.27 / 0.27 mA'],
 ['Short at a 10 mA limit', '66 mA', '9 mA'],
 ['Short at a 20 mA limit', '66 mA', '19 mA'],
 ['Short at a 100 mA limit', '67 mA [V]', '99 mA'],
 ['Short at a 1 A limit', '76 mA', '0.81 A'],
 ['Short at a 3 A limit', '93 mA', '1.13 A, 5.2 W'],
 ['0.3 V set, 1 A load', 'Collapses to 11 mV', 'Holds 0.3 V'],
 ['5 ohm load after a 40 ms short at 5 V', 'Stuck at 0.46 V', 'Back in 15 ms'],
 ['0 to 2.9 A step at 5 V', '764 mV dip, 0.38 ms', '705 mV dip, 0.37 ms'],
 ['0 to 1 mA step at 1.4 V', '36 mV dip, 2.0 ms', '24 mV dip, 1.4 ms'],
 ['Loop speed and setpoint steps', '', 'Unchanged'],
]) + '<p>Step times are back within 10 mV. A hot board folds a short lower: at 85 C a 20 mA limit holds 13 mA. The changes never raise a limit.</p>')
doc.append('<h2 id="cost">What it costs</h2><ul><li>The LOW range ends at 0.27 mA. Today it ends between 0.17 and 0.45 mA, depending on voltage.</li>'
 '<li>In AUTO, 37 of 60 load steps are as fast as today or faster and 23 are slower. The worst is 0.16 ms later to 10 mV: 2.9 A at 15.2 V. Most of the 23 are small steps at 12 V and above.</li>'
 '<li>The last millivolt after a 2.9 A step at 5 or 12 V takes about 1 ms longer.</li><li>A 3 A short puts 5.2 W in the LDO instead of 0.5 W. With the heatsink it stays under 110 C in a 40 C room.</li></ul>')
doc.append('<h2 id="not">Not fixable with the allowed parts</h2><ul><li><b>Low-range noise stays at 3.1 uA at 400 kSPS [V].</b> 450 nA is not reached. Every version that got there slowed the LOW range or the output, upset the output in a short, or needed a new IC. Averaged it is 0.83 uA at 390 SPS and 48 nA at 18 SPS [V].</li>'
 '<li><b>Minimum output stays at 70 mV [V].</b> The old pull-down fix does not work with the rest of the set.</li></ul>')
doc.append('<h2 id="heat">Your decision: heat below 3 V</h2><p>3 A below about 3 V out is too much for the LDO, today and after these changes. Only its own thermal shutdown at 125 C stops it. With the heatsink, at 3 A:</p>'
 + tbl(['Output', 'LDO power', 'Time to 125 C [I]'], [['0.5 to 0.8 V', '12 to 13 W', '35 to 100 s'], ['1.5 V', '9.6 W', '1 to 2 min'], ['2 V', '8.1 W', 'Minutes'], ['3 V', '5.1 W', 'Never, 25 C room']])
 + '<p>Highest steady current that keeps it at 110 C:</p>' + tbl(['Room', '0 V', '0.5 V', '1 V', '1.5 V', '2 V', '2.5 V', '3 V and up'], [['25 C', '1.4 A', '1.5 A', '1.8 A', '2.0 A', '2.4 A', '3.0 A', '3 A'], ['40 C', '1.1 A', '1.3 A', '1.4 A', '1.7 A', '2.0 A', '2.4 A', '3 A']])
 + tbl(['Option', 'Result'], [['<b>Firmware power limit (recommended)</b>', 'Lowers the current limit by the table above. Covers every case, no parts. You dropped it on 14 December, so it is not built.'],
   ['R60 from 20 k to 21.5 k', 'Saves 0.84 W at 3 A. Does not cover 1 V at 3 A and leaves the LDO almost no input margin.'],
   ['Leave it', 'The thermal shutdown is the only protection.']]))
doc.append('<h2 id="bench1">Bench first, before any soldering</h2><p>The model shows two oscillations that the bench has never seen. Both would be there today. Neither part is in the set.</p>'
 + tbl(['Test', 'Setup', 'Pass: change nothing', 'Fail: fit this'], [
  ['1. <code>VPRE</code> ringing', '12 V, 3.1 A limit, AUTO. 100 uF polymer, 20 mohm or less, right at the posts. Load 0 to 2.9 A, 5 times, 10 s each. Scope on <code>OUT+</code>, AC, 20 mV/div, 20 us/div', 'Under 10 mV pp', '70 to 90 mV pp at 20 to 50 kHz. C43 47 pF to 100 pF. Cost: 0 to 0.3 A at 5 V settles in 0.79 ms, not 0.53'],
  ['2. Current limit pulses', '5 V, 20 mA limit, short guard off. Short the posts through a 0.05 ohm shunt. Scope on the shunt, 5 mV/div, 20 us/div. Repeat at 100 mA after change 6', 'Flat, under 1 mV pp', '7 mV pp or more every 20 to 26 us. C40 4.7 nF to 10 nF'],
 ]) + '<p>Test 1 needs a 100 uF, 25 V polymer capacitor. A normal electrolytic hides the fault.</p>')
doc.append('<h2 id="steps">Steps</h2><ul><li>Output off: <code>vout 0</code>, <code>k1 0</code>. Then USB and 24 V out.</li><li>ESD wrist strap.</li><li>Order: changes 1 to 4, bench check A, changes 5 and 6, bench check B.</li></ul>' + ''.join(body))
doc.append('<h2 id="bench2">Bench after</h2><p>DC on the Keithley. Output off before any rewiring.</p>' + bench('A', 'Check A, after changes 1 to 4', [
  ['Chatter', '1.4 V, 1000 uF, 100 k pot, AUTO. Sweep 0.1 to 0.5 mA and back', 'Tens of range changes', '2 range changes'],
  ['Trip point', 'Same sweep at 1.4, 5 and 15 V', '0.46 / 0.23 mA / no return', 'Up 0.21 to 0.32 mA, down 0.15 to 0.26 mA, at every voltage'],
  ['Zero', 'No load, 1 to 15 V, read <code>INA_200R_OUT</code>', '290 mV step near 3.3 V', 'No step']])
 + bench('B', 'Check B, after changes 5 and 6', [
  ['Short, low limits', '5 V, posts shorted through the Keithley, limits 10, 20, 100 mA', '66 to 67 mA', '8 to 10, 18 to 20, 97 to 100 mA'],
  ['Short, 3 A', '5 V, 3 A limit, short guard off, under 2 s', 'About 93 mA', '0.95 to 1.25 A'],
  ['Low voltage', '0.3 V set, 1 A load', 'Collapses', '0.300 V'],
  ['Release', '5 V, 5 ohm load, 40 ms short', 'Stuck near 0.46 V', 'Back to 5 V'],
  ['Heat', '3 V, 3 A, 10 min, heatsink', '83 C [V]', '85 C or less, 25 C room']])
 + '<p>Run the zero and gain calibration after the rework, not before.</p>')
cl = ['<h2 id="checklist">Checklist</h2><div class="cl">']
last = None
for ch, sid, lab, txt in gfig.CHECKLIST:
    if ch != last:
        cl.append(f'<h4>{"Change "+str(ch)}</h4>'); last = ch
    cl.append(f'<label><input type="checkbox" data-id="{sid}"><span>{lab} {txt}</span></label>')
cl.append('</div>')
doc.append('\n'.join(cl))
doc.append('<p class="foot">Pictures: 3D render of the board (2026-11-25) with overlays from the live PCB. Pad data read from EasyEDA, nets from the 2026-12-15 netlist. Full record: HW-FINAL-report.md.</p></main>'
 '<script>document.querySelectorAll("input[data-id]").forEach(function(c){var k="rw2:"+c.dataset.id;try{c.checked=localStorage.getItem(k)=="1"}catch(e){}c.addEventListener("change",function(){document.querySelectorAll(\'input[data-id="\'+c.dataset.id+\'"]\').forEach(function(o){o.checked=c.checked});try{localStorage.setItem(k,c.checked?"1":"0")}catch(e){}})})</script></body></html>')
open(os.path.join(HERE, 'index.src.html'), 'w', encoding='utf-8').write('\n'.join(doc))
print('ok', len(gfig.CHECKLIST), 'steps')
