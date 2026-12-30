"""Calls to address 0: a function the linker dropped. All PA_COLD_INL functions of a file share one group named after the first;
two files with the same first one keep a single group, and what only the other had is gone without a word (0.1.72, 12-29).
null_calls.py <elf>..   Exit 1 when one is found."""
import glob, os, re, subprocess, sys

od = sorted(glob.glob(os.path.expanduser('~/.platformio/packages/*/bin/riscv*objdump.exe')))[0]
bad = 0
for elf in sys.argv[1:]:
    p = subprocess.run([od, '-d', '-C', '--no-show-raw-insn', elf], capture_output=True, text=True, creationflags=0x08000000)
    fn, n, calls = '', 0, 0
    for l in p.stdout.splitlines():
        m = re.match(r'[0-9a-f]+ <(.*)>:$', l)
        if m:
            fn = m[1]
        calls += '\tjal' in l
        if re.search(r'\t(jr\s+(zero|-?\d+\(zero\))|jalr\s+(\w+,)?(zero|-?\d+\(zero\)))', l):
            print('null_calls: %s calls address 0: %s' % (fn, l.strip())); n += 1
    if calls < 1000:
        print('null_calls: only %d calls read in %s, not checked' % (calls, elf)); n += 1
    print('null_calls: %s: %d calls looked at, %d to nowhere' % (os.path.basename(os.path.dirname(elf)), calls, n), flush=True)
    bad += n
sys.exit(1 if bad else 0)
