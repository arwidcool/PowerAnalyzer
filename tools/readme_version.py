"""Puts the versions from the sources into README.md: the badges, the version line and What's new.

    python tools/readme_version.py          write
    python tools/readme_version.py check    exit 1 when the README is behind

App: app/ui/package.json and app/ui/src/state/whatsnew.ts. Boards: firmware/*/include/board_info.h.
"""
import json
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BRAND = ROOT / 'docs/readme/brand'


def fw(folder):
    text = (ROOT / 'firmware' / folder / 'include/board_info.h').read_text(encoding='utf-8')
    return '.'.join(re.search(rf'#define FW_VERSION_{k}\s+(\d+)', text).group(1) for k in ('MAJOR', 'MINOR', 'PATCH'))


def news():
    text = (ROOT / 'app/ui/src/state/whatsnew.ts').read_text(encoding='utf-8').split('export const NEWS', 1)[1].split('\n];', 1)[0]
    out = []
    for block in re.split(r"\{ version: '", text)[1:]:
        items = re.findall(r"title: '((?:[^'\\]|\\.)*)', line: '((?:[^'\\]|\\.)*)'", block)
        out.append((block.split("'", 1)[0], [tuple(s.replace("\\'", "'") for s in i) for i in items]))
    return out


def number(v):
    return tuple(int(n) for n in v.split('.'))


def blocks():
    app = json.loads((ROOT / 'app/ui/package.json').read_text(encoding='utf-8'))['version']
    main, panel = fw('main-h417'), fw('front-panel-v203')
    entries = [n for n in news() if number(n[0]) <= number(app)]
    line = lambda n: f'**{n[0]}.** ' + ' '.join(f'**{t}**: {s}' for t, s in n[1])
    new = ' '.join(f'**{t}**: {s}' for t, s in entries[0][1]) if entries[0][0] == app else ''
    version = f"**Version {app}**, with main board {main} and front panel {panel}. {new} [All changes](#whats-new)".replace('  ', ' ')
    whats = '\n\n'.join(line(n) for n in entries[:4]) + '\n\n<details>\n<summary>Earlier versions</summary>\n\n' + '\n\n'.join(line(n) for n in entries[4:]) + '\n\n</details>'
    return {'version': version, 'news': whats}


def main():
    check = sys.argv[1:] == ['check']
    path = ROOT / 'README.md'
    old = path.read_bytes().decode('utf-8')
    text = old.replace('\r\n', '\n')
    for name, body in blocks().items():
        text, n = re.subn(rf'(<!-- {name} -->\n).*?(\n<!-- /{name} -->)', lambda m: m[1] + body + m[2], text, flags=re.S)
        if n != 1:
            sys.exit(f'README.md: the marks of "{name}" are missing')
    before = {p.name: p.read_bytes().replace(b'\r\n', b'\n') for p in BRAND.glob('badge-*.svg')}
    if check:
        app = json.loads((ROOT / 'app/ui/package.json').read_text(encoding='utf-8'))['version']
        want = {'badge-version.svg': app, 'badge-main-firmware.svg': fw('main-h417'), 'badge-panel-firmware.svg': fw('front-panel-v203')}
        behind = [k for k, v in want.items() if f': {v}</title>'.encode() not in before.get(k, b'')]
        if text != old.replace('\r\n', '\n'):
            behind.append('README.md')
        print('behind: ' + ', '.join(behind) if behind else 'README is up to date')
        sys.exit(1 if behind else 0)
    path.write_bytes(text.replace('\n', '\r\n').encode('utf-8') if '\r\n' in old else text.encode('utf-8'))
    subprocess.run([sys.executable, str(BRAND / 'make_brand.py')], check=True)


if __name__ == '__main__':
    main()
