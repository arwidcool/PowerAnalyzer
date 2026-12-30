# Fusion script. Rebuilds the component Knob inside Main Case of the case design.
import adsk.core, adsk.fusion, math, os
KX, KZ = 77.0, 62.2
TRAVEL = 2.0
GAP = TRAVEL + 0.5
KY0 = -104.368 - GAP

def run(_context: str):
    app = adsk.core.Application.get(); d = adsk.fusion.Design.cast(app.activeProduct)
    r = d.rootComponent; mcOcc = r.occurrences.itemByName('Main Case:1'); mc = mcOcc.component
    HGT = 14.0
    old = [o for o in mc.occurrences if o.component.name == 'Knob'][0]; look = old.component.bRepBodies.item(0).appearance; mat = old.component.bRepBodies.item(0).material
    for o in list(mc.occurrences):
        if o.component.name.startswith('Knob'): o.deleteMe()
    d.computeAll()
    o = mc.occurrences.addNewComponent(adsk.core.Matrix3D.create()); c = o.component; c.name = 'Knob'
    tbm = adsk.fusion.TemporaryBRepManager.get(); P3 = lambda x, y, z: adsk.core.Point3D.create(x/10, y/10, z/10)
    ZR_O, ZR_I = HGT - 4.4, HGT - 2.4
    ZC_S, ZC_E = HGT - 1.6, HGT - 0.8
    dome = [(14.0 - i*2.0, ZC_E + 0.8*(1 - ((14.0 - i*2.0)/14.0)**2)) for i in range(7)]
    pts = [(0, 12.2), (2.1, 12.2), (3.1, 11.2), (3.1, 7.1), (4.2, 6.0), (4.2, 0.0), (17.4, 0.0), (18.0, 0.6), (18.0, ZR_O), (14.6, ZR_I), (14.6, ZC_S), (14.3, ZC_S + 0.55)] + dome + [(0, HGT)]
    sk = c.sketches.add(c.xZConstructionPlane); sk.name = 'Knob profile'
    P = lambda rr, z: sk.modelToSketchSpace(P3(rr, 0, z)); L = sk.sketchCurves.sketchLines; prev = None; first = None
    for i in range(len(pts)):
        a, b = pts[i], pts[(i+1) % len(pts)]
        ln = L.addByTwoPoints(prev.endSketchPoint if prev else P(*a), first.startSketchPoint if i == len(pts)-1 else P(*b)); first = first or ln; prev = ln
    ri = c.features.revolveFeatures.createInput(sk.profiles.item(0), c.zConstructionAxis, adsk.fusion.FeatureOperations.NewBodyFeatureOperation)
    ri.setAngleExtent(False, adsk.core.ValueInput.createByString('360 deg'))
    rf = c.features.revolveFeatures.add(ri); rf.name = 'Knob body'; kb = rf.bodies.item(0); kb.name = 'Knob'
    pre = tbm.copy(kb); acc = [None]
    def add(t):
        if acc[0] is None: acc[0] = t
        else: tbm.booleanOperation(acc[0], t, adsk.fusion.BooleanTypes.UnionBooleanType)
    for i in range(60):
        a = 2*math.pi*i/60; ux, uy = math.cos(a), math.sin(a)
        add(tbm.createBox(adsk.core.OrientedBoundingBox3D.create(P3(17.85*ux, 17.85*uy, (ZR_O + 1.0)/2 + 0.3), adsk.core.Vector3D.create(ux, uy, 0), adsk.core.Vector3D.create(-uy, ux, 0), 0.13, 0.07, (ZR_O + 1.0)/10)))
    rd, Dd, hd = 7.0, 14.0, 1.8
    dx = dy = rd / math.sqrt(2); zs = ZC_E + 0.8*(1 - (rd/14)**2); Rs = ((Dd/2)**2 + hd**2) / (2*hd)
    add(tbm.createSphere(P3(dx, dy, zs - hd + Rs), Rs/10))
    ann = tbm.createCylinderOrCone(P3(dx, dy, zs - 0.6), (Dd/2 + 0.5)/10, P3(dx, dy, HGT + 1.5), (Dd/2 + 0.5)/10)
    tbm.booleanOperation(ann, tbm.createCylinderOrCone(P3(dx, dy, zs - 2), (Dd/2)/10, P3(dx, dy, HGT + 2), (Dd/2)/10), adsk.fusion.BooleanTypes.DifferenceBooleanType)
    tbm.booleanOperation(ann, tbm.createCylinderOrCone(P3(0, 0, 0), 1.43, P3(0, 0, HGT + 2), 1.43), adsk.fusion.BooleanTypes.IntersectionBooleanType)
    add(ann)
    ind = tbm.createBox(adsk.core.OrientedBoundingBox3D.create(P3(0, 16.3, ZR_O - 1.0), adsk.core.Vector3D.create(0, 1, 0), adsk.core.Vector3D.create(1, 0, 0), 0.22, 0.09, 0.8))
    shell = tbm.copy(pre); low = tbm.copy(pre); tr = adsk.core.Matrix3D.create(); tr.translation = adsk.core.Vector3D.create(0, 0, -0.06); tbm.transform(low, tr)
    tbm.booleanOperation(shell, low, adsk.fusion.BooleanTypes.DifferenceBooleanType); tbm.booleanOperation(ind, shell, adsk.fusion.BooleanTypes.IntersectionBooleanType)
    add(ind)
    bf = c.features.baseFeatures.add(); bf.startEdit(); c.bRepBodies.add(acc[0], bf).name = 'detail tool'; bf.finishEdit(); bf.name = 'Knob detail tool'
    tools = adsk.core.ObjectCollection.create(); [tools.add(b) for b in bf.bodies]
    ci = c.features.combineFeatures.createInput(kb, tools); ci.operation = adsk.fusion.FeatureOperations.CutFeatureOperation; ci.isKeepToolBodies = False
    c.features.combineFeatures.add(ci).name = 'Ribs, dimple, rim and indicator'
    g = {}; exec(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'sketch_helper.py'), encoding='utf-8').read(), g)
    VS = adsk.core.ValueInput.createByString
    for n, e, k in (('KnobGrip', '5.8 mm', 'Knob: diameter between the 3 round grip ribs, shaft is 5.95 to 6.00; smaller = tighter'), ('KnobFlatGrip', '1.35 mm', 'Knob: grip ribs on the flat, from the axis; shaft is 1.40 to 1.50'), ('KnobFlat', '1.6 mm', 'Knob: flat of the bore, from the axis'), ('KnobRib', '1.6 mm', 'Knob: grip rib diameter')):
        if not d.userParameters.itemByName(n): d.userParameters.add(n, VS(e), 'mm', k)
    kb = c.bRepBodies.itemByName('Knob'); Sk, JOIN = g['Sk'], g['JOIN']
    Sk(c, 'xy', 'Bore flat').rect('-3.3 mm', '3.3 mm', 'KnobFlat', '3.6 mm').ext('7.5 mm', '4.8 mm', JOIN, 'Bore flat', kb)
    for i, a in enumerate((-90, 5, 175)):
        R = '(KnobGrip / 2 + KnobRib / 2)'
        Sk(c, 'xy', 'Grip rib %d' % (i+1)).circle('0 mm' if a == -90 else '%s * cos(%d deg)' % (R, a), '%s * sin(%d deg)' % (R, a), 'KnobRib').ext('7.5 mm', '4.8 mm', JOIN, 'Grip rib %d' % (i+1), c.bRepBodies.itemByName('Knob'))
    for i, x in enumerate(('-1.3 mm', '1.3 mm')):
        Sk(c, 'xy', 'Flat rib %d' % (i+1)).circle(x, 'KnobFlatGrip + KnobRib / 2', 'KnobRib').ext('7.5 mm', '4.8 mm', JOIN, 'Flat rib %d' % (i+1), c.bRepBodies.itemByName('Knob'))
    kb = c.bRepBodies.itemByName('Knob'); kb.material = mat; kb.appearance = look
    M = adsk.core.Matrix3D.create(); M.setWithArray([1,0,0,KX/10, 0,0,-1,KY0/10, 0,1,0,KZ/10, 0,0,0,1])
    prox = [x for x in mcOcc.childOccurrences if x.component.name == 'Knob'][0]; prox.transform2 = M
    if d.snapshots.hasPendingSnapshot: d.snapshots.add()
    d.computeAll()
    kbw = [b for x in r.allOccurrences if x.fullPathName == 'Main Case:1+' + prox.name for b in x.bRepBodies][0]
    x = kbw.boundingBox
    print('KNOB: height %.2f, gap %.2f (travel %.1f + 0.5), one body, lumps %d, vol %.2f cm3, world Y %.2f..%.2f' % (HGT, GAP, TRAVEL, kbw.lumps.count, kbw.volume, x.maxPoint.y*10, x.minPoint.y*10))
    def clashes(shift):
        t0 = tbm.copy(kbw); m2 = adsk.core.Matrix3D.create(); m2.translation = adsk.core.Vector3D.create(0, shift/10, 0); tbm.transform(t0, m2)
        hits = {}
        for o2 in r.allOccurrences:
            p = o2.fullPathName
            if not p.startswith('Main Case:1+') or p.split('+')[1].startswith('Knob'): continue
            for b in o2.bRepBodies:
                if not b.boundingBox.intersects(kbw.boundingBox) and shift == 0: continue
                t = tbm.copy(t0); tbm.booleanOperation(t, tbm.copy(b), adsk.fusion.BooleanTypes.IntersectionBooleanType)
                if t.volume*1000 > 0.01: k = o2.name.split('~')[0][:20]; hits[k] = round(hits.get(k, 0) + t.volume*1000, 2)
        return hits
    print('not healthy:', [f.name for f in list(c.features.revolveFeatures)+list(c.features.extrudeFeatures)+list(c.features.combineFeatures) if f.healthState != 0] or 'none')
