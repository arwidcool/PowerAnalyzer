"""gen_lcd_font.py - writes src/display/Fonts.cpp: the display's 4-bit anti-aliased fonts (F26).

Usage: D:/BetterSPICE-temp/agents/fonts/venv/Scripts/python.exe tools/gen_lcd_font.py [--report FILE.json]
Needs freetype-py, fonttools, brotli (pip). Light glue only: runs when a font changes, never in the build.

Source fonts (SIL OFL 1.1, BetterSPICE Branding/assets/fonts, read in place, never copied):
  Barlow 1.408   barlow/barlow-latin-{500,600,700,800}-normal.woff2
  JetBrains Mono 2.211   jetbrains-mono/jetbrains-mono-latin-500-normal.woff2
The woff2 files are unpacked to TTF in the scratch dir; Delta, Omega and the right arrow are not in the Latin
subsets, so they are built here as outlines from the font's own stem and bar widths (no other source).

Pixel tuning per size:
  em = cap / capHeight, so the cap height is a whole number of pixels; FreeType light autohinting snaps the
  baseline and the x-height to whole pixels.
  per glyph: the outline is stretched horizontally so its width is a whole number of pixels and shifted so its left edge
  is on a pixel boundary; vertical stems of the stem width land on whole pixels.
  digits: the font's own tnum glyphs, one advance for all ten, each centred in it.
Glyph format (Fonts.h): rows of 4-bit alpha, raster order, run-length tokens (alpha << 4) | (run - 1).
"""
import ctypes, io, json, os, sys, math
import freetype
from fontTools.ttLib import TTFont
from fontTools.pens.ttGlyphPen import TTGlyphPen

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "src", "display", "Fonts.cpp")
BRAND = "C:/Users/CIA/Documents/BetterSPICE Branding/assets/fonts/"
SCRATCH = "D:/BetterSPICE-temp/agents/fonts/ttf2/"

ASCII = [c for c in range(32, 127)]
EXTRA = [0xB5, 0xB0, 0xB1, 0xB7, 0xD7, 0x2212, 0x2013, 0x394, 0x3A9, 0x2192]   # micro deg +- dot x minus endash Delta Omega arrow
FULL = ASCII + EXTRA
NUM = [ord(c) for c in " 0123456789.,:+-"] + [0x2212, 0xB0]

PROC = {0x394: "uniProcDelta", 0x3A9: "uniProcOmega", 0x2192: "uniProcArrow"}

MONOSET = ASCII + [0xB5, 0xB0, 0xB1, 0xB7, 0x2212]
# name, source file, em in px (= the CSS font-size of pc/board/home-v2.src.html), charset, c++ identifier, tracking px.
# cap = round(0.70 em), x-height = round(0.51 em). Sizes follow the owner's home mockup v2 and the F25 minimums.
FONTS = [
    ("xl",    "barlow/barlow-latin-700-normal.woff2", 54, NUM,  "kXL", 0),      # primary readout: cap 38
    ("value", "barlow/barlow-latin-600-normal.woff2", 32, FULL, "kValue", 0),  # values, units: cap 22, x-height 16
    ("label", "barlow/barlow-latin-600-normal.woff2", 23, FULL, "kLabel", 1),  # eyebrows, units: cap 16
    ("small", "barlow/barlow-latin-600-normal.woff2", 19, FULL, "kSmall", 0),  # pills, key names, tabs: cap 13
    ("tiny",  "barlow/barlow-latin-600-normal.woff2", 17, FULL, "kTiny", 0),   # key sub-lines: cap 12
    ("mono",  "jetbrains-mono/jetbrains-mono-latin-500-normal.woff2", 30, MONOSET, "kMono", 0),
]
ALIASES = [("kSmallT", "kSmall", 1)]      # same bitmaps, 1 px tracking (key names, tabs)
GAMMA = 0.85              # coverage curve: light text on a dark ground needs a little extra weight (matched to the browser mockup ink)
GAMMA_SMALL = 0.70        # same, for 23 px and below
MONO_CELL = 18          # px per character, mono font


def area(p):
    return 0.5 * sum(p[i][0] * p[(i + 1) % len(p)][1] - p[(i + 1) % len(p)][0] * p[i][1] for i in range(len(p)))


def contour(pen, pts, cw):
    """TrueType outer contours run clockwise (negative signed area, y up)."""
    if (area(pts) < 0) != cw:
        pts = pts[::-1]
    pen.moveTo((round(pts[0][0]), round(pts[0][1])))
    for q in pts[1:]:
        pen.lineTo((round(q[0]), round(q[1])))
    pen.closePath()


def stroke(path, wfun):
    n = len(path)
    L, R = [], []
    for i in range(n):
        a, b = path[max(i - 1, 0)], path[min(i + 1, n - 1)]
        tx, ty = b[0] - a[0], b[1] - a[1]
        m = math.hypot(tx, ty)
        tx, ty = tx / m, ty / m
        w = wfun(tx, ty) / 2
        L.append((path[i][0] - ty * w, path[i][1] + tx * w))
        R.append((path[i][0] + ty * w, path[i][1] - tx * w))
    return L + R[::-1]


def build_procedural(f, mono):
    """Delta, Omega, arrow as outlines. Dimensions come from the font itself."""
    cm = f.getBestCmap()
    gl = f["glyf"]
    ib = gl[cm[ord("I")]]
    s = ib.xMax - ib.xMin                      # vertical stem
    hb = gl[cm[ord("-")]]
    h = hb.yMax - hb.yMin                      # horizontal bar
    ymid = (hb.yMax + hb.yMin) / 2
    cap = f["OS/2"].sCapHeight
    adv = f["hmtx"][cm[ord("0")]][0] if mono else 600
    T = 480 if mono else 580                   # total glyph width
    res = {}
    # Delta: outer triangle, inner triangle shrunk about the incentre by the stroke
    TD = 520 if mono else 660
    x0 = (adv - TD) / 2 if mono else 40
    A, B, C = (x0 + TD / 2, cap), (x0 + TD, 0), (x0, 0)
    a, b, c = math.dist(B, C), math.dist(A, C), math.dist(A, B)
    inc = ((a * A[0] + b * B[0] + c * C[0]) / (a + b + c), (a * A[1] + b * B[1] + c * C[1]) / (a + b + c))
    r = abs(area([A, B, C])) * 2 / (a + b + c)
    k = (r - 0.85 * h) / r
    inner = [(inc[0] + (p[0] - inc[0]) * k, inc[1] + (p[1] - inc[1]) * k) for p in (A, B, C)]
    pen = TTGlyphPen(None)
    contour(pen, [A, B, C], True)
    contour(pen, inner, False)
    res[0x394] = (pen.glyph(), adv if mono else TD + 80)
    # Omega: ring stroke with legs, feet as bars
    Wd = T / 1.22
    ax = (Wd - s) / 2
    ay = 0.40 * cap
    cx = (adv if mono else T + 80) / 2
    cyc = cap - h / 2 - ay
    path = []
    ex = 0.90 * ax
    path.append((cx - ex, h))
    steps = 48
    for i in range(steps + 1):
        ph = math.radians(210 - 240 * i / steps)
        path.append((cx + ax * math.cos(ph), cyc + ay * math.sin(ph)))
    path.append((cx + ex, h))
    pen = TTGlyphPen(None)
    contour(pen, stroke(path, lambda tx, ty: h * tx * tx + s * ty * ty), True)
    fl = s / 2 + 0.17 * Wd
    for sx in (-1, 1):
        contour(pen, [(cx + sx * ex - fl, 0), (cx + sx * ex + fl, 0), (cx + sx * ex + fl, h), (cx + sx * ex - fl, h)], True)
    res[0x3A9] = (pen.glyph(), adv if mono else T + 80)
    # right arrow: bar plus solid head, centred on the minus bar
    ad = adv if mono else T + 80
    xa, xt = (ad - T) / 2 + (0 if mono else 0), (ad + T) / 2
    hw, hl = 0.30 * cap, 0.36 * T
    pts = [(xa, ymid + h / 2), (xt - hl, ymid + h / 2), (xt - hl, ymid + hw), (xt, ymid),
           (xt - hl, ymid - hw), (xt - hl, ymid - h / 2), (xa, ymid - h / 2)]
    pen = TTGlyphPen(None)
    contour(pen, pts, True)
    res[0x2192] = (pen.glyph(), ad)
    return res


def prepare(src, key):
    """woff2 -> TTF in scratch with the built glyphs added. Returns the TTF path and the tnum map."""
    os.makedirs(SCRATCH, exist_ok=True)
    out = SCRATCH + key + ".ttf"
    f = TTFont(BRAND + src)
    f.flavor = None
    mono = "jetbrains" in src
    procs = build_procedural(f, mono)
    order = f.getGlyphOrder()
    for cp, (g, adv) in procs.items():
        name = PROC[cp]
        order = order + [name]
        f.setGlyphOrder(order)
        f["glyf"].glyphs[name] = g
        f["glyf"].glyphOrder = order
        g.recalcBounds(f["glyf"])
        f["hmtx"][name] = (adv, int(g.xMin))
        for t in f["cmap"].tables:
            if t.isUnicode():
                t.cmap[cp] = name
    f["post"].extraNames = []
    f["post"].mapping = {}
    f["post"].formatType = 3.0
    f.save(out)
    tn = {}
    if "GSUB" in f:
        gs = f["GSUB"].table
        idx = set()
        for fr in gs.FeatureList.FeatureRecord:
            if fr.FeatureTag == "tnum":
                idx.update(fr.Feature.LookupListIndex)
        for i in idx:
            for st in gs.LookupList.Lookup[i].SubTable:
                st = getattr(st, "ExtSubTable", st)
                if hasattr(st, "mapping"):
                    tn.update(st.mapping)
    return out, tn, f["head"].unitsPerEm, f["OS/2"].sCapHeight, f.getReverseGlyphMap(), f.getBestCmap(), dict(f["hmtx"].metrics)


def encode(a):
    out, i = [], 0
    while i < len(a):
        v, n = a[i], 1
        while i + n < len(a) and a[i + n] == v and n < 16:
            n += 1
        out.append((v << 4) | (n - 1))
        i += n
    return out


def render_font(name, src, em_css, charset, ident, report):
    gamma = GAMMA if em_css >= 30 else GAMMA_SMALL
    cap_px = int(round(0.7 * em_css))
    key = os.path.basename(src).replace(".woff2", "")
    path, tn, upem, capu, gid, cmap, hm = prepare(src, key)
    mono = "jetbrains" in src
    face = freetype.Face(path)
    em = float(em_css)
    if mono:
        em = MONO_CELL * upem / 600.0
    base = freetype.FT_LOAD_TARGET_LIGHT | freetype.FT_LOAD_FORCE_AUTOHINT
    numeric = set(range(48, 58))
    flags0 = freetype.FT_LOAD_TARGET_LIGHT | freetype.FT_LOAD_FORCE_AUTOHINT

    def hinted(e):
        face.set_char_size(int(round(e * 64)))
        out = []
        for ch in "Hx":
            face.load_glyph(face.get_char_index(ord(ch)), flags0)
            out.append(face.glyph.outline.get_cbox().yMax / 64.0)
        return out

    if not mono:
        # the autohinter rounds the x-height first and scales the caps with it: search the em (within 1.5 %) whose
        # hinted cap and x-height are both whole and equal the design values
        capT, xhT = round(0.70 * em_css), round(0.51 * em_css)
        best = None
        for k in range(-30, 7):
            e = em_css + k * 0.05
            c, xh = hinted(e)
            sc = 4 * abs(c - capT) + 2 * abs(xh - xhT) + abs(k) * 0.01
            if best is None or sc < best[0]:
                best = (sc, e, c, xh)
        em = best[1]
        hinted(em)
        print(f"  {name}: css {em_css} -> em {em:.2f} cap {best[2]} xh {best[3]}", flush=True)
    else:
        hinted(em)

    gnames = {}

    def gindex(cp):
        gname = cmap.get(cp)
        if gname is None:
            return None
        if cp in numeric and gname in tn:
            gname = tn[gname]
        gnames[cp] = gname
        return gid[gname]

    # vertical stem of 'H' at mid height, in px: the whole-pixel stem the stretch aims for
    kxs = 1.0
    if 72 in cmap:
        face.load_glyph(gid[cmap[72]], flags0 | freetype.FT_LOAD_RENDER)
        b = face.glyph.bitmap
        mid = [b.buffer[(b.rows // 4) * b.pitch + c] / 255.0 for c in range(b.width)]
        run, st = 0.0, 0.0
        for v in mid:
            if v > 0.02:
                run += v
            elif run > 0:
                st = run
                break
        else:
            st = run
        if st >= 1.5:
            kxs = max(0.85, min(1.15, round(st) / st))
        print(f"  {name}: H stem {st:.2f} px -> x factor {kxs:.3f}", flush=True)
    entries = []
    digitAdv = None
    stem_px = None
    for cp in sorted(charset):
        gi = gindex(cp)
        if gi is None:
            print(f"  {name}: missing U+{cp:04X}")
            continue
        flags = base | (freetype.FT_LOAD_NO_HINTING if cp in PROC else 0)
        face.set_transform(freetype.Matrix(0x10000, 0, 0, 0x10000), freetype.Vector(0, 0))
        face.load_glyph(gi, flags)
        adv_u = hm[gnames[cp]][0]
        adv = int(round(adv_u * em / upem))
        if mono:
            adv = MONO_CELL
        if cp == 32:
            entries.append((cp, 0, 0, 0, 0, adv, []))
            continue
        cb = face.glyph.outline.get_cbox()
        x0, x1 = cb.xMin / 64.0, cb.xMax / 64.0
        wpx = x1 - x0
        nw = max(1, round(wpx * kxs))
        kx = nw / wpx
        nx0 = x0 * kx
        left = math.floor(nx0 + 0.5)
        dx = left - nx0
        # FreeType skips the autohinter when a transform is set, so: hint at the identity, then stretch the hinted
        # outline ourselves and rasterise it.
        face.load_glyph(gi, flags)
        ol = face.glyph.outline._FT_Outline
        mx = freetype.Matrix(int(round(kx * 0x10000)), 0, 0, 0x10000)
        freetype.FT_Outline_Transform(ctypes.byref(ol), ctypes.byref(mx))
        freetype.FT_Outline_Translate(ctypes.byref(ol), int(round(dx * 64)), 0)
        face.glyph.render(freetype.FT_RENDER_MODE_NORMAL)
        bm = face.glyph.bitmap
        w, h, pitch = bm.width, bm.rows, bm.pitch
        buf = bm.buffer
        al = []
        for r in range(h):
            for c in range(w):
                cov = buf[r * pitch + c] / 255.0
                al.append(int(round(15 * (cov ** gamma))))
        if cp in numeric:
            digitAdv = adv if digitAdv is None else digitAdv
            assert digitAdv == adv, (name, cp, adv, digitAdv)
        entries.append((cp, w, h, face.glyph.bitmap_left, face.glyph.bitmap_top, adv, al))
    # tabular digits: centre every digit in the common advance
    if digitAdv:
        fixed = []
        for e in entries:
            fixed.append(e)
        entries = fixed
    asc = max(e[4] for e in entries)
    desc = max(e[2] - e[4] for e in entries)
    data, glyphs = [], []
    for cp, w, h, bl, bt, adv, al in entries:
        glyphs.append((len(data), w, h, bl, bt, adv))
        data += encode(al)
    assert len(data) < 65536
    info = {"name": name, "ident": ident, "src": src, "cap_px": cap_px, "em": em, "asc": asc, "desc": desc,
            "bytes_data": len(data), "bytes_glyph": 8 * len(glyphs), "bytes_cp": 2 * len(glyphs), "glyphs": len(glyphs),
            "digit_adv": digitAdv}
    report.append(info)
    return entries, glyphs, data, asc, desc, info


def arr(name, typ, vals, per=16):
    s = f"LCD_DATA static const {typ} {name}[{len(vals)}] = {{\n"
    for i in range(0, len(vals), per):
        s += "    " + ", ".join(f"0x{v:02X}" if typ == "uint8_t" else str(v) for v in vals[i:i + per]) + ",\n"
    return s + "};\n"


def main():
    rep = []
    src = ["/* Fonts.cpp - GENERATED by tools/gen_lcd_font.py. Never edit; regenerate.",
           " * 4-bit anti-aliased bitmap fonts, run-length tokens (alpha << 4) | (run - 1), format in Fonts.h.",
           " * Barlow 1.408 (c) 2017 The Barlow Project Authors, JetBrains Mono 2.211 (c) 2020 The JetBrains Mono Project",
           " * Authors. SIL Open Font License 1.1, texts in licenses/. Rasterised and hinted bitmaps are modified versions",
           " * of the Font Software under that licence; neither family declares a Reserved Font Name. */",
           '#include "Fonts.h"', "", "namespace Fonts {", "", "namespace {", ""]
    tail = []
    for name, srcf, emc, cs, ident, trk in FONTS:
        cap = int(round(0.7 * emc)) if 'jetbrains' not in srcf else 22
        entries, glyphs, data, asc, desc, info = render_font(name, srcf, emc, cs, ident, rep)
        n = len(glyphs)
        src.append(arr(f"{ident}Data", "uint8_t", data))
        src.append(arr(f"{ident}Cp", "uint16_t", [e[0] for e in entries]))
        g = ["    {%d, %d, %d, %d, %d, %d}," % (o, w, h, x, y, a) for (o, w, h, x, y, a) in glyphs]
        src.append(f"LCD_DATA static const Glyph {ident}G[{n}] = {{\n" + "\n".join(g) + "\n};\n")
        cap_h = cap
        tail.append(f'LCD_DATA const Font {ident} = {{"{name}", {ident}Data, {ident}G, {ident}Cp, {n}u, {asc}u, {desc}u, {asc + desc}u, '
                    f'{cap_h}u, {info["digit_adv"] or 0}u, {trk}u}};')
        print(f"{name:6s} cap {cap:2d} em {info['em']:.2f} asc {asc} desc {desc} glyphs {n:3d} data {len(data):6d} B"
              f" total {len(data) + 10 * n} B", flush=True)
    for al, base, trk in ALIASES:
        tail.append(f'LCD_DATA const Font {al} = {{{base}.name, {base}.data, {base}.glyph, {base}.cp, {base}.count, {base}.asc, {base}.desc, {base}.h, {base}.cap, {base}.digitAdv, {trk}u}};')
    src.append("}  // namespace\n")
    src += tail
    src.append("\nLCD_DATA const Font *const kAll[] = {" + ", ".join("&" + f[4] for f in FONTS) + "};")
    src.append(f"const uint8_t kAllCount = {len(FONTS)}u;")
    src.append("\n}  // namespace Fonts\n")
    open(OUT, "w", newline="\n").write("\n".join(src))
    tot = sum(i["bytes_data"] + i["bytes_glyph"] + i["bytes_cp"] for i in rep)
    print(f"wrote {OUT}: {tot} B in all", flush=True)
    if "--report" in sys.argv:
        json.dump(rep, open(sys.argv[sys.argv.index("--report") + 1], "w"), indent=1)


if __name__ == "__main__":
    main()
