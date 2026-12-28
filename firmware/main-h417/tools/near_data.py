"""near_data.py - the variables next to the global pointer, one list per core (ldscripts/near_<core>.ld).

  python tools/near_data.py <build dir>/main_v5f v5f        and the same with main_v3f v3f

A variable within 2 KB of gp is reached with one instruction (4 B) instead of two (8 B), in RAM code and in flash code.
There is room for 4 KB of them, so the ones used from the most places per byte come first. It only decides where a
variable lies: a list that is out of date costs bytes, never behaviour. Run it after a build when the images grow.
"""
import collections
import glob
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HOME = os.environ.get("PLATFORMIO_CORE_DIR") or os.path.join(os.path.expanduser("~"), ".platformio")
ROOM = {"v5f": 3540, "v3f": 3270}   # what .near can hold within reach: 4 KB less .sdata, .srodata and the largest alignment


def run(tool, *args):
    exe = os.path.join(HOME, "packages", "toolchain-riscv", "bin", "riscv-wch-elf-" + tool + (".exe" if os.name == "nt" else ""))
    return subprocess.run([exe, *args], capture_output=True, text=True, timeout=60, check=True,
                          creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0)).stdout


def main(build, core):
    text = open(glob.glob(os.path.join(build, "*.map"))[0], errors="replace").read()
    gone = set()   # sections the linker threw away
    for name, path in re.findall(r"^ (\.\S+)\s+0x0+\s+0x[0-9a-f]+ (\S.*)$", text[:text.find("Memory Configuration")], re.M):
        gone.add((path.replace("\\", "/").split("/src/")[-1], name))
    src = os.path.join(build, "src")
    uses, size, align, home, outside = collections.Counter(), {}, {}, {}, []
    for o in sorted(glob.glob(os.path.join(src, "**", "*.o"), recursive=True)):
        obj = os.path.relpath(o, src).replace("\\", "/")
        sec = {}
        for m in re.finditer(r"^\s*\[\s*(\d+)\] (\S+)\s+\S+\s+\S+ \S+ (\S+) \S+\s+\S*\s+\d+\s+\d+\s+(\d+)$", run("readelf", "-SW", o), re.M):
            sec[m[1]] = (m[2], int(m[3], 16), int(m[4]))
        here = {}
        for line in run("readelf", "-sW", o).splitlines():
            p = line.split()
            if len(p) == 8 and p[3] == "OBJECT" and p[6] in sec and re.match(r"\.s?bss\.", sec[p[6]][0]):
                name, n, al = sec[p[6]]
                here[p[7]] = key = (obj, name)
                size[key], align[key] = n, al
                if p[4] != "LOCAL":
                    home[p[7]] = key
            elif len(p) == 8 and p[7].startswith(".LANCHOR") and p[6] in sec and re.match(r"\.s?bss\.", sec[p[6]][0]):
                here[p[7]] = (obj, sec[p[6]][0])   # the compiler's other name for it
        for m in re.finditer(r"R_RISCV_HI20\s+\S+\s+(\S+) [+-]", run("readelf", "-rW", o)):
            if m[1] in here:
                uses[here[m[1]]] += 1
            else:
                outside.append(m[1])
    for s in outside:
        if s in home:
            uses[home[s]] += 1
    left, pick = ROOM[core], []
    for k in sorted((k for k in size if uses[k] and k not in gone), key=lambda k: (-uses[k] / max(size[k], 1), k)):
        if size[k] <= left:
            left -= size[k]
            pick.append(k)
    pick.sort(key=lambda k: (-align[k], k))   # no gaps
    out = ["/* Written by tools/near_data.py: variables within reach of gp, most used per byte first in. Placement only. */"]
    out += ["*?%s(%s)" % (o.replace("/", "?"), s) for o, s in pick]
    path = os.path.join(ROOT, "ldscripts", "near_%s.ld" % core)
    with open(path, "w", newline="\n") as f:
        f.write("\n".join(out) + "\n")
    print("near_data %s: %d variables, %d B, %d of %d uses" % (core, len(pick), ROOM[core] - left, sum(uses[k] for k in pick),
                                                               sum(uses[k] for k in size if k not in gone)))


if __name__ == "__main__":
    if len(sys.argv) != 3 or sys.argv[2] not in ROOM:
        sys.exit(__doc__)
    main(*sys.argv[1:])
