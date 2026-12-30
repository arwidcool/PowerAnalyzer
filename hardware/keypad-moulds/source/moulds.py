# Writes the key mat moulds to out/: .scad files and geometry.json. Add --stl to also run OpenSCAD.
import os, sys, math, json, subprocess
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import key_layout as C

OUT = os.path.join(HERE, 'out')
STL_DIR = os.path.join(OUT, 'stl')
SCAD_DIR = os.path.join(OUT, 'scad')
OPENSCAD, FAST = C.OPENSCAD, C.FAST
Y, poly = C.Y, C.poly

LAYER = 0.08
KEY_TOP = 7.52
RISE = 1.20
R_WEB = 0.95
R_MIN = 0.40
LAND = 0.60
PIN_HOLE_D = 3.0
M2_BOSSES = [(55.0, 115.0, 7.1), (95.0, 115.0, 7.1), (97.0, 3.0, 4.2), (3.0, 64.0, 4.2)]
M2_CLR = 0.2
M2_RIM = 0.10
RIM = 0.30
PED_CLR = 0.2
TAPE_D = 0.08
LEG = 0.40
LEGEND = 'groove'
DRAFT, CHAMF = 2.0, 0.40
CAV_TOP, LID_T, WALL = 10.0, 6.0, 9.0
PIN_D, PIN_HOLE, PIN_H = 3.0, 3.4, 4.0
PLUNGER_DRAFT = 30.0
SOCKET_VENT = 1.0
TRAVELS = (1.04, 1.20, 1.52)
MAIN_WEBS = (0.36, 0.44, 0.52)
SIDE_WEBS = (0.40, 0.48, 0.56)
TEST_WEBS = (0.36, 0.48, 0.60)
TEST_TRAVELS = (1.20, 1.52)
TH_MAIN = math.atan(RISE / R_WEB)
TH_SIDE = math.atan(RISE / 0.745)

def q(z): return round(round(z / LAYER) * LAYER, 4)
def tv(t, th): return t / math.cos(th)

def z_a_of(t, th, ZA): return ZA - tv(t, th)
ZA_MAIN = q(math.ceil((max(TRAVELS) + tv(max(MAIN_WEBS), TH_MAIN)) / LAYER) * LAYER)
ZA_SIDE = max(q(math.ceil((max(TRAVELS) + tv(max(SIDE_WEBS), TH_SIDE)) / LAYER) * LAYER), q(max(TRAVELS) + RISE))
ZA_TEST = q(math.ceil((max(TEST_TRAVELS) + tv(max(TEST_WEBS), TH_MAIN)) / LAYER) * LAYER)
CASE_INNER = 1.68 + 1.1

MAIN, SIDE, KNOB = C.MAIN, C.SIDE, C.KNOB
ENC = (KNOB['cx'], KNOB['cy'])
MAT8 = dict(x=0.4, y=58.8, w=99.6 - 0.4, h=139.9 - 58.8)
SIDE_COL = dict(x=min(i['x'] for i in SIDE), w=SIDE[0]['w'],
                y=min(i['y'] for i in SIDE) - C.SIDE_END, h=max(i['y'] + i['h'] for i in SIDE) - min(i['y'] for i in SIDE) + 2 * C.SIDE_END)
SIDE_FRAME = 3.0
SIDE_FRAME_CLR = 0.3

def bbox(it):
    if it['t'] == 'circ': r = it['d'] / 2; return (it['cx'] - r, it['cy'] - r, it['cx'] + r, it['cy'] + r)
    return (it['x'], it['y'], it['x'] + it['w'], it['y'] + it['h'])

def runs(it, items, mat, holes, enc, free_x=False):
    x0, y0, x1, y1 = bbox(it)
    room = dict(L=x0 - mat['x'] - RIM, R=mat['x'] + mat['w'] - x1 - RIM, T=y0 - mat['y'] - RIM, B=mat['y'] + mat['h'] - y1 - RIM)
    for jt in items:
        if jt is it: continue
        a0, b0, a1, b1 = bbox(jt)
        ov_y = min(y1, b1) - max(y0, b0) > -2.0; ov_x = min(x1, a1) - max(x0, a0) > -2.0
        if ov_y and a1 <= x0 + 1e-6: room['L'] = min(room['L'], (x0 - a1 - LAND) / 2)
        if ov_y and a0 >= x1 - 1e-6: room['R'] = min(room['R'], (a0 - x1 - LAND) / 2)
        if ov_x and b1 <= y0 + 1e-6: room['T'] = min(room['T'], (y0 - b1 - LAND) / 2)
        if ov_x and b0 >= y1 - 1e-6: room['B'] = min(room['B'], (b0 - y1 - LAND) / 2)
    circles = ([] if it['t'] == 'circ' else [(hx, hy, hd / 2, RIM if hd <= PIN_HOLE_D + 1e-6 else M2_RIM) for hx, hy, hd in holes]) + ([(enc[0], enc[1], C.ENC_R, RIM)] if enc else [])
    for cx, cy, cr, rim in circles:
        if y0 - cr < cy < y1 + cr:
            if cx <= x0: room['L'] = min(room['L'], x0 - (cx + cr) - rim)
            if cx >= x1: room['R'] = min(room['R'], (cx - cr) - x1 - rim)
        if x0 - cr < cx < x1 + cr:
            if cy <= y0: room['T'] = min(room['T'], y0 - (cy + cr) - rim)
            if cy >= y1: room['B'] = min(room['B'], (cy - cr) - y1 - rim)
    r = {k: min(R_WEB, round(v, 3)) for k, v in room.items()}
    from shapely.geometry import Polygon as _Poly, Point as _Pt
    for hx, hy, hd in holes:
        P = _Pt(hx, Y(hy)); need = hd / 2 + (RIM if hd <= PIN_HOLE_D + 1e-6 else M2_RIM)
        face = [k for k, c in (('L', hx < x0), ('R', hx > x1), ('T', hy < y0), ('B', hy > y1)) if c]
        while face and _Poly(grown_pts(it, {k: max(v, 0.0) for k, v in r.items()})).distance(P) < need - 1e-4:
            if all(r[k] <= 0 for k in face): break
            for k in face: r[k] = max(0.0, round(r[k] - 0.01, 3))
    r = {k: (0.0 if v < R_MIN else v) for k, v in r.items()}
    if free_x: r['L'] = r['R'] = 0.0
    if it['t'] == 'circ':
        m = min(r.values()); r = {k: m for k in r}
    return r

def low_pts(it, side=False):
    if not side: return C.outline_pts(it)
    return grown_pts(it, dict(L=0, R=0, T=0, B=0), side=True)

def inset_pts(it, d, side=False):
    if d <= 1e-4: return low_pts(it, side)
    if it['t'] == 'circ':
        rr = it['d'] / 2 - d
        return [(it['cx'] + rr * math.cos(2 * math.pi * k / 96), Y(it['cy']) + rr * math.sin(2 * math.pi * k / 96)) for k in range(96)]
    if side: return grown_pts(it, dict(L=0, R=0, T=-d, B=-d), side=True)
    return [(x, y) for x, y in C.outline_pts(it, -d)]

def grown_pts(it, r, n=10, side=False):
    if it['t'] == 'circ':
        rr = it['d'] / 2 + r['L']
        return [(it['cx'] + rr * math.cos(2 * math.pi * k / 96), Y(it['cy']) + rr * math.sin(2 * math.pi * k / 96)) for k in range(96)]
    x, y, w, h = it['x'] - r['L'], it['y'] - r['T'], it['w'] + r['L'] + r['R'], it['h'] + r['T'] + r['B']
    g = dict(TL=min(r['L'], r['T']), TR=min(r['R'], r['T']), BR=min(r['R'], r['B']), BL=min(r['L'], r['B']))
    big, small = (0.3, 0.3) if side else (3.0, 0.6)
    rad = dict(TL=min(big + g['TL'], w / 2, h / 2), TR=min(small + g['TR'], w / 2, h / 2), BR=min(big + g['BR'], w / 2, h / 2), BL=min(small + g['BL'], w / 2, h / 2))
    cs = [((x + rad['TL'], y + rad['TL']), rad['TL'], 180, 270), ((x + w - rad['TR'], y + rad['TR']), rad['TR'], 270, 360),
          ((x + w - rad['BR'], y + h - rad['BR']), rad['BR'], 0, 90), ((x + rad['BL'], y + h - rad['BL']), rad['BL'], 90, 180)]
    pts = []
    for (cx, cy), rc, a0, a1 in cs:
        for k in range(n + 1):
            a = math.radians(a0 + (a1 - a0) * k / n)
            pts.append((cx + rc * math.cos(a), Y(cy + rc * math.sin(a))))
    return pts

def legend8(it):
    return C.legend(it)

def key_solid8(it, z0):
    cx, cy = C.centre(it); w, h = C.size(it)
    H = KEY_TOP - z0 - CHAMF
    t = math.tan(math.radians(DRAFT)) * H
    sx, sy = (w - 2 * t) / w, (h - 2 * t) / h
    cs = [(w - 2 * t - 2 * CHAMF) / (w - 2 * t), (h - 2 * t - 2 * CHAMF) / (h - 2 * t)]
    p = poly([(x - cx, yy - cy) for x, yy in C.outline_pts(it)])
    body = (f'translate([{cx:.3f},{cy:.3f},{z0 - 0.01:.3f}]) union(){{ linear_extrude(height={H + 0.01:.3f},scale=[{sx:.4f},{sy:.4f}]) {p}'
            f' translate([0,0,{H + 0.01:.3f}]) linear_extrude(height={CHAMF:.3f},scale=[{cs[0]:.4f},{cs[1]:.4f}]) scale([{sx:.4f},{sy:.4f}]) {p} }}')
    if LEGEND == 'groove':
        return f'union(){{ {body} translate([0,0,{KEY_TOP - 0.01:.3f}]) linear_extrude(height={LEG + 0.01:.3f}) {{ {legend8(it)} }} }}'
    return f'difference(){{ {body} translate([0,0,{KEY_TOP - LEG:.3f}]) linear_extrude(height={LEG + 0.2:.3f}) {{ {legend8(it)} }} }}'

def collar(it, r, ZA, base, side=False):
    return (f'hull(){{ linear_extrude(height={ZA:.3f}) {poly(low_pts(it, side))} '
            f'translate([0,0,-0.01]) linear_extrude(height={base + 0.01:.3f}) {poly(grown_pts(it, r, side=side))} }}')

def tape_former(it):
    cx, cy = C.centre(it); w, h = C.size(it)
    if it['kind'] in ('out', 'power'):
        return f'translate([{cx:.3f},{cy:.3f}]) difference(){{ circle(d=14.8,$fn=96); circle(d=6.2,$fn=64); }}'
    if it['kind'] == 'num':
        return f'translate([{cx:.3f},{cy:.3f}]) difference(){{ circle(d=9.8,$fn=64); circle(d=6.2,$fn=64); }}'
    if it['kind'] == 'enter':
        return ' '.join(f'translate([{cx + s * dx:.3f},{cy:.3f}]) square([2.3,5.7],center=true);' for dx in (3.7, 11.2, 18.7) for s in (-1, 1))
    if h > w:
        return ' '.join(f'translate([{cx:.3f},{cy + s * 4.2:.3f}]) square([6.3,2.3],center=true);' for s in (-1, 1))
    return ' '.join(f'translate([{cx + s * 3.7:.3f},{cy:.3f}]) square([2.3,6.7],center=true);' for s in (-1, 1))

def led_points(it):
    cx, cy = C.centre(it)
    if it['kind'] == 'enter': return [(9.05, cy), (24.0, cy), (38.95, cy)]
    return [(cx, cy)]

def frustum(it, r, za, zf, side=False):
    return (f'hull(){{ linear_extrude(height={za:.3f}) {poly(low_pts(it, side))} '
            f'linear_extrude(height={zf:.3f}) {poly(grown_pts(it, r, side=side))} }}')

def mat_outline(m, r=2.0): return C.mat_outline(m, r)

def rect2(x, y, w, h, r=0.0):
    if r <= 0: return f'translate([{x:.3f},{Y(y + h):.3f}]) square([{w:.3f},{h:.3f}]);'
    return f'translate([{x + r:.3f},{Y(y + h) + r:.3f}]) offset(r={r}) square([{w - 2 * r:.3f},{h - 2 * r:.3f}]);'

class Mould:
    def __init__(self, name, items, ZA, th, webs, travels, outline2d, holes=(), enc=None, side=False, mat=None,
                 webs_per_key=None, extra_cav='', label_text=None):
        self.name, self.items, self.ZA, self.th, self.webs, self.travels = name, items, ZA, th, webs, travels
        self.base = q(ZA - RISE)
        self.outline2d, self.holes, self.enc, self.side, self.mat = outline2d, list(holes), enc, side, mat
        self.webs_per_key = webs_per_key
        self.extra_cav = extra_cav
        self.label_text = label_text or []
        self.R = {id(it): runs(it, items, mat, self.holes, enc, free_x=side) for it in items}
        x0, y0, x1, y1 = self.extent()
        self.bx0, self.by0 = x0 - WALL, Y(y1) - WALL
        self.bw, self.bh = (x1 - x0) + 2 * WALL, (y1 - y0) + 2 * WALL
        self.pins = [(self.bx0 + 4.5, self.by0 + 4.5), (self.bx0 + self.bw - 4.5, self.by0 + 4.5),
                     (self.bx0 + 4.5, self.by0 + self.bh - 4.5), (self.bx0 + self.bw - 4.5, self.by0 + self.bh - 4.5)]

    def extent(self):
        m = self.mat
        if self.side:
            f = SIDE_FRAME + SIDE_FRAME_CLR
            return (m['x'] - f, m['y'] - f, m['x'] + m['w'] + f, m['y'] + m['h'] + f)
        return (m['x'], m['y'], m['x'] + m['w'], m['y'] + m['h'])

    def excl(self):
        e = []
        for hx, hy, hd in self.holes:
            c = f'translate([{hx:.3f},{Y(hy):.3f}]) circle(d={hd},$fn=64);'
            m = self.mat
            if m:
                gaps = {'L': hx - hd / 2 - m['x'], 'R': m['x'] + m['w'] - hx - hd / 2, 'T': hy - hd / 2 - m['y'], 'B': m['y'] + m['h'] - hy - hd / 2}
                k = min(gaps, key=gaps.get)
                if gaps[k] < 1.0:
                    far = 6.0
                    tx = {'L': hx - far, 'R': hx + far}.get(k, hx); ty = {'T': hy - far, 'B': hy + far}.get(k, hy)
                    c = f'hull(){{ {c} translate([{tx:.3f},{Y(ty):.3f}]) circle(d={hd},$fn=64); }}'
            e.append(c)
        if self.enc: e.append(f'translate([{self.enc[0]:.3f},{Y(self.enc[1]):.3f}]) circle(r={C.ENC_R},$fn=96);')
        return ' '.join(e)

    def web_t(self, it, t):
        return self.webs_per_key[self.items.index(it)] if self.webs_per_key else t

    def cavity(self):
        base, ZA = self.base, self.ZA
        cuts = []
        if self.side:
            m = self.mat; f = SIDE_FRAME + SIDE_FRAME_CLR
            cuts.append(f'translate([0,0,-0.01]) linear_extrude(height={base + 0.01:.3f}) difference(){{ {rect2(m["x"] - f, m["y"] - f, m["w"] + 2 * f, m["h"] + 2 * f, 0.8)} {self.excl()} }}')
            gut = rect2(m["x"] - f, m["y"] - f, m["w"] + 2 * f, m["h"] + 2 * f, 0.8)
        else:
            cuts.append(f'translate([0,0,-0.01]) linear_extrude(height={base + 0.01:.3f}) difference(){{ {self.outline2d} {self.excl()} }}')
            gut = self.outline2d
        cuts.append(f'translate([0,0,-0.01]) linear_extrude(height=1.01) difference() {{ offset(r=3) {gut} offset(r=2) {gut} }}')
        for it in self.items:
            cuts.append(collar(it, self.R[id(it)], ZA, base, self.side))
            cuts.append(key_solid8(it, ZA))
        cuts.append(self.extra_cav)
        pins = ' '.join(f'translate([{x:.3f},{y:.3f},{-PIN_H:.3f}]) cylinder(d={PIN_D},h={PIN_H + 0.01:.3f},$fn=40);' for x, y in self.pins)
        return f'''// {self.name} CAVITY half (V8 bell web). Print with the z = 0 face UP (rotate 180 deg about X). Written by moulds.py
use <{C.FONT_FILE}>
$fn = 48;
union() {{
  difference() {{
    translate([{self.bx0:.3f},{self.by0:.3f},0]) cube([{self.bw:.3f},{self.bh:.3f},{CAV_TOP}]);
    {chr(10).join('    ' + c for c in cuts)}
  }}
  {pins}
}}
'''

    def lid_params(self, t, T, it=None):
        tt = self.web_t(it, t) if it is not None else t
        za = self.ZA - tv(tt, self.th)
        zf = za - RISE
        return za, zf

    def lid(self, t, T):
        parts, cuts = [], []
        for it in self.items:
            za, zf = self.lid_params(t, T, it)
            assert za >= T - 1e-6, (self.name, t, T, za)
            assert zf > 0.05, (self.name, t, zf)
            parts.append(frustum(it, self.R[id(it)], za, zf, self.side))
        if self.side:
            m = self.mat; f = SIDE_FRAME
            hx_cut = ("offset(delta=" + str(PED_CLR) + ") { " + self.excl() + " }") if self.holes else ''
            parts.append(f'linear_extrude(height={self.base:.3f}) difference(){{ {rect2(m["x"] - f, m["y"] - f, m["w"] + 2 * f, m["h"] + 2 * f, 0.5)} {rect2(m["x"], m["y"], m["w"], m["h"], 0)} {hx_cut} }}')
            clip = f'translate([0,0,-1]) linear_extrude(height=20) {rect2(m["x"] - f, m["y"] - f, m["w"] + 2 * f, m["h"] + 2 * f, 0.5)}'
        else:
            clip = f'translate([0,0,-1]) linear_extrude(height=20) difference(){{ offset(delta=-{PED_CLR}) {self.outline2d} {"offset(delta=" + str(PED_CLR) + ") { " + self.excl() + " }" if self.excl() else ""} }}'
        for it in self.items:
            za, zf = self.lid_params(t, T, it)
            ins = (za - T) * math.tan(math.radians(PLUNGER_DRAFT))
            lo = inset_pts(it, ins, self.side)
            cuts.append(f'hull(){{ translate([0,0,{T:.3f}]) linear_extrude(height=0.001) {poly(lo)} translate([0,0,{za:.3f}]) linear_extrude(height=1.0) {poly(low_pts(it, self.side))} }}')
        formers = ' '.join(tape_former(it) for it in self.items)
        vents = [p for it in self.items for p in led_points(it)]
        lid_vents = self.lid_vents(t, T)
        return f'''// {self.name} LID (V8 bell web): travel {T:.2f} mm, web {t:.2f} mm. Print flat, pedestals UP. Written by moulds.py
$fn = 48;
difference() {{
  union() {{
    translate([{self.bx0:.3f},{self.by0:.3f},{-LID_T}]) cube([{self.bw:.3f},{self.bh:.3f},{LID_T}]);
    difference() {{
      intersection() {{ union() {{ {' '.join(parts)} }} {clip} }}
      {' '.join(cuts)}
    }}
    // copper-tape recess formers (one layer) on the socket floors
    {self.former_solids(T, formers)}
  }}
  {' '.join(f'translate([{x:.3f},{y:.3f},{-LID_T - 1}]) cylinder(d={PIN_HOLE},h={LID_T + 2},$fn=40);' for x, y in self.pins)}
  // vents: one at each LED (socket = inverted cup), plus overflow / crossing vents
  {' '.join(f'translate([{x:.3f},{y:.3f},{-LID_T - 1}]) cylinder(d={SOCKET_VENT},h={LID_T + 4},$fn=24);' for x, y in vents)}
  {' '.join(f'translate([{x:.3f},{y:.3f},{-LID_T - 1}]) cylinder(d={d},h={LID_T + 4},$fn=32);' for x, y, d in lid_vents)}
}}
'''

    def former_solids(self, T, formers):
        return f'translate([0,0,{T - 0.01:.3f}]) linear_extrude(height={TAPE_D + 0.01:.3f}) union() {{ {formers} }}'

    def lid_vents(self, t, T):
        import shapely.geometry as G
        plinths = G.MultiPolygon([G.Polygon(grown_pts(it, self.R[id(it)], side=self.side)) for it in self.items]).buffer(0)
        out = []
        if self.side:
            m = self.mat; cx = m['x'] + m['w'] / 2
            k0 = min(it['y'] for it in self.items); k1 = max(it['y'] + it['h'] for it in self.items)
            for yy in ((m['y'] + k0 - R_WEB) / 2, (m['y'] + m['h'] + k1 + R_WEB) / 2):
                out.append((round(cx, 3), round(Y(yy), 3), 1.5))
            return out
        nums = [it for it in self.items if it['t'] == 'key']
        cands = set()
        for a in nums:
            for b in nums:
                gx = (a['x'] + a['w'] + b['x']) / 2; gy = (a['y'] + a['h'] + b['y']) / 2
                if 1.9 < b['x'] - (a['x'] + a['w']) < 3.6 and 1.9 < b['y'] - (a['y'] + a['h']) < 3.6:
                    cands.add((round(gx, 2), round(gy, 2)))
        for gx, gy in sorted(cands):
            p = G.Point(gx, Y(gy))
            if not plinths.contains(p) and plinths.distance(p) >= 0.6 + 0.25: out.append((gx, Y(gy), 1.2))
        mat = G.Polygon([(self.mat['x'] + 2.5, Y(self.mat['y'] + 2.5)), (self.mat['x'] + self.mat['w'] - 2.5, Y(self.mat['y'] + 2.5)),
                         (self.mat['x'] + self.mat['w'] - 2.5, Y(self.mat['y'] + self.mat['h'] - 2.5)), (self.mat['x'] + 2.5, Y(self.mat['y'] + self.mat['h'] - 2.5))])
        bad = plinths.buffer(1.5 + 1.25)
        for hx, hy, hd in self.holes: bad = bad.union(G.Point(hx, Y(hy)).buffer(max(4, hd / 2 + 2.5)))
        if self.enc: bad = bad.union(G.Point(self.enc[0], Y(self.enc[1])).buffer(C.ENC_R + 2.5))
        ok = mat.difference(bad)
        pts = []
        if not ok.is_empty:
            yy = self.mat['y'] + 3
            while yy < self.mat['y'] + self.mat['h']:
                xx = self.mat['x'] + 3
                while xx < self.mat['x'] + self.mat['w']:
                    if ok.contains(G.Point(xx, Y(yy))) and all(math.hypot(xx - a, Y(yy) - b) > 9 for a, b in pts): pts.append((xx, Y(yy)))
                    xx += 1.0
                yy += 1.0
            if len(pts) > 10:
                pick = [pts[0]]
                while len(pick) < 10:
                    pick.append(max(pts, key=lambda q_: min(math.hypot(q_[0] - a, q_[1] - b) for a, b in pick)))
                pts = pick
        out += [(round(x, 3), round(y, 3), 2.5) for x, y in pts]
        return out

    def mat_scad(self, cav_stl, lid_stl):
        if self.side:
            m = self.mat; reg = rect2(m['x'], m['y'], m['w'], m['h'], 0)
        else:
            reg = self.outline2d
        return f'''// cast silicone mat ({self.name}), reference only: region minus cavity minus lid
difference() {{
  linear_extrude(height={KEY_TOP + LEG + 0.3:.3f}) {reg}
  import("{cav_stl}");
  import("{lid_stl}");
}}
'''

def in_box(x, y, m, grow=0.0):
    return m['x'] - grow <= x <= m['x'] + m['w'] + grow and m['y'] - grow <= y <= m['y'] + m['h'] + grow

def main_mould():
    holes = [(x, y, PIN_HOLE_D) for x, y in C.MAT_HOLES] + [(x, y, d + M2_CLR) for x, y, d in M2_BOSSES if in_box(x, y, MAT8)]
    return Mould('V8-MAIN', MAIN, ZA_MAIN, TH_MAIN, MAIN_WEBS, TRAVELS, mat_outline(MAT8), holes=holes, enc=ENC, mat=MAT8)

def side_mould():
    holes = [(x, y, d + M2_CLR) for x, y, d in M2_BOSSES if in_box(x, y, SIDE_COL, 4.0)]
    return Mould('V8-SIDE', SIDE, ZA_SIDE, TH_SIDE, SIDE_WEBS, TRAVELS, None, holes=holes, side=True, mat=SIDE_COL)

TEST_KEYS = []
def test_mould():
    global TEST_KEYS
    labs = ['8', '5', 'DEL']
    x0, y0 = 10.0, 10.0
    TEST_KEYS = [dict(t='key', x=x0 + k * (14 + 2.5), y=y0, w=14, h=12, lab=labs[k], kind='num') for k in range(3)]
    mat = dict(x=x0 - 4.0, y=y0 - 4.0, w=3 * 14 + 2 * 2.5 + 8.0, h=12 + 8.0 + 4.0)
    lab = ' '.join(f'translate([{it["x"] + 7:.3f},{Y(it["y"] + 12 + 3.6):.3f},{q(ZA_TEST - RISE) - 0.01:.3f}]) linear_extrude(height={LEG + 0.01:.3f}) '
                   f'offset(r=0.06) text("{w * 100:.0f}",size=3.5,font="{C.FONT}",halign="center",valign="center");' for it, w in zip(TEST_KEYS, TEST_WEBS))
    return Mould('V8-TEST3', TEST_KEYS, ZA_TEST, TH_MAIN, TEST_WEBS, TEST_TRAVELS, mat_outline(mat, 1.5), mat=mat,
                 webs_per_key=list(TEST_WEBS), extra_cav=lab)

def lid_name(M, t, T):
    if M.webs_per_key: return f'{M.name}-LID-travel{T:.2f}-webs{"-".join(f"{w:.2f}" for w in M.webs_per_key)}'
    return f'{M.name}-LID-travel{T:.2f}-web{t:.2f}'

def variants(M):
    if M.webs_per_key: return [(None, T) for T in M.travels]
    return [(t, T) for T in M.travels for t in M.webs]

def write_all():
    os.makedirs(STL_DIR, exist_ok=True); os.makedirs(SCAD_DIR, exist_ok=True)
    jobs = []
    for M in (main_mould(), side_mould(), test_mould()):
        pc = os.path.join(SCAD_DIR, f'{M.name}-CAVITY.scad'); open(pc, 'w', encoding='utf-8').write(M.cavity()); jobs.append(pc)
        for t, T in variants(M):
            tt = t if t is not None else M.webs[0]
            pl = os.path.join(SCAD_DIR, lid_name(M, t, T) + '.scad'); open(pl, 'w', encoding='utf-8').write(M.lid(tt, T)); jobs.append(pl)
    return jobs

def run_stl(paths, parallel=6):
    procs, done = [], []
    pending = list(paths)
    while pending or procs:
        while pending and len(procs) < parallel:
            f = pending.pop(0); stl = os.path.join(STL_DIR, os.path.basename(f)[:-5] + '.stl')
            procs.append((f, stl, subprocess.Popen([OPENSCAD] + FAST + ['--export-format=binstl', '-o', stl, f], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)))
        f, stl, p = procs.pop(0)
        o, _ = p.communicate(timeout=900)
        done.append((os.path.basename(stl), p.returncode, (o.decode(errors='ignore').strip().splitlines() or [''])[-1]))
    return done

def describe():
    out = {}
    for M in (main_mould(), side_mould(), test_mould()):
        ks = []
        for it in M.items:
            r = M.R[id(it)]
            ks.append(dict(lab=it.get('lab') or it['kind'], kind=it['kind'], centre=[round(v, 3) for v in (C.centre(it)[0], -C.centre(it)[1])],
                           size=list(C.size(it)), runs=r,
                           angles={k: (round(math.degrees(math.atan(RISE / v)), 1) if v > 0 else None) for k, v in r.items()}))
        var = []
        for t, T in variants(M):
            for i, it in enumerate(M.items if M.webs_per_key else M.items[:1]):
                tt = M.web_t(it, t) if M.webs_per_key else t
                za = M.ZA - tv(tt, M.th)
                var.append(dict(lid=lid_name(M, t, T), travel=T, web=tt, web_vertical=round(tv(tt, M.th), 3),
                                web_layers=round(tv(tt, M.th) / LAYER, 2), socket_rim=round(za, 3), plunger=round(za - T, 3),
                                foot=round(za - RISE, 3), key=(it.get('lab') if M.webs_per_key else None)))
        out[M.name] = dict(ZA=M.ZA, base=M.base, theta_nominal=round(math.degrees(M.th), 2), keys=ks, variants=var,
                           block=[round(M.bw, 3), round(M.bh, 3)], pins=M.pins, holes=M.holes, enc=M.enc, mat=M.mat,
                           vents={lid_name(M, t, T): M.lid_vents(t if t is not None else M.webs[0], T) for t, T in variants(M)[:1]})
    open(os.path.join(OUT, 'geometry.json'), 'w', encoding='utf-8').write(json.dumps(out, indent=1))
    return out

if __name__ == '__main__':
    jobs = write_all()
    d = describe()
    for k, v in d.items():
        print(k, 'ZA', v['ZA'], 'base', v['base'], 'theta', v['theta_nominal'], 'block', v['block'])
        for kk in v['keys']: print('   ', kk['lab'], kk['runs'], kk['angles'])
    if '--stl' in sys.argv:
        for r in run_stl(jobs): print(*r)
