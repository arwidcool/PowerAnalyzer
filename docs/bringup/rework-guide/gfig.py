#!/usr/bin/env python3
"""Figure library: SVG overlays in board mil on 3D renders / flat layout crops of the live board.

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
 'N1':  (2800, 3230, -1770, -2240),
 'N2':  (3110, 3350, -970, -1160),
 'R42': (2900, 3100, -2190, -2360),
}

NETCOL = {
 'GND': '#3DBE6B', 'OUT+': '#FF8A2A', 'OUT+_BUF': '#4FC3F7', '$5N24142': '#F2D13A',
 'CC_REF': '#C792EA', 'INA_REF': '#FF6B6B', 'VLDO': '#FF9ECF', 'HIGH_CMP': '#7EE0C3',
 '$3N19780': '#B8E986', '2R_OUT': '#FFB74D', '20mR_OUT': '#F48FB1', 'CV_OUT': '#64B5F6',
 '$5N24144': '#E0E0E0', 'COS_ADJ': '#F2D13A', '$5N24121': '#B8E986', '$5N24167': '#FFB74D', 'CC_OUT': '#C792EA',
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
    def __init__(s, key, tag, flat=False, view=None):
        s.key = key
        s.imgid = key + ('-flat' if flat else '')
        s.xa, s.xb, s.yt, s.yb = view or REG[key]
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
            ty = -y - h / 2 + fs * 0.5 + fs * 1.2 * (i + 0.68)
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
        s.rect(cx, cy, bw, bh, color, fill=color, op=.8, rot=rot)
        legs = {1: (-37.4, 32), 2: (37.4, 32), 3: (0, -32)}
        out = {}
        for n, (lx, ly) in legs.items():
            a = math.radians(rot)
            x = cx + lx * math.cos(a) - ly * math.sin(a)
            y = cy + lx * math.sin(a) + ly * math.cos(a)
            out[n] = (x, y)
            s.rect(x, y, 20, 28, '#0D0D0D', fill='#E8E8E8', op=1, rot=rot)
            s.add(f'<text x="{x:.1f}" y="{-y+6:.1f}" font-size="17" text-anchor="middle" font-weight="700" fill="#0D0D0D">{n}</text>')
        s.add(f'<text x="{cx:.1f}" y="{-cy+7:.1f}" font-size="20" text-anchor="middle" fill="#0D0D0D" font-weight="700">{html.escape(tag)}</text>')
        return out

    def mark(s, x, y, letter, r=None):
        """Yellow lettered solder point"""
        r = r or s.fs * 0.8
        s.add(f'<circle cx="{x:.1f}" cy="{-y:.1f}" r="{r:.1f}" fill="#FFD54F" stroke="#0D0D0D" stroke-width="{r*.16:.1f}"/>'
              f'<text x="{x:.1f}" y="{-y+r*.46:.1f}" font-size="{r*1.35:.1f}" text-anchor="middle" font-weight="700" fill="#0D0D0D">{letter}</text>')

    def part(s, a, b, text, w=20):
        """0402 drawn from a to b: pink body, silver ends, value on it"""
        L = math.hypot(b[0]-a[0], b[1]-a[1]); ang = math.degrees(math.atan2(-(b[1]-a[1]), b[0]-a[0]))
        cx, cy = (a[0]+b[0])/2, -(a[1]+b[1])/2
        t = ang if -90 < ang <= 90 else ang - 180
        f = min(w*.62, L*.62/max(1, len(text))*1.75)
        s.add(f'<g transform="translate({cx:.1f} {cy:.1f})"><g transform="rotate({ang:.1f})"><rect x="{-L/2:.1f}" y="{-w/2}" width="{L:.1f}" height="{w}" rx="2" fill="#E8E8E8" stroke="#0D0D0D" stroke-width="1"/>'
              f'<rect x="{-L/2+L*.17:.1f}" y="{-w/2}" width="{L*.66:.1f}" height="{w}" fill="{NEW}"/></g>'
              f'<text transform="rotate({t:.1f})" y="{f*.36:.1f}" font-size="{f:.1f}" text-anchor="middle" font-weight="700" fill="#0D0D0D">{html.escape(text)}</text></g>')

    def svg(s, extra_id=''):
        body = '\n'.join(s.e)
        return (f'<svg class="fig" viewBox="{s.xa} {-s.yt} {s.W} {s.H}" xmlns="http://www.w3.org/2000/svg" role="img" aria-label="{html.escape(s.tag)}" font-family="Barlow, sans-serif">'
                f'<use href="#img-{s.imgid}"/>{body}</svg>')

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

