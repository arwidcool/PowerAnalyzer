# Key layout, legends and tool settings for moulds.py. Positions in mm, y down from the top edge of the panel.
# Legends use the Barlow Bold font. Put Barlow-Bold.ttf beside the written .scad files or install it.
import math, shutil

OPENSCAD = shutil.which('openscad') or 'openscad'
FAST = []
FONT_FILE = 'Barlow-Bold.ttf'

ITEMS = [{'t': 'key', 'x': 5.749999999999999, 'y': 60.5, 'w': 12.180000000000001, 'h': 8.0, 'lab': '', 'kind': 'soft'},
 {'t': 'key', 'x': 20.430000000000003, 'y': 60.5, 'w': 12.180000000000001, 'h': 8.0, 'lab': '', 'kind': 'soft'},
 {'t': 'key', 'x': 35.11, 'y': 60.5, 'w': 12.180000000000001, 'h': 8.0, 'lab': '', 'kind': 'soft'},
 {'t': 'key', 'x': 49.79, 'y': 60.5, 'w': 12.180000000000001, 'h': 8.0, 'lab': '', 'kind': 'soft'},
 {'t': 'key', 'x': 64.47, 'y': 60.5, 'w': 12.180000000000001, 'h': 8.0, 'lab': '', 'kind': 'soft'},
 {'t': 'key', 'x': 91.8, 'y': 7.0444900000000015, 'w': 7.6, 'h': 12.7, 'lab': '', 'kind': 'soft'},
 {'t': 'key', 'x': 91.8, 'y': 21.835, 'w': 7.6, 'h': 12.7, 'lab': '', 'kind': 'soft'},
 {'t': 'key', 'x': 91.8, 'y': 36.62551, 'w': 7.6, 'h': 12.7, 'lab': '', 'kind': 'soft'},
 {'t': 'key', 'x': 2, 'y': 74.0, 'w': 14, 'h': 12, 'lab': '7', 'kind': 'num'},
 {'t': 'key', 'x': 19, 'y': 74.0, 'w': 14, 'h': 12, 'lab': '8', 'kind': 'num'},
 {'t': 'key', 'x': 36, 'y': 74.0, 'w': 14, 'h': 12, 'lab': '9', 'kind': 'num'},
 {'t': 'key', 'x': 2, 'y': 88.5, 'w': 14, 'h': 12, 'lab': '4', 'kind': 'num'},
 {'t': 'key', 'x': 19, 'y': 88.5, 'w': 14, 'h': 12, 'lab': '5', 'kind': 'num'},
 {'t': 'key', 'x': 36, 'y': 88.5, 'w': 14, 'h': 12, 'lab': '6', 'kind': 'num'},
 {'t': 'key', 'x': 2, 'y': 103.0, 'w': 14, 'h': 12, 'lab': '1', 'kind': 'num'},
 {'t': 'key', 'x': 19, 'y': 103.0, 'w': 14, 'h': 12, 'lab': '2', 'kind': 'num'},
 {'t': 'key', 'x': 36, 'y': 103.0, 'w': 14, 'h': 12, 'lab': '3', 'kind': 'num'},
 {'t': 'key', 'x': 2, 'y': 117.5, 'w': 14, 'h': 12, 'lab': '.', 'kind': 'num'},
 {'t': 'key', 'x': 19, 'y': 117.5, 'w': 14, 'h': 12, 'lab': '0', 'kind': 'num'},
 {'t': 'key', 'x': 36, 'y': 117.5, 'w': 14, 'h': 12, 'lab': 'DEL', 'kind': 'num'},
 {'t': 'key', 'x': 2, 'y': 132.0, 'w': 44, 'h': 7.0, 'lab': 'ENTER', 'kind': 'enter'},
 {'t': 'key', 'x': 52.5, 'y': 121, 'w': 21.5, 'h': 18, 'lab': 'OUTPUT', 'kind': 'out', 'style': 'output'},
 {'t': 'circ', 'cx': 77, 'cy': 96, 'd': 36, 'lab': 'KNOB', 'kind': 'knob', 'style': 'soft'},
 {'t': 'circ', 'cx': 89, 'cy': 129.5, 'd': 18, 'lab': 'POWER', 'kind': 'power'}]

FONT = 'Barlow:style=Bold'
FDM = dict(nozzle=0.4, min_wall=1.2, min_gap=2.0, cap_char=4.5, cap_word=3.5)
WORD = dict(size=3.9, spacing=1.22, grow=0.09)
OUTW = dict(size=3.5, spacing=1.11, grow=0.04, dx=0.113)
PWR_APEX = 0.4
CLOSE_R = 0.32
DIGIT_SIZE = 4.64
KNOB = [it for it in ITEMS if it['kind'] == 'knob'][0]
MAIN = [it for it in ITEMS if it['kind'] != 'knob' and not (it['kind'] == 'soft' and it.get('x', 0) > 86)]
SIDE = [it for it in ITEMS if it['kind'] == 'soft' and it.get('x', 0) > 86]
ENC_R = 10.0
MAT_HOLES = [(3.5, 70.7), (96.5, 61.3), (49.25, 136.5), (77.0, 137.0)]
SIDE_END = 3.9
def Y(y): return -y
def outline_pts(it, grow=0.0, n=8):
    if it['t'] == 'circ':
        r = it['d'] / 2 + grow
        return [(it['cx'] + r * math.cos(2 * math.pi * k / 64), Y(it['cy']) + r * math.sin(2 * math.pi * k / 64)) for k in range(64)]
    x, y, w, h = it['x'] - grow, it['y'] - grow, it['w'] + 2 * grow, it['h'] + 2 * grow
    r1 = min(3.0 + grow, w / 2, h / 2); r2 = min(0.6 + grow, w / 2, h / 2)
    corners = [((x + r1, y + r1), r1, 180, 270), ((x + w - r2, y + r2), r2, 270, 360),
               ((x + w - r1, y + h - r1), r1, 0, 90), ((x + r2, y + h - r2), r2, 90, 180)]
    pts = []
    for (cx, cy), r, a0, a1 in corners:
        for k in range(n + 1):
            a = math.radians(a0 + (a1 - a0) * k / n)
            pts.append((cx + r * math.cos(a), Y(cy + r * math.sin(a))))
    return pts
def poly(pts):
    return 'polygon([' + ','.join(f'[{x:.3f},{y:.3f}]' for x, y in pts) + ']);'
def centre(it):
    return (it['cx'], Y(it['cy'])) if it['t'] == 'circ' else (it['x'] + it['w'] / 2, Y(it['y'] + it['h'] / 2))
def size(it):
    return (it['d'], it['d']) if it['t'] == 'circ' else (it['w'], it['h'])
def legend(it):
    cx, cy = centre(it); w, h = size(it)
    lab = it.get('lab', '')
    if it['kind'] == 'soft':
        L = 0.42 * max(w, h)
        return (f'translate([{cx:.3f},{cy:.3f}]) square([{L:.3f},0.8],center=true);' if w >= h else
                f'translate([{cx:.3f},{cy:.3f}]) square([0.8,{L:.3f}],center=true);')
    if it['kind'] == 'power':
        r = it['d'] * 0.2
        return (f'translate([{cx:.3f},{cy:.3f}]) union(){{ difference(){{ circle(r={r + 0.55:.3f},$fn=64); circle(r={r - 0.55:.3f},$fn=64);'
                f' translate([0,{r * PWR_APEX:.3f}]) rotate(45) square([{r * 1.6:.3f},{r * 1.6:.3f}],center=false); }}'
                f' translate([0,{r * 0.55:.3f}]) square([1.1,{r * 1.1:.3f}],center=true); }}')
    if it.get('style') == 'output':
        bar = f'translate([{cx:.3f},{cy + h / 2 - 2.6:.3f}]) square([{w * 0.6:.3f},0.9],center=true);'
        txt = f'translate([{cx + OUTW.get("dx", 0):.3f},{cy - h * 0.1:.3f}]) offset(r={OUTW["grow"]}) text("OUTPUT",size={OUTW["size"]},spacing={OUTW["spacing"]},font="{FONT}",halign="center",valign="center");'
        return bar + txt
    cap = FDM['cap_char'] if len(lab) <= 2 else FDM['cap_word']
    if lab == '.':
        return f'translate([{cx:.3f},{cy - 1.4:.3f}]) circle(d=1.4,$fn=24);'
    if len(lab) > 2:
        return f'translate([{cx:.3f},{cy:.3f}]) offset(r={WORD["grow"]}) text("{lab}",size={WORD["size"]},spacing={WORD["spacing"]},font="{FONT}",halign="center",valign="center");'
    return (f'translate([{cx:.3f},{cy:.3f}]) offset(r=-{CLOSE_R}) offset(r={CLOSE_R}) '
            f'text("{lab}",size={DIGIT_SIZE},font="{FONT}",halign="center",valign="center");')
def mat_outline(m, r=2.0):
    x, y, w, h = m['x'], m['y'], m['w'], m['h']
    return (f'translate([{x + r:.3f},{Y(y + h) + r:.3f}]) offset(r={r}) square([{w - 2 * r:.3f},{h - 2 * r:.3f}]);')
