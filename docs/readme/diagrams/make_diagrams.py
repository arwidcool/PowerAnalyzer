"""The system block diagram, the signal path and the firmware flow of PowerAnalyzer, as SVG.

Run from the repository: python docs/readme/diagrams/make_diagrams.py
Text is Barlow as outlines (the fonts and the glyph code are those of docs/readme/brand/make_brand.py), so GitHub shows
it right. 900 units wide, no text under 14 units. A label that does not fit its box stops the script.
"""
import os
import sys

from fontTools.pens.svgPathPen import SVGPathPen

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'brand'))
import make_brand as brand  # noqa: E402

GROUND, TEXT, SOFT, DIM, ORANGE, EDGE = brand.GROUND, brand.TEXT, brand.SOFT, brand.DIM, brand.ORANGE, brand.EDGE
CARD, CARD_EDGE = '#161616', '#3A3A3A'
KIND = {  # colour, width, dash
    'power': (ORANGE, 3.5, None),
    'analog': ('#FFD24A', 2, None),
    'digital': ('#4DB2FF', 2, None),
    'control': ('#9A9A9A', 2, '6 4'),
}


# Barlow's Latin files have no ohm sign, so it is drawn here, in font units (1000 to the em, y up)
OHM = ('M45 0 L45 85 L195 85 C100 150 45 262 45 405 C45 590 165 712 340 712 C515 712 635 590 635 405 C635 262 580 150 485 85 '
       'L635 85 L635 0 L385 0 L385 112 C482 160 535 265 535 400 C535 535 460 625 340 625 C220 625 145 535 145 400 '
       'C145 265 198 160 295 112 L295 0 Z')
OHM_ADVANCE = 680


class Sheet:
    def __init__(self, w, h, name):
        self.w, self.h, self.name = w, h, name
        self.glyphs, self.lines, self.boxes, self.over = {}, [], [], []

    def text(self, s, x, y, size, weight=500, fill=TEXT, anchor='middle', room=None, layer=None):
        """size is the em size in units; x, y the anchor on the baseline."""
        f = brand.FACES[weight]
        k = size / f.upm
        names = [None if c == 'Ω' else f.cmap[ord(c)] for c in s]
        advance = [OHM_ADVANCE if n is None else f.hmtx[n][0] for n in names]
        width = sum(advance) * k
        if room is not None and width > room:
            raise SystemExit(f'{self.name}: "{s}" is {width:.0f} wide, room {room:.0f}')
        cur = x - (width / 2 if anchor == 'middle' else width if anchor == 'end' else 0)
        uses = []
        for c, n, a in zip(s, names, advance):
            if c != ' ':
                gid = 'ohm' if n is None else f'g{weight}_{ord(c):x}'
                if n is None:
                    self.glyphs[gid] = OHM
                elif gid not in self.glyphs:
                    pen = SVGPathPen(f.gs, ntos=brand.num)
                    f.gs[n].draw(pen)
                    self.glyphs[gid] = pen.getCommands()
                uses.append(f'<use href="#{gid}" x="{brand.num((cur - x) / k)}"/>')
            cur += a * k
        (self.boxes if layer is None else layer).append(
            f'<g fill="{fill}" transform="translate({brand.num(x)} {brand.num(y)}) scale({k:.5f} {-k:.5f})">{"".join(uses)}</g>')
        return width

    def box(self, x, y, w, h, title, *lines, edge=CARD_EDGE):
        self.boxes.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="2" fill="{CARD}" stroke="{edge}"/>')
        block = 17 + 19 * len(lines)
        base = y + (h - block) / 2 + 14
        self.text(title, x + w / 2, base, 16, 700, TEXT, room=w - 12)
        for i, s in enumerate(lines):
            self.text(s, x + w / 2, base + 20 + 19 * i, 14, 500, SOFT, room=w - 10)

    def group(self, x, y, w, h, title):
        self.lines.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="2" fill="none" stroke="#2E2E2E"/>')
        self.text(title, x + 12, y + 22, 14, 700, DIM, 'start')

    def line(self, kind, *pts, start=False, end=True):
        colour, width, dash = KIND[kind]
        d = 'M' + ' L'.join(f'{a} {b}' for a, b in pts)
        dashed = f' stroke-dasharray="{dash}"' if dash else ''
        self.lines.append(f'<path d="{d}" fill="none" stroke="{colour}" stroke-width="{width}"{dashed}/>')
        for on, tip, prev in ((end, pts[-1], pts[-2]), (start, pts[0], pts[1])):
            if on:
                dx = (tip[0] > prev[0]) - (tip[0] < prev[0])
                dy = (tip[1] > prev[1]) - (tip[1] < prev[1])
                bx, by = tip[0] - 9 * dx, tip[1] - 9 * dy
                self.over.append(f'<path d="M{tip[0]} {tip[1]} L{bx - 5 * dy} {by + 5 * dx} L{bx + 5 * dy} {by - 5 * dx} Z" fill="{colour}"/>')

    def label(self, s, x, y, fill=SOFT, anchor='middle'):
        """A label on top of the lines, with the ground behind it."""
        f = brand.FACES[500]
        width = sum(f.hmtx[f.cmap[ord(c)]][0] for c in s) * 14 / f.upm
        left = x - (width / 2 if anchor == 'middle' else width if anchor == 'end' else 0)
        self.over.append(f'<rect x="{left - 4:.1f}" y="{y - 13}" width="{width + 8:.1f}" height="17" fill="{GROUND}"/>')
        self.text(s, x, y, 14, 500, fill, anchor, layer=self.over)

    def header(self, title, kinds):
        self.text(title, 24, 40, 24, 700, TEXT, 'start')
        x = 24
        for kind, name in kinds:
            colour, width, dash = KIND[kind]
            dashed = f' stroke-dasharray="{dash}"' if dash else ''
            self.lines.append(f'<path d="M{x} 66 h34" stroke="{colour}" stroke-width="{width}" fill="none"{dashed}/>')
            x += 42 + self.text(name, x + 42, 71, 14, 500, SOFT, 'start') + 34

    def save(self, title):
        defs = ''.join(f'<path id="{i}" d="{d}"/>' for i, d in sorted(self.glyphs.items()))
        svg = (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {self.w} {self.h}" width="{self.w}" height="{self.h}" '
               f'role="img" aria-label="{title}">\n<title>{title}</title>\n<defs>{defs}</defs>\n'
               f'<rect x="0.5" y="0.5" width="{self.w - 1}" height="{self.h - 1}" rx="2" fill="{GROUND}" stroke="{EDGE}"/>\n'
               + '\n'.join(self.lines + self.boxes + self.over) + '\n</svg>\n')
        with open(os.path.join(HERE, self.name), 'w', encoding='utf-8', newline='\n') as fh:
            fh.write(svg)
        print('wrote', self.name, len(svg), 'bytes', flush=True)


def block_diagram():
    s = Sheet(900, 1210, 'block-diagram.svg')
    s.header('System block diagram', [('power', 'Power'), ('analog', 'Analog'), ('digital', 'Digital data'), ('control', 'Control')])
    a, b, c, w = 24, 328, 632, 244   # three columns, 60 between them for the lines
    wc = 228                         # the right column leaves room for two lines beside it

    s.group(12, 88, 876, 860, 'MAIN BOARD')
    # power column
    s.box(a, 124, 116, 62, '24 V DC', 'terminals')
    s.box(a + 128, 124, 116, 62, 'USB-C PD', '21 or 20 V')
    s.box(a, 216, w, 64, 'Input and power switch', 'fuses, surge protection')
    s.box(a, 310, w, 84, 'Buck pre-regulator', 'LMR51450, keeps 0.4 V', 'above the output')
    s.box(a, 424, w, 84, 'Linear stage', 'COS29752, sets the voltage,', 'heat held at 5 W')
    s.box(a, 538, w, 96, 'Shunts and range FETs', '200 Ω, 2 Ω, 20 mΩ', 'LOW, MID, HIGH')
    s.box(a, 672, w, 64, 'Output relay', 'and discharge path')
    s.box(a, 772, w, 84, 'Output', '0 to 15 V, 0 to 3 A', '4-wire Kelvin sense', edge=ORANGE)
    s.line('power', (82, 186), (82, 216))
    s.line('power', (210, 186), (210, 216))
    for y0, y1 in ((280, 310), (394, 424), (508, 538), (634, 672), (736, 772)):
        s.line('power', (146, y0), (146, y1))

    # analog column
    s.box(b, 124, w, 62, 'Supply rails', '12 V, 5 V, 3.3 V, 1.2 V')
    s.box(b, 216, w, 64, '2.5 V reference', 'ADR3425')
    s.box(b, 310, w, 84, 'Set point DACs', 'voltage: DAC8551, 16 bit', 'current: MCU, 12 bit')
    s.box(b, 424, w, 74, 'CV and CC loop', 'op-amps, no mode switch')
    s.box(b, 538, w, 64, '3 current amplifiers', 'INA240A1, gain 20')
    s.box(b, 660, w, 84, 'Fast ADC, 16 bit', 'TPC51701: current 800 kSPS,', 'voltage 200 kSPS')
    s.box(b, 772, w, 84, 'Voltage sense', 'buffers and dividers,', 'slow ADC ADS1115')
    s.line('analog', (450, 280), (450, 310))
    s.line('analog', (450, 394), (450, 424))
    s.line('analog', (328, 452), (268, 452))                                      # loop -> linear stage
    s.line('analog', (268, 570), (328, 570))                                      # shunts -> amplifiers
    s.line('analog', (450, 538), (450, 498))                                      # HIGH amplifier -> CC loop
    s.line('analog', (450, 602), (450, 660))                                      # amplifiers -> ADC
    s.line('analog', (268, 814), (328, 814))                                      # output -> voltage sense
    s.line('analog', (450, 772), (450, 744))                                      # sense -> ADC
    s.line('analog', (328, 792), (298, 792), (298, 478), (328, 478))              # sense -> CV loop
    s.label('voltage', 298, 562)

    # digital column
    s.box(c, 124, wc, 62, 'Computer', 'app, web page, SCPI', edge=ORANGE)
    s.box(c, 216, wc, 64, 'USB 3.0 and Ethernet', 'sample stream and control')
    s.box(c, 310, wc, 292, 'CH32H417', 'main processor, two cores', '', 'V5F at 400 MHz: sampling,', 'ranges, protection,', 'USB and Ethernet', '', 'V3F at 200 MHz: display', 'and microSD card', edge=ORANGE)
    s.box(c, 660, wc, 84, 'Storage', 'microSD card, EEPROM', 'for calibration')
    s.box(c, 772, wc, 84, 'Test I/O', '8 logic inputs,', 'trigger in or out')
    s.line('digital', (746, 216), (746, 186), start=True)
    s.line('digital', (746, 310), (746, 280), start=True)
    s.line('digital', (632, 352), (572, 352))                                     # MCU -> DACs
    s.line('digital', (572, 690), (606, 690), (606, 585), (632, 585), start=True)  # ADC <-> MCU
    s.line('digital', (746, 602), (746, 660), start=True)
    s.line('digital', (860, 814), (868, 814), (868, 570), (860, 570))             # logic -> MCU
    s.line('control', (632, 515), (290, 515), (290, 605), (268, 605))             # MCU -> range FETs
    s.line('control', (632, 525), (618, 525), (618, 632), (300, 632), (300, 704), (268, 704))   # MCU -> relay
    s.label('range', 540, 520)
    s.label('relay', 540, 637)
    s.label('set', 602, 346)

    # front panel
    s.group(12, 978, 876, 216, 'FRONT PANEL, FULL INSTRUMENT ONLY')
    s.box(a, 1012, w, 70, 'Keys and knob', '22 keys, POWER, encoder')
    s.box(a, 1102, w, 70, 'Lights and sound', 'RGB LEDs and a buzzer')
    s.box(b, 1012, w, 160, 'CH32V203', 'panel processor', '', 'keys, knob, lights,', 'clock, POWER key')
    s.box(c, 1012, wc, 160, '3.5 inch display', '480 x 320', 'driven by the V3F core', 'of the main board')
    s.line('control', (268, 1047), (328, 1047), start=True)
    s.line('control', (268, 1137), (328, 1137), start=True)
    s.line('digital', (450, 1012), (450, 920), (594, 920), (594, 560), (632, 560), start=True)
    s.label('serial link, 1 Mbaud', 450, 966)
    s.line('digital', (860, 334), (880, 334), (880, 1092), (860, 1092))
    s.label('display bus', 872, 966, anchor='end')
    s.line('control', (328, 1032), (306, 1032), (306, 900), (18, 900), (18, 248), (24, 248))
    s.label('power on and off', 40, 905, anchor='start')
    s.save('PowerAnalyzer system block diagram')


def signal_path():
    s = Sheet(900, 900, 'signal-path.svg')
    s.header('Signal path', [('power', 'Power'), ('analog', 'Analog'), ('digital', 'Digital data'), ('control', 'Control')])
    w, h = 183, 84
    x = [24, 247, 470, 693]

    def row(y, kinds, boxes):
        for i, box in enumerate(boxes):
            if box:
                s.box(x[i], y, w, h, *box)
        for i, kind in enumerate(kinds):
            if kind:
                s.line(kind, (x[i] + w, y + h // 2), (x[i + 1], y + h // 2))

    s.group(12, 92, 876, 260, 'SOURCE: WHAT SETS THE OUTPUT')
    row(128, ['digital', 'analog', 'analog'], [('Set points', 'firmware:', 'voltage and limit'), ('DACs', '16 bit voltage,', '12 bit current'),
                                              ('CV and CC loop', 'whichever limit', 'comes first'), ('Linear stage', 'fed by the', 'pre-regulator')])
    row(242, [None, None, None], [('Output', '0 to 15 V,', '0 to 3 A'), ('Output relay', 'a real', 'disconnect'), ('Shunts', '200 Ω, 2 Ω,', '20 mΩ'), None])
    s.line('power', (784, 212), (784, 284), (653, 284))
    s.line('power', (470, 284), (430, 284))
    s.line('power', (247, 284), (207, 284))

    s.group(12, 372, 876, 260, 'MEASURE: CURRENT AND VOLTAGE')
    row(408, ['analog', 'analog', 'digital'], [('Shunt', 'the range in use,', 'about 40 to 80 mV full'), ('Amplifier', 'INA240A1,', 'gain 20'),
                                               ('Fast ADC', '16 bit, current', 'at 800 kSPS'), ('Sample pairs', 'two make one:', '400 kSPS')])
    row(522, ['analog', 'analog', 'digital'], [('Output voltage', 'at the output,', 'behind the shunts'), ('Buffer, divider', 'draws nothing', 'through the shunts'),
                                               ('Fast ADC', 'same converter,', '200 kSPS'), ('Sample stream', 'raw, every', 'sample')])
    s.line('digital', (784, 492), (784, 522))

    s.group(12, 652, 876, 232, 'RANGE AND OUT')
    s.box(24, 688, 396, 80, 'Range up', 'a sample over the limit switches one range up,', 'by a timer compare, with no code in between')
    s.box(24, 786, 396, 80, 'Range down', 'firmware switches down when the last samples', 'are clearly under the limit')
    s.box(470, 688, 406, 80, 'Display and SCPI readings', 'zero, calibration and the current of the', 'unit’s own output capacitor taken off')
    s.box(470, 786, 183, 80, 'USB 3.0', 'and Ethernet')
    s.box(693, 786, 183, 80, 'App', 'corrections,', 'figures, files')
    s.line('digital', (653, 826), (693, 826))
    s.line('digital', (850, 606), (850, 688))
    s.line('digital', (720, 606), (720, 646), (456, 646), (456, 826), (470, 826))
    s.line('control', (222, 688), (222, 668), (436, 668), (436, 354), (561, 354), (561, 326))
    s.label('range FETs', 436, 362)
    s.save('PowerAnalyzer signal path')


def firmware_flow():
    s = Sheet(900, 860, 'firmware-flow.svg')
    s.header('Firmware flow', [('digital', 'Next step'), ('power', 'Output off')])
    w, h = 256, 62
    x = [30, 322, 614]

    def ask(i, y, *text):   # a question
        s.box(x[i], y, w, h, *text, edge='#4DB2FF')

    def down(i, y0, y1, label=None):
        s.line('digital', (x[i] + w // 2, y0), (x[i] + w // 2, y1))
        if label:
            s.label(label, x[i] + w // 2, (y0 + y1) // 2 + 4)

    s.group(12, 92, 292, 752, 'POWER ON')
    s.group(304, 92, 292, 752, 'OUTPUT ON')
    s.group(596, 92, 292, 752, 'WHILE IT RUNS')
    y = [130, 230, 330, 430, 530, 630]
    s.box(x[0], y[0], w, h, 'Start', 'display core first, then main core')
    s.box(x[0], y[1], w, h, 'Pins safe', 'output and relay off')
    s.box(x[0], y[2], w, h, 'Check every part', 'converters, relay, links, calibration')
    ask(0, y[3], 'All right?')
    s.box(x[0], y[4], w, h, 'Zero the ranges', 'relay open')
    s.box(x[0], y[5], w, h, 'Ready', 'output off, waits for OUTPUT')
    s.box(x[0], 758, w, h, 'Show the fault', 'output stays off', edge=ORANGE)
    for a in (0, 1, 2):
        down(0, y[a] + h, y[a + 1])
    down(0, y[3] + h, y[4], 'yes')
    down(0, y[4] + h, y[5])
    s.line('power', (x[0], y[3] + 31), (20, y[3] + 31), (20, 789), (x[0], 789))
    s.label('no', 20, 740)

    s.box(x[1], y[0], w, h, 'Pre-regulator on')
    s.box(x[1], y[1], w, h, 'Linear stage on', 'at 0 V, with the current limit')
    ask(1, y[2], 'Output test passed?', 'the voltage reading is checked')
    s.box(x[1], y[3], w, h, 'Relay closes', 'still at 0 V')
    s.box(x[1], y[4], w, h, 'Voltage ramps up')
    s.box(x[1], y[5], w, h, 'Output on')
    s.box(x[1], 758, w, h, 'Output off', 'relay opens, 0 V, fault shown', edge=ORANGE)
    for a in (0, 1, 3, 4):
        down(1, y[a] + h, y[a + 1])
    down(1, y[2] + h, y[3], 'yes')
    s.line('power', (x[1], y[2] + 31), (312, y[2] + 31), (312, 780), (x[1], 780))
    s.label('no', 312, 740)
    s.line('digital', (x[0] + w, y[5] + 31), (296, y[5] + 31), (296, y[0] + 31), (x[1], y[0] + 31))

    s.box(x[2], y[0], w, h, 'Next sample', 'started by a hardware timer')
    ask(2, y[1], 'Over the range limit?', 'yes: one range up at once')
    ask(2, y[2], 'Small enough for finer?', 'yes: one range down')
    s.box(x[2], y[3], w, h, 'Send the sample', 'USB or Ethernet')
    ask(2, y[4], 'Over a trip limit?', 'voltage, current, short, supply')
    s.box(x[2], 758, w, h, 'Output off', 'relay opens, 0 V, fault shown', edge=ORANGE)
    for a in (0, 1, 2, 3):
        down(2, y[a] + h, y[a + 1])
    s.line('power', (x[2] + w // 2, y[4] + h), (x[2] + w // 2, 758))
    s.label('yes', x[2] + w // 2, 680)
    s.line('digital', (x[2] + w, y[4] + 31), (880, y[4] + 31), (880, y[0] + 31), (x[2] + w, y[0] + 31))
    s.label('no', 880, 400)
    s.line('digital', (x[1] + w, y[5] + 31), (588, y[5] + 31), (588, y[0] + 31), (x[2], y[0] + 31))
    s.save('PowerAnalyzer firmware flow')


if __name__ == '__main__':
    block_diagram()
    signal_path()
    firmware_flow()
