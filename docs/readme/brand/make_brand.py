"""Artwork for the GitHub READMEs: banner, wordmarks, badges, buttons, divider and the standalone symbol.

Run from the repository: python docs/readme/brand/make_brand.py   (writes the .svg files next to this script)
Needs fontTools and brotli. Letters are Barlow from app/ui/src/assets/fonts, converted to outlines, so GitHub shows the
right font. Ground #0D0D0D, one accent #FF6B00, hairlines, no shadows, no gradients. Versions are read from the sources.
"""
import os
import re

from fontTools.misc.transform import Transform
from fontTools.pens.svgPathPen import SVGPathPen
from fontTools.pens.transformPen import TransformPen
from fontTools.ttLib import TTFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, '..', '..', '..')
FONTS = os.path.join(ROOT, 'app', 'ui', 'src', 'assets', 'fonts')
ORANGE, GROUND, TEXT, DIM, SOFT = '#FF6B00', '#0D0D0D', '#F2F2F2', '#8C8C8C', '#C8C8C8'
LINE = '#262626'   # hairline on the ground
EDGE = '#3D444D'   # card edge that reads on GitHub's dark (#0D1117) and light page


def num(v):
    s = f'{v:.2f}'.rstrip('0').rstrip('.')
    return '0' if s in ('-0', '') else s


class Face:
    def __init__(self, weight):
        self.font = TTFont(os.path.join(FONTS, f'barlow-latin-{weight}-normal.woff2'))
        self.upm = self.font['head'].unitsPerEm
        self.cap = self.font['OS/2'].sCapHeight
        self.gs = self.font.getGlyphSet()
        self.cmap = self.font.getBestCmap()
        self.hmtx = self.font['hmtx']


FACES = {w: Face(w) for w in (500, 600, 700, 800)}


def run(weight, text, cap, x, baseline, track=0.0):
    """Outline `text` with cap height `cap` at (x, baseline). Returns (path d, width)."""
    f = FACES[weight]
    k = cap / f.cap
    t = track * f.upm * k
    out, cur = [], x
    for ch in text:
        glyph = f.cmap[ord(ch)]
        if ch != ' ':
            pen = SVGPathPen(f.gs, ntos=num)
            f.gs[glyph].draw(TransformPen(pen, Transform(k, 0, 0, -k, cur, baseline)))
            out.append(pen.getCommands())
        cur += f.hmtx[glyph][0] * k + t
    return ' '.join(out), cur - x - t


def width(weight, text, cap, track=0.0):
    return run(weight, text, cap, 0, 0, track)[1]


def write(name, w, h, title, body):
    svg = (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {num(w)} {num(h)}" width="{num(w)}" height="{num(h)}" '
           f'role="img" aria-label="{title}">\n<title>{title}</title>\n{body}\n</svg>\n')
    with open(os.path.join(HERE, name), 'w', encoding='utf-8', newline='\n') as fh:
        fh.write(svg)
    print('wrote', name, flush=True)


def wordmark(x, baseline, cap, ink):
    """Power in the text colour, Analyzer in the accent. Returns (svg, width)."""
    track = -0.012
    d1, w1 = run(800, 'Power', cap, x, baseline, track)
    gap = track * 1000 * cap / 700
    d2, w2 = run(800, 'Analyzer', cap, x + w1 + gap, baseline, track)
    return f'<path d="{d1}" fill="{ink}"/><path d="{d2}" fill="{ORANGE}"/>', w1 + gap + w2


def wordmark_width(cap):
    return wordmark(0, 0, cap, TEXT)[1]


# ---- banner: wordmark, tagline and a drawn current trace (decoration, not a recording) ---------------------------
def banner():
    W, H = 1280, 360
    cap = 92
    wm, ww = wordmark((W - wordmark_width(cap)) / 2, 166, cap, TEXT)
    tag, tc = 'SOURCE, MEASURE, STREAM', 17
    tw = width(600, tag, tc, 0.3)
    dt, _ = run(600, tag, tc, (W - tw) / 2, 214, 0.3)
    base = 318
    # sleep, a radio burst, sleep, a longer active phase, sleep
    pts = [(40, base), (196, base), (196, 276), (206, 276), (206, 300), (222, 300), (222, 262), (232, 262), (232, base),
           (428, base), (428, 292), (492, 292), (492, 270), (500, 270), (500, 292), (548, 292), (548, base), (742, base),
           (742, 252), (750, 252), (750, 288), (766, 288), (766, 258), (774, 258), (774, 288), (790, 288), (790, 264),
           (798, 264), (798, base), (990, base), (990, 296), (1086, 296), (1086, base), (1240, base)]
    trace = 'M' + ' L'.join(f'{x} {y}' for x, y in pts)
    grid = ''.join(f'M{x} 248 V332 ' for x in range(40, W - 39, 120)) + 'M40 248 H1240 M40 290 H1240 M40 332 H1240'
    bar = f'<rect x="{num(W / 2 - 40)}" y="40" width="80" height="6" fill="{ORANGE}"/>'
    write('poweranalyzer-banner.svg', W, H, 'PowerAnalyzer: source, measure, stream',
          f'<rect x="0.5" y="0.5" width="{W - 1}" height="{H - 1}" rx="2" fill="{GROUND}" stroke="{EDGE}"/>\n'
          f'<path d="{grid}" stroke="{LINE}" stroke-width="1" fill="none"/>\n'
          f'{bar}\n{wm}\n<path d="{dt}" fill="{DIM}"/>\n'
          f'<path d="{trace}" stroke="{ORANGE}" stroke-width="2.5" fill="none" stroke-linejoin="miter"/>')


def wordmarks():
    cap = 70
    ww = wordmark_width(cap)
    for name, ink in (('poweranalyzer-wordmark-on-dark.svg', TEXT), ('poweranalyzer-wordmark-on-light.svg', GROUND)):
        wm, _ = wordmark(2, 74, cap, ink)   # descender of y reaches below the baseline
        write(name, ww + 4, 96, 'PowerAnalyzer', wm)


# ---- badges ------------------------------------------------------------------------------------------------------
def badge(name, label, value):
    h, pad, cap = 26, 10, 8.4
    wl = width(600, label, cap, 0.08) + 2 * pad
    wv = width(700, value, cap, 0.04) + 2 * pad
    W = round(wl + wv)
    base = h / 2 + cap / 2
    dl, _ = run(600, label, cap, pad, base, 0.08)
    dv, _ = run(700, value, cap, wl + pad, base, 0.04)
    write(name, W, h, f'{label.lower()}: {value}',
          f'<rect width="{W}" height="{h}" rx="2" fill="#161616"/>\n'
          f'<rect x="{num(wl)}" width="{num(W - wl)}" height="{h}" fill="{ORANGE}"/>\n'
          f'<rect x="0.5" y="0.5" width="{W - 1}" height="{h - 1}" rx="2" fill="none" stroke="{EDGE}"/>\n'
          f'<path d="{dl}" fill="{SOFT}"/>\n<path d="{dv}" fill="{GROUND}"/>')


def button(name, text, filled, icon):
    h, cap = 44, 11
    tw = width(700, text, cap, 0.12)
    W = round(tw + 16 + 12 + 2 * 22)
    d, _ = run(700, text, cap, 22 + 16 + 12, h / 2 + cap / 2, 0.12)
    ground, ink, mark = (ORANGE, GROUND, GROUND) if filled else (GROUND, TEXT, ORANGE)
    x, y = 22, h / 2 - 8
    shapes = {
        'download': f'M{x + 8} {y} V{y + 10} M{x + 3} {y + 6} L{x + 8} {y + 11} L{x + 13} {y + 6} M{x} {y + 15} H{x + 16}',
        'book': f'M{x + 8} {y + 3} L{x + 1} {y + 1} V{y + 13} L{x + 8} {y + 15} L{x + 15} {y + 13} V{y + 1} L{x + 8} {y + 3} V{y + 15}',
    }
    edge = ORANGE
    write(name, W, h, text.capitalize(),
          f'<rect x="0.5" y="0.5" width="{W - 1}" height="{h - 1}" rx="2" fill="{ground}" stroke="{edge}"/>\n'
          f'<path d="{shapes[icon]}" stroke="{mark}" stroke-width="2" fill="none"/>\n<path d="{d}" fill="{ink}"/>')


def divider():
    W, H, m = 1280, 24, 12
    x = 600
    pts = f'M0 {m} H{x} V5 H{x + 12} V{m} H{x + 30} V2 H{x + 42} V{m} H{x + 66} V7 H{x + 80} V{m} H{W}'
    write('divider.svg', W, H, 'divider', f'<path d="{pts}" stroke="{ORANGE}" stroke-width="1.5" fill="none"/>')


# ---- symbol 9A (marketing/logo/sym9.py): the block with the bar graph cut out, used on the standalone case -------
def symbol():
    bars = ''.join(f'<rect x="{num((i - 2) * 19.5 - 6)}" y="{40 - h}" width="12" height="{h}" fill="#000"/>'
                   for i, h in enumerate((16, 34, 80, 80, 34)))
    write('symbol-9a.svg', 116, 116, 'PowerAnalyzer standalone symbol',
          f'<mask id="m" maskUnits="userSpaceOnUse" x="0" y="0" width="116" height="116"><g transform="translate(58 58)">'
          f'<rect x="-58" y="-58" width="116" height="116" rx="16" fill="#fff"/>{bars}</g></mask>\n'
          f'<rect width="116" height="116" fill="{ORANGE}" mask="url(#m)"/>')


# ---- figures from the sources ------------------------------------------------------------------------------------
def read(*parts):
    with open(os.path.join(ROOT, *parts), encoding='utf-8') as fh:
        return fh.read()


def fw_version(folder):
    text = read('firmware', folder, 'include', 'board_info.h')
    return '.'.join(re.search(rf'#define FW_VERSION_{k}\s+(\d+)', text).group(1) for k in ('MAJOR', 'MINOR', 'PATCH'))


def main():
    banner()
    wordmarks()
    badge('badge-version.svg', 'VERSION', re.search(r'"version": "([\d.]+)"', read('app', 'ui', 'package.json')).group(1))
    badge('badge-main-firmware.svg', 'MAIN BOARD', fw_version('main-h417'))
    badge('badge-panel-firmware.svg', 'FRONT PANEL', fw_version('front-panel-v203'))
    badge('badge-sample-rate.svg', 'CURRENT', '800 kSPS')
    badge('badge-app.svg', 'APP RUNS IN', 'Your browser')
    badge('badge-resolution.svg', 'RESOLUTION', '5 nA')
    badge('badge-output.svg', 'OUTPUT', '0 to 15 V · 3 A')
    button('button-download.svg', 'DOWNLOAD POWERANALYZER', True, 'download')
    button('button-manual.svg', 'OPEN THE MANUAL', False, 'book')
    divider()
    symbol()


if __name__ == '__main__':
    main()
