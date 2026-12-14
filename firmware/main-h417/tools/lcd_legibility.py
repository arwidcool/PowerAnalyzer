#!/usr/bin/env python
"""Legibility check of the display UI (F25): every text, its size as seen from 50 and 70 cm, contrast, verdict.

  python tools/lcd_legibility.py [--textlog textlog.json] [--svgdir DIR] [--out DIR]

LCD screens: text runs come from the real drawing code (lcdsim --textlog, which logs every Gfx::text/num call).
SVG mockups: font-size, weight, fill and position of every <text>, with glyph metrics read from the Barlow TTFs.
Writes legibility.json (for the board), items.csv and tables.md into --out.
Thresholds and their sources: THRESHOLDS below and reports/F25-legibility-report.md.
"""
import csv
import json
import math
import os
import re
import sys
import xml.etree.ElementTree as ET

PANEL_W_MM, PANEL_H_MM, PANEL_W_PX, PANEL_H_PX = 73.44, 48.96, 480, 320
PITCH = PANEL_W_MM / PANEL_W_PX            # 0.153 mm per pixel
DIST_MM = (500.0, 700.0)                   # 50 cm and 70 cm (design distance)

# Character height in arc minutes (x-height for text with lower case, else capital / digit height).
# Source: BSR/HFES 100-2026 public draft, 4.9.1 [V]: min 16', comfortable 22', <30' for body text,
# footnotes where speed is unimportant 12', low contrast (<3:1) text 30', essential info larger.
# The class mapping and the 30' primary figure are [I] (our choice from that text).
THRESHOLDS = {
    #            hard floor, target (arcmin)
    "primary":   (22.0, 30.0),   # V / I readouts: essential, read first
    "secondary": (16.0, 22.0),   # values: tiles, set values, stats
    "nav":       (16.0, 22.0),   # soft-key and tab labels
    "label":     (12.0, 16.0),   # captions, units, status text (4.9.1 footnote tier)
}
CLASS_NAMES = {"primary": "primary readout", "secondary": "secondary value", "nav": "nav/tab", "label": "label"}
CONTRAST_MIN, CONTRAST_GOOD = 3.0, 4.5     # HFES 100-2026 4.8.3 (3:1) [V]; WCAG 2.1 1.4.3 (4.5:1 normal text) [V]
LOW_CONTRAST_MIN_ARCMIN = 30.0             # HFES 4.9.1: characters under 3:1 need >= 30'
STROKE_PCT = (10.0, 16.0)                  # HFES 4.9.3: stroke 10-16 % of character height, >= 1 px

FONT_DIR = os.path.join(os.environ.get("LOCALAPPDATA", ""), "Microsoft", "Windows", "Fonts")


# ---------- colour ----------
def q8(v8):
    """8-bit value after RGB666 quantisation (top 6 bits kept, widened as the model does)."""
    v6 = v8 >> 2
    return (v6 << 2) | (v6 >> 4)


def rgb565_to_8(c):
    r5, g6, b5 = c >> 11, (c >> 5) & 63, c & 31
    r6, b6 = (r5 << 1) | (r5 >> 4), (b5 << 1) | (b5 >> 4)
    e = lambda v: (v << 2) | (v >> 4)
    return (e(r6), e(g6), e(b6))


def hex_to_8(h):
    h = h.strip().lstrip("#")
    if len(h) == 3:
        h = "".join(ch * 2 for ch in h)
    return tuple(q8(int(h[i:i + 2], 16)) for i in (0, 2, 4))


def lum(rgb):
    def f(v):
        v /= 255.0
        return v / 12.92 if v <= 0.03928 else ((v + 0.055) / 1.055) ** 2.4
    r, g, b = (f(v) for v in rgb)
    return 0.2126 * r + 0.7152 * g + 0.0722 * b


def contrast(a, b):
    la, lb = lum(a), lum(b)
    hi, lo = max(la, lb), min(la, lb)
    return (hi + 0.05) / (lo + 0.05)


def hexs(rgb):
    return "#%02X%02X%02X" % rgb


# ---------- geometry ----------
def arcmin(h_mm, d_mm):
    return math.degrees(2 * math.atan(h_mm / (2 * d_mm))) * 60.0


def mm_for(arc, d_mm):
    return 2 * d_mm * math.tan(math.radians(arc / 60.0) / 2)


# ---------- Barlow metrics (SVG mockups) ----------
class Barlow:
    def __init__(self):
        from fontTools.ttLib import TTFont
        self.f = {}
        for w, name in ((400, "Barlow-Regular.ttf"), (700, "Barlow-Bold.ttf")):
            p = os.path.join(FONT_DIR, name)
            if os.path.exists(p):
                self.f[w] = TTFont(p)
        if not self.f:
            raise SystemExit("lcd_legibility: Barlow TTFs not found in " + FONT_DIR)

    def _font(self, weight):
        return self.f[400] if weight < 550 or 700 not in self.f else self.f[700]

    def _bounds(self, font, ch):
        cmap = font.getBestCmap()
        g = font["glyf"][cmap[ord(ch)]]
        return g.xMin, g.yMin, g.xMax, g.yMax

    def ratios(self, weight):
        """cap, x-height, stem (of 'l') as fractions of the em, weight interpolated 400..700."""
        out = []
        for ws in (400, 700):
            f = self.f.get(ws) or self.f[400]
            upm = f["head"].unitsPerEm
            H = self._bounds(f, "H")
            x = self._bounds(f, "x")
            l = self._bounds(f, "l")
            out.append((H[3] / upm, x[3] / upm, (l[2] - l[0]) / upm))
        t = min(1.0, max(0.0, (weight - 400) / 300.0))
        return tuple(a + (b - a) * t for a, b in zip(out[0], out[1]))

    def advance(self, text, size, weight, spacing):
        f = self._font(weight)
        upm = f["head"].unitsPerEm
        cmap, hm = f.getBestCmap(), f["hmtx"]
        w = 0.0
        for ch in text:
            g = cmap.get(ord(ch))
            w += (hm[g][0] / upm if g else 0.5) * size + spacing
        return w


# ---------- items ----------
def classify(font, text, x, y, w, size_px):
    """font: 'big'|'mid'|'small'|'svg'. size_px: LCD cell height or SVG font-size."""
    if font == "big" or (font == "svg" and size_px >= 40):
        return "primary"
    in_nav = (y >= 292) or (x >= 406 and 22 < y < 292)
    if in_nav:
        return "nav"
    if font == "mid" or (re.search(r"\d", text) and not re.search(r"[A-Z]{3,}", text)):
        return "secondary"   # a value: has digits and no capitalised word ("KELVIN 4-WIRE", "USB3" are labels)
    return "label"


def finish(it):
    """Fill the derived numbers: heights, angles, contrast, verdict, smallest passing sizes."""
    ch = it["char_h_px"]
    it["char_h_mm"] = ch * PITCH
    it["arcmin50"] = arcmin(it["char_h_mm"], DIST_MM[0])
    it["arcmin70"] = arcmin(it["char_h_mm"], DIST_MM[1])
    fg, bg = it["fg_rgb"], it["bg_rgb"]
    it["fg"], it["bg"] = hexs(fg), hexs(bg)
    it["contrast"] = contrast(fg, bg)
    it["stroke_pct"] = 100.0 * it["stroke_px"] / ch if ch else 0.0
    lo, good = THRESHOLDS[it["class"]]
    a = it["arcmin70"]
    c = it["contrast"]
    size_v = "CHANGE" if a < lo else ("MIN" if a < good else "PASS")
    if c < CONTRAST_MIN:
        con_v = "PASS" if a >= LOW_CONTRAST_MIN_ARCMIN else "CHANGE"
        if con_v == "PASS":
            con_v = "MIN"
    else:
        con_v = "MIN" if c < CONTRAST_GOOD else "PASS"
    order = {"PASS": 0, "MIN": 1, "CHANGE": 2}
    it["verdict"] = max(size_v, con_v, key=lambda v: order[v])
    it["size_verdict"], it["contrast_verdict"] = size_v, con_v
    need_lo = mm_for(lo if c >= CONTRAST_MIN else max(lo, LOW_CONTRAST_MIN_ARCMIN), DIST_MM[1]) / PITCH
    need_good = mm_for(good, DIST_MM[1]) / PITCH
    it["need_char_h_px"] = [need_lo, need_good]
    it["need"] = [it["size_for"](need_lo), it["size_for"](need_good)]
    return it


def verdict_at(it, d_mm):
    """Verdict of a finished item at another viewing distance."""
    a = arcmin(it["char_h_mm"], d_mm)
    lo, good = THRESHOLDS[it["class"]]
    sv = 2 if a < lo else (1 if a < good else 0)
    c = it["contrast"]
    if c < CONTRAST_MIN:
        cv = 1 if a >= LOW_CONTRAST_MIN_ARCMIN else 2
    else:
        cv = 1 if c < CONTRAST_GOOD else 0
    return ("PASS", "MIN", "CHANGE")[max(sv, cv)]


def lcd_items(textlog):
    d = json.load(open(textlog))
    fm = d["fonts"]
    out = {}
    for s in d["screens"]:
        items = []
        for r in s["runs"]:
            f = r["font"]
            m = fm[f]
            has_lower = bool(re.search(r"[a-z]", r["s"])) and f == "small"
            base = m["x_h"] if has_lower else m["cap_h"]
            sc = r["scale"]
            it = {
                "src": "lcd", "text": r["s"],
                "font": "%s x%d" % (f, sc) if f == "small" else f,
                "x": r["x"], "y": r["y"], "w": r["w"], "h": r["h"],
                "metric": "x-height" if has_lower else ("digit" if f != "small" else "cap"),
                "char_h_px": base * sc, "stroke_px": m["stroke"] * sc,
                "fg_rgb": rgb565_to_8(r["fg"]), "bg_rgb": rgb565_to_8(r["bg"]),
            }
            it["class"] = classify(f, r["s"], r["x"], r["y"], r["w"], m["cell_h"] * sc)
            if f == "small":
                it["size_for"] = lambda px, b=base: "small x%d" % max(1, math.ceil(px / b - 1e-9))
            else:
                it["size_for"] = lambda px: "digits %d px high" % math.ceil(px - 1e-9)
            items.append(finish(it))
        out[s["screen"]] = {"w": s["w"], "h": s["h"], "items": items}
    return out


def svg_items(path, barlow):
    ns = "{http://www.w3.org/2000/svg}"
    root = ET.parse(path).getroot()
    shapes, items = [], []
    bg_root = (0x0D, 0x0D, 0x0D)

    def walk(e):
        tag = e.tag.replace(ns, "")
        if tag == "rect":
            fill = e.get("fill", "none")
            if fill != "none":
                shapes.append((float(e.get("x", 0)), float(e.get("y", 0)), float(e.get("width", 0)),
                               float(e.get("height", 0)), hex_to_8(fill)))
        elif tag == "text":
            text_item(e)
        for c in e:
            if c.tag.replace(ns, "") != "text":
                walk(c)

    def bg_at(px, py):
        col = bg_root
        for (x, y, w, h, c) in shapes:
            if x <= px <= x + w and y <= py <= y + h:
                col = c
        return col

    def text_item(e):
        fam = e.get("font-family", "")
        size = float(e.get("font-size", 11))
        weight = int(e.get("font-weight", 400))
        fill = e.get("fill", "#FFFFFF")
        sp = float(e.get("letter-spacing", 0))
        anchor = e.get("text-anchor", "start")
        x, y = float(e.get("x", 0)), float(e.get("y", 0))
        segs = [(e.text or "", size, weight, fill, 0.0)]
        for t in e:
            segs.append((t.text or "", float(t.get("font-size", size)), int(t.get("font-weight", weight)),
                         t.get("fill", fill), float(t.get("dx", 0))))
            if t.tail:
                segs.append((t.tail, size, weight, fill, 0.0))
        mono = "Mono" in fam
        total = 0.0
        widths = []
        for (s, sz, wt, fl, dx) in segs:
            w = len(s) * (0.6 * sz + sp) if mono else barlow.advance(s, sz, wt, sp)
            widths.append(w)
            total += w + dx
        cx = x - total if anchor == "end" else (x - total / 2 if anchor == "middle" else x)
        for (s, sz, wt, fl, dx), w in zip(segs, widths):
            cx += dx
            if s.strip():
                cap, xh, stem = barlow.ratios(wt) if not mono else (0.73, 0.55, 0.09)
                has_lower = bool(re.search(r"[a-z]", s))
                chh = (xh if has_lower else cap) * sz
                bg = bg_at(cx + w / 2, y - cap * sz / 2)
                it = {"src": "svg", "text": s.strip(), "font": "%s %g/%d" % ("Mono" if mono else "Barlow", sz, wt),
                      "x": cx, "y": y - cap * sz, "w": w, "h": cap * sz,
                      "metric": "x-height" if has_lower else "cap", "char_h_px": chh,
                      "stroke_px": stem * sz, "fg_rgb": hex_to_8(fl), "bg_rgb": bg}
                it["class"] = classify("svg", s, cx, y, w, sz)
                ratio = xh if has_lower else cap
                it["size_for"] = lambda px, r=ratio, m=mono: "font-size %d px" % math.ceil(px / r - 1e-9)
                items.append(finish(it))
            cx += w

    for e in root:
        walk(e)
    return {"w": int(float(root.get("width", 480))), "h": int(float(root.get("height", 320))), "items": items}


# ---------- output ----------
def group_rows(items):
    g = {}
    for it in items:
        k = (it["class"], it["font"], it["fg"], it["bg"], it["metric"])
        g.setdefault(k, []).append(it)
    order = ["primary", "secondary", "nav", "label"]
    return sorted(g.items(), key=lambda kv: (order.index(kv[0][0]), -kv[1][0]["char_h_px"], kv[0][1]))


def md_table(name, scr):
    lines = ["#### %s" % name, "",
             "| class | font | n | texts | char h px | mm | arcmin 70 cm (50 cm) | contrast | stroke px (%) | verdict | smallest size: floor / target |",
             "|---|---|---|---|---|---|---|---|---|---|---|"]
    for (cls, font, fg, bg, metric), its in group_rows(scr["items"]):
        i0 = its[0]
        texts = "; ".join(dict.fromkeys(x["text"] for x in its))
        if len(texts) > 110:
            texts = texts[:107] + "..."
        lines.append("| %s | %s | %d | %s | %.1f %s | %.2f | %.1f (%.1f) | %.1f:1 %s on %s | %.1f (%.0f%%) | %s | %s / %s |" % (
            CLASS_NAMES[cls], font, len(its), texts.replace("|", "/"), i0["char_h_px"], i0["metric"], i0["char_h_mm"],
            i0["arcmin70"], i0["arcmin50"], i0["contrast"], i0["fg"], i0["bg"], i0["stroke_px"], i0["stroke_pct"],
            i0["verdict"], i0["need"][0], i0["need"][1]))
    lines.append("")
    return "\n".join(lines)


def main(argv):
    here = os.path.dirname(os.path.abspath(__file__))
    textlog = "D:/pio-build/PowerAnalyzer-lcdsim/textlog.json"
    svgdir = os.path.join(here, "..", "..", "..", "..", "front-panel", "08-display-ui")
    out = "D:/pio-build/PowerAnalyzer-lcdsim/legibility"
    a = list(argv)
    while a:
        k = a.pop(0)
        if k == "--textlog": textlog = a.pop(0)
        elif k == "--svgdir": svgdir = a.pop(0)
        elif k == "--out": out = a.pop(0)
        else:
            print(__doc__)
            return 2
    os.makedirs(out, exist_ok=True)
    screens = {}
    for n, s in lcd_items(textlog).items():
        screens["lcd-" + n] = s
    barlow = Barlow()
    svgs = sorted(f for f in os.listdir(svgdir) if re.match(r"SCREEN-0\d-[a-z]+\.svg$", f))
    for f in svgs:
        screens["mock-" + f[len("SCREEN-"):-4]] = svg_items(os.path.join(svgdir, f), barlow)
    # json for the board (drop callables)
    pub = {"panel": {"w_mm": PANEL_W_MM, "h_mm": PANEL_H_MM, "w_px": PANEL_W_PX, "h_px": PANEL_H_PX, "pitch_mm": PITCH},
           "thresholds": {k: {"min": v[0], "target": v[1]} for k, v in THRESHOLDS.items()},
           "contrast": {"min": CONTRAST_MIN, "good": CONTRAST_GOOD}, "lowContrastArcmin": LOW_CONTRAST_MIN_ARCMIN,
           "distances_mm": list(DIST_MM), "screens": {}}
    rows = []
    md = []
    for name, s in screens.items():
        its = []
        for it in s["items"]:
            p = {k: v for k, v in it.items() if k not in ("size_for", "fg_rgb", "bg_rgb")}
            its.append(p)
            rows.append(dict(screen=name, **{k: (round(v, 2) if isinstance(v, float) else v) for k, v in p.items()
                                             if k not in ("src", "need_char_h_px")}))
        pub["screens"][name] = {"w": s["w"], "h": s["h"], "items": its}
        c = {"PASS": 0, "MIN": 0, "CHANGE": 0}
        for it in s["items"]:
            c[it["verdict"]] += 1
        md.append("### %s: %d texts, PASS %d, MIN %d, CHANGE %d\n" % (name, len(s["items"]), c["PASS"], c["MIN"], c["CHANGE"]))
        md.append(md_table(name, s))
        print("%-22s texts %3d  PASS %3d  MIN %3d  CHANGE %3d" % (name, len(s["items"]), c["PASS"], c["MIN"], c["CHANGE"]), flush=True)
    # summary at both distances and the proposals (distinct class + font combinations that are not PASS at 70 cm)
    sm = ["| screen | texts | 70 cm: PASS / MIN / CHANGE | 50 cm: PASS / MIN / CHANGE |", "|---|---|---|---|"]
    for name, s in screens.items():
        cs = []
        for d in DIST_MM[::-1]:
            c = {"PASS": 0, "MIN": 0, "CHANGE": 0}
            for it in s["items"]:
                c[verdict_at(it, d)] += 1
            cs.append("%d / %d / %d" % (c["PASS"], c["MIN"], c["CHANGE"]))
        sm.append("| %s | %d | %s | %s |" % (name, len(s["items"]), cs[0], cs[1]))
    prop = {}
    for name, s in screens.items():
        for it in s["items"]:
            if it["verdict"] == "PASS":
                continue
            k = (name.split("-")[0], it["class"], it["font"], it["metric"])
            e = prop.setdefault(k, {"n": 0, "screens": set(), "ex": [], "it": it})
            e["n"] += 1
            e["screens"].add(name.split("-", 1)[1] if name.startswith("mock") else name)
            if it["text"] not in e["ex"] and len(e["ex"]) < 4:
                e["ex"].append(it["text"])
    pr = ["| source | class | now | metric | texts | arcmin 70 cm | proposed (floor / target) | e.g. |", "|---|---|---|---|---|---|---|---|"]
    order = ["primary", "secondary", "nav", "label"]
    for k in sorted(prop, key=lambda k: (k[0] != "lcd", order.index(k[1]), k[2])):
        e = prop[k]
        i0 = e["it"]
        pr.append("| %s | %s | %s | %s | %d | %.1f | %s / %s | %s |" % (
            "LCD code" if k[0] == "lcd" else "mockups", CLASS_NAMES[k[1]], k[2], k[3], e["n"], i0["arcmin70"],
            i0["need"][0], i0["need"][1], "; ".join(e["ex"]).replace("|", "/")))
    md.insert(0, "### Summary\n\n" + "\n".join(sm) + "\n\n### Too small: what to change\n\n" + "\n".join(pr) + "\n")
    json.dump(pub, open(os.path.join(out, "legibility.json"), "w"), indent=1)
    keys = ["screen", "text", "class", "font", "metric", "char_h_px", "char_h_mm", "arcmin70", "arcmin50", "fg", "bg",
            "contrast", "stroke_px", "stroke_pct", "verdict", "size_verdict", "contrast_verdict", "x", "y", "w", "h"]
    with open(os.path.join(out, "items.csv"), "w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, keys, extrasaction="ignore")
        w.writeheader()
        for r in rows:
            r = dict(r)
            r["need_floor"], r["need_target"] = r.pop("need", ["", ""])
            w.writerow(r)
    open(os.path.join(out, "tables.md"), "w", encoding="utf-8").write("\n".join(md))
    print("wrote", out, flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
