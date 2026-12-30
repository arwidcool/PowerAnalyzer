# Writes the four corner mounts and the shims to out/. Reads the case parts from ../../case-full.
# Needs numpy, trimesh, shapely, scipy, manifold3d and matplotlib. Units are mm.
import os, math
import numpy as np, trimesh
from shapely import affinity
from shapely.geometry import MultiPoint, Polygon, Point, box
from shapely.ops import unary_union
from matplotlib.textpath import TextPath
from matplotlib.font_manager import FontProperties

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, 'out')
B = trimesh.boolean
Z0 = -14.4                      # case underside
CX, YF, YR = 50, -88, 130       # case centre, front and rear screw lines
H, SEAT = 8.5, 4.6              # mount height, material under the screw head
C = [(4.9, -96.1), (4.9, 120.5)]   # rubber pad centres
PR, PD = 5.15, 1.2              # 10 mm stick-on pad, 1.2 sunk

def layer(p, z): return np.c_[np.array(p.exterior.coords)[:-1], np.full(len(p.exterior.coords) - 1, z)]
def cyl(x, y, r, z0, z1, n=64):
    c = trimesh.creation.cylinder(radius=r, height=z1 - z0, sections=n); c.apply_translation([x, y, (z0 + z1) / 2]); return c
def cut(m, c): return B.difference([m] + c, engine='manifold')
def mir(m, ax, c):
    q = m.copy(); T = np.eye(4); T[ax, ax] = -1; T[ax, 3] = 2 * c; q.apply_transform(T)
    if q.volume < 0: q.invert()
    return q

def outline():
    pts = []
    for n in ('bottom-frame', 'front-frame', 'back-cover'):
        c = trimesh.load(os.path.join(HERE, '..', '..', 'case-full', n + '.stl'), force='mesh')
        for z in (-12.9, -12.4):
            pts.append(trimesh.intersections.mesh_plane(c, [0, 0, 1], [0, 0, z])[:, :, :2].reshape(-1, 2))
    return MultiPoint(np.vstack(pts)).convex_hull

O = outline().buffer(-.3)

def part(x1, y0, y1, front, r=13):
    q = box(-40, -140 if front else y0, x1, y1 if front else 180).buffer(-r).buffer(r, 64)
    return O.intersection(q).convex_hull

def soft(p):
    L = [(0, 1.3), (1.2, .15), (1.6, 0), (H - 4.6, 0)]
    L += [(H - 4.6 + 4.6 * t, 2.0 * (1 - math.sqrt(1 - t * t * .93)) / (1 - math.sqrt(.07))) for t in np.linspace(.12, 1, 16)]
    return trimesh.convex.convex_hull(np.vstack([layer(p.buffer(-i, 64) if i else p, Z0 - z) for z, i in L]))

W = [part(27, 0, -77, 1), part(27, 111, 0, 0)]
Y = [YF, YR]

def mount(i):
    c = [cyl(12, Y[i], 1.7, Z0 - H - 1, Z0 + 2), cyl(12, Y[i], 3.3, Z0 - H - 1, Z0 - SEAT), cyl(*C[i], PR, Z0 - H - 1, Z0 - H + PD)]
    if i == 0: c.append(cyl(20, -98.2, 3.8, Z0 - 3.2, Z0 + 1))
    return cut(soft(W[i]), c)

# shim outline: the same shape fits all four corners
yb = O.bounds[1] + O.bounds[3]
fold = lambda q: affinity.affine_transform(q, [1, 0, 0, -1, 0, yb])
P = W[0].buffer(-.9).intersection(fold(W[1].buffer(-.9)))
P = P.difference(unary_union([Point(12, YF).buffer(1.75), Point(12, yb - YR).buffer(1.75), Point(20, -98.2).buffer(3.8)]))

def txt(s):
    t = TextPath((0, 0), s, size=6.5, prop=FontProperties(family='Arial', weight='bold')); g = None
    for q in t.to_polygons(): g = Polygon(q) if g is None else g.symmetric_difference(Polygon(q))
    x0, y0, x1, y1 = g.bounds
    return affinity.translate(g, 3.6 - (x0 + x1) / 2, -92 - (y0 + y1) / 2)

def ext(p, h, z):
    m = [trimesh.creation.extrude_polygon(q, h) for q in getattr(p, 'geoms', [p])]
    for q in m: q.apply_translation([0, 0, z])
    return m

def save(m, name):
    assert m.is_watertight and len(m.split()) == 1, name
    q = m.copy(); q.apply_translation(-q.bounds[0]); q.export(os.path.join(OUT, name + '.stl'))
    print(name, q.extents.round(2))

os.makedirs(OUT, exist_ok=True)
M = [mount(0), mount(1)]
flip = trimesh.transformations.rotation_matrix(math.pi, [0, 1, 0])
for name, m in (('mount-front-left', M[0]), ('mount-front-right', mir(M[0], 0, CX)),
                ('mount-rear-left', M[1]), ('mount-rear-right', mir(M[1], 0, CX))):
    q = m.copy(); q.apply_transform(flip); save(q, name)
for s in (.4, .8, 1.2, 1.6, 2.0, 3.0):
    save(cut(ext(P, s, 0)[0], ext(txt(f'{s:.1f}'), 1, s - .2)), f'shim-{s:.1f}mm')
