from lib import *
def r(c): return ' / '.join(x.strip() for x in con(c,.35).splitlines()[1:] if x.strip() and x.strip()!='>')
def chk(n,got,exp): log('PASS' if got==exp else 'FAIL',n,'read',got,'' if got==exp else 'expected '+str(exp))
def fl(c): 
    try: return round(float(q(c)),6)
    except Exception as e: return str(e)
def home(): key(4,7)
def setup(n,row): key(4,n); turn(-20); turn(row) if row else None
def opt(n,row,d): setup(n,row); key(12); turn(d); key(12); time.sleep(.15)
