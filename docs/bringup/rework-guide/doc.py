"""Writes index.src.html. Run: python doc.py (build.py runs it)"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gfig import *
import gfig, figs
from figs import strip
F = figs.all_figs()

def fig(k, cap):
    return f'<figure>{F[k].svg()}<figcaption>{cap}</figcaption></figure>'
def pair(a, b):
    return f'<div class="two">{a}{b}</div>'
def tbl(head, rows):
    return '<div class="scroll"><table><tr>' + ''.join(f'<th>{h}</th>' for h in head) + '</tr>' + ''.join(
        '<tr>' + ''.join(f'<td>{c}</td>' for c in r) + '</tr>' for r in rows) + '</table></div>'
def job(n, title, why, parts, sketch, points, box, pics, st, chk, undo):
    o = f'<section class="job" id="j{n}"><h3>Job {n}. {title}</h3><p>{why}</p>'
    o += f'<p class="need"><b>Take:</b> {parts}</p>'
    o += '<div class="top"><div>'
    if sketch: o += '<h4>What connects to what</h4>' + strip(sketch)
    if points: o += '<ul class="pts">' + ''.join(f'<li><b class="pt">{a}</b> {b}</li>' for a, b in points) + '</ul>'
    o += f'</div><figure class="ovw">{overview(box, "Where on the board")}<figcaption>Where on the board</figcaption></figure></div>'
    o += pics + '<h4>Do this</h4>' + steps(n, st)
    if chk:
        o += '<h4>Check with the meter, board unplugged</h4>' + tbl(['Probes on', 'Good', 'Bad'], chk)
    return o + f'<p class="undo"><b>To undo:</b> {undo}</p></section>'
NB = 'No beep'; BR = 'Beep: solder bridge, clean it'

noise = [
job(1, 'Three parts across R58', 'This removes most of the noise.', '2 x 100 R, 1 x 470 nF',
 ['A', ('r', '100 R'), ('r', '100 R'), ('c', '470 nF'), 'B'],
 [('A', 'left end of R58 (<code>VLDO</code>)'), ('B', 'right end of R58 (<code>COS_ADJ</code>)')], 'N1',
 fig('1', 'R58 stays on the board. The three parts stand up over it like a small arch. They are drawn flat here.'),
 ['Solder the three parts together in a row: 100 R, 100 R, 470 nF.', 'Measure across the two 100 R: 200 R.', 'Solder one end of the row to A.', 'Solder the other end to B.', 'Make sure the row only touches A and B.'],
 [('A and B', NB, BR)], 'take the three parts off.'),
job(2, 'New R55, and 47 pF next to it', 'Jobs 2 and 3 keep the output fast after job 1.', '1 x 100 k, 1 x 47 pF',
 ['A', ('c', '47 pF'), 'B'],
 [('A', 'right end of C39'), ('B', 'right end of R55, just below it')], 'N1',
 fig('2', 'R55 is the part right under C39.'),
 ['Take R55 (10 k) off. Keep it for undo.', 'Solder the 100 k in its place.', 'Solder the 47 pF upright between A and B.'],
 [('A and B', NB, BR), ('Left end of C39 and left end of R55', 'Beep', 'No beep: R55 is not soldered well')], 'put the 10 k back and take the 47 pF off.'),
job(3, '3 k and 47 nF to ground', 'Works together with job 2.', '1 x 3 k, 1 x 47 nF',
 ['A', ('r', '3 k'), ('c', '47 nF'), 'B'],
 [('A', 'right end of R55, the same spot as B in job 2'), ('B', 'bottom left leg of U15 (<code>GND</code>)')], 'N1',
 fig('3', 'The joint between the two parts stays in the air.'),
 ['Solder the 3 k and the 47 nF together in a row.', 'Solder the 3 k end to A.', 'Solder the 47 nF end to B.', 'Make sure nothing touches the leg above B.'],
 [('A and B', NB, BR), ('B and the leg above it', NB, BR)], 'take both parts off.'),
job(4, 'BAT54 diode', 'This keeps the current limit fast in a short. <b>Do not skip it.</b>', '1 x BAT54, 1 x 100 R, thin wire, glue',
 ['A', ('d', 'BAT54', 'leg 1', 'leg 3'), ('r', '100 R'), 'B'],
 [('A', 'bottom left leg of D12 (<code>CC_OUT</code>)'), ('B', 'right end of R59 (<code>COS_ADJ</code>)')], 'N1',
 fig('4', '<b>Drawn upside down, legs up.</b> Leg 3 is the one alone on its side. With leg 3 at the top, leg 1 is bottom right. If the marking faces you, leg 1 is bottom left.'),
 ['Glue the BAT54 on its back left of R59, with leg 3 at the top.', 'Wire from leg 1 to A.', 'Solder the 100 R to leg 3.', 'Wire from the other end of the 100 R to B.', 'Leave leg 2 free.'],
 [('Diode mode: red on A, black on leg 3', '0.2 to 0.35 V', 'OL or 0: wrong leg or bridge'), ('Leg 3 and B', 'About 100 R', 'Over 200 R: bad joint')], 'take the diode, the resistor and the wires off.'),
job(5, 'BAV99 diode', 'This makes the voltage dip smaller when a load switches on.', '1 x BAV99, 1 x 18 nF, 1 x 100 R, thin wire, glue',
 ['A', ('c', '18 nF'), ('p', 'BAV99', 'leg 3', 'legs 1+2'), ('r', '100 R'), 'B'],
 [('A', 'bottom right leg of D12 (<code>CV_OUT</code>)'), ('B', 'right end of R58 (<code>COS_ADJ</code>)')], 'N1',
 fig('5', 'The BAV99 lies on its back too, legs up. With leg 3 at the bottom, leg 1 is top left.'),
 ['Join legs 1 and 2 of the BAV99 with solder or a bit of wire.', 'Glue it on its back left of the BAT54, with leg 3 at the bottom.', 'Solder the 100 R to legs 1 and 2.', 'Wire from the other end of the 100 R to B.', 'Solder the 18 nF to leg 3.', 'Wire from the other end of the 18 nF to A.'],
 [('Diode mode: leg 3 and legs 1+2', '0.5 to 0.8 V, both ways round', 'OL one way: legs 1 and 2 are not joined'), ('A and leg 3', NB, BR)], 'take the three parts and the wires off.')
 + fig('all', 'Jobs 1 to 5 together. It should look like this.'),
job(6, '47 pF on top of C43', 'This stops the output ringing with a big capacitor and a heavy load.', '1 x 47 pF',
 None, [('A', 'left end of C43'), ('B', 'right end of C43')], 'N2',
 fig('6', 'C43 stays on the board. The new part lies on top of it.'),
 ['Lay the 47 pF on top of C43.', 'Solder both ends to the ends of C43.'],
 [('A and B', NB, BR)], 'take the top part off.'),
]
opt = [
job(7, 'BAV99 at Q13', 'One leg of Q13 comes off its pad. The BAV99 goes in between. Only together with job 8.', '1 x BAV99, 2 thin wires of about 5 and 10 mm, kapton tape, glue',
 ['A', ('d', 'BAV99', 'leg 1', 'leg 3'), 'B'],
 [('A', 'the bare pad, after the leg is lifted (<code>CC_REF</code>)'), ('B', 'the lifted leg of Q13')], 'C1',
 fig('7a', '1. Only this leg of Q13 comes off the board.')
 + f'<figure>{figs.side7()}<figcaption>2. From the side. The BAV99 lies on its back on Q13, legs up.</figcaption></figure>'
 + fig('7', '3. From above, finished. Leg 3 is at the bottom, so leg 1 is top left.'),
 ['Heat the bottom leg of Q13, the one on its own. Lift it about 0.5 mm off its pad. The other two legs stay soldered.', 'Slide a bit of kapton between the leg and the pad. Leave the outer end of the pad bare.', 'Turn the BAV99 on its back, marking down, legs up. Glue it on top of Q13 with leg 3 at the bottom.', 'Wire 1: from leg 3 to the lifted leg (B).', 'Wire 2: from leg 1, top left, to the bare pad (A).', 'Leg 2, top right, gets nothing.'],
 [('Diode mode: red on A, black on B', '0.5 to 0.8 V', 'Near 0: the leg still touches the pad. Open: wire on the wrong leg')], 'take the BAV99 and wires off, press the leg down and solder it.'),
job(8, 'New R71 and C45', 'Only together with job 7.', '1 x 470 k, 1 x 100 nF',
 None, None, 'C1', fig('8', 'R71 and C45 are swapped for new values.'),
 ['Take R71 (100 k) off. Solder the 470 k in its place.', 'Take C45 (470 nF) off. Solder the 100 nF in its place.'],
 [('Both ends of C45', NB, BR)], 'put the old parts back.'),
]

doc = [open(os.path.join(HERE, 'head.html'), encoding='utf-8').read()]
doc.append('''<h1>Noise fix: how to fit it</h1>
<p class="sub">PowerAnalyzer main board V1.0. 16 December 2026. Simulated, not tested on the board yet.</p>
<div class="lead"><p><b>Six small solder jobs fix the noise.</b> The current sensing is not touched. Everything can be undone.</p><p><b>Already fitted 100 nF in job 5?</b> Swap that one for 18 nF. Nothing else changes.</p></div>
<nav class="links"><a href="#get">What you get</a><a href="#parts">Parts</a><a href="#read">How to read the pictures</a><a href="#noise">Noise, jobs 1 to 6</a><a href="#after">When you are done</a><a href="#opt">Optional</a><a href="#more">All numbers</a></nav>''')
doc.append('<h2 id="get">What you get</h2>' + tbl(['', 'Original board', 'After'], [
 ['Noise in LOW, at 400 kSPS', '3.1 uA', '<b>0.35 uA</b>'],
 ['Noise in MID', '70 uA', '16 uA'],
 ['Noise in HIGH', '0.92 mA', '0.90 mA, almost the same'],
 ['LOW range, settled load up to', '0.45 mA at 1.4 V, 0.18 mA at 15 V', '<b>At least 0.36 mA, 0.32 mA at 15 V</b>, by firmware'],
 ['MID range, settled load up to', '30 mA', '<b>45 mA</b>, by firmware']])
 + '<p><b>The downside:</b> after a load step that changes range, the last 10 mV takes up to 7 ms to settle. Some steps also overshoot or dip more than before, see <a href="#more">All numbers</a>.</p>')
doc.append('<h2 id="parts">Parts to get</h2><p>Normal 5 % resistors are fine. Size 0402 unless it says otherwise.</p>' + tbl(['Part', 'How many', 'For job', 'LCSC'], [[a, b, c, f'<span class="mono">{d}</span>'] for a, b, c, d in [
 ('100 R', 4, '1, 4, 5', 'C2906860'), ('100 k', 1, '2', 'C55205171'), ('3 k', 1, '3', 'C453635'),
 ('47 pF', 2, '2, 6', 'C60137'), ('47 nF', 1, '3', 'C466239'), ('18 nF', 1, '5', 'in hand'), ('470 nF', 1, '1', 'C5448876'),
 ('BAT54 diode', 1, '4', 'C53207106'), ('BAV99 diode', 1, '5', 'C7420336')]])
 + '<p>Also: 30 AWG wire, glue, tweezers.</p><p>In job 1 one 200 R or 220 R can replace the two 100 R.</p>')
doc.append('<h2 id="read">How to read the pictures</h2><ul class="pts"><li><b class="pt">A</b> <b class="pt">B</b> Yellow letters are the spots you solder to. The same letters are in the picture, the sketch and the steps.</li>'
 '<li><i class="sw" style="background:#FF2FA0"></i> Pink is new: the parts and wires you add.</li><li><i class="sw" style="background:#FF8A2A"></i> Orange is kapton tape, job 7 only.</li></ul>'
 '<p>Hold the board with the black and red output posts towards you. Left, right, top and bottom then match the pictures.</p>'
 '<h4>Before you solder</h4><ul><li>Output off, then unplug 24 V and USB.</li><li>Wear the ESD strap.</li></ul>')
doc.append('<h2 id="noise">Noise: jobs 1 to 6</h2><p><b>Do all six before you power the board.</b></p>' + ''.join(noise))
doc.append('''<h2 id="after">When you are done</h2><ol class="big"><li>Plug in USB and 24 V. <b>Leave the output off.</b></li>
<li>Tell me. I flash the firmware made for the changed board. The old firmware makes the voltage overshoot.</li>
<li>We test it together. I tell you what to connect.</li></ol>''' + tbl(['Test', 'How', 'Good'], [
 ['Noise', '5 V, 100 k pot, LOW range', '0.45 uA or less'],
 ['Voltage step', '5.0 to 5.1 V, no load, scope on the output', 'Smooth, no overshoot above 3 mV'],
 ['Ringing', '5 V and 12 V, 100 uF on the output, load 0 to 2.9 A', 'No ringing'],
 ['Short', '5 V, 100 mA limit, output shorted through the Keithley', '60 to 75 mA, no fault'],
 ['Range hold', 'After calibration. 100 k pot, 0.1 to 0.5 mA and back, at 1.4, 5 and 15 V', 'LOW up to the value above, then MID, no flipping']])
 + '<p>Calibrate after the soldering. The range hold starts working once the zero table is in.</p>')
doc.append('<h2 id="opt">Optional: more current in a dead short</h2><p>The current limit already works into a load. In a dead short the board drops to about 67 to 93 mA, whatever limit you set. Jobs 7 and 8 raise that. <b>I recommend them.</b></p>'
 + tbl(['Limit you set', 'In a short now', 'With jobs 7 and 8'], [['20 mA', '66 mA', '19 mA'], ['100 mA', '67 mA', '99 mA'], ['1 A', '76 mA', '0.81 A'], ['3 A', '93 mA', '1.13 A']])
 + '<p>Parts: BAV99 (C7420336), 470 k (C2906944), 100 nF (C960916). Also kapton tape and a needle.</p>'
 + ''.join(opt))
doc.append('<h2 id="more">All numbers</h2><p>From simulation, except those marked (bench).</p>' + tbl(['', 'Original board', 'After'], [
 ['LOW noise at 400 kSPS', '3.1 uA (bench)', '0.35 uA, worst case 0.39'],
 ['LOW noise at 10 kSPS', '2.7 uA (bench)', '0.31 uA'],
 ['Hardware switch to MID at 1.4 / 5 / 15 V', '0.45 / 0.23 / 0.18 mA', 'The same'],
 ['Hardware switch back to LOW', '0.38 / 0.16 / 0.10 mA', 'The same'],
 ['Dip at 3.3 V, 0 to 10 mA', '64 mV', '39 mV'],
 ['Dip at 3.3 V, 0 to 300 mA', '116 mV, within 10 mV in 0.13 ms', '75 mV, within 10 mV in 2.5 ms'],
 ['Dip at 5 V, 0 to 2.9 A', '764 mV, within 10 mV in 0.4 ms', '773 mV, within 10 mV in 1.7 ms'],
 ['Overshoot at 3.3 V, 0.1 to 100 mA', '165 mV', '174 mV'],
 ['Overshoot at 3.3 V, 0.1 to 300 mA', '180 mV', '288 mV'],
 ['Overshoot at 3.3 V, 0.1 mA to 1 A', '180 mV', '223 mV'],
 ['Overshoot at 15 V, 0.1 to 100 mA', '150 mV', '76 mV'],
 ['Dip at 15 V, 0.1 mA to 1 A', '401 mV', '567 mV'],
 ['3 A limit into 2 ohm', '106 mA ripple', 'No ripple']])
 + '<p>The LDO heatsink stays. Without it the LDO reached 96 C in 40 s at 3 V and 3 A (bench).</p>')
doc.append('<p class="foot">Pictures: 3D render of the board. Solder points from the live PCB and the 15 December netlist. Full record: HW-26-noise-report.md. Jobs 1 to 5 are HW-26, 6 is HW-24, 7 is HW-22, 8 is HW-23.</p></main>'
 '<script>document.querySelectorAll("input[data-id]").forEach(function(c){var k="rw5:"+c.dataset.id;try{c.checked=localStorage.getItem(k)=="1"}catch(e){}c.addEventListener("change",function(){try{localStorage.setItem(k,c.checked?"1":"0")}catch(e){}})})</script></body></html>')
open(os.path.join(HERE, 'index.src.html'), 'w', encoding='utf-8').write('\n'.join(doc))
print('ok', len(gfig.CHECKLIST), 'steps')
