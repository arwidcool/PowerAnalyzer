# capcmp.py OLD.txt NEW.txt: capraw 'plain' rows (reading less model, no hold) per window after a step, two runs side by side
import sys
def rd(p):
    cols = [[] for _ in range(9)]
    for l in open(p, encoding='utf-8', errors='replace'):
        if ' plain ' in l and 'share' not in l:
            f = l.split('plain')[1].split()
            for i in range(9):
                if i < len(f) and f[i] != '.':
                    try: cols[i].append(abs(int(f[i])))
                    except ValueError: pass
    return cols
a, b = rd(sys.argv[1]), rd(sys.argv[2]); names = ['30-60 ms', '60-100', '100-200', '200-400', '400-700', '0.7-1 s', '1-2 s', '2-3 s', '3-5 s']
for n, x, y in zip(names, a, b):
    if not x: continue
    x.sort(); y.sort(); q = lambda z, f: z[min(int(len(z) * f), len(z) - 1)]
    print('  %-9s n %3d | median %7d -> %7d | 90 %% %8d -> %8d | worst %8d -> %8d' % (n, len(x), q(x, .5), q(y, .5), q(x, .9), q(y, .9), x[-1], y[-1]))
