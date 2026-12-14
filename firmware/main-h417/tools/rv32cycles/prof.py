"""Instructions per function from an rv32cycles profile (RV32_PROFILE). Light glue: nm and a sum.
python tools/rv32cycles/prof.py bench.elf profile.txt"""
import bisect, subprocess, sys, os
nm = os.path.expanduser("~/.platformio/packages/toolchain-riscv/bin/riscv-wch-elf-nm")
syms = []
for l in subprocess.run([nm, "-n", "-C", sys.argv[1]], capture_output=True, text=True, timeout=60).stdout.splitlines():
    p = l.split(" ", 2)
    if len(p) == 3 and p[1] in "tTW":
        syms.append((int(p[0], 16), p[2]))
addrs = [a for a, _ in syms]
tot, per = 0, {}
for l in open(sys.argv[2]):
    a, n = l.split()
    a, n = int(a, 16), int(n)
    k = bisect.bisect_right(addrs, a) - 1
    name = syms[k][1] if k >= 0 else "?"
    per[name] = per.get(name, 0) + n
    tot += n
for name, n in sorted(per.items(), key=lambda x: -x[1])[:25]:
    print("%5.1f %%  %12d  %s" % (100.0 * n / tot, n, name))
