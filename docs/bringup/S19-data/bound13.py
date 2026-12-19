# bound13.py REC.ms.csv [...]: the firmware's own plain-branch weights (env W, nA/V) scored on raw readings of each record,
# against the board model, both with the own-draw level per volt free (fitted on the record itself, the same freedom for both).
import sys, os, numpy as np
sys.argv, av = [sys.argv[0], 'x'], sys.argv[1:]
src = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'bound12.py')).read().split("all_ = sys.argv[1]")[0]
exec(src)
W = np.array([float(x) for x in os.environ.get('W', '0,0,19482,6460,12668,-1818,0,0,0').split(',')])
print('%-28s %s' % ('rms/worst nA, 100-row means:', '  5-30 ms     30-100 ms    0.1-0.3 s    0.3-1 s      1-3 s      over 3 s'))
for p in av:
    R = load(p); S = stat(R, 2, 0)[:, :18]; ok = R['ok']
    print(os.path.basename(p), 'rows', len(R['v']), 'used', int(ok.sum()))
    for name, mod in (('board model', R['fw']), ('slow part + plain branches', R['slow'] + R['br'] @ W)):
        y = R['raw'] - mod; G = S[ok].T @ S[ok]
        ws = np.linalg.solve(G + 1e-6 * np.trace(G) / len(G) * np.eye(len(G)), S[ok].T @ y[ok]); r = y - S @ ws
        line('  ' + name, R, r)
