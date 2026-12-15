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

def change(n, title, tag, what, box, pics, st, chk, undo):
    return (f'<section id="c{n}"><h3>Change {n}: {title} <span class="tag">{tag}</span></h3><p>{what}</p>'
            + where(box, 'Where on the board. Top side, top edge up.') + pics
            + '<h4>Steps</h4>' + steps(n, st) + '<h4>Check, board unpowered</h4>' + meter(chk) + f'<p><b>Undo:</b> {undo}</p></section>')

body = [
'<h3 class="nb">A. Noise</h3><p>Changes 1 to 5 work together. Fit all five before turning the output on.</p>',
change(1, 'RC across R58', 'HW-26', '100 R, 100 R and 470 nF in series, on top of R58. Cuts the LDO noise.', 'N1',
 pair(fig('N1_before', 'Before.'), fig('N1_a', 'After. The order of the three parts does not matter.')),
 ['Solder the two 100 R end to end, then the 470 nF. Measure the two resistors: 200 R.', 'Solder one end to R58 pad 2 (<code>VLDO</code>), the side away from R62.', 'Solder the other end to R58 pad 1 (<code>COS_ADJ</code>).'],
 [('No short', 'R58 pad 1 and pad 2', 'not under 500 R')], 'Remove the chain.'),
change(2, 'R55 to 100 k, 47 pF beside it', 'HW-26', 'Gives the loop back the speed that change 1 takes.', 'N1',
 fig('N1_b', 'After.'),
 ['Remove R55 (10 k). Keep it. Fit 100 k.', 'Solder 47 pF from C39 pad 2 to R55 pad 2. They are 1.2 mm apart, one above the other.'],
 [('47 pF', 'C39 pad 2 and R55 pad 2', 'open, no short')], 'Put the 10 k back, remove the 47 pF.'),
change(3, '3 k and 47 nF to GND', 'HW-26', 'In series from the CV amp input to <code>GND</code>. Works with change 2.', 'N1',
 fig('N1_c', 'After.'),
 ['Solder the 3 k and the 47 nF end to end.', 'Solder the 3 k end to R55 pad 2.', 'Solder the 47 nF end to U15 pin 4 (<code>GND</code>). Keep clear of pin 3.'],
 [('No short', 'R55 pad 2 and <code>GND</code>', 'open once charged'), ('Pin 3 free', 'U15 pin 3 and pin 4', 'no short')], 'Remove both parts.'),
change(4, 'BAT54 for shorts', 'HW-26', 'BAT54 and 100 R in series from <code>CC_OUT</code> to <code>COS_ADJ</code>. Keeps the current limit fast. Do not leave it out.', 'N1',
 fig('N1_d', 'After. BAT54 glued upside down, legs up.'),
 ['Glue the BAT54 on the free area, legs up.', 'Wire pin 1 (anode) to D12 pad 1 (<code>CC_OUT</code>).', 'Solder 100 R to pin 3 (cathode). Wire its other end to R59 pad 1 (<code>COS_ADJ</code>).', 'Leave pin 2 open.'],
 [('Diode forward', 'red on D12 pad 1, black on the joint of pin 3 and 100 R', '0.2 to 0.35 V, diode range'), ('100 R', 'BAT54 pin 3 and R59 pad 1', 'about 100 R')], 'Remove the BAT54 and the 100 R.'),
change(5, 'BAV99 for load steps', 'HW-26', '100 nF, BAV99 and 100 R in series from <code>CV_OUT</code> to <code>COS_ADJ</code>. Cuts the dip when a load wakes up.', 'N1',
 fig('N1_e', 'After. BAV99 pins 1 and 2 joined. It sits beside the BAT54, drawn here alone.'),
 ['Join BAV99 pins 1 and 2. Glue it beside the BAT54, legs up.', 'Solder 100 R to the joined pins. Wire its other end to R58 pad 1 (<code>COS_ADJ</code>).', 'Solder 100 nF to pin 3. Wire its other end to D12 pad 2 (<code>CV_OUT</code>).'],
 [('Both ways', 'BAV99 pin 3 and the joined pins, both directions', '0.5 to 0.8 V, diode range'), ('Cap blocks', 'D12 pad 2 and BAV99 pin 3', 'open, no short')], 'Remove the three parts.'),
change(6, '47 pF on top of C43', 'HW-24', 'C43 becomes 94 pF. Stops ringing with 100 uF at 2.9 A.', 'N2',
 fig('N2', 'After. C43 stays in place.'),
 ['Lay the 47 pF on C43.', 'Solder both ends.'],
 [('No short', 'C43 pad 1 and pad 2', 'open')], 'Remove the top capacitor.'),
'<h3 class="nb">B. Range trip</h3>',
change(7, '5.1 k on top of R128', 'HW-1', '649 R becomes 576 R, threshold node to <code>GND</code>. Sets the LOW to MID trip to 0.27 mA.', 'A',
 fig('A_c1', 'After. R128 stays in place.'),
 ['Lay the 5.1 k on R128.', 'Solder both ends.'],
 [('R128 with the 5.1 k', 'R128 pad 1 and pad 2', '565 to 580 R [I]')], 'Remove the 5.1 k.'),
change(8, 'U30 pin 1 to OUT+_BUF', 'HW-3', 'The 200 R current amp reads <code>OUT+_BUF</code> instead of <code>OUT+</code>. The trip and the LOW zero stop moving with voltage.', 'B1',
 pair(fig('B1_before', 'Before.'), fig('B1_after', 'After. Kapton under the lifted foot.')) + pair(fig('R42_before', 'R42 pad 1 is OUT+_BUF.'), fig('R42_after', 'Wire end on R42 pad 1.')) + fig('Bw', 'Wire route, about 25 mm.'),
 ['Heat U30 pin 1 and lift it 0.5 mm with a needle.', 'Slide kapton under the foot.', 'Cut 35 mm of 30 AWG wire. Tin 1 mm at each end.', 'Solder one end to the lifted foot.', 'Solder the other end to R42 pad 1 (<code>OUT+_BUF</code>).', 'Tape the wire down.'],
 [('Wire', 'lifted foot and R42 pad 1', 'under 1 R'), ('Foot is free', 'lifted foot and U30 pad 1 (<code>OUT+</code>)', 'not under 1 k'), ('No short', 'lifted foot and U30 pin 2 (<code>GND</code>)', 'open')], 'Remove the wire and the kapton, press the pin back on its pad, solder.'),
change(9, '4.07 R at U29 pin 8', 'HW-4', '10 R, 10 R and 22 R in parallel, between <code>20mR_OUT</code> and the lifted pin. The trip and the MID zero stop moving with voltage.', 'B2',
 pair(fig('B2_before', 'Before.'), fig('B2_after', 'After. Bundle from the pad to the foot.')),
 ['Stack the two 10 R (0603). Solder both ends together.', 'Lay the 22 R (0402) on top. Bridge its ends to the stack with solder.', 'Measure the bundle: 4.0 to 4.2 R.', 'Heat U29 pin 8 and lift it 0.5 mm. Slide kapton under it.', 'Solder one end of the bundle to pad 8 (<code>20mR_OUT</code>).', 'Solder the lifted foot to the other end.'],
 [('Bundle fitted', 'pad 8 and lifted foot', '4.0 to 4.2 R plus leads'), ('No short', 'lifted foot and U29 pin 7 (<code>INA_REF</code>)', 'open')], 'Remove the bundle and the kapton, press the pin back on its pad, solder.'),
'<h3 class="nb">C. Optional</h3>',
change(10, 'BAV99 in series with Q13 pin 3', 'HW-22', 'The diode stops the foldback from pulling <code>CC_REF</code> to zero. The current limit then holds in a short.', 'C1',
 pair(fig('C1_before', 'Before. Q13 pin 3 is at the bottom.'), fig('C1_diode', 'After. BAV99 glued upside down on Q13, legs up.')),
 ['Heat Q13 pin 3 and lift it 0.5 mm. Slide kapton under it.', 'Flip the BAV99 top to bottom, legs up. Glue it on Q13 with pin 3 towards the lifted pin.', 'Solder BAV99 pin 3 to the lifted Q13 pin 3.', 'Wire BAV99 pin 1 to Q13 pad 3 (<code>CC_REF</code>), about 5 mm.', 'Leave BAV99 pin 2 open.'],
 [('Diode forward', 'red on pad 3 (<code>CC_REF</code>), black on the lifted pin', '0.5 to 0.8 V, diode range'), ('Pin is free', 'pad 3 and lifted pin', 'not under 1 k'), ('Pin 2 open', 'BAV99 pin 2 and <code>CC_REF</code>', 'no short')], 'Remove the BAV99, press the pin back on its pad, solder.'),
change(11, 'R71 to 470 k and C45 to 100 nF', 'HW-23', 'Both on the fold node. The diode then holds low limits too, with the fold as fast as today.', 'C1',
 fig('C1_vals', 'After. Same footprints.'),
 ['Remove R71 (100 k). Fit 470 k.', 'Remove C45 (470 nF). Fit 100 nF.'],
 [('No short', 'C45 pad 1 and pad 2', 'not under 1 k'), ('C45 ground', 'C45 pad 2 and <code>GND</code>', 'under 1 R')], 'Put the 100 k and the 470 nF back.'),
change(12, 'Kick network across R127', 'HW-2', '20 k and 470 nF in series from <code>HIGH_CMP</code> to the threshold node. Stops the range chatter.', 'A',
 pair(fig('A_before', 'Before.'), fig('A_c2', 'After. The free ends meet over R127.')),
 ['Tin both pads of R127.', 'Solder one end of the 20 k to R127 pad 1 (<code>HIGH_CMP</code>).', 'Solder one end of the 470 nF to R127 pad 2 (threshold node).', 'Solder the two free ends together. Keep them off R127 and R128.'],
 [('R127 stays', 'R127 pad 1 and pad 2', 'about 845 k [I]'), ('20 k', 'R127 pad 1 and the joint', 'about 20 k'), ('No short', 'the joint and GND', 'open')], 'Remove both parts.'),
]

def bench(sid, title, rows):
    return f'<h3 class="nb">{title}</h3>' + tbl(['Test', 'Setup', 'Today', 'Pass'], rows)

head = open(os.path.join(HERE, 'head.html'), encoding='utf-8').read()
doc = [head]
doc.append('''<h1>Noise and range trip fix, main board V1.0</h1>
<p class="sub">15 December 2026. Simulated as one set in BetterSPICE. Nothing is fitted yet.</p>
<div class="lead"><p><b>Two fixes: 13 parts for the noise, 4 parts and 2 lifted pins for the range trip.</b> Every part is an ordinary value from the main board BOM. Every change can be undone.</p>
<p>LOW range noise goes from 3.1 uA to about 0.39 uA at 400 kSPS. The range trip stays at 0.27 mA from 1.4 to 15 V.</p></div>
<nav class="links"><a href="#list">Change list</a><a href="#parts">Parts</a><a href="#gain">What you get</a><a href="#cost">What it costs</a><a href="#opt">Your decision: shorts</a><a href="#steps">Steps</a><a href="#bench2">Bench after</a></nav>''')
doc.append('<h2 id="list">Change list</h2>' + tbl(['#', 'Where', 'Change'], [
 ['<b>A. Noise</b>', '', ''],
 ['1', 'Across R58, <code>VLDO</code> to <code>COS_ADJ</code>', 'Add 100 R + 100 R + 470 nF in series'],
 ['2', 'R55, and C39 pad 2 to R55 pad 2', '10 k to 100 k, and add 47 pF'],
 ['3', 'R55 pad 2 to <code>GND</code>', 'Add 3 k + 47 nF in series'],
 ['4', '<code>CC_OUT</code> to <code>COS_ADJ</code>', 'Add BAT54 + 100 R'],
 ['5', '<code>CV_OUT</code> to <code>COS_ADJ</code>', 'Add 100 nF + BAV99 + 100 R'],
 ['6', 'C43', 'Stack 47 pF on it'],
 ['<b>B. Range trip</b>', '', ''],
 ['7', 'R128, threshold node to <code>GND</code>', 'Stack 5.1 k on the 649 R'],
 ['8', 'U30 pin 1', 'Lift it, wire to <code>OUT+_BUF</code> at R42 pad 1'],
 ['9', 'U29 pin 8', 'Lift it, 10 R + 10 R + 22 R in parallel to its pad'],
 ['<b>C. Optional</b>', '', ''],
 ['10, 11', 'Q13 pin 3, R71, C45', 'Higher current in a dead short. See Your decision'],
 ['12', 'Across R127', '20 k + 470 nF. Range chatter. The firmware hold already cures it'],
]) + '<p>The heatsink under the LDO stays on the list: 96 C in 40 s at 3 V and 3 A without it [V].</p>')
doc.append('<h2 id="parts">Parts to pull</h2><p>5 % resistors are fine.</p>' + partsline([
 ('100 R', '0402, changes 1, 4 and 5. A single 200 R or 220 R also works in change 1', 'C2906860', 4), ('470 nF', '0402, change 1', 'C5448876', 1),
 ('100 k', '0402, change 2', 'C55205171', 1), ('47 pF', '0402 C0G, changes 2 and 6', 'C60137', 2), ('3 k', '0402, change 3', 'C453635', 1), ('47 nF', '0402, change 3', 'C466239', 1),
 ('BAT54', 'SOT-23, change 4', 'C53207106', 1), ('100 nF', '0402, change 5', 'C960916', 1), ('BAV99', 'SOT-23, change 5', 'C7420336', 1),
 ('5.1 k', '0402, change 7', 'C54920691', 1), ('10 R', '0603, change 9', 'C22859', 2), ('22 R', '0402, change 9', 'C2929994', 1),
 ('Wire 30 AWG, kapton, glue', 'changes 4, 5, 8 and 9', '', '')])
 + '<p>Optional: BAV99, 470 k (C2906944) and 100 nF for 10 and 11. 20 k (C705630) and 470 nF for 12.</p>')
doc.append('<h2 id="gain">What you get</h2><p>All simulated unless marked [V], measured on the bench.</p>' + tbl(['', 'Today', 'After'], [
 ['LOW noise, 400 kSPS', '3.1 uA [V]', '<b>0.39 uA</b>, worst case 0.44'],
 ['LOW noise, 10 kSPS', '2.7 uA [V]', '0.33 uA'],
 ['MID noise, 400 kSPS', '70 uA', '16 uA'],
 ['HIGH noise, 400 kSPS', '0.92 mA', '0.90 mA'],
 ['LOW to MID trip at 1.4 / 5 / 15 V', '0.45 / 0.23 / 0.18 mA', '<b>0.27 / 0.27 / 0.28 mA</b>'],
 ['Back to LOW at 1.4 / 5 / 15 V', '0.38 / 0.16 / 0.10 mA', '0.21 / 0.21 / 0.21 mA'],
 ['Dip, 0 to 10 mA at 3.3 V', '64 mV', '30 mV'],
 ['Dip, 0 to 300 mA at 3.3 V', '116 mV', '69 mV'],
 ['Dip, 0 to 2.9 A at 5 V', '764 mV', '796 mV'],
 ['3 A limit into 2 ohm', '106 mA ripple', 'No ripple'],
]) + '<p>LOW noise is the model times 1.07, the ratio between bench and model today. Worst case: 5 % resistors, 20 % capacitors.</p>')
doc.append('<h2 id="cost">What it costs</h2><ul><li><b>The last few millivolts take longer after a load step that changes range.</b> 0 to 300 mA at 3.3 V: within 10 mV in 2.9 ms, today 0.13 ms. 0 to 2.9 A at 5 V: 1.8 ms, today 0.4 ms.</li>'
 '<li><b>HIGH noise hardly changes.</b> It comes from the current amplifier itself.</li>'
 '<li>Setpoint steps take 2.2 ms to 63 %, today 3 ms [V]. The new firmware without this rework would do 0.1 ms in MID and HIGH.</li>'
 '<li>The firmware must be switched to the new board before the output is turned on. With the old setting a setpoint step overshoots by 84 %.</li></ul>')
doc.append('<h2 id="opt">Your decision: current in a dead short</h2><p>Constant current already works into a load. 20 mA, 100 mA, 1 A and 3 A limits hold to 0.2 %. Only a dead short is different: the board folds back to about 67 mA to protect the LDO.</p>'
 + tbl(['Limit', 'Today, in a short', 'With changes 10 and 11'], [['20 mA', '66 mA', '19 mA'], ['100 mA', '67 mA [V]', '99 mA'], ['1 A', '76 mA', '0.81 A'], ['3 A', '93 mA', '1.13 A, 5.2 W in the LDO']])
 + '<p>Recommended. Holding the full 3 A in a short puts 13 to 14 W in the LDO, which overheats it.</p>')
doc.append('<h2 id="steps">Steps</h2><ul><li>Output off: <code>vout 0</code>, <code>k1 0</code>. Then USB and 24 V out.</li><li>ESD wrist strap.</li><li>Order: A, then firmware, then bench check A. B, then bench check B.</li></ul>' + ''.join(body))
doc.append('<h2 id="bench2">Bench after</h2><p><b>First flash the firmware built for the new board (<code>CFG_HW_NOISE_FIX</code> 1).</b> DC on the Keithley. Output off before any rewiring.</p>' + bench('A', 'Check A, after changes 1 to 6', [
  ['LOW noise', '5 V, 100 k pot, LOW range, 400 kSPS stream', '3.1 uA rms [V]', '0.45 uA rms or less'],
  ['Setpoint step', '5.0 to 5.1 V, no load, scope on <code>OUT+</code>', '3 ms to 63 % [V]', '2 to 3 ms, overshoot under 3 mV'],
  ['Ringing', '5 V and 12 V, 100 uF low-ESR at the posts, 0 to 2.9 A', '', 'No ringing'],
  ['Short', '5 V, 100 mA limit, posts shorted through the Keithley', '67 mA [V]', '60 to 75 mA, no trip']])
 + bench('B', 'Check B, after changes 7 to 9', [
  ['Trip point', '100 k pot, AUTO. Sweep 0.1 to 0.5 mA and back at 1.4, 5 and 15 V', '0.46 / 0.23 / 0.18 mA', 'Up 0.21 to 0.32 mA, down 0.15 to 0.26 mA, at every voltage'],
  ['Zero', 'No load, 1 to 15 V, read <code>INA_200R_OUT</code>', '290 mV step near 3.3 V', 'No step']])
 + bench('C', 'Check C, after changes 10 and 11', [
  ['Short, low limits', '5 V, posts shorted through the Keithley, limits 20 and 100 mA', '66 to 67 mA', '18 to 20, 97 to 100 mA'],
  ['Short, 3 A', '5 V, 3 A limit, short guard off, under 2 s', 'About 93 mA', '0.95 to 1.25 A']])
 + '<p>Run the zero and gain calibration after the rework, not before.</p>')
cl = ['<h2 id="checklist">Checklist</h2><div class="cl">']
last = None
for ch, sid, lab, txt in gfig.CHECKLIST:
    if ch != last:
        cl.append(f'<h4>{"Change "+str(ch)}</h4>'); last = ch
    cl.append(f'<label><input type="checkbox" data-id="{sid}"><span>{lab} {txt}</span></label>')
cl.append('</div>')
doc.append('\n'.join(cl))
doc.append('<p class="foot">Pictures: 3D render of the board (2026-11-25) with overlays from the live PCB. Pad data read from EasyEDA, nets from the 2026-12-15 netlist. Full record: HW-26-noise-report.md.</p></main>'
 '<script>document.querySelectorAll("input[data-id]").forEach(function(c){var k="rw3:"+c.dataset.id;try{c.checked=localStorage.getItem(k)=="1"}catch(e){}c.addEventListener("change",function(){document.querySelectorAll(\'input[data-id="\'+c.dataset.id+\'"]\').forEach(function(o){o.checked=c.checked});try{localStorage.setItem(k,c.checked?"1":"0")}catch(e){}})})</script></body></html>')
open(os.path.join(HERE, 'index.src.html'), 'w', encoding='utf-8').write('\n'.join(doc))
print('ok', len(gfig.CHECKLIST), 'steps')
