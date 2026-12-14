"""Build the S4 CV-loop / range-oscillation fix report (ARS-SMU-CV-001) with the shared front-panel builder.

Run (from anywhere):  python PowerAnalyzer/tools/build_s4_report.py
Output: reports/BetterSPICE_PowerAnalyzer_CV-Loop-Range-Oscillation-Fix.html + .pdf

Does not edit the builder. It adds, around it:
  - markdown images (![caption](path)) resolved against the markdown folder, embedded, shown as figures
  - baked marketing/page-dots.jpg instead of the CSS dot grid + mask (that froze PDF viewers)
  - static JetBrains Mono TTFs from marketing/fonts (the Google variable font prints as Type 3)
  - the cover date (the builder hard-codes 2026-11-17)
Fill the TBD fields in ENTRY (kicker, sub, heroes) when the report is final.
"""
import base64, datetime, importlib.util, os, re, subprocess, sys, types

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))            # SMU project root
BUILDER = os.path.join(ROOT, "front-panel", "tools", "fp_report_build.py")
MD_DIR = os.path.join(ROOT, "PowerAnalyzer", "docs", "bringup")
TMP = "D:/BetterSPICE-temp/agents/s4-pdf"
os.makedirs(TMP, exist_ok=True)
os.environ["TEMP"] = TMP                                          # Chrome profile goes to D:

ENTRY = dict(
    src=os.path.join(MD_DIR, "S4-cv-range-fix-report.md"), doc="ARS-SMU-CV-001",
    out="BetterSPICE_PowerAnalyzer_CV-Loop-Range-Oscillation-Fix",
    eyebrow="BETTERSPICE · POWER ANALYZER MAIN BOARD", eyebrow_short="POWER ANALYZER MAIN BOARD",
    title=("CV Loop &amp; ", "Range Oscillation Fix"),
    kicker="Two capacitor changes on existing pads stop the output oscillation <b>in every range, 0 to 1000 uF</b>.",
    sub="The bench sawtooth in LOW and AUTO was reproduced in ngspice with vendor models and traced to the range resistor inside the CV loop. C39 goes to 1 nF and a 3.3 nF to 4.7 nF cap stacks on R45: no wire, no respin.",
    heroes=[("0-1000 uF", "STABLE DUT CAP, ALL RANGES"), ("56 mV", "2.9 A STEP DIP (SPEC 157)"), ("+31 mV", "RANGE-CHANGE GLITCH (SPEC 46)"), ("2 PARTS", "VALUE CHANGE + STACKED CAP")],
    board="MAIN BOARD V1.0", netlist="2026-12-13 EXPORT", pb=True)

spec = importlib.util.spec_from_file_location("fp_report_build", BUILDER)
fpb = importlib.util.module_from_spec(spec)
spec.loader.exec_module(fpb)

# ---- images: <p><img alt=caption src=rel></p> -> embedded figure --------------------------------------------
_fig = [0]
def _img(m):
    alt, src = m.group(1), m.group(2)
    p = src if os.path.isabs(src) else os.path.join(MD_DIR, src)
    if not os.path.exists(p):
        sys.exit("IMAGE NOT FOUND: " + p)
    ext = os.path.splitext(p)[1].lower().lstrip(".").replace("jpg", "jpeg")
    b = base64.b64encode(open(p, "rb").read()).decode()
    _fig[0] += 1
    cap = f'<figcaption><span class="fnum">Fig {_fig[0]}</span>{alt}</figcaption>' if alt else ""
    return f'<figure class="fig"><div class="plate"><img src="data:image/{ext};base64,{b}" alt=""></div>{cap}</figure>'

_body_html = fpb.body_html
def body_html(md_text, pb):
    h, toc = _body_html(md_text, pb)
    h = re.sub(r'<p>\s*<img alt="([^"]*)" src="([^"]+)"\s*/?>\s*</p>', _img, h)
    h = re.sub(r'<img alt="([^"]*)" src="([^"]+)"\s*/?>', _img, h)   # image inside a list or table
    return h, toc
fpb.body_html = body_html

# ---- page-level fixes, applied to the HTML just before Chrome prints it ------------------------------------
def _fix_html(path):
    t = open(path, encoding="utf-8").read()
    t = t.replace("&family=JetBrains+Mono:wght@400;500;700", "")           # no variable font from Google
    fonts = "".join(
        f"@font-face{{font-family:'JetBrains Mono';font-style:normal;font-weight:{w};"
        f"src:url('file:///{ROOT.replace(os.sep, '/')}/marketing/fonts/JetBrainsMono-{n}.ttf') format('truetype');}}"
        for w, n in [(400, "Regular"), (500, "Medium"), (600, "SemiBold"), (700, "Bold"), (800, "ExtraBold")])
    dots = base64.b64encode(open(os.path.join(ROOT, "marketing", "page-dots.jpg"), "rb").read()).decode()
    css = (f"<style>{fonts}"
           f".cover>.dots{{position:absolute;inset:-16mm -15mm;z-index:0;background:#0D0D0D url(data:image/jpeg;base64,{dots}) center/100% 100% no-repeat !important;"
           f"-webkit-mask-image:none !important;mask-image:none !important;}}</style>")
    t = t.replace("</head>", css + "</head>", 1)
    t = t.replace("<b>2026-11-17</b>", f"<b>{datetime.date.today().isoformat()}</b>", 1)
    t = re.sub(r'<p class="wavecap">.*?</p>', '<p class="wavecap">The trace this instrument is built to capture</p>', t, count=1, flags=re.S)  # template caption is off-topic here
    open(path, "w", encoding="utf-8", newline="\n").write(t)

_run = subprocess.run
def run(cmd, **kw):
    for a in cmd:
        if a.startswith("file:///"):
            _fix_html(a[8:])
    return _run(cmd, **kw)
fpb.subprocess = types.SimpleNamespace(run=run, DEVNULL=subprocess.DEVNULL)

if __name__ == "__main__":
    head, banner, wave = fpb.template_parts()
    fpb.build(ENTRY, head, banner, wave)
