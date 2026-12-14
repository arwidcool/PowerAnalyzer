"""Writes index.src.html. Run: python doc.py"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gfig import *
import gfig, figs
F = figs.all_figs()

def fig(k, cap):
    return f'<figure>{F[k].svg()}<figcaption>{cap}</figcaption></figure>'
def where(box, cap):
    return f'<figure class="ovw">{overview(box, cap)}<figcaption>{cap}</figcaption></figure>'
def flat(k, cap):
    return f'<figure class="flat"><img src="img/{k}-flat.png" alt="{cap}"><figcaption>{cap}</figcaption></figure>'
def sot(kind):
    if kind == 'fet':
        return ('<div class="card"><div class="k">2N7002K (SOT-23)</div><p class="mono">Markings up: pin 1 G bottom left, pin 2 S bottom right, pin 3 D top.</p>'
                '<p>G gate. S source. D drain. Dead-bug: flip the part top to bottom, legs up. Then pin 3 is south, pin 1 north-west, pin 2 north-east.</p></div>')
    return ('<div class="card"><div class="k">MMBT3904 (SOT-23)</div><p class="mono">Pin 1 B, pin 2 E, pin 3 C.</p></div>')

SEC = []
def change(n, title, fix, what, box, before, after, parts, st, chk, extra='', pin=''):
    h = f'<section id="c{n}"><h3>Change {n}: {title} <span class="tag todo">{fix}</span></h3><p>{what}</p>'
    h += where(box, f'Where on the board (top side, top edge up). Box = change {n}.')
    h += before + after + extra
    h += '<h4>Parts</h4>' + (partsline(parts) if parts else '<p>None. Existing parts only.</p>')
    if pin: h += pin
    h += '<h4>Steps</h4>' + steps(n, st)
    h += '<h4>Check, board unpowered</h4>' + meter(chk)
    h += '</section>'
    return h

body = []
# ------------------------------------------------------------- change 1
body.append(change(1, 'Threshold divider R128 649 R to 634 R', 'Fix 1: range switch',
 'Sets the LOW to MID trip (<code>HIGH_CMP</code>) to 0.41 mA. Swap one resistor on the threshold node.', 'A',
 fig('A_before', 'Before. R128 pad 2 is the threshold node, pad 1 is GND.') + flat('A', 'Layout: pad numbers and traces.'),
 fig('A_c1', 'After. Same footprint, new value.'),
 [('R128 (net GND to threshold node)', '634 R 0.1%, R0402', 'C853505', 1)],
 ['Remove R128 (649 R, R0402). Hot air or two irons.', 'Clean both pads with braid and flux.', 'Fit 634 R. Marking 6340.', 'Look: no solder bridge to R127, R126.'],
 [('Pad 1 to pad 2 of R128', 'R128 pad 1 (GND) and pad 2', '624 to 640 R in circuit [I], 634 R alone'),
  ('Pad 1 to GND', 'R128 pad 1 and any GND', 'under 1 R'),
  ('No short', 'R128 pad 2 and R126 pad 2 (+2.5_VREF)', 'not under 1 R')]))
# ------------------------------------------------------------- change 2
body.append(change(2, 'Kick RC: 20 k plus 470 nF across R127', 'Fix 1: range switch',
 'Pushes the <code>HIGH_CMP</code> threshold away after each range change. Stops the chatter. Series 20 k and 470 nF, stacked over R127.', 'A',
 fig('A_before', 'Before. R127 pad 1 is HIGH_CMP, pad 2 is the threshold node.'),
 fig('A_c2', 'After. 20 k on pad 1, 470 nF on pad 2, free ends meet over R127.'),
 [('Resistor', '20 k, R0402', 'C705630', 1), ('Capacitor', '470 nF, C0402', 'C5448876', 1)],
 ['Tin R127 pad 1 and pad 2 lightly.', 'Put the 20 k on pad 1, one end only. Free end points over the body of R127.', 'Put the 470 nF on pad 2, one end only. Free end points over the body.', 'Hold the two free ends together and solder them. Do not touch R127 body.', 'Look: the new pair makes no contact with R128 or U34 pads.'],
 [('R127 pad 1 to pad 2', 'R127 pads', 'about 845 k, the 470 nF blocks DC [I]'),
  ('Joint to R127 pad 1', 'free-end joint and pad 1', 'about 20 k'),
  ('No short', 'joint and R128 pads', 'open')]))
# ------------------------------------------------------------- change 3
body.append(change(3, 'Lift U30 pin 1 and wire it to OUT+_BUF', 'Fix 1: offset',
 'The 200 R current amp reads OUT+_BUF instead of OUT+. Pin 1 of U30 is lifted and wired to R42 pad 1.', 'B1',
 fig('B1_before', 'Before. U30 pin 1 is OUT+.') + fig('R42_before', 'R42 pad 1 is OUT+_BUF. Pad 2 stays.') + flat('B1', 'Layout: U30 pads.'),
 fig('B1_after', 'After. Foot lifted, kapton under it, wire on the foot.') + fig('R42_after', 'Wire end on R42 pad 1.') + fig('Bw', 'Route. About 25 mm in a line.'),
 [('Wire', '30 AWG insulated, cut 35 mm', 'n/a', 1), ('Kapton tape', 'small piece', 'n/a', 1)],
 ['Cut 35 mm of 30 AWG. Strip and tin 1 mm each end.', 'Slide kapton under pin 1 of U30 (OUT+ pad).', 'Heat the foot and lift it with a needle. Bend it up 0.5 mm. It must touch no pad.', 'Solder the wire to the lifted foot.', 'Solder the other end to R42 pad 1 (OUT+_BUF), on the terminal.', 'Tape the wire down away from the IC pins.'],
 [('U30 pad 1 pad to R42 pad 1', 'U30 pad 1 pad and R42 pad 1', 'not under 1 k'),
  ('Foot to R42 pad 1', 'lifted foot and R42 pad 1', 'under 1 R'),
  ('Foot to GND', 'lifted foot and GND', 'not under 1 R'),
  ('Foot to U30 pad 2', 'foot and U30 pad 2 (GND)', 'open'),
  ('No short', 'foot and U30 pad 8', 'open')],
 pin=sot('bjt').replace('MMBT3904 (SOT-23)', 'U30 INA240A1DR (SOIC-8)').replace('Pin 1 B, pin 2 E, pin 3 C.', 'Pin 1 OUT+ side input (lift this one). Pin 8 is opposite.')))
# ------------------------------------------------------------- change 4
body.append(change(4, 'Lift U29 pin 8 and add 4.02 R', 'Fix 1: range switch and offset',
 'A 4.02 R is added in series with U29 pin 8 (<code>20mR_OUT</code>). Its drop cancels the bias of the two <code>2R_OUT</code> pins.', 'B2',
 fig('B2_before', 'Before. Pin 8 is 20mR_OUT.') + flat('B2', 'Layout: U29 pads.'),
 fig('B2_after', 'After. 4.02 R from the pad to the lifted foot.'),
 [('Resistor', '4.02 R 1%, R0402', 'C830255 (unconfirmed)', 1), ('Kapton', 'small piece', 'n/a', 1)],
 ['Lift pin 8 of U29 (20mR_OUT). Bend it up 0.5 mm.', 'Put the 4.02 R on pad 8, one end on the pad.', 'Bend the foot down onto the free end of the 4.02 R. Solder.', 'Kapton keeps the foot off the pad.'],
 [('Pad 8 to lifted foot', 'U29 pad 8 pad and foot', '4.0 R'),
  ('Foot to U29 pad 7', 'foot and pad 7 (INA_REF)', 'open'),
  ('Pad 8 to 2R_OUT', 'pad 8 and U29 pad 1', 'about 2 R [I]')]))
# ------------------------------------------------------------- change 5-8
c1b = fig('C1_before', 'Before. Q13 pad 1 and C45 pad 1 are the fold node.') + flat('C1', 'Layout: Q13, R72, C45 pads.')
body.append(change(5, 'R72 100 R to 1.00 k', 'Fix 2: short circuit',
 'R72 sits between INA_REF and the Q13 emitter.', 'C1', c1b, fig('C1_c5', 'After. Same footprint.'),
 [('R72', '1.00 k 1%, R0402', 'C106235', 1)],
 ['Remove R72 (100 R).', 'Clean the pads.', 'Fit 1.00 k. Marking 1001.'],
 [('R72 pad 1 to pad 2', 'R72 pads', '1.00 k in circuit [I]'), ('No short', 'R72 pad 2 and C45 pad 1', 'not under 1 R')]))
body.append(change(6, 'C45 470 nF to 220 nF', 'Fix 2: short circuit',
 'C45 is on the fold node, pad 2 is GND.', 'C1', fig('C1_before', 'Before.'), fig('C1_c6', 'After. Same footprint.'),
 [('C45', '220 nF X5R, C0402', 'C50767368', 1)],
 ['Remove C45 (470 nF).', 'Clean the pads.', 'Fit 220 nF.'],
 [('C45 pad 2 to GND', 'C45 pad 2 and GND', 'under 1 R'), ('No short', 'C45 pad 1 and pad 2', 'meter charges the cap, no steady short')]))
body.append(change(7, 'Q13 MMBT3904 replaced by 2N7002K, gate leg up', 'Fix 2: short circuit',
 'The fold clamp becomes a FET. Drain on pad 3, source on pad 2, gate leg bent up and kept off pad 1.', 'C1',
 fig('C1_before', 'Before. Q13 MMBT3904.'), fig('C1_c7', 'After. Pin 3 on pad 3, pin 2 on pad 2, pin 1 bent up.'),
 [('Q13', '2N7002K, SOT-23', 'C3008053', 1)],
 ['Remove Q13 (MMBT3904).', 'Clean pads 1, 2, 3.', 'Bend pin 1 of the 2N7002K up 1 mm.', 'Solder pin 3 (D) on pad 3 (CC_REF) and pin 2 (S) on pad 2.', 'Check: pin 1 touches nothing.'],
 [('Pin 3 to CC_REF', 'pad 3 and R65 pad 2', 'under 1 R'),
  ('Source to drain, red on S', 'pad 2 and pad 3', 'about 0.5 V diode drop'), ('Reverse', 'black on S', 'open'),
  ('Gate leg to pad 1', 'bent leg and pad 1', 'open')],
 pin='<p><b>On this board Q13 is turned: pin 3 points down, pin 1 is top right. Follow the picture.</b></p>' + sot('fet')))
body.append(change(8, '1 M gate resistor on pad 1', 'Fix 2: short circuit',
 'A 1 M ties the gate node to the fold node. The gate leg meets the top end of the 1 M. This point is the G node.', 'C1',
 fig('C1_c7', 'Before this change.'), fig('C1_c8', 'After. 1 M upright on pad 1, gate leg on its top end.'),
 [('R', '1 M 1%, R0402', 'C138033', 1)],
 ['Stand the 1 M upright on Q13 pad 1. One end soldered to the pad.', 'Bend the Q13 gate leg onto the top end of the 1 M. Solder.', 'Look: no contact with D15 or C45.'],
 [('Pad 1 to G node', 'pad 1 and joint', 'about 1 M'), ('Gate to GND', 'joint and GND', 'above 1 M'), ('No short', 'joint and D15 pad 1, joint and C45 pad 2', 'not under 1 R')]))
# ------------------------------------------------------------- change 9
body.append(change(9, 'Hold-off 2N7002K (QH), dead-bug', 'Fix 2: short circuit',
 'QH holds the G node low while <code>CV_OUT</code> is HIGH (voltage mode). When current limit takes over, <code>CV_OUT</code> drops to 0 V and the fold can act. Dead-bug: legs up, glued on park zone P2.', 'C2',
 fig('C2_before', 'Park zones. P2 left, P1 right.') + flat('C2', 'Layout: Q12, R70 pads.'),
 fig('C2_c9', 'After. Gate to D12 pad 2, source to Q12 pad 2, drain to the G node.') + fig('D', 'Gate wire route. About 18 mm.'),
 [('QH', '2N7002K, SOT-23', 'C3008053', 1), ('Wire', '30 AWG, 3 pieces', 'n/a', 3), ('Kapton', 'under QH body', 'n/a', 1)],
 ['Kapton on park zone P2. Glue QH on it, markings down, legs up.', 'Gate wire: pin 1 to D12 pad 2 (CV_OUT), cut 30 mm.', 'Source wire: pin 2 to Q12 pad 2 (GND).', 'Drain wire: pin 3 to the G node.', 'Tape wires down.'],
 [('Source to GND', 'QH pin 2 and GND', 'under 1 R'), ('Gate to CV_OUT', 'QH pin 1 and D12 pad 2', 'under 1 R'),
  ('Drain to G node', 'QH pin 3 and gate leg joint', 'under 1 R'), ('Gate to drain', 'QH pin 1 and pin 3', 'open'), ('Body diode', 'S to D', 'about 0.5 V')],
 pin=sot('fet')))
body.append(change(10, 'Pull-down 2N7002K (QP) and 22 R', 'Fix 3: minimum output',
 'When the fold node is high (output at <code>vout 0</code> or folded), QP pulls <code>VLDO</code> to GND through 22 R. Gate on the fold node, drain via 22 R to <code>VLDO</code>, source GND. Dead-bug on P1.', 'C2',
 fig('C2_before', 'Park zones.'), fig('C2_c10', 'After. Gate to Q12 pad 3, source to Q12 pad 2, drain through the 22 R.'),
 [('QP', '2N7002K, SOT-23', 'C3008053', 1), ('R', '22 R 1%, R0402', 'C2929994', 1), ('Wire', '30 AWG, 3 pieces', 'n/a', 3)],
 ['Kapton on P1. Glue QP legs up.', 'Gate wire, about 10 mm: pin 1 to Q12 pad 3 (fold node).', 'Source wire, about 10 mm: pin 2 to Q12 pad 2 (GND).', 'Stack the 22 R on R70 pad 2 (VLDO).', 'Drain wire, about 15 mm: pin 3 to the free end of the 22 R.'],
 [('Source to GND', 'QP pin 2 and GND', 'under 1 R'), ('Gate to fold node', 'QP pin 1 and Q12 pad 3', 'under 1 R'),
  ('22 R', 'QP pin 3 and VLDO', 'about 22 R'), ('No short', 'QP pin 3 and GND', 'open')],
 pin=sot('fet')))

BENCH = {
 1: ('Bench check 1: range switch and offset', [
   'Output off. K1 off, LOW forced, no load.', 'Read <code>INA_200R_OUT</code> at <code>OUT+</code> 1, 5, 10, 15 V. All four within 2 mV (was +290 mV step).',
   'K1 on, AUTO, pot load. Sweep slowly at 1.4, 8, 14 V. LOW to MID trip 0.38 to 0.44 mA, release 0.32 to 0.38 mA. No <code>HIGH_CMP</code> toggling.',
   'At 5 V in AUTO, raise the load from 20 to 40 mA. MID to HIGH changes at 25 to 35 mA (model 27.6).', '<code>vout 0</code> and <code>k1 0</code>.']),
 2: ('Bench check 2: short circuit', [
   'Keithley DC. Output off after each test.', '1 R power resistor, limit 1 A, <code>k1 1</code>, <code>vout 0.3</code>. Expect 0.300 V and 300 mA after 1 s.',
   'Short the posts, Keithley in series, <code>vout 5</code>, <code>k1 1</code>. Limit 10 mA: about 9 mA then about 1.3 mA after 10 ms, no F21 trip. Limit 100 mA: 99 then about 2 mA. Limit 1 A: 999 then about 22 mA (was 67 mA).',
   'Hard short at 3 A with thick wire at the posts. 3 A then about 65 mA, steady.', '<code>vout 0</code> and <code>k1 0</code>.']),
 3: ('Bench check 3: minimum output', [
   'No load, <code>k1 0</code>, <code>vout 5</code>, then <code>vout 0</code>.', 'Read <code>OUT+</code> after 1 s. Expect 22 to 25 mV (was 70 mV).', '<code>vout 0</code> and <code>k1 0</code>.'])}

def bench(n, g):
    t, items = BENCH[n]
    return f'<section id="b{n}"><h2>{t}</h2>' + steps('B%d' % n, items) + '</section>'.replace('', '')

tools = partsline([
 ('Resistor 634 R 0.1%', 'R0402', 'C853505', 1), ('Resistor 20 k', 'R0402', 'C705630', 1), ('Capacitor 470 nF', 'C0402', 'C5448876', 1),
 ('Resistor 4.02 R 1%', 'R0402', 'C830255', '1 + 1 spare'), ('Resistor 1.00 k', 'R0402', 'C106235', 1), ('Capacitor 220 nF', 'C0402', 'C50767368', 1),
 ('Resistor 1 M', 'R0402', 'C138033', 1), ('Resistor 22 R', 'R0402', 'C2929994', 1), ('2N7002K', 'SOT-23', 'C3008053', 3),
 ('Wire 30 AWG insulated (Kynar wire-wrap)', 'about 1 m', 'n/a', 1)])

head = open(os.path.join(HERE, 'head.html'), encoding='utf-8').read()
doc = [head]
doc.append('<h1>Rework guide, main board V1.0</h1><p class="sub">10 hand changes in 3 stages. Top side, board top edge up. Tick each step.</p>')
doc.append('<h2>Tools and parts</h2><p>Hot air or two irons, flux, braid, fine tweezers, needle, loupe, kapton, cyanoacrylate glue, meter.</p>' + tools)
doc.append('<h2>Safety</h2><ul><li>Board unpowered, USB and 24 V out.</li><li>Output off: <code>vout 0</code>, <code>k1 0</code>.</li><li>ESD wrist strap.</li>'
 '<li>These checks use the meter and Keithley, no scope. If a scope is used: ground clip on the output negative post, fitted with the output off. Never clip on an 0402 pad.</li></ul>')
doc.append('<h2>Fitting order</h2><ol><li>Stage 1: changes 1 to 4, then bench check 1.</li><li>Stage 2: changes 5 to 9, then bench check 2.</li><li>Stage 3: change 10, then bench check 3.</li></ol>')
doc.append('<h2>Stage 1: range switch and offset</h2>' + ''.join(body[0:4]) + bench(1, 0))
doc.append('<h2>Stage 2: short circuit</h2>' + ''.join(body[4:9]) + bench(2, 0))
doc.append('<h2>Stage 3: minimum output</h2>' + ''.join(body[9:10]) + bench(3, 0))
cl = ['<h2 id="checklist">Checklist</h2><div class="cl">']
last = None
for ch, sid, lab, txt in gfig.CHECKLIST:
    if ch != last:
        cl.append(f'<h4>{"Bench check "+str(ch)[1] if str(ch).startswith("B") else "Change "+str(ch)}</h4>'); last = ch
    cl.append(f'<label><input type="checkbox" data-id="{sid}"><span>{lab} {txt}</span></label>')
cl.append('</div>')
doc.append('\n'.join(cl))
doc.append('<p class="foot">Pictures: 3D render of the board (2026-11-25) with overlays from the live PCB. Pad data read from EasyEDA, nets from the 2026-12-14 netlist.</p></main>'
 '<script>document.querySelectorAll("input[data-id]").forEach(function(c){var k="rw:"+c.dataset.id;try{c.checked=localStorage.getItem(k)=="1"}catch(e){}c.addEventListener("change",function(){document.querySelectorAll(\'input[data-id="\'+c.dataset.id+\'"]\').forEach(function(o){o.checked=c.checked});try{localStorage.setItem(k,c.checked?"1":"0")}catch(e){}})})</script></body></html>')
open(os.path.join(HERE, 'index.src.html'), 'w', encoding='utf-8').write('\n'.join(doc))
print('ok', len(gfig.CHECKLIST), 'steps')
