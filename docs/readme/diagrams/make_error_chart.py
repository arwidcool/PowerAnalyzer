"""Draws ../chart-error-dark.png and -light.png: the current error beside three other instruments, on a log scale.

    python docs/readme/diagrams/make_error_chart.py     needs Playwright with Chromium

Shares of the reading in percent. PowerAnalyzer: measured. At 5 mA two ways of measuring give 0.11 % low and 0.115 % high.
Others: limits worked out from the makers' specifications.
"""
import base64
import math
from pathlib import Path

from playwright.sync_api import sync_playwright

HERE = Path(__file__).resolve().parent
FONTS = HERE.parents[2] / 'app/ui/src/assets/fonts'
# current, PowerAnalyzer, Otii Arc Pro, Joulescope JS320, Nordic PPK2
ROWS = [('300 µA', 0.067, 0.117, 0.417, 12), ('5 mA', 0.12, 0.1, 0.35, 12), ('100 mA', 0.04, 0.25, 0.3, 20), ('1 A', 0.1, 0.115, 0.3, 20)]
THEME = {'dark': dict(bg='#1A1A1A', t='#FFFFFF', m='#A0A0A0', grid='#333333', o='#8B8B8B', a='#FF6B00'),
         'light': dict(bg='#FFFFFF', t='#1A1A1A', m='#666666', grid='#E6E6E6', o='#7A7A7A', a='#FF6B00')}


def x(p):
    return 246 + 359.5 * math.log10(p / 0.01)


def mark(kind, cx, cy, c):
    bg = f'stroke="{c["bg"]}" stroke-width="6" paint-order="stroke"'
    if kind == 0:
        return f'<circle cx="{cx:.1f}" cy="{cy}" r="11.5" fill="{c["a"]}" {bg}/>'
    if kind == 1:
        return f'<rect x="{cx - 6.5:.1f}" y="{cy - 6.5}" width="13" height="13" fill="{c["o"]}" {bg}/>'
    d = f'M{cx:.1f} {cy - 9.5}l9.5 9.5-9.5 9.5-9.5-9.5z' if kind == 2 else f'M{cx:.1f} {cy - 7}l7.5 13h-15z'
    return f'<path d="{d}" fill="{c["o"]}" {bg}/>'


def svg(c):
    o = [f'<svg xmlns="http://www.w3.org/2000/svg" width="1600" height="757" font-family="Barlow"><rect width="1600" height="757" fill="{c["bg"]}"/>']

    def text(px, py, s, size, fill, weight=400, anchor='start'):
        o.append(f'<text x="{px:.1f}" y="{py}" font-size="{size}" font-weight="{weight}" fill="{fill}" text-anchor="{anchor}">{s}</text>')

    text(56, 93, 'Current error compared', 44, c['t'], 700)
    text(56, 136, 'Error as a share of the reading. Further left is better.', 26, c['m'])
    for px, kind, name in ((246, 0, 'PowerAnalyzer'), (498, 2, 'Joulescope JS320'), (792, 1, 'Otii Arc Pro'), (1030, 3, 'Nordic PPK2')):
        o.append(mark(kind, px, 197, c))
        text(px + 24, 206, name, 25, c['t'] if kind == 0 else c['m'], 700 if kind == 0 else 400)
    for p in (0.01, 0.1, 1, 10):
        o.append(f'<path d="M{x(p):.1f} 241V605" stroke="{c["grid"]}"/>')
        text(x(p), 639, f'{p:g} %', 23, c['m'], 400, 'middle')
    for i, (name, *v) in enumerate(ROWS):
        y = 287 + 90 * i
        text(206, y + 9, name, 27, c['t'], 600, 'end')
        o.append(f'<path d="M{x(min(v)):.1f} {y}H{x(max(v)):.1f}" stroke="{c["o"]}" stroke-width="2"/>')
        o += [mark(k, x(v[k]), y, c) for k in (3, 2, 1, 0)]
        text(x(v[0]), y - 25, f'{v[0]:g} %', 23, c['t'], 600, 'middle')
    text(56, 698, 'PowerAnalyzer: measured on one unit after calibration, at the nearest measured points. Others: limits worked out from the makers’ specifications.', 21, c['m'])
    return ''.join(o) + '</svg>'


def face(w):
    f = next(FONTS.glob(f'barlow-latin-{w}-normal*.woff2'))
    return f'@font-face{{font-family:Barlow;font-weight:{w};src:url(data:font/woff2;base64,{base64.b64encode(f.read_bytes()).decode()})}}'


def main():
    css = ''.join(face(w) for w in (400, 600, 700))
    with sync_playwright() as p:
        b = p.chromium.launch()
        page = b.new_page(viewport={'width': 1600, 'height': 757})
        for name, c in THEME.items():
            page.set_content(f'<style>{css}body{{margin:0}}svg{{display:block}}</style>{svg(c)}')
            page.evaluate('document.fonts.ready')
            page.wait_for_timeout(300)
            page.screenshot(path=str(HERE.parent / f'chart-error-{name}.png'))
        b.close()


if __name__ == '__main__':
    main()
