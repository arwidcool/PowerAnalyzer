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
    f.part((2905, -1924), (2905, -1964), '100 nF')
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
def fig7():
    f = Fig('A', 'Job 7', view=(1990, 2260, -2800, -2990))
    f.part((2120, -2906), (2120, -2961), '5.1 k', w=23)
    f.mark(2101, -2911, 'A', 8); f.mark(2101, -2956, 'B', 8)
    f.label(2040, -2850, ['R127: leave it'], '#E8E8E8', anchor=(2112, -2850), size=1.0)
    f.label(2215, -2960, ['on top of R128'], NEW, anchor=(2132, -2935), size=1.0)
    return f
def fig8a():
    f = Fig('B1', 'Job 8, lifted leg'); p = pad('U30', 1)
    f.rect(p['x'], p['y'], 40, 70, KAP, fill=KAP, op=.75)
    f.mark(p['x'], p['y'] + 6, 'A', 12)
    wire(f, [(p['x'] - 8, p['y'] + 12), (3410, -3080), (3385, -2990), (3350, -2890)])
    f.label(3565, -3205, ['kapton under the lifted leg'], KAP, anchor=(p['x'] + 8, p['y'] - 28), size=1.1)
    f.label(3430, -2905, ['wire to B'], NEW, anchor=(3362, -2920), size=1.1)
    return f
def fig8b():
    f = Fig('R42', 'Job 8, R42 end'); p = pad('R42', 1)
    wire(f, [(p['x'] + 3, p['y']), (3045, -2300), (3065, -2358)], 3)
    f.mark(p['x'] + 3, p['y'], 'B', 7)
    f.label(2950, -2325, ['R42'], '#E8E8E8', anchor=(2994, -2276), size=1.3)
    f.label(3065, -2235, ['wire from A'], NEW, anchor=(3045, -2298), size=1.3)
    return f
def fig8w():
    f = Fig('Bw', 'Job 8, wire route'); p1, p2 = P_('U30', 1), P_('R42', 1)
    wire(f, [p1, p2], 7); f.mark(*p1, 'A', 20); f.mark(*p2, 'B', 20)
    return f
def fig9():
    f = Fig('B2', 'Job 9'); p = pad('U29', 8); x = p['x']
    f.rect(x, p['y'] - 16, 34, 40, KAP, fill=KAP, op=.75)
    f.part((x, p['y'] - 18), (x, p['y'] + 42), '3.9 R', w=32)
    f.mark(x - 25, p['y'] + 32, 'A', 11); f.mark(x - 25, p['y'] - 12, 'B', 11)
    f.label(3560, -2462, ['A: bare pad, B: lifted leg'], '#FFD54F', size=1.1)
    f.label(3590, -2555, ['kapton under the leg'], KAP, anchor=(x + 15, p['y'] - 30), size=1.1)
    return f

# ---- optional
def fig10():
    f = Fig('C1', 'Job 10'); x3, y3 = P_('Q13', 3)
    f.rect(x3, y3 + 8, 34, 22, KAP, fill=KAP, op=.75)
    l = f.sot23(3710, -2270, 'BAV99', NEW, tag='BAV99')
    wire(f, [(l[1][0] - 8, l[1][1] + 6), (3640, -2240), (3640, -2350), (x3, y3 - 12)])
    f.mark(x3, y3 - 14, 'A', 8); f.mark(x3, y3 + 10, 'B', 8)
    f.label(3845, -2335, ['A: bare pad', 'B: lifted leg'], '#FFD54F', size=1)
    f.label(3850, -2215, ['leg 2 stays free'], '#E8E8E8', anchor=l[2], size=1)
    return f
def fig11():
    f = Fig('C1', 'Job 11')
    f.part((3757, -2138), (3811, -2138), '470 k', w=23); f.part((3756, -2184), (3809, -2184), '100 nF', w=23)
    return f
def fig12():
    f = Fig('A', 'Job 12', view=(1990, 2260, -2780, -2970)); a, b = P_('R127', 1), P_('R127', 2)
    f.part(a, (2088, -2846), '20 k', w=15); f.part((2088, -2852), b, '470 nF', w=15)
    f.mark(a[0] + 3, a[1] + 4, 'A', 7); f.mark(b[0] + 3, b[1] - 4, 'B', 7)
    f.label(2205, -2800, ['R127'], '#E8E8E8', anchor=(2126, -2850), size=1.1)
    return f

def all_figs():
    return {'1': fig1(), '2': fig2(), '3': fig3(), '4': fig4(), '5': fig5(), 'all': figall(), '6': fig6(), '7': fig7(),
            '8a': fig8a(), '8b': fig8b(), '8w': fig8w(), '9': fig9(), '10': fig10(), '11': fig11(), '12': fig12()}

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
