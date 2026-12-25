# frames a second on the graph page: output on, steady and moving; then with the page-like network reader. Home at the end.
from cclib import *
import threading
def te(t):
    con('lcd te',.03); time.sleep(t); a=con('lcd te',.25); m=re.search(r'(\d+) frames in (\d+) ms',a); k=re.search(r'longest frame (\d+) us, (\d+) torn',a)
    return "%.1f a second, longest frame %s us, torn %s"%(int(m[1])*1000/int(m[2]),k[1],k[2]) if m else 'unread'
con("ui key 0",.3); con("ui key 1",.5)
stop=[0]
def mv():
    n=0
    while not stop[0]: w("VOLT %g"%(5,6,4,7)[n%4]); n+=1; time.sleep(.15)
def rd():
    s=socket.create_connection((IP,5026)); s.settimeout(3)
    while not stop[0]: s.recv(1<<17)
    s.close()
try:
    print("graph, output off:",te(4),flush=True)
    w("VOLT 5"); w("OUTP ON"); time.sleep(2); print("graph, 5 V steady:",te(4),flush=True)
    a=threading.Thread(target=mv); a.start(); time.sleep(.5); print("graph, moving:",te(5),flush=True)
    b=threading.Thread(target=rd); b.start(); time.sleep(.5); print("graph, moving, stream running:",te(5),flush=True)
finally:
    stop[0]=1; time.sleep(.5); w("OUTP OFF"); w("VOLT 5"); con("ui key 0",.3)
print(con('lcd te',.3)[-420:]); print(q("SYST:FAUL?"),q("OUTP?"))
