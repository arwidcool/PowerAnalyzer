import sys
a = sys.argv[1:]
sys.argv = ['x', 'zcatch-1.txt', 'none', '0']
import zcatch
for c in a: print(zcatch.cout(c, 0.5)[-1:], flush=True)
