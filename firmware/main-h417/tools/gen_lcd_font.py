"""gen_lcd_font.py - writes sdcard/FONTS.BIN: the display's 4-bit anti-aliased fonts (F26), as a font pack.

The pack goes in the SD card root. The V3F loads it at boot (src/v3f/SdFonts.cpp); lcdsim loads the same file.
No font is in either flash image (owner, 2026-12-14). Pack layout: src/display/FontPack.cpp.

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
Glyph format (src/display/Fonts.h): rows of 4-bit alpha, raster order, run-length tokens (alpha << 4) | (run - 1).
"""
import ctypes, io, json, os, struct, sys, math, zlib
import freetype
from fontTools.ttLib import TTFont
from fontTools.pens.ttGlyphPen import TTGlyphPen

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "sdcard", "FONTS.BIN")   # copy to the SD card root
BRAND = os.path.join(ROOT, "..", "..", "app", "ui", "src", "assets", "fonts", "")   # the fonts the app ships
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
# kSmallT (kSmall with 1 px tracking) is made by the loader, src/display/FontPack.cpp: no extra bytes in the pack.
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
    f = TTFont(BRAND + os.path.basename(src))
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


# Font pack FONTS.BIN, little-endian, read by src/display/FontPack.cpp (layout there). The SD card root holds it.
PACK_MAGIC = b"PAFN"
PACK_VERSION = 1
PACK_HDR = 16          # magic, u16 version, u16 fonts, u32 file bytes, u32 crc32 of bytes 16..end
PACK_DIR = 32          # per font: name[8], u16 count, u8 asc desc h cap digitAdv track, u32 cp, glyph, data, dataLen


def pack(fonts):
    """fonts: (name, asc, desc, cap, digitAdv, track, entries, glyphs, data). Returns the file bytes."""
    n = len(fonts)
    body = bytearray()
    dirs = []
    base = PACK_HDR + PACK_DIR * n
    for name, asc, desc, cap, dadv, trk, entries, glyphs, data in fonts:
        while (base + len(body)) % 4:
            body.append(0)
        off_cp = base + len(body)
        for e in entries:
            body += struct.pack("<H", e[0])
        while (base + len(body)) % 4:
            body.append(0)
        off_g = base + len(body)
        for (o, w, h, x, y, a) in glyphs:
            body += struct.pack("<HBBbbBB", o, w, h, x, y, a, 0)   # = struct Fonts::Glyph, 8 bytes
        off_d = base + len(body)
        body += bytes(data)
        nm = name.encode("ascii")
        assert len(nm) < 8
        dirs.append(struct.pack("<8sHBBBBBBIIII", nm, len(glyphs), asc, desc, asc + desc, cap, dadv, trk,
                                off_cp, off_g, off_d, len(data)))
    rest = b"".join(dirs) + bytes(body)
    total = PACK_HDR + len(rest)
    hdr = PACK_MAGIC + struct.pack("<HHII", PACK_VERSION, n, total, zlib.crc32(rest) & 0xFFFFFFFF)
    return hdr + rest


def main():
    rep = []
    fonts = []
    for name, srcf, emc, cs, ident, trk in FONTS:
        cap = int(round(0.7 * emc)) if 'jetbrains' not in srcf else 22
        entries, glyphs, data, asc, desc, info = render_font(name, srcf, emc, cs, ident, rep)
        n = len(glyphs)
        fonts.append((name, asc, desc, cap, info["digit_adv"] or 0, trk, entries, glyphs, data))
        print(f"{name:6s} cap {cap:2d} em {info['em']:.2f} asc {asc} desc {desc} glyphs {n:3d} data {len(data):6d} B"
              f" total {len(data) + 10 * n} B", flush=True)
    blob = pack(fonts)
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    open(OUT, "wb").write(blob)
    print(f"wrote {OUT}: {len(blob)} B, crc32 {zlib.crc32(blob[PACK_HDR:]) & 0xFFFFFFFF:08x}", flush=True)
    if "--report" in sys.argv:
        json.dump(rep, open(sys.argv[sys.argv.index("--report") + 1], "w"), indent=1)


if __name__ == "__main__":
    main()
