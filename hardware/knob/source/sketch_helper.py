import adsk.core, adsk.fusion, math
C, F = adsk.core, adsk.fusion
app = C.Application.get()
de = F.Design.cast(app.activeProduct)
um = de.unitsManager
VS = C.ValueInput.createByString
NEW, JOIN, CUT = (F.FeatureOperations.NewBodyFeatureOperation, F.FeatureOperations.JoinFeatureOperation, F.FeatureOperations.CutFeatureOperation)
def ev(e): return um.evaluateExpression(e, 'mm')
class Sk:
    def __init__(s, c, plane, name, at=None):
        s.c, s.pl, s.y = c, plane, 0
        if at:
            i = c.constructionPlanes.createInput(); n = c.xZConstructionPlane.geometry.normal.y
            i.setByOffset(c.xZConstructionPlane, VS(at if n > 0 else f'-({at})')); at_pl = c.constructionPlanes.add(i); at_pl.name = name; at_pl.isLightBulbOn = False; s.y = ev(at)
            s.s = c.sketches.addWithoutEdges(at_pl)
        else: s.s = c.sketches.addWithoutEdges({'xy': c.xYConstructionPlane, 'xz': c.xZConstructionPlane}[plane]); s.s.name = name; s.s.isComputeDeferred = False
    def pt(s, a, b):
        u, v = ev(a), ev(b)
        return s.s.modelToSketchSpace(C.Point3D.create(u, v, 0) if s.pl == 'xy' else C.Point3D.create(u, s.y, v))
    def fix(s, p, a, b):
        O, D, G = s.s.originPoint, s.s.sketchDimensions, s.s.geometricConstraints
        for e, hor in ((a, True), (b, False)):
            v = ev(e)
            if abs(v) < 1e-7:
                (G.addVerticalPoints if hor else G.addHorizontalPoints)(O, p); continue
            d = D.addDistanceDimension(O, p, F.DimensionOrientations.HorizontalDimensionOrientation if hor else F.DimensionOrientations.VerticalDimensionOrientation, C.Point3D.create(p.geometry.x / 2, p.geometry.y / 2, 0))
            d.parameter.expression = e if v > 0 else '-(' + e + ')'
    def circle(s, a, b, dia):
        p = s.pt(a, b); s.n = getattr(s, 'n', 0) + 1; p.x += .013 * s.n if abs(ev(a)) > 1e-7 else 0; p.y += .017 * s.n if abs(ev(b)) > 1e-7 else 0
        k = s.s.sketchCurves.sketchCircles.addByCenterRadius(p, ev(dia) / 2); s.fix(k.centerSketchPoint, a, b)
        s.s.sketchDimensions.addDiameterDimension(k, C.Point3D.create(k.centerSketchPoint.geometry.x + 1, k.centerSketchPoint.geometry.y + 1, 0)).parameter.expression = dia
        return s
    def rect(s, x0, x1, y0, y1):
        L = s.s.sketchCurves.sketchLines.addTwoPointRectangle(s.pt(x0, y0), s.pt(x1, y1)); G = s.s.geometricConstraints
        for i in range(4):
            l = L.item(i); g = (l.startSketchPoint.geometry, l.endSketchPoint.geometry)
            if l.geometricConstraints.count == 0 or not any(isinstance(k, (F.HorizontalConstraint, F.VerticalConstraint)) for k in l.geometricConstraints):
                (G.addHorizontal if abs(g[0].y - g[1].y) < 1e-6 else G.addVertical)(l)
        s.fix(L.item(0).startSketchPoint, x0, y0); s.fix(L.item(1).endSketchPoint, x1, y1); return s
    def poly(s, P):
        ln = s.s.sketchCurves.sketchLines; Q = [s.pt(*p) for p in P]
        for k, (q, p) in enumerate(zip(Q, P)): q.x += .009 * (k + 1) if abs(ev(p[0])) > 1e-7 else 0; q.y += .007 * (k + 1) if abs(ev(p[1])) > 1e-7 else 0
        L = [ln.addByTwoPoints(Q[0], Q[1])]
        for q in Q[2:]: L.append(ln.addByTwoPoints(L[-1].endSketchPoint, q))
        ln.addByTwoPoints(L[-1].endSketchPoint, L[0].startSketchPoint)
        for l, p in zip(L, P): s.fix(l.startSketchPoint, *p)
        s.fix(L[-1].endSketchPoint, *P[-1]); return s
    def ext(s, start, dist, op, name, body=None):
        n = s.s.referencePlane.geometry.normal; sg = n.z if s.pl == 'xy' else n.y
        zs = s.s.xDirection.crossProduct(s.s.yDirection); sg = zs.z if s.pl == 'xy' else zs.y
        pr = C.ObjectCollection.create()
        for p in s.s.profiles:
            if not getattr(s, 'ring', False) or p.profileLoops.count == 2: pr.add(p)
        assert pr.count, name
        i = s.c.features.extrudeFeatures.createInput(pr, op); w = (lambda e: e) if sg > 0 else (lambda e: '-(' + e + ')')
        i.startExtent = F.OffsetStartDefinition.create(VS(w(start)))
        i.setOneSideExtent(F.DistanceExtentDefinition.create(VS(w(dist))), F.ExtentDirections.PositiveExtentDirection)
        if body: i.participantBodies = [body]
        f = s.c.features.extrudeFeatures.add(i); f.name = name
        if op == NEW: f.bodies.item(0).name = name
        s.s.isVisible = False
        return f
