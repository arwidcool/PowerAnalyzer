# Writes the base and lid of the drill and mark jig to out/. Needs numpy, trimesh and manifold3d.
# Units are mm. z = 0 is the face the tape lies on.
import os
import numpy as np, trimesh, manifold3d as m3
from manifold3d import Manifold as M

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'out')
T = .2                                  # tape
LW, WL = 10.3, 20.3                     # lanes for 10 and 20 mm tape
BT, RH, RW, CL = 4.0, .8, 1.6, .35      # base, guide rail height and width, groove clearance
PL, BO, BH = 2.2, 7.8, 4.2              # lid top, boss diameter, boss top
GD, SW, SF = 5.3, 1.2, 2.2              # drill guide, slot width at the tape and at the top
PIN, PH = 4.0, 4.35                     # locating pin, pin hole

def bx(x0, x1, y0, y1, z0, z1): return M.cube([x1 - x0, y1 - y0, z1 - z0]).translate([x0, y0, z0])
def cy(x, y, z0, z1, d, d2=None): return M.cylinder(z1 - z0, d / 2, (d2 or d) / 2, 64).translate([x, y, z0])
def rb(x0, x1, y0, y1, z0, z1, r=3):
    return M.batch_hull([cy(x, y, z0, z1, 2 * r) for x in (x0 + r, x1 - r) for y in (y0 + r, y1 - r)])
def U(l): return M.batch_boolean(l, m3.OpType.Add)

lanes = [(0, LW), (18, LW), (44, WL)]
X0, X1, Y0, Y1 = -5, 91, -10.5, 59.5
XE = 106                                # the base runs past the lid, the tapes go in there
MY = 28.5
pins = [(3, MY), (86.5, MY)]
bolts = [(28.75, MY), (74.75, MY)]
holes = [(6.75 + i * 13.5, 0) for i in range(6)] + [(5.75 + i * 11.5, 16.25) for i in range(7)] + [(10.5, 42.7), (38, 44)]

# pencil lines: x0, y0, x1, y1
seg = []
seg += [(x, -6, x, 6) for x in [i * 13.5 for i in range(1, 7)]]
seg += [(x, 12, x, 24) for x in [i * 11.5 for i in range(1, 8)]]
seg += [(x - 1.5, 19.5, x + 1.5, 19.5) for x in [i * 11.5 for i in range(1, 8)]] + [(.3, 19.5, 1.6, 19.5)]
seg += [(21, 33, 21, 55)] + [(a, 51.4, b, 51.4) for a, b in ((.3, 5), (8, 12.5), (15.5, 20.8))]
R = 16.2 / 2
h = R * np.tan(np.pi / 8)
for k in range(8):
    a = k * np.pi / 4
    n = np.array([np.cos(a), np.sin(a)]); t = np.array([-n[1], n[0]]); c = np.array([38, 44]) + n * R
    p, q = c - t * (h - 1.75), c + t * (h - 1.75)
    seg.append((*p, *q))

def slot(s):
    P = [(s[0], s[1]), (s[2], s[3])]
    hull = lambda z0, z1, d, d2=None: M.batch_hull([cy(x, y, z0, z1, d, d2) for x, y in P])
    return hull(-1, T + .4, SW + .3) + hull(-1, 1.21, SW) + hull(1.2, PL + .6, SW, SF + .4)

def rail(g, z1, x1):                    # guide rails on both sides of each lane and the stop at x = 0
    z0 = -.5 if g == 0 else -1
    r = []
    for y, w in lanes:
        r += [bx(-RW - g, x1, y - w / 2 - RW - g, y - w / 2 + g, z0, z1),
              bx(-RW - g, x1, y + w / 2 - g, y + w / 2 + RW + g, z0, z1),
              bx(-RW - g, g, y - w / 2 - RW - g, y + w / 2 + RW + g, z0, z1)]
    return U(r) - U([bx(x - 2.3 + g, x + 2.3 - g, 10.5, 13.3, -2, 9) for x, y in holes if y == 16.25])

flare = U([M.batch_hull([bx(94, 94.01, y - w / 2, y + w / 2, -1, 3),
                         bx(XE + .5, XE + .51, y - w / 2 - .7, y + w / 2 + .7, -1, 3)]) for y, w in lanes])
base = rb(X0, XE, Y0, Y1, -BT, 0) + (rail(0, RH, XE) - flare)
base -= U([cy(x, y, -9, 5, 5.6) for x, y in holes] + [cy(x, y, -9, 5, 4.1) for x, y in bolts])
base += U([cy(x, y, -1, 1.6, PIN) + cy(x, y, 1.6, 2.0, PIN, PIN - .8) for x, y in pins])

lid = rb(X0, X1, Y0, Y1, T, PL) + U([cy(x, y, PL - .5, BH, BO) for x, y in holes + bolts])
lid -= rail(CL, RH + T + .2, X1 + 5)
lid -= U([cy(x, y, -1, 20, PH) for x, y in pins]) + U([slot(s) for s in seg])
lid -= U([cy(x, y, -1, 20, GD) for x, y in holes] + [cy(x, y, BH - .3, BH + .01, GD, GD + .6) for x, y in holes])
lid -= U([cy(x, y, -1, 20, 3.4) for x, y in bolts] + [cy(x, y, BH - 1.65, BH + .01, 3.4, 6.2) for x, y in bolts])
lid -= U([cy(43, Y0 - 7, -1, 20, 18), cy(43, Y1 + 7, -1, 20, 18)])

os.makedirs(OUT, exist_ok=True)
for name, m in (('base', base), ('lid', lid)):
    q = m.to_mesh(); t = trimesh.Trimesh(q.vert_properties[:, :3], q.tri_verts)
    t.apply_translation(-t.bounds[0]); t.export(os.path.join(OUT, name + '.stl'))
    print(name, 'watertight', t.is_watertight, t.extents.round(1))
