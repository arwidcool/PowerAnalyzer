#!/usr/bin/env python3
"""Writes index.src.html (the rework guide) from the live-board data in data/parts.json.

Pictures: img/*.png are crops of the live PCB (EasyEDA top-layer PDF export, 2026-12-14).
Overlays are SVG in board mil (y flipped), drawn over those crops. Pad positions and sizes
come from the live board (data/parts.json), never typed in by hand.
Run:  python gen_src.py   then   python build.py
"""
import json, math, os, html

HERE = os.path.dirname(os.path.abspath(__file__))
P = json.load(open(os.path.join(HERE, 'data', 'parts.json'), encoding='utf-8'))['value']

# image regions (xa, xb, ytop, ybot) in mil, must match data/crops.py
REG = {
 'board': (-330, 4000, 260, -4300),
 'A':   (1950, 2310, -2740, -3010),
 'B1':  (3330, 3700, -2880, -3230),
 'Bw':  (2940, 3560, -2200, -3200),
 'B2':  (3330, 3700, -2440, -2780),
 'C1':  (3600, 3930, -2100, -2370),
 'C2':  (3590, 3937, -2340, -2700),
 'Dw':  (3100, 3800, -1930, -2650),
 'R42': (2900, 3100, -2190, -2360),
}

NETCOL = {
 'GND': '#3DBE6B', 'OUT+': '#FF8A2A', 'OUT+_BUF': '#4FC3F7', '$5N24142': '#F2D13A',
 'CC_REF': '#C792EA', 'INA_REF': '#FF6B6B', 'VLDO': '#FF9ECF', 'HIGH_CMP': '#7EE0C3',
 '$3N19780': '#B8E986', '2R_OUT': '#FFB74D', '20mR_OUT': '#F48FB1', 'CV_OUT': '#64B5F6',
 '$5N24144': '#E0E0E0',
}
NEW = '#FF2FA0'     # added parts and wires
OLD = '#9A9A9A'     # removed parts

def pad(d, n):
    for p in P[d]['pads']:
        if p['n'] == str(n):
            return p
    raise KeyError((d, n))

def padsize(p):
    t, w, h = p['shape'][0], p['shape'][1], p['shape'][2]
    if abs(p.get('rot', 0)) % 180 == 90:
        w, h = h, w
    return t, w, h

class Fig:
    def __init__(s, key, tag, w=None):
        s.key = key
        s.xa, s.xb, s.yt, s.yb = REG[key]
        s.W = s.xb - s.xa
        s.H = s.yt - s.yb
        s.fs = s.W / 34.0
        s.e = []
        s.tag = tag
        s.boxes = []

    # ---- primitives (all in board mil; Y = -y)
    def add(s, t): s.e.append(t)

    def rect(s, cx, cy, w, h, color, sw=None, fill='none', dash=None, rot=0, op=1):
        sw = sw or s.fs * 0.14
        da = f' stroke-dasharray="{dash}"' if dash else ''
        s.add(f'<rect x="{cx-w/2:.1f}" y="{-cy-h/2:.1f}" width="{w:.1f}" height="{h:.1f}" fill="{fill}" fill-opacity="{op}" stroke="{color}" stroke-width="{sw:.2f}"{da} transform="rotate({-rot} {cx:.1f} {-cy:.1f})"/>')

    def line(s, pts, color, sw=None, dash=None, arrow=False, op=1):
        sw = sw or s.fs * 0.2
        da = f' stroke-dasharray="{dash}"' if dash else ''
        d = ' '.join(f'{x:.1f},{-y:.1f}' for x, y in pts)
        me = ' marker-end="url(#arr)"' if arrow else ''
        s.add(f'<polyline points="{d}" fill="none" stroke="{color}" stroke-width="{sw:.2f}" stroke-linecap="round" stroke-linejoin="round"{da} stroke-opacity="{op}"{me}/>')

    def dot(s, x, y, color, r=None):
        r = r or s.fs * 0.3
        s.add(f'<circle cx="{x:.1f}" cy="{-y:.1f}" r="{r:.2f}" fill="{color}"/>')

    def cross(s, x, y, color, r=None):
        r = r or s.fs * 0.7
        sw = s.fs * 0.25
        s.add(f'<path d="M{x-r:.1f},{-y-r:.1f} L{x+r:.1f},{-y+r:.1f} M{x-r:.1f},{-y+r:.1f} L{x+r:.1f},{-y-r:.1f}" stroke="{color}" stroke-width="{sw:.2f}" stroke-linecap="round"/>')

    def label(s, x, y, lines, color, anchor=None, size=1.0, fill='#0D0D0D'):
        """Label box with its centre at (x, y) (mil). Optional leader to anchor (x,y)."""
        fs = s.fs * size
        wmax = max(len(t) for t in lines)
        w = wmax * fs * 0.62 + fs * 0.9
        h = len(lines) * fs * 1.22 + fs * 0.5
        if anchor:
            s.line([anchor, (x, y)], color, sw=s.fs * 0.1, op=.9)
            s.dot(anchor[0], anchor[1], color, r=s.fs * 0.22)
        s.add(f'<rect x="{x-w/2:.1f}" y="{-y-h/2:.1f}" width="{w:.1f}" height="{h:.1f}" rx="{fs*.25:.1f}" fill="{fill}" fill-opacity=".88" stroke="{color}" stroke-width="{s.fs*0.1:.2f}"/>')
        for i, t in enumerate(lines):
            ty = -y - h / 2 + fs * 0.5 + fs * 1.2 * (i + 0.8)
            wt = 'font-weight="700"' if i == 0 else ''
            s.add(f'<text x="{x:.1f}" y="{ty:.1f}" font-size="{fs:.2f}" text-anchor="middle" fill="{color if i==0 else "#E8E8E8"}" {wt}>{html.escape(t)}</text>')

    def pad(s, d, n, dx=0, dy=0, name=None, color=None, mark=True, size=1.0, text=None):
        p = pad(d, n)
        t, w, h = padsize(p)
        col = color or NETCOL.get(p['net'], '#DDDDDD')
        if t == 'OVAL':
            r = min(w, h) / 2
            s.add(f'<rect x="{p["x"]-w/2:.1f}" y="{-p["y"]-h/2:.1f}" width="{w:.1f}" height="{h:.1f}" rx="{r:.1f}" fill="{col}" fill-opacity=".28" stroke="{col}" stroke-width="{s.fs*0.14:.2f}"/>')
        else:
            s.add(f'<rect x="{p["x"]-w/2:.1f}" y="{-p["y"]-h/2:.1f}" width="{w:.1f}" height="{h:.1f}" fill="{col}" fill-opacity=".28" stroke="{col}" stroke-width="{s.fs*0.14:.2f}"/>')
        if mark and (dx or dy):
            net = p['net'] if p['net'] else 'no net'
            lines = text or [f'{d} pad {n}', net if len(net) < 16 else net[:15]]
            s.label(p['x'] + dx, p['y'] + dy, lines, col, anchor=(p['x'], p['y']), size=size)
        return p

    def box(s, ds, color='#8A8A8A', pad_m=10, dash='4 3'):
        xs, ys = [], []
        for d in ds:
            for p in P[d]['pads']:
                t, w, h = padsize(p)
                xs += [p['x'] - w / 2, p['x'] + w / 2]
                ys += [p['y'] - h / 2, p['y'] + h / 2]
        x0, x1, y0, y1 = min(xs) - pad_m, max(xs) + pad_m, min(ys) - pad_m, max(ys) + pad_m
        s.rect((x0 + x1) / 2, (y0 + y1) / 2, x1 - x0, y1 - y0, color, dash=dash, sw=s.fs * 0.1)

    def sot23(s, cx, cy, kind, color, rot=0, tag=''):
        """Dead-bug SOT-23 seen from above, legs up: pin 3 south, pin 1 NW, pin 2 NE (rot 0)."""
        bw, bh = 114, 50
        s.rect(cx, cy, bw, bh, color, fill=color, op=.18)
        legs = {1: (-37.4, 32), 2: (37.4, 32), 3: (0, -32)}
        for n, (lx, ly) in legs.items():
            a = math.radians(rot)
            x = cx + lx * math.cos(a) - ly * math.sin(a)
            y = cy + lx * math.sin(a) + ly * math.cos(a)
            s.rect(x, y, 16, 28, color, fill=color, op=.55, rot=rot)
            s.add(f'<text x="{x:.1f}" y="{-y+s.fs*0.35:.1f}" font-size="{s.fs*1.05:.2f}" text-anchor="middle" font-weight="700" fill="#fff">{n}</text>')
        s.add(f'<text x="{cx:.1f}" y="{-cy+s.fs*0.35:.1f}" font-size="{s.fs*0.95:.2f}" text-anchor="middle" fill="{color}" font-weight="700">{html.escape(tag)}</text>')
        return {1: (cx - 37.4, cy + 32), 2: (cx + 37.4, cy + 32), 3: (cx, cy - 32)}

    def svg(s, extra_id=''):
        body = '\n'.join(s.e)
        return (f'<svg class="fig" viewBox="{s.xa} {-s.yt} {s.W} {s.H}" xmlns="http://www.w3.org/2000/svg" role="img" aria-label="{html.escape(s.tag)}" font-family="Barlow, sans-serif">'
                f'<use href="#img-{s.key}"/>{body}</svg>')

def overview(box_key, caption):
    xa, xb, yt, yb = REG[box_key]
    bxa, bxb, byt, byb = REG['board']
    W = bxb - bxa; H = byt - byb
    sw = W / 160
    x0, x1 = xa - 90, xb + 90
    y0, y1 = yt + 90, yb - 90
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    big = (x1 - x0) < 400 and (y0 - y1) < 400
    t = (f'<svg class="ov" viewBox="{bxa} {-byt} {W} {H}" xmlns="http://www.w3.org/2000/svg" role="img" aria-label="{html.escape(caption)}" font-family="Barlow, sans-serif">'
         f'<use href="#img-board"/>'
         f'<rect x="{x0}" y="{-y0}" width="{x1-x0}" height="{y0-y1}" fill="none" stroke="#FF2FA0" stroke-width="{sw*2:.1f}"/>'
         f'<rect x="{x0-sw}" y="{-y0-sw}" width="{x1-x0+2*sw}" height="{y0-y1+2*sw}" fill="none" stroke="#fff" stroke-width="{sw*0.6:.1f}"/>'
         f'</svg>')
    return t

# ============================================================ content helpers
STEP_COUNTER = {'n': 0}
CHECKLIST = []   # (change label, step id, text)

def steps(change, items):
    out = ['<ol class="steps">']
    for i, it in enumerate(items, 1):
        sid = f'c{change}s{i}'
        CHECKLIST.append((change, sid, f'{change}.{i}', it))
        out.append(f'<li><label><input type="checkbox" data-id="{sid}"><span>{it}</span></label></li>')
    out.append('</ol>')
    return '\n'.join(out)

def meter(rows):
    """rows: (what, probes, expect) tuples -> table"""
    t = ['<table class="chk"><tr><th>Meter</th><th>Between</th><th>Expect</th><th>Read</th></tr>']
    for a, b, c in rows:
        t.append(f'<tr><td>{a}</td><td>{b}</td><td>{c}</td><td class="blank"></td></tr>')
    t.append('</table>')
    return '\n'.join(t)

def partsline(items):
    return '<table class="parts"><tr><th>Part</th><th>Value, package</th><th>LCSC</th><th>Qty</th></tr>' + ''.join(
        f'<tr><td>{a}</td><td>{b}</td><td class="mono">{c}</td><td>{d}</td></tr>' for a, b, c, d in items) + '</table>'

def card(title, body, cls=''):
    return f'<div class="card {cls}"><div class="k">{title}</div>{body}</div>'

# ============================================================ figures
FIGS = {}

# ---------- change 1 and 2: area A
def figA_before():
    f = Fig('A', 'R126, R127, R128 before')
    f.pad('R127', 1, dx=70, dy=22, text=['R127 pad 1', 'HIGH_CMP'])
    f.pad('R127', 2, dx=-70, dy=-10, text=['R127 pad 2', 'threshold node'])
    f.pad('R128', 2, dx=-62, dy=14, text=['R128 pad 2', 'threshold node'])
    f.pad('R128', 1, dx=70, dy=-14, text=['R128 pad 1', 'GND'])
    f.pad('R126', 1, dx=-48, dy=22, text=['R126 pad 1', 'threshold node'])
    f.pad('R126', 2, dx=-8, dy=-20, text=['R126 pad 2', '+2.5_VREF'], color='#BBBBBB')
    f.label(2160, -2800, ['Top side. Board top edge is up.'], '#888888')
    return f

def figA_c1():
    f = figA_before()
    f.tag = 'R128 swap'
    f.rect(2119.8, -2933.6, 22, 50, NEW, dash='5 3')
    f.label(2200, -2958, ['R128: 649 R out, 634 R in', 'same two pads'], NEW, anchor=(2128, -2940))
    return f

def figA_c2():
    f = Fig('A', 'R127 stack')
    f.pad('R127', 1, mark=False)
    f.pad('R127', 2, mark=False)
    f.pad('R128', 2, mark=False)
    f.pad('R126', 1, mark=False)
    # R127 body outline (vertical 0402 between its pads)
    f.rect(2120, -2850, 24, 56, OLD, dash='4 3', sw=f.fs * .1)
    # 20k: one end on pad 1 (HIGH_CMP), body over R127
    f.rect(2105, -2848, 18, 44, NEW, fill=NEW, op=.25)
    f.rect(2135, -2852, 18, 44, '#FFB020', fill='#FFB020', op=.25)
    f.dot(2120, -2850, '#FFFFFF', r=f.fs * .4)
    f.label(2088, -2808, ['20 k (new)', 'one end on R127 pad 1'], NEW, anchor=(2105, -2832))
    f.label(2160, -2886, ['470 nF (new)', 'one end on R127 pad 2'], '#FFB020', anchor=(2135, -2872))
    f.label(2186, -2822, ['free ends meet', 'over R127: solder them'], '#FFFFFF', anchor=(2122, -2850))
    f.label(2062, -2866, ['R127 pad 2', 'threshold'], NETCOL['$3N19780'], anchor=(2112, -2867))
    f.label(2062, -2822, ['R127 pad 1', 'HIGH_CMP'], NETCOL['HIGH_CMP'], anchor=(2112, -2833))
    return f

# ---------- change 3 and 4: U30 pin 1 / R42 / U29 pin 8
def figB1_before():
    f = Fig('B1', 'U30 pin 1 before')
    f.pad('U30', 1, dx=-58, dy=-26, text=['U30 pad 1', 'OUT+'])
    f.pad('U30', 2, dx=0, dy=-38, text=['U30 pad 2', 'GND'], color='#3DBE6B')
    f.pad('U30', 3, dx=60, dy=-38, text=['U30 pad 3', 'INA_REF'])
    f.pad('U30', 8, dx=-58, dy=40, text=['U30 pad 8', '2R_OUT'])
    f.label(3592, -3068, ['Top row is U30 pins 8 to 5', 'bottom row is pins 1 to 4'], '#888888', size=.85)
    return f

def figB1_after():
    f = Fig('B1', 'U30 pin 1 after')
    f.pad('U30', 1, mark=False, color=OLD)
    p = pad('U30', 1)
    # lifted foot: arrow up out of the pad plus kapton
    f.rect(p['x'], p['y'], 38, 94, '#FFFFFF', dash='4 3', sw=f.fs * .1, fill='#FFD54F', op=.25)
    f.label(3522, -3174, ['kapton under the lifted foot'], '#FFD54F', anchor=(p['x'] + 8, p['y'] - 30), size=.85)
    f.cross(p['x'], p['y'] + 8, '#FF4D4D', r=f.fs * .8)
    f.label(3560, -3100, ['pin 1 foot lifted off', 'its pad (OUT+)'], '#FF4D4D', anchor=(p['x'] + 6, p['y'] + 12))
    f.line([(p['x'] - 8, p['y'] + 30), (3412, -3090), (3392, -3060)], NEW, sw=f.fs * .35, arrow=True)
    f.label(3500, -3068, ['wire on the lifted foot', 'to R42 pad 1 (OUT+_BUF)'], NEW)
    f.pad('U30', 2, mark=False, color='#3DBE6B')
    return f

def figR42_before():
    f = Fig('R42', 'R42 before')
    f.pad('R42', 1, dx=0, dy=-26, text=['R42 pad 1', 'OUT+_BUF'])
    f.pad('R42', 2, dx=-6, dy=24, text=['R42 pad 2', '$5N24170'], color='#BBBBBB')
    return f

def figR42_after():
    f = Fig('R42', 'R42 after')
    f.pad('R42', 1, mark=False)
    f.pad('R42', 2, mark=False, color='#BBBBBB')
    p = pad('R42', 1)
    f.line([(p['x'] + 4, p['y'] - 3), (3040, -2300), (3052, -2308)], NEW, sw=f.fs * .35)
    f.dot(p['x'], p['y'], NEW, r=f.fs * .6)
    f.label(3012, -2252, ['wire end soldered on', 'R42 pad 1 / its terminal'], NEW, anchor=(p['x'], p['y']), size=.9)
    f.label(2982, -2308, ['R42 pad 2 untouched'], '#BBBBBB', size=.85)
    return f

def figBw():
    f = Fig('Bw', 'F1 wire route')
    p1 = pad('U30', 1)
    p2 = pad('R42', 1)
    f.line([(p1['x'] - 5, p1['y'] + 20), (3395, -3095), (3395, -2273), (p2['x'] + 4, p2['y'])], NEW, sw=f.fs * .35, dash=None)
    f.dot(p1['x'], p1['y'], '#FF4D4D', r=f.fs * .6)
    f.dot(p2['x'], p2['y'], NEW, r=f.fs * .6)
    f.label(3330, -3170, ['U30 pad 1 (lifted foot)', 'OUT+'], '#FF8A2A', anchor=(p1['x'], p1['y']))
    f.label(3200, -2190, ['R42 pad 1', 'OUT+_BUF'], '#4FC3F7', anchor=(p2['x'], p2['y']))
    f.label(3480, -2680, ['30 AWG wire', '~25 mm in a line', 'cut 35 mm', 'route by eye, tack with kapton'], NEW, size=.9)
    return f

def figB2_before():
    f = Fig('B2', 'U29 pin 8 before')
    f.pad('U29', 8, dx=-58, dy=34, text=['U29 pad 8', '20mR_OUT'])
    f.pad('U29', 7, dx=0, dy=44, text=['U29 pad 7', 'INA_REF'])
    f.pad('U29', 1, mark=False)
    f.label(3592, -2552, ['Top row is U29 pins 8 to 5'], '#888888', size=.85)
    return f

def figB2_after():
    f = Fig('B2', 'U29 pin 8 after')
    p = pad('U29', 8)
    f.pad('U29', 8, mark=False, color=NETCOL['20mR_OUT'])
    f.pad('U29', 7, mark=False)
    # resistor on the outer end of the pad (north end), foot over the other terminal
    f.rect(p['x'], p['y'] + 33, 20, 40, NEW, fill=NEW, op=.3)
    f.label(3548, -2447, ['4.02 R (new)', 'lower end on pad 8, upper end on the foot'], NEW, anchor=(p['x'] + 8, p['y'] + 38), size=.85)
    f.rect(p['x'], p['y'] - 8, 22, 54, '#FFFFFF', dash='4 3', sw=f.fs * .1, fill='#FFD54F', op=.22)
    f.label(3560, -2560, ['kapton on the pad, under the foot'], '#FFD54F', anchor=(p['x'] + 10, p['y'] - 20), size=.85)
    f.line([(p['x'] - 3, p['y'] + 60), (p['x'] - 3, p['y'] + 46)], '#FF4D4D', sw=f.fs * .3, arrow=True)
    f.label(3478, -2432, ['pin 8 foot lifted', 'and bent onto the resistor'], '#FF4D4D', anchor=(p['x'] - 8, p['y'] + 48), size=.85)
    return f

# ---------- changes 5 to 8: area C1
def figC1_before():
    f = Fig('C1', 'Q13 area before')
    f.pad('Q13', 1, dx=36, dy=-20, text=['Q13 pad 1', 'fold node'])
    f.pad('Q13', 2, dx=-34, dy=-22, text=['Q13 pad 2', '$5N24144'])
    f.pad('Q13', 3, dx=0, dy=-26, text=['Q13 pad 3', 'CC_REF'])
    f.pad('R72', 1, dx=-36, dy=20, text=['R72 pad 1', 'INA_REF'])
    f.pad('R72', 2, dx=-38, dy=-4, text=['R72 pad 2', '$5N24144'])
    f.pad('C45', 1, dx=36, dy=-24, text=['C45 pad 1', 'fold node'])
    f.pad('C45', 2, dx=64, dy=-6, text=['C45 pad 2', 'GND'])
    f.pad('R71', 1, mark=False)
    f.pad('R71', 2, mark=False)
    f.label(3885, -2125, ['R71'], '#888888', size=.8)
    return f

def figC1_c5():
    f = figC1_before()
    f.tag = 'R72 swap'
    f.rect(3720, -2160, 24, 62, NEW, dash='5 3')
    f.label(3680, -2105, ['R72: 100 R out, 1.00 k in'], NEW, anchor=(3716, -2160))
    return f

def figC1_c6():
    f = figC1_before()
    f.tag = 'C45 swap'
    f.rect(3782.8, -2184.4, 62, 24, NEW, dash='5 3')
    f.label(3846, -2218, ['C45: 470 nF out, 220 nF in'], NEW, anchor=(3790, -2190), size=.9)
    return f

def figC1_c7():
    f = Fig('C1', 'Q13 swap')
    f.pad('Q13', 1, mark=False)
    f.pad('Q13', 2, mark=False)
    f.pad('Q13', 3, mark=False)
    c = (3710, -2285)
    f.rect(c[0], c[1] + 5, 100, 82, NEW, dash='5 3')
    # 2N7002K legs on pads 2 and 3; gate leg bent up
    f.label(3690, -2362, ['pin 3 DRAIN', 'on pad 3 (CC_REF)'], '#C792EA', anchor=(3710, -2334))
    f.label(3652, -2210, ['pin 2 SOURCE', 'on pad 2'], '#E0E0E0', anchor=(3672.6, -2236))
    f.label(3795, -2262, ['pin 1 GATE', 'bent up, NOT on pad 1'], '#FF4D4D', anchor=(3747.4, -2240))
    f.cross(3747.4, -2236.4, '#FF4D4D', r=f.fs * .6)
    f.label(3710, -2290, ['2N7002K'], NEW, size=.9)
    return f

def figC1_c8():
    f = Fig('C1', '1 M gate resistor')
    f.pad('Q13', 1, mark=False)
    f.pad('Q13', 2, mark=False)
    f.pad('Q13', 3, mark=False)
    x, y = 3747.4, -2236.4
    f.rect(x + 14, y, 44, 22, NEW, fill=NEW, op=.3)
    f.dot(x + 28, y, '#FFFFFF', r=f.fs * .35)
    f.label(3822, -2216, ['1 M (new)', 'left end on Q13 pad 1'], NEW, anchor=(x + 4, y), size=.9)
    f.label(3822, -2268, ['G node: free end of the 1 M', 'plus the bent-up gate leg'], '#FF4D4D', anchor=(x + 30, y - 4), size=.9)
    return f

# ---------- change 9, 10: C2 and the wide D figure
QH = (3655, -2550)   # centre of the hold-off FET (dead-bug), park zone P2
QP = (3860, -2610)   # centre of the pull-down FET (dead-bug), park zone P1

def figC2_before():
    f = Fig('C2', 'Park zones')
    f.pad('Q12', 1, dx=-26, dy=-26, text=['Q12 pad 1', '$5N24131'], size=.85)
    f.pad('Q12', 2, dx=22, dy=-24, text=['Q12 pad 2', 'GND'], size=.85)
    f.pad('Q12', 3, dx=34, dy=22, text=['Q12 pad 3', 'fold node'], size=.85)
    f.pad('R70', 1, dx=-52, dy=-12, text=['R70 pad 1', '$5N24131'], size=.85)
    f.pad('R70', 2, dx=-52, dy=14, text=['R70 pad 2', 'VLDO'], size=.85)
    f.rect(3657, -2550, 105, 140, '#FFFFFF', dash='6 4', sw=f.fs * .12)
    f.label(3657, -2638, ['park zone P2'], '#FFFFFF', size=.85)
    f.rect(3860, -2610, 150, 150, '#FFFFFF', dash='6 4', sw=f.fs * .12)
    f.label(3860, -2698, ['park zone P1'], '#FFFFFF', size=.85)
    return f

def figC2_c9():
    f = Fig('C2', 'Hold-off FET')
    f.pad('Q12', 2, mark=False)
    f.pad('Q13', 1, mark=False)
    legs = f.sot23(QH[0], QH[1], '2N7002K', NEW, tag='QH')
    # wires: source (2, NE) to Q12 pad 2; drain (3, S) up to the G node; gate (1, NW) to D12 pad 2
    q12_2 = (pad('Q12', 2)['x'], pad('Q12', 2)['y'])
    f.line([legs[2], (legs[2][0] + 20, legs[2][1] + 12), (q12_2[0] - 10, q12_2[1] - 8), q12_2], '#3DBE6B', sw=f.fs * .3)
    f.line([legs[3], (legs[3][0] + 74, legs[3][1] - 4), (3770, -2330)], '#FF4D4D', sw=f.fs * .3)
    f.line([legs[1], (legs[1][0] - 20, legs[1][1] + 30), (3592, -2470)], '#64B5F6', sw=f.fs * .3, arrow=True)
    f.label(3745, -2670, ['QH pin 3 DRAIN: wire to', 'the G node (change 8)'], '#FF4D4D', size=.85)
    f.label(3855, -2400, ['QH pin 2 SOURCE', 'to Q12 pad 2 (GND)'], '#3DBE6B', size=.85)
    f.label(3662, -2418, ['QH pin 1 GATE:', 'wire to CV_OUT'], '#64B5F6', size=.85)
    return f

def figC2_c10():
    f = Fig('C2', 'Pull-down FET and 22 R')
    f.pad('Q12', 2, mark=False)
    f.pad('Q12', 3, mark=False)
    f.pad('R70', 2, mark=False)
    legs = f.sot23(QP[0], QP[1], '2N7002K', NEW, tag='QP')
    q12_2 = (pad('Q12', 2)['x'], pad('Q12', 2)['y'])
    q12_3 = (pad('Q12', 3)['x'], pad('Q12', 3)['y'])
    f.line([legs[1], (legs[1][0] - 18, legs[1][1] + 70), (q12_3[0] - 20, q12_3[1] - 14), q12_3], '#F2D13A', sw=f.fs * .3)
    f.line([legs[2], (legs[2][0] + 10, legs[2][1] + 26), q12_2], '#3DBE6B', sw=f.fs * .3)
    # 22 R stacked on R70 pad 2, wire from QP drain
    f.rect(3710 + 6, -2423 + 2, 40, 20, NEW, fill=NEW, op=.35, rot=0)
    f.line([legs[3], (legs[3][0] - 30, legs[3][1] - 26), (3730, -2500), (3732, -2432)], NEW, sw=f.fs * .3)
    f.label(3690, -2395, ['22 R (new)', 'one end on R70 pad 2'], NEW, anchor=(3722, -2420), size=.85)
    f.label(3785, -2330, ['QP pin 1 GATE to', 'Q12 pad 3 (fold node)'], '#F2D13A', size=.85)
    f.label(3890, -2440, ['QP pin 2 SOURCE', 'to Q12 pad 2 (GND)'], '#3DBE6B', size=.85)
    f.label(3780, -2685, ['QP pin 3 DRAIN: wire to', 'the free end of the 22 R'], NEW, size=.85)
    return f

def figD():
    f = Fig('Dw', 'CV_OUT wire')
    d = pad('D12', 2)
    f.line([(d['x'], d['y']), (3300, -2060), (3600, -2300), (3600, -2480), (3615, -2540)], '#64B5F6', sw=f.fs * .35)
    f.dot(d['x'], d['y'], '#64B5F6', r=f.fs * .6)
    f.label(3330, -1965, ['D12 pad 2', 'CV_OUT'], '#64B5F6', anchor=(d['x'], d['y']))
    f.label(3560, -2600, ['to QH pin 1 (gate)', 'in park zone P2'], '#64B5F6', anchor=(3618, -2545), size=.9)
    f.label(3450, -2380, ['30 AWG, ~19 mm in a line', 'cut 30 mm', 'route by eye, tack with kapton'], '#64B5F6', size=.9)
    return f

def all_figs():
    figs = {
     'A_before': figA_before(), 'A_c1': figA_c1(), 'A_c2': figA_c2(),
     'B1_before': figB1_before(), 'B1_after': figB1_after(),
     'R42_before': figR42_before(), 'R42_after': figR42_after(), 'Bw': figBw(),
     'B2_before': figB2_before(), 'B2_after': figB2_after(),
     'C1_before': figC1_before(), 'C1_c5': figC1_c5(), 'C1_c6': figC1_c6(), 'C1_c7': figC1_c7(), 'C1_c8': figC1_c8(),
     'C2_before': figC2_before(), 'C2_c9': figC2_c9(), 'C2_c10': figC2_c10(), 'D': figD(),
    }
    return figs
