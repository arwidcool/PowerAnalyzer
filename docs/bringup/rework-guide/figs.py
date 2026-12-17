"""All figures of the guide. Coordinates are board mil (EasyEDA PCB, y negative downward).
Pad positions come from the live board (data/parts.json) through gfig.pad().
Yellow letters = solder points, pink = new part, pink line = new wire."""
from gfig import *

def P_(d, n):
    p = pad(d, n)
    return (p['x'], p['y'])

KAP = '#FF8A2A'
def wire(f, pts, sw=4.5):
    f.line(pts, '#0D0D0D', sw=sw + 2.5); f.line(pts, NEW, sw=sw)

# ---- noise parts, each drawn the same way in its own job and in the "all fitted" picture
def put1(f):
    a, b = P_('R58', 2), P_('R58', 1)
    f.part(a, (3100, -1806), '100 R', w=15); f.part((3102, -1795), (3143, -1781), '100 R', w=15); f.part((3152, -1784), b, '470 nF', w=15)
    f.dot(3100, -1800, '#E8E8E8', r=6); f.dot(3148, -1782, '#E8E8E8', r=6)
def put2(f):
    x, y = 2870, -2132.5
    f.part((x - 26, y), (x + 26, y), '', w=23)
    f.part(P_('C39', 2), P_('R55', 2), '47 pF')
def put3(f):
    f.part(P_('R55', 2), (2907, -2168), '3 k'); f.part((2907, -2168), P_('U15', 4), '47 nF')
def put4(f):
    l = f.sot23(3045, -1878, 'BAT54', NEW, rot=180, tag='BAT54')
    wire(f, [(l[1][0], l[1][1] - 13), (3066, -1960), P_('D12', 1)])
    wire(f, [(l[3][0], l[3][1] + 13), (3056, -1826), (3066, -1832)]); f.part((3064, -1832), (3104, -1846), '100 R'); wire(f, [(3104, -1846), P_('R59', 1)])
    return l
def put5(f):
    l = f.sot23(2905, -1880, 'BAV99', NEW, tag='BAV99')
    wire(f, [(l[1][0], l[1][1] + 13), (l[2][0], l[2][1] + 13)])
    wire(f, [(l[2][0], l[2][1] + 13), (2955, -1822)]); f.part((2952, -1822), (2990, -1806), '100 R')
    wire(f, [(2988, -1806), (3040, -1782), (3105, -1776), (3196, -1778), (3200, -1812), P_('R58', 1)])
    f.part((2905, -1924), (2905, -1964), '18 nF')
    wire(f, [(2905, -1964), (2930, -2012), (3060, -2036), (3165, -2034), P_('D12', 2)])
    return l

def fig1():
    f = Fig('N1', 'Job 1', view=(2985, 3225, -1771, -1905)); put1(f)
    f.mark(*P_('R58', 2), 'A', 8); f.mark(*P_('R58', 1), 'B', 8)
    return f
def fig2():
    f = Fig('N1', 'Job 2', view=(2805, 3015, -2012, -2215)); put2(f)
    f.mark(*P_('C39', 2), 'A', 8); f.mark(*P_('R55', 2), 'B', 8)
    f.label(2955, -2035, ['C39'], '#E8E8E8', anchor=(2872, -2085), size=1.2)
    f.label(2855, -2195, ['R55, now 100 k'], NEW, anchor=(2858, -2142), size=1.2)
    return f
def fig3():
    f = Fig('N1', 'Job 3', view=(2805, 3015, -2012, -2215)); put3(f)
    f.mark(*P_('R55', 2), 'A', 8); f.mark(2950, -2184, 'B', 8)
    f.label(2840, -2060, ['R55'], '#E8E8E8', anchor=(2866, -2130), size=1.2)
    f.label(2960, -2060, ['U15, bottom left leg'], '#E8E8E8', anchor=(2962, -2180), size=1.1)
    return f
V45 = (2815, 3225, -1771, -2065)
def fig4():
    f = Fig('N1', 'Job 4', view=V45); l = put4(f)
    f.mark(*P_('D12', 1), 'A', 10); f.mark(*P_('R59', 1), 'B', 10)
    f.label(2915, -1945, ['leg 2 stays free'], '#E8E8E8', anchor=(l[2][0] - 4, l[2][1] - 8), size=1.1)
    return f
def fig5():
    f = Fig('N1', 'Job 5', view=V45); put5(f)
    f.mark(*P_('D12', 2), 'A', 10); f.mark(*P_('R58', 1), 'B', 10)
    return f
def figall():
    f = Fig('N1', 'All noise parts fitted')
    put1(f); put2(f); put3(f); put4(f); put5(f)
    f.label(2845, -2205, ['R55: 100 k'], NEW, anchor=(2860, -2142), size=.8)
    return f
def fig6():
    f = Fig('N2', 'Job 6')
    f.part((3202, -1065), (3258, -1065), '47 pF', w=25)
    f.mark(3206, -1065, 'A', 7); f.mark(3254, -1065, 'B', 7)
    return f

# ---- range trip
# ---- optional
V7 = (3601, 3930, -2185, -2368)
def fig7a():
    f = Fig('C1', 'Job 7, the leg to lift', view=V7); x3, y3 = P_('Q13', 3)
    f.rect(x3, y3 + 2, 30, 44, '#FFD54F', sw=3)
    f.label(3850, -2330, ['Lift this leg', 'the one on its own'], '#FFD54F', anchor=(x3 + 15, y3), size=1)
    for n in (1, 2): x, y = P_('Q13', n); f.rect(x, y, 30, 44, '#E8E8E8', sw=2)
    f.label(3850, -2205, ['These two stay'], '#E8E8E8', anchor=(P_('Q13', 2)[0] + 15, P_('Q13', 2)[1]), size=1)
    f.label(3710, -2268, ['Q13'], '#E8E8E8', size=1.2)
    return f
def fig7():
    f = Fig('C1', 'Job 7, the wires', view=V7); x3, y3 = P_('Q13', 3)
    f.rect(x3, y3 + 8, 34, 22, KAP, fill=KAP, op=.75)
    l = f.sot23(3710, -2262, 'BAV99', NEW, tag='BAV99')
    wire(f, [(l[1][0] - 8, l[1][1] + 6), (3640, -2240), (3640, -2350), (x3, y3 - 12)])
    wire(f, [(l[3][0], l[3][1] - 10), (x3, y3 + 12)])
    f.mark(x3, y3 - 14, 'A', 8); f.mark(x3, y3 + 10, 'B', 8)
    f.label(3850, -2335, ['A: bare pad', 'B: lifted leg'], '#FFD54F', size=1)
    f.label(3850, -2270, ['wire 1: leg 3 to B'], NEW, anchor=(l[3][0] + 2, l[3][1] - 14), size=1)
    f.label(3850, -2300, ['wire 2: leg 1 to A'], NEW, size=1)
    f.label(3850, -2205, ['leg 2 stays free'], '#E8E8E8', anchor=l[2], size=1)
    return f
def side7():
    """Side view: what lies on what"""
    T = lambda x, y, t, c='#E8E8E8', a='start': f'<text x="{x}" y="{y}" font-size="17" text-anchor="{a}" fill="{c}">{t}</text>'
    L = lambda p, c='#E8E8E8', w=1.2: f'<polyline points="{p}" fill="none" stroke="{c}" stroke-width="{w}" stroke-linecap="round" stroke-linejoin="round"/>'
    M = lambda x, y, t: f'<circle cx="{x}" cy="{y}" r="13" fill="#FFD54F" stroke="#0D0D0D" stroke-width="2"/><text x="{x}" y="{y+6}" font-size="17" font-weight="700" text-anchor="middle" fill="#0D0D0D">{t}</text>'
    o = ['<rect x="40" y="250" width="600" height="26" fill="#2F7D55"/>', T(52, 269, 'board'),
         '<rect x="178" y="243" width="56" height="7" fill="#C9CDD2"/><rect x="420" y="243" width="72" height="7" fill="#C9CDD2"/>',
         '<rect x="250" y="160" width="140" height="76" fill="#6E6E6E"/>', T(320, 205, 'Q13', '#FFFFFF', 'middle'),
         L('250,205 226,205 214,239 184,239', '#E8E8E8', 8), L('390,198 418,198 434,214 466,214', '#E8E8E8', 8),
         f'<rect x="408" y="226" width="60" height="8" fill="{KAP}"/>',
         f'<rect x="250" y="84" width="140" height="70" fill="{NEW}"/>', T(320, 126, 'BAV99', '#0D0D0D', 'middle'),
         L('250,112 226,112 214,76 186,76', '#E8E8E8', 8), L('390,112 414,112 426,76 454,76', '#E8E8E8', 8),
         L('452,76 474,110 468,204', '#0D0D0D', 8), L('452,76 474,110 468,204', NEW, 5),
         L('188,76 150,60 320,30 560,44 560,226 486,242', '#0D0D0D', 8), L('188,76 150,60 320,30 560,44 560,226 486,242', NEW, 5),
         M(456, 206, 'B'), M(492, 240, 'A'), T(180, 102, 'leg 1', '#FFD54F', 'end'), T(436, 66, 'leg 3', '#FFD54F'),
         T(484, 150, 'wire 1', NEW), T(572, 150, 'wire 2', NEW), T(402, 296, 'kapton under the lifted leg', KAP, 'middle'), L('436,281 436,236', KAP, 1.5)]
    return f'<svg class="strip" viewBox="0 10 680 296" style="max-width:680px;width:100%" xmlns="http://www.w3.org/2000/svg" role="img" aria-label="Job 7 from the side" font-family="Barlow, sans-serif">{"".join(o)}</svg>'
def fig8():
    f = Fig('C1', 'Job 8')
    f.part((3757, -2138), (3811, -2138), '470 k', w=23); f.part((3756, -2184), (3809, -2184), '100 nF', w=23)
    return f
def all_figs():
    return {'1': fig1(), '2': fig2(), '3': fig3(), '4': fig4(), '5': fig5(), 'all': figall(), '6': fig6(), '7a': fig7a(), '7': fig7(), '8': fig8()}

# ---- wiring sketch: what is joined to what, in order
def strip(items):
    """items: 'A'/'B'.. points, ('r',v) resistor, ('c',v) capacitor, ('d',name,left leg,right leg) diode, ('p',name,l,r) pair"""
    x, o, Y = 30, [], 46
    W = {'r': 96, 'c': 84, 'd': 150, 'p': 170, 'w': 110}
    tx = lambda x, y, t, c='#E8E8E8', s=16: o.append(f'<text x="{x}" y="{y}" font-size="{s}" text-anchor="middle" fill="{c}">{html.escape(t)}</text>')
    ln = lambda x0, x1, y0=Y, y1=Y: o.append(f'<line x1="{x0}" y1="{y0}" x2="{x1}" y2="{y1}" stroke="#E8E8E8" stroke-width="2.5"/>')
    tri = lambda x, y, d=1: o.append(f'<path d="M{x-11*d},{y-11} L{x-11*d},{y+11} L{x+9*d},{y} z" fill="{NEW}"/><line x1="{x+10*d}" y1="{y-11}" x2="{x+10*d}" y2="{y+11}" stroke="{NEW}" stroke-width="3.5"/>')
    for i, it in enumerate(items):
        if isinstance(it, str):
            if i: ln(x - 14, x + 12); x += 26
            o.append(f'<circle cx="{x}" cy="{Y}" r="15" fill="#FFD54F"/><text x="{x}" y="{Y+6}" font-size="18" font-weight="700" text-anchor="middle" fill="#0D0D0D">{it}</text>'); x += 15
            continue
        k, w = it[0], W[it[0]]; c = x + w / 2
        if k == 'r': ln(x, c - 26); o.append(f'<rect x="{c-26}" y="{Y-11}" width="52" height="22" fill="{NEW}"/>'); ln(c + 26, x + w); tx(c, Y + 36, it[1])
        if k == 'c':
            ln(x, c - 6); ln(c + 6, x + w)
            for d in (-6, 6): o.append(f'<line x1="{c+d}" y1="{Y-16}" x2="{c+d}" y2="{Y+16}" stroke="{NEW}" stroke-width="4.5"/>')
            tx(c, Y + 36, it[1])
        if k == 'w': ln(x, x + w); tx(c, Y + 24, it[1])
        if k == 'd': ln(x, x + w); tri(c, Y); tx(c, Y + 36, it[1]); tx(x + 30, Y - 12, it[2], '#FFD54F', 14); tx(x + w - 30, Y - 12, it[3], '#FFD54F', 14)
        if k == 'p':
            ln(x, c - 34); ln(c + 34, x + w)
            for dy in (-15, 15): ln(c - 34, c + 34, Y + dy, Y + dy)
            for dx in (-34, 34): ln(c + dx, c + dx, Y - 15, Y + 15)
            tri(c, Y - 15, 1); tri(c, Y + 15, -1); tx(c, Y + 44, it[1]); tx(x + 22, Y - 12, it[2], '#FFD54F', 14); tx(x + w - 24, Y - 12, it[3], '#FFD54F', 14)
        x += w
    return f'<svg class="strip" viewBox="0 0 {x+16} 98" style="max-width:{x+16}px" xmlns="http://www.w3.org/2000/svg" role="img" aria-label="Wiring order" font-family="Barlow, sans-serif">{"".join(o)}</svg>'
