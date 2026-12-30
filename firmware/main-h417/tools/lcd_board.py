#!/usr/bin/env python
"""Put every rendered LCD screen on the ui-mockup screen board.

  python tools/lcd_board.py [PNG_DIR] [BOARD_DIR] [--serve]

Also the 8 UI-spec mockups (front-panel/08-display-ui) and, per screen, <name>.real.html: the screen at true
physical size on the owner's monitor with the legibility overlay (needs tools/lcd_legibility.py output).
Defaults: PNG_DIR = D:/pio-build/PowerAnalyzer-lcdsim/screens, BOARD_DIR = pc/board.
One page per PNG (the render at 2x, pixel-exact), one <name>.snap.json, then snap.mjs takes
each screen. --serve starts the board on http://localhost:5197/ (notes layer, name powera-lcd).
Retake after a code change:  lcdsim --all --outdir <PNG_DIR>  then  lcd_board.py --why "Your note N: ..."
"""
import glob
import json
import os
import shutil
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
NOTES = os.path.expanduser("~/.claude/tools/ui-notes")
PUP = os.path.expanduser("~/Documents/BetterSPICE/ui/node_modules")
SCALE = 2

PAGE = """<!doctype html><html><head><meta charset="utf-8"><title>{title}</title>
<style>html,body{{margin:0;background:#1b1d22;color:#d8dbe2;font:14px Segoe UI,Arial,sans-serif}}
main{{padding:24px}}h1{{font-size:18px;margin:0 0 4px}}p{{margin:0 0 16px;color:#8d93a0}}
img{{display:block;width:{w}px;height:{h}px;image-rendering:pixelated;border:1px solid #3a3e48}}</style></head>
<body><main><h1>{title}</h1><p>{note}</p><img src="{src}" alt="{title}"></main></body></html>
"""


def png_size(p):
    d = open(p, "rb").read(24)
    return struct.unpack(">II", d[16:24])


def mock_screens(svgdir):
    """SVG mockups: the 2x PNG next to each SVG, box-filtered to the panel's 480x320."""
    from PIL import Image
    out = []
    for f in sorted(glob.glob(os.path.join(svgdir, "SCREEN-0?-*.png"))):
        base = os.path.basename(f)
        if "annotated" in base:
            continue
        name = "mock-" + base[len("SCREEN-"):-4]
        im = Image.open(f).convert("RGB")
        if im.size != (480, 320):
            im = im.resize((480, 320), Image.BOX)
        tmp = os.path.join(os.environ.get("TEMP", "."), name + ".png")
        im.save(tmp)
        out.append((name, tmp))
    return out


def counts(items, dist=700):
    c = {"PASS": 0, "MIN": 0, "CHANGE": 0}
    for it in items:
        c[it["verdict"]] += 1
    return c


def main(argv):
    serve = "--serve" in argv
    why = None
    if "--why" in argv:
        i = argv.index("--why")
        why = argv[i + 1]
        del argv[i:i + 2]
    args = [a for a in argv if not a.startswith("--")]
    pngs = args[0] if args else "D:/pio-build/PowerAnalyzer-lcdsim/screens"
    board = os.path.abspath(args[1] if len(args) > 1 else os.path.join(ROOT, "pc", "board"))
    leg_path = "D:/pio-build/PowerAnalyzer-lcdsim/legibility/legibility.json"
    svgdir = os.path.join(ROOT, "..", "..", "..", "front-panel", "08-display-ui")
    img_dir = os.path.join(board, "img")
    os.makedirs(img_dir, exist_ok=True)
    files = [("lcd-" + os.path.splitext(os.path.basename(f))[0], f) for f in sorted(glob.glob(os.path.join(pngs, "*.png")))]
    if not files:
        print("lcd_board: no PNGs in " + pngs)
        return 1
    leg = json.load(open(leg_path)) if os.path.exists(leg_path) else None
    if leg is None:
        print("lcd_board: no legibility data (run tools/lcd_legibility.py): boards without overlay")
    else:
        files += mock_screens(svgdir)
    tpl = open(os.path.join(HERE, "lcd_real_template.html"), encoding="utf-8").read()
    for name, f in files:
        shutil.copyfile(f, os.path.join(img_dir, name + ".png"))
        w, h = png_size(f)
        sc = leg["screens"].get(name) if leg else None
        note = "%dx%d, %s" % (w, h, "from src/display via lcdsim" if name.startswith("lcd-") else "UI spec mockup, SCREEN-%s (SVG, raster at 1x)" % name[5:])
        link = ""
        if sc:
            c = counts(sc["items"])
            note += " | at 70 cm: %d texts, %d meet target, %d at floor, %d too small" % (len(sc["items"]), c["PASS"], c["MIN"], c["CHANGE"])
            link = ' <a style="color:#7fb6ff" href="%s.real.html">true size + legibility overlay</a>' % name
            sub = {k: v for k, v in leg.items() if k != "screens"}
            sub["screens"] = {name: sc}
            page = tpl.replace("__NAME__", name).replace("__DESC__", note + ".").replace("__IMG__", "img/" + name + ".png") \
                .replace("__KEY__", name).replace("__DATA__", json.dumps(sub))
            with open(os.path.join(board, name + ".real.html"), "w", encoding="utf-8") as o:
                o.write(page)
        # screen page: the render itself, nothing else, so the owner pins notes on the pixels
        with open(os.path.join(board, name + ".src.html"), "w", encoding="utf-8") as o:
            o.write(PAGE.format(title=name, w=w * SCALE, h=h * SCALE, src="img/" + name + ".png", note=note + "." + link))
        spec = {"title": name, "url": "file:///" + os.path.join(board, name + ".src.html").replace("\\", "/"),
                "width": w * SCALE + 80, "height": h * SCALE + 140, "steps": [{"wait": 200}]}
        with open(os.path.join(board, name + ".snap.json"), "w") as o:
            json.dump(spec, o, indent=1)
    env = dict(os.environ, UI_NOTES_PUPPETEER=PUP)
    cmd = ["node", NOTES + "/snap.mjs", "--all", board]
    if why:
        cmd += ["--why", why]
    r = subprocess.run(cmd, env=env, stdin=subprocess.DEVNULL, timeout=600)
    if r.returncode:
        return r.returncode
    print("lcd_board: %d screens in %s" % (len(files), board))
    serve_cmd = ["node", NOTES + "/server.mjs", "--name", "powera-lcd", "--dir", board, "--port", "5197"]
    print("open with: " + " ".join('"%s"' % a if " " in a else a for a in serve_cmd) + "   then http://localhost:5197/")
    if serve:
        subprocess.Popen(serve_cmd)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
