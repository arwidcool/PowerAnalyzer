"""Builds rework-guide.html: images and fonts embedded."""
import os, re, base64, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import gfig
subprocess_ok = os.system(f'python "{os.path.join(HERE,"doc.py")}"') == 0
src = open(os.path.join(HERE, 'index.src.html'), encoding='utf-8').read()
def b64(p, mime): return f'data:{mime};base64,' + base64.b64encode(open(p, 'rb').read()).decode()
img = os.path.join(HERE, 'img')
defs = ''
for k, (xa, xb, yt, yb) in gfig.REG.items():
    defs += f'<image id="img-{k}" href="{b64(os.path.join(img,k+".jpg"),"image/jpeg")}" x="{xa}" y="{-yt}" width="{xb-xa}" height="{yt-yb}"/>'
defs += '<marker id="arr" markerWidth="6" markerHeight="6" refX="5" refY="3" orient="auto"><path d="M0,0 L6,3 L0,6 z" fill="context-stroke"/></marker>'
src = src.replace('<main>', f'<svg width="0" height="0" style="position:absolute"><defs>{defs}</defs></svg><main>', 1)
src = re.sub(r'src="img/([^"]+\.png)"', lambda m: 'src="' + b64(os.path.join(img, m.group(1)), 'image/png') + '"', src)
rep = os.path.join(HERE, '..', 'overnight-12-14', 'report.html')
css = ''
if os.path.exists(rep):
    t = open(rep, encoding='utf-8').read()
    css = ''.join(re.findall(r'@font-face\s*\{[^}]*\}', t))
if not css:
    css = ''
src = src.replace('/*FONTS*/', css)
open(os.path.join(HERE, 'rework-guide.html'), 'w', encoding='utf-8').write(src)
print('built', len(src) // 1024, 'KB', 'fontfaces', css.count('@font-face'))
