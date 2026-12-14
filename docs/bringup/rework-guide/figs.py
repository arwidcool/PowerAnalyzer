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
    f = Fig('A', 'R128 swap')
    for n in (1, 2):
        f.pad('R128', n, mark=False)
    f.rect(2119.8, -2933.6, 34, 68, NEW, dash='5 3')
    f.label(2040, -2933, ['R128 (649 R)', 'out, 634 R in'], NEW, anchor=(2102, -2933), size=SZ)
    f.pad('R127', 1, mark=False)
    f.pad('R127', 2, mark=False)
    f.pad('R126', 1, mark=False)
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
    f.label(3432, -2468, ['4.02 R (new)', 'pad to foot'], NEW, anchor=(p['x'] - 8, p['y'] + 20), size=SZ)
    f.label(3480, -2575, ['pin 8 foot lifted,', 'bent onto the resistor'], '#FF4D4D', anchor=(p['x'] - 6, p['y'] - 8), size=SZ)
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

def figC1_c5():
    f = Fig('C1', 'R72 swap')
    f.pad('R72', 1, mark=False)
    f.pad('R72', 2, mark=False)
    f.rect(3720, -2160, 34, 74, NEW, dash='5 3')
    f.label(3650, -2128, ['R72: 100 R out', '1.00 k in'], NEW, anchor=(3705, -2150), size=SZ)
    return f

def figC1_c6():
    f = Fig('C1', 'C45 swap')
    f.pad('C45', 1, mark=False)
    f.pad('C45', 2, mark=False)
    f.rect(3782.8, -2184.4, 64, 34, NEW, dash='5 3')
    f.label(3855, -2222, ['C45: 470 nF out', '220 nF in'], NEW, anchor=(3800, -2196), size=SZ)
    return f

def figC1_c7():
    f = Fig('C1', 'Q13 swap')
    f.pad('Q13', 1, mark=False)
    f.pad('Q13', 2, mark=False)
    f.pad('Q13', 3, mark=False)
    f.rect(3710, -2282, 112, 100, NEW, dash='5 3')
    f.label(3735, -2358, ['pin 3 DRAIN on', 'pad 3 (CC_REF)'], '#C792EA', anchor=(3710, -2335), size=SZ)
    f.label(3640, -2200, ['pin 2 SOURCE', 'on pad 2'], '#E0E0E0', anchor=(3672, -2236), size=SZ)
    f.label(3845, -2262, ['pin 1 GATE: bent up,', 'NOT on pad 1'], '#FF4D4D', anchor=(3750, -2240), size=SZ)
    f.cross(3747.4, -2236.4, '#FF4D4D', r=f.fs * .8)
    return f

def figC1_c8():
    f = Fig('C1', '1 M gate resistor')
    f.pad('Q13', 1, mark=False)
    f.pad('Q13', 2, mark=False)
    f.pad('Q13', 3, mark=False)
    x, y = P_('Q13', 1)
    f.rect(x, y, 22, 22, NEW, fill=NEW, op=.55)
    f.dot(x, y, '#FFFFFF', r=f.fs * .45)
    f.label(3850, -2175, ['1 M (new): upright on pad 1,', 'top end = G node'], NEW, anchor=(x + 6, y - 4), size=SZ)
    f.label(3850, -2292, ['gate leg bent onto', 'the top end of the 1 M'], '#FF4D4D', anchor=(x + 4, y + 6), size=SZ)
    return f

# ---------------- changes 9, 10 : dead-bug FETs
QH = (3682, -2548)   # hold-off FET, park zone P2
QP = (3860, -2610)   # pull-down FET, park zone P1

def figC2_before():
    f = Fig('C2', 'Park zones')
    f.pad('Q12', 1, dx=-30, dy=-42, text=['Q12 pad 1', '$5N24131'], size=SZ)
    f.pad('Q12', 2, dx=52, dy=-35, text=['Q12 pad 2', 'GND'], size=SZ)
    f.pad('Q12', 3, dx=70, dy=15, text=['Q12 pad 3', 'fold node'], size=SZ)
    f.pad('R70', 1, dx=-55, dy=-5, text=['R70 pad 1', '$5N24131'], size=SZ)
    f.pad('R70', 2, dx=-55, dy=25, text=['R70 pad 2', 'VLDO'], size=SZ)
    f.rect(QH[0], QH[1] - 3, 124, 116, '#FFFFFF', dash='6 4', sw=f.fs * .14)
    f.label(QH[0], QH[1] - 70, ['park zone P2'], '#FFFFFF', size=SZ)
    f.rect(QP[0], QP[1] - 3, 124, 116, '#FFFFFF', dash='6 4', sw=f.fs * .14)
    f.label(QP[0], QP[1] - 70, ['park zone P1'], '#FFFFFF', size=SZ)
    return f

def figC2_c9():
    f = Fig('C2', 'Hold-off FET')
    f.pad('Q12', 2, mark=False)
    f.pad('R70', 1, mark=False)
    legs = f.sot23(QH[0], QH[1], '2N7002K', NEW, tag='QH')
    q12_2 = P_('Q12', 2)
    f.line([legs[2], (legs[2][0] + 25, legs[2][1] - 12), (3830, -2522), (q12_2[0], q12_2[1] - 12), q12_2], '#3DBE6B', sw=f.fs * .3)
    f.line([legs[3], (3750, legs[3][1]), (3750, -2400), (3750, -2342)], '#FF4D4D', sw=f.fs * .3, arrow=True)
    f.line([legs[1], (3612, -2500), (3606, -2420), (3606, -2346)], '#64B5F6', sw=f.fs * .3, arrow=True)
    f.label(3880, -2395, ['QH pin 2 SOURCE', 'to Q12 pad 2 (GND)'], '#3DBE6B', anchor=(q12_2[0] + 6, q12_2[1] + 8), size=SZ)
    f.label(3830, -2660, ['QH pin 3 DRAIN: wire to', 'the G node (change 8)'], '#FF4D4D', anchor=legs[3], size=SZ)
    f.label(3650, -2615, ['QH pin 1 GATE: wire to', 'D12 pad 2 (CV_OUT)'], '#64B5F6', anchor=legs[1], size=SZ)
    return f

def figC2_c10():
    f = Fig('C2', 'Pull-down FET and 22 R')
    f.pad('Q12', 2, mark=False)
    f.pad('Q12', 3, mark=False)
    f.pad('R70', 2, mark=False)
    legs = f.sot23(QP[0], QP[1], '2N7002K', NEW, tag='QP')
    q12_2 = P_('Q12', 2); q12_3 = P_('Q12', 3)
    f.line([legs[1], (3803, -2552), (3803, -2440), q12_3], '#F2D13A', sw=f.fs * .3)
    f.line([legs[2], (3900, -2520), (3862, -2500), q12_2], '#3DBE6B', sw=f.fs * .3)
    # 22 R stacked on R70 pad 2, running north
    r70_2 = P_('R70', 2)
    f.rect(r70_2[0], r70_2[1] + 20, 20, 40, NEW, fill=NEW, op=.5)
    f.line([legs[3], (3800, -2672), (3745, -2640), (3745, -2420), (r70_2[0] + 4, r70_2[1] + 40)], NEW, sw=f.fs * .3)
    f.label(3640, -2395, ['22 R (new): one end', 'on R70 pad 2'], NEW, anchor=(r70_2[0] - 4, r70_2[1] + 22), size=SZ)
    f.label(3860, -2375, ['QP pin 1 GATE to', 'Q12 pad 3 (fold node)'], '#F2D13A', anchor=(q12_3[0] + 10, q12_3[1] - 2), size=SZ)
    f.label(3883, -2462, ['QP pin 2 SOURCE', 'to Q12 pad 2 (GND)'], '#3DBE6B', anchor=(q12_2[0] + 6, q12_2[1] + 8), size=SZ)
    f.label(3780, -2692, ['QP pin 3 DRAIN: wire to', 'the free end of the 22 R'], NEW, anchor=legs[3], size=SZ)
    return f

def figD():
    f = Fig('Dw', 'CV_OUT wire')
    d = P_('D12', 2)
    g = (QH[0] - 37.4, QH[1] + 32)
    f.line([d, g], '#64B5F6', sw=f.fs * .3)
    f.dot(d[0], d[1], '#64B5F6', r=f.fs * .5)
    f.dot(g[0], g[1], '#64B5F6', r=f.fs * .5)
    f.label(3300, -1990, ['D12 pad 2', 'CV_OUT'], '#64B5F6', anchor=d, size=.8)
    f.label(3560, -2610, ['QH pin 1 (gate)', 'park zone P2'], '#64B5F6', anchor=g, size=.8)
    f.label(3330, -2400, ['30 AWG wire', 'straight line 18 mm', 'cut it 30 mm', 'route by eye'], '#64B5F6', size=.8)
    return f

def all_figs():
    return {
     'A_before': figA_before(), 'A_c1': figA_c1(), 'A_c2': figA_c2(),
     'B1_before': figB1_before(), 'B1_after': figB1_after(),
     'R42_before': figR42_before(), 'R42_after': figR42_after(), 'Bw': figBw(),
     'B2_before': figB2_before(), 'B2_after': figB2_after(),
     'C1_before': figC1_before(), 'C1_c5': figC1_c5(), 'C1_c6': figC1_c6(), 'C1_c7': figC1_c7(), 'C1_c8': figC1_c8(),
     'C2_before': figC2_before(), 'C2_c9': figC2_c9(), 'C2_c10': figC2_c10(), 'D': figD(),
    }
