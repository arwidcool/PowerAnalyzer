from h2 import *
def F(b): return 1 if ui()[0]>>b&1 else 0
def D(): return re.search(r'disp\s+(\d+)',con('set',.35)).group(1)
def P(): return re.search(r'theme.*',con('panel',.35)).group(0).strip()
def bl(): 
    m=re.search(r'.*(?:bl|backlight|bright)[^\r\n]*',con('lcd',.35)); return m.group(0).strip() if m else '-'
try:
    key(4,3)
    if F(10): key(5)
    if F(6): key(6); time.sleep(.3)
    log('after trigger test: armed',F(10),'inputs',F(6),r('logic'))
    # REC mark
    w('SYST:REC 1'); time.sleep(.2); log('REC 1 without a stream: flag',F(9),'REC?',q('SYST:REC?'))
    st=socket.create_connection(('192.168.0.104',5026),3); st.settimeout(.2)
    e=time.time()+1.5; n=0
    while time.time()<e:
        try: n+=len(st.recv(65536))
        except socket.timeout: pass
    import threading; go=[1]
    def drain():
        while go[0]:
            try:
                if not st.recv(65536): break
            except socket.timeout: pass
            except OSError: break
    th=threading.Thread(target=drain); th.start()
    log('stream open,',n,'bytes: flag',F(9)); w('SYST:REC 0'); time.sleep(.3); log('REC 0: flag',F(9)); w('SYST:REC 1'); time.sleep(.3); log('REC 1: flag',F(9))
    go[0]=0; th.join(); st.close(); time.sleep(1.5); log('stream closed: flag',F(9),'REC?',q('SYST:REC?'))
    # System page
    print(con('lcd',.4)); log('start disp',D(),P(),bl())
    for row,name,d in ((3,'average +1',1),(3,'average back',-1),(4,'intro changed',1),(4,'intro back',1),(6,'units changed',1),(6,'units back',1),(7,'theme Focused',1),(7,'theme Safe',1),(7,'theme Lab',1)):
        opt(4,row,d); time.sleep(.3); log(name,'> disp',D())
    for row,name,d in ((5,'fan +1',1),(5,'fan back',-1),(8,'key theme +1',1),(8,'key theme back',-1),(1,'key lights +5',1),(2,'sound -5',-1),(2,'sound back',1)):
        opt(4,row,d); time.sleep(.3); log(name,'>',P())
    opt(4,0,-2); log('backlight -10 >',bl()); opt(4,0,2); log('backlight +10 >',bl())
    con('panel bright 32'); log('key lights put back >',P())
finally:
    con('logic off'); out()
