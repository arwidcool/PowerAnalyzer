"""All figures of the guide. Coordinates are board mil (EasyEDA PCB, y negative downward).
Pad positions come from the live board (data/parts.json) through gfig.pad()."""
from gfig import *

def P_(d, n):
    p = pad(d, n)
    return (p['x'], p['y'])

SZ = .85

# ---------------- change 1 and 2 : area A (R126, R127, R128)
def figA_before():
    f = Fig('A', 'R126, R127, R128 before')
    f.pad('R127', 1, dx=-85, dy=45, text=['R127 pad 1', 'HIGH_CMP'], size=SZ)
    f.pad('R127', 2, dx=-85, dy=24, text=['R127 pad 2', 'threshold node'], size=SZ)
    f.pad('R128', 2, dx=-85, dy=-8, text=['R128 pad 2', 'threshold node'], size=SZ)
    f.pad('R128', 1, dx=-85, dy=-42, text=['R128 pad 1', 'GND'], size=SZ)
    f.pad('R126', 1, dx=22, dy=-62, text=['R126 pad 1', 'threshold node'], size=SZ)
    f.pad('R126', 2, dx=70, dy=-30, text=['R126 pad 2', '+2.5_VREF'], color='#BBBBBB', size=SZ)
    return f

def figA_c1():
    f = Fig('A', 'R128 stack')
    f.pad('R128', 1, mark=False)
    f.pad('R128', 2, mark=False)
    f.rect(2119.8, -2933.6, 22, 56, NEW, fill=NEW, op=.45)
    f.label(2030, -2933, ['5.1 k (new)', 'on top of R128'], NEW, anchor=(2112, -2933), size=SZ)
    return f

def figA_c2():
    f = Fig('A', 'R127 stack')
    f.pad('R127', 1, mark=False)
    f.pad('R127', 2, mark=False)
    f.rect(2120, -2850, 24, 56, OLD, dash='4 3', sw=f.fs * .1)
    f.rect(2111, -2846, 16, 40, NEW, fill=NEW, op=.35)
    f.rect(2129, -2854, 16, 40, '#FFB020', fill='#FFB020', op=.35)
    f.dot(2120, -2850, '#FFFFFF', r=f.fs * .35)
    f.label(2045, -2800, ['20 k (new): end on', 'R127 pad 1 (HIGH_CMP)'], NEW, anchor=(2108, -2831), size=SZ)
    f.label(2200, -2895, ['470 nF (new): end on', 'R127 pad 2'], '#FFB020', anchor=(2133, -2868), size=SZ)
    f.label(2205, -2808, ['free ends meet', 'over R127: solder'], '#FFFFFF', anchor=(2122, -2849), size=SZ)
    f.label(2040, -2880, ['R127 pad 2', 'threshold node'], NETCOL['$3N19780'], anchor=(2110, -2867), size=SZ)
    return f

# ---------------- change 3 : U30 pin 1 to R42 pad 1
def figB1_before():
    f = Fig('B1', 'U30 before')
    f.pad('U30', 1, dx=-60, dy=-50, text=['U30 pad 1', 'OUT+'], size=SZ)
    f.pad('U30', 2, dx=0, dy=-62, text=['U30 pad 2', 'GND'], size=SZ)
    f.pad('U30', 3, dx=70, dy=-62, text=['U30 pad 3', 'INA_REF'], size=SZ)
    f.pad('U30', 8, dx=-60, dy=48, text=['U30 pad 8', '2R_OUT'], size=SZ)
    return f

def figB1_after():
    f = Fig('B1', 'U30 after')
    p = pad('U30', 1)
    f.pad('U30', 1, mark=False, color=OLD)
    f.rect(p['x'], p['y'] + 4, 40, 84, '#FFD54F', fill='#FFD54F', op=.32, dash='4 3', sw=f.fs * .1)
    f.cross(p['x'], p['y'] + 6, '#FF4D4D', r=f.fs * .9)
    f.label(3395, -3200, ['kapton on pad 1', 'under the lifted foot'], '#FFD54F', anchor=(p['x'] - 14, p['y'] - 22), size=SZ)
    f.line([(p['x'], p['y'] + 22), (p['x'] - 36, p['y'] + 70), (3390, -3040), (3350, -2960)], NEW, sw=f.fs * .35, arrow=True)
    f.label(3560, -3070, ['30 AWG wire on the lifted foot', 'to R42 pad 1 (OUT+_BUF)'], NEW, size=SZ)
    f.label(3520, -3000, ['foot of pin 1 bent up, free of', 'the pad (pad stays on OUT+)'], '#FF4D4D', anchor=(p['x'] + 8, p['y'] + 30), size=SZ)
    return f

def figR42_before():
    f = Fig('R42', 'R42 before')
    f.pad('R42', 1, dx=45, dy=50, text=['R42 pad 1', 'OUT+_BUF'], size=1.4)
    f.pad('R42', 2, dx=-45, dy=50, text=['R42 pad 2', '$5N24170'], color='#BBBBBB', size=1.4)
    return f

def figR42_after():
    f = Fig('R42', 'R42 after')
    f.pad('R42', 1, mark=False)
    f.pad('R42', 2, mark=False, color='#BBBBBB')
    p = pad('R42', 1)
    f.dot(p['x'] + 6, p['y'], NEW, r=f.fs * .8)
    f.line([(p['x'] + 6, p['y']), (p['x'] + 40, p['y'] + 30), (p['x'] + 80, p['y'] + 70)], NEW, sw=f.fs * .45, arrow=True)
    f.label(3040, -2330, ['wire end on the R42', 'terminal at pad 1'], NEW, anchor=(p['x'] + 6, p['y']), size=1.4)
    return f

def figBw():
    f = Fig('Bw', 'F1 wire route')
    p1 = P_('U30', 1); p2 = P_('R42', 1)
    f.line([p1, p2], NEW, sw=f.fs * .28)
    f.dot(p1[0], p1[1], '#FF4D4D', r=f.fs * .5)
    f.dot(p2[0], p2[1], NEW, r=f.fs * .5)
    f.label(3350, -3170, ['U30 pad 1 (lifted foot)', 'OUT+'], '#FF8A2A', anchor=p1, size=.8)
    f.label(3200, -2240, ['R42 pad 1', 'OUT+_BUF'], '#4FC3F7', anchor=p2, size=.8)
    f.label(3330, -2720, ['30 AWG wire', 'straight line 25 mm', 'cut it 35 mm', 'route by eye'], NEW, size=.8)
    return f

# ---------------- change 4 : U29 pin 8
def figB2_before():
    f = Fig('B2', 'U29 before')
    f.pad('U29', 8, dx=-62, dy=-12, text=['U29 pad 8', '20mR_OUT'], size=SZ)
    f.pad('U29', 7, dx=10, dy=-70, text=['U29 pad 7', 'INA_REF'], size=SZ)
    f.pad('U29', 1, dx=-62, dy=-10, text=['U29 pad 1', '2R_OUT'], size=SZ)
    return f

def figB2_after():
    f = Fig('B2', 'U29 after')
    p = pad('U29', 8)
    f.pad('U29', 8, mark=False, color=OLD)
    f.rect(p['x'], p['y'] - 17, 24, 44, '#FFD54F', fill='#FFD54F', op=.3, dash='4 3', sw=f.fs * .1)
    f.rect(p['x'], p['y'] + 17, 20, 40, NEW, fill=NEW, op=.5)
    f.cross(p['x'], p['y'] - 8, '#FF4D4D', r=f.fs * .7)
    f.label(3432, -2468, ['10 R + 10 R + 22 R', 'bundle, pad to foot'], NEW, anchor=(p['x'] - 8, p['y'] + 20), size=SZ)
    f.label(3480, -2575, ['pin 8 foot lifted,', 'bent onto the bundle'], '#FF4D4D', anchor=(p['x'] - 6, p['y'] - 8), size=SZ)
    f.label(3560, -2470, ['kapton on the pad'], '#FFD54F', anchor=(p['x'] + 10, p['y'] - 28), size=SZ)
    return f

# ---------------- changes 5 to 8 : area C1
def figC1_before():
    f = Fig('C1', 'Q13 area before')
    f.pad('R72', 1, dx=-50, dy=-12, text=['R72 pad 1', 'INA_REF'], size=SZ)
    f.pad('R72', 2, dx=-48, dy=-34, text=['R72 pad 2', '$5N24144'], size=SZ)
    f.pad('C45', 2, dx=82, dy=14, text=['C45 pad 2', 'GND'], size=SZ)
    f.pad('C45', 1, dx=70, dy=-30, text=['C45 pad 1', 'fold node'], size=SZ)
    f.pad('Q13', 1, dx=60, dy=-56, text=['Q13 pad 1', 'fold node'], size=SZ)
    f.pad('Q13', 2, dx=-50, dy=-40, text=['Q13 pad 2', '$5N24144'], size=SZ)
    f.pad('Q13', 3, dx=60, dy=20, text=['Q13 pad 3', 'CC_REF'], size=SZ)
    return f

def figC1_vals():
    f = Fig('C1', 'R71 and C45 swap')
    f.pad('R71', 1, mark=False); f.pad('R71', 2, mark=False)
    f.pad('C45', 1, mark=False); f.pad('C45', 2, mark=False)
    f.rect(3784, -2138, 66, 32, NEW, dash='5 3')
    f.rect(3782.8, -2184.4, 64, 32, NEW, dash='5 3')
    f.label(3680, -2122, ['R71: 100 k out', '470 k in'], NEW, anchor=(3752, -2138), size=SZ)
    f.label(3870, -2215, ['C45: 470 nF out', '100 nF in'], NEW, anchor=(3812, -2192), size=SZ)
    return f

def figC1_diode():
    f = Fig('C1', 'BAV99 on Q13')
    x3, y3 = P_('Q13', 3)
    f.pad('Q13', 3, mark=False)
    f.rect(x3, y3 - 2, 34, 22, '#FFD54F', fill='#FFD54F', op=.35, dash='4 3', sw=f.fs * .1)
    legs = f.sot23(3710, -2270, 'BAV99', NEW, tag='BAV99')
    f.line([legs[3], (3710, -2318)], '#FF4D4D', sw=f.fs * .4)
    f.dot(3710, -2316, '#FF4D4D', r=f.fs * .45)
    f.line([legs[1], (3640, -2240), (3640, -2350), (x3 - 14, y3 - 14)], '#C792EA', sw=f.fs * .35)
    f.dot(x3 - 12, y3 - 14, '#C792EA', r=f.fs * .4)
    f.label(3845, -2318, ['BAV99 pin 3 to the', 'lifted Q13 pin 3'], '#FF4D4D', anchor=(3714, -2316), size=SZ)
    f.label(3668, -2185, ['BAV99 pin 1: wire', 'to pad 3 (CC_REF)'], '#C792EA', anchor=legs[1], size=SZ)
    f.label(3845, -2205, ['BAV99 pin 2', 'stays open'], '#E0E0E0', anchor=legs[2], size=SZ)
    return f

# ---------------- noise fix: areas N1 (U15, R49, R55, C39, D12, R58, R59) and N2 (C43)
BL = '#4FC3F7'; YE = '#FFB020'
def figN1_before():
    f = Fig('N1', 'Noise fix area before')
    f.pad('R58', 2, dx=-95, dy=32, text=['R58 pad 2', 'VLDO'], size=SZ)
    f.pad('R58', 1, dx=8, dy=36, text=['R58 pad 1', 'COS_ADJ'], size=SZ)
    f.pad('R55', 2, dx=12, dy=-72, text=['R55 pad 2', 'CV amp in-'], size=SZ)
    f.pad('C39', 2, dx=72, dy=32, text=['C39 pad 2', 'node N2'], size=SZ)
    f.pad('D12', 1, dx=-62, dy=-42, text=['D12 pad 1', 'CC_OUT'], size=SZ)
    f.pad('D12', 2, dx=8, dy=-48, text=['D12 pad 2', 'CV_OUT'], size=SZ)
    f.pad('U15', 4, dx=62, dy=-34, text=['U15 pin 4', 'GND'], size=SZ)
    return f

def chain(f, pts, parts, color):
    """parts in series along pts (n+1 points for n parts): body boxes with joints"""
    for i, p in enumerate(parts):
        (x0, y0), (x1, y1) = pts[i], pts[i + 1]
        f.line([(x0, y0), (x1, y1)], color, sw=f.fs * .9, op=.75)
        f.dot(x0, y0, '#FFFFFF', r=f.fs * .28); f.dot(x1, y1, '#FFFFFF', r=f.fs * .28)

def figN1_a():
    f = Fig('N1', 'RC across R58')
    f.pad('R58', 1, mark=False); f.pad('R58', 2, mark=False)
    a, b = P_('R58', 2), P_('R58', 1)
    chain(f, [a, (3095, -1795), (3150, -1780), b], '123', NEW)
    f.label(2960, -1812, ['100 R + 100 R + 470 nF', 'in series, R58 pad to pad'], NEW, anchor=(3110, -1791), size=SZ)
    return f

def figN1_b():
    f = Fig('N1', 'R55 and 47 pF')
    for n in (1, 2): f.pad('R55', n, mark=False); f.pad('C39', n, mark=False)
    x, y = 2870, -2132.5
    f.rect(x, y, 64, 30, NEW, dash='5 3')
    p, q = P_('C39', 2), P_('R55', 2)
    f.rect((p[0] + q[0]) / 2 + 6, (p[1] + q[1]) / 2, 22, 42, BL, fill=BL, op=.5)
    f.label(2905, -2195, ['R55: 10 k out', '100 k in'], NEW, anchor=(x, y - 14), size=SZ)
    f.label(3000, -2060, ['47 pF: C39 pad 2', 'to R55 pad 2'], BL, anchor=(2900, -2108), size=SZ)
    return f

def figN1_c():
    f = Fig('N1', '3 k and 47 nF to GND')
    f.pad('R55', 2, mark=False); f.pad('U15', 4, mark=False)
    chain(f, [P_('R55', 2), (2908, -2168), (2936, -2187)], '12', NEW)
    f.label(2900, -2060, ['3 k: end on', 'R55 pad 2'], NEW, anchor=(2896, -2149), size=SZ)
    f.label(3010, -2215, ['47 nF: end on', 'U15 pin 4 (GND)'], YE, anchor=(2926, -2180), size=SZ)
    return f

def figN1_d():
    f = Fig('N1', 'BAT54 and 100 R')
    f.pad('D12', 1, mark=False); f.pad('R59', 1, mark=False)
    legs = f.sot23(3000, -1880, 'BAT54', NEW, tag='BAT54')
    f.line([legs[1], (2945, -1860), (2945, -1975), P_('D12', 1)], '#C792EA', sw=f.fs * .35)
    b = P_('R59', 1)
    f.line([legs[3], (3000, -1930), (3085, -1905)], NEW, sw=f.fs * .35)
    f.line([(3085, -1905), (3125, -1897)], YE, sw=f.fs * .9, op=.8)
    f.line([(3125, -1897), (3172, -1890), b], NEW, sw=f.fs * .35)
    f.label(2895, -1945, ['pin 1: wire to', 'D12 pad 1 (CC_OUT)'], '#C792EA', anchor=(2945, -1950), size=SZ)
    f.label(3105, -1945, ['pin 3: 100 R to', 'R59 pad 1 (COS_ADJ)'], YE, anchor=(3105, -1901), size=SZ)
    f.label(3105, -1825, ['pin 2', 'stays open'], '#E0E0E0', anchor=legs[2], size=SZ)
    return f

def figN1_e():
    f = Fig('N1', 'Boost')
    f.pad('D12', 2, mark=False); f.pad('R58', 1, mark=False)
    legs = f.sot23(3010, -1890, 'BAV99', NEW, tag='BAV99')
    f.line([legs[1], (3010, -1846), legs[2]], '#FFFFFF', sw=f.fs * .35)
    f.line([legs[2], (3075, -1835)], NEW, sw=f.fs * .35)
    f.line([(3075, -1835), (3115, -1835)], YE, sw=f.fs * .9, op=.8)
    f.line([(3115, -1835), (3150, -1843), P_('R58', 1)], NEW, sw=f.fs * .35)
    c = P_('D12', 2)
    f.line([legs[3], (3010, -1950)], NEW, sw=f.fs * .35)
    f.line([(3010, -1950), (3010, -1990)], BL, sw=f.fs * .9, op=.8)
    f.line([(3010, -1990), (3030, -2035), (3150, -2035), c], NEW, sw=f.fs * .35)
    f.label(2925, -1840, ['pins 1 and 2', 'joined'], '#FFFFFF', anchor=(3000, -1848), size=SZ)
    f.label(3080, -1795, ['100 R to R58', 'pad 1 (COS_ADJ)'], YE, anchor=(3095, -1833), size=SZ)
    f.label(2915, -1975, ['100 nF', 'on pin 3'], BL, anchor=(3006, -1970), size=SZ)
    f.label(3120, -2075, ['wire to D12', 'pad 2 (CV_OUT)'], NEW, anchor=(3150, -2035), size=SZ)
    return f

def figN2():
    f = Fig('N2', 'C43 stack')
    f.pad('C43', 1, mark=False); f.pad('C43', 2, mark=False)
    f.rect(3230, -1065, 56, 24, NEW, fill=NEW, op=.45)
    f.label(3290, -1110, ['47 pF (new)', 'on top of C43'], NEW, anchor=(3236, -1067), size=1.1)
    return f

def all_figs():
    return {
     'N1_before': figN1_before(), 'N1_a': figN1_a(), 'N1_b': figN1_b(), 'N1_c': figN1_c(), 'N1_d': figN1_d(), 'N1_e': figN1_e(), 'N2': figN2(),
     'A_before': figA_before(), 'A_c1': figA_c1(), 'A_c2': figA_c2(),
     'B1_before': figB1_before(), 'B1_after': figB1_after(),
     'R42_before': figR42_before(), 'R42_after': figR42_after(), 'Bw': figBw(),
     'B2_before': figB2_before(), 'B2_after': figB2_after(),
     'C1_before': figC1_before(), 'C1_vals': figC1_vals(), 'C1_diode': figC1_diode(),
    }
