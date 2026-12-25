import os,atexit
LOCK='D:/pio-build/tmp/unit.lock'   # one session at a time on the unit
import time
for _k in range(int(os.environ.get('LOCK_WAIT','0'))*4+1):   # LOCK_WAIT: seconds to wait for it
    try: os.mkdir(LOCK); break
    except FileExistsError: time.sleep(.25)
else: raise SystemExit('unit.lock is there: another session uses the unit')
print(time.strftime('%H:%M:%S'),'lock taken',flush=True)
atexit.register(os.rmdir,LOCK)
import socket,serial,time,sys
s=socket.create_connection(('192.168.0.104',5025),3); s.settimeout(3); f=s.makefile('rb')
def q(c): s.sendall((c+'\n').encode()); return f.readline().decode().strip()
def w(c): s.sendall((c+'\n').encode())
p=serial.Serial('COM17',921600,timeout=.03)
def con(c,t=.4):
    p.reset_input_buffer(); p.write((c+'\r').encode()); e=time.time()+t; b=b''
    while time.time()<e: b+=p.read(4096)
    return b.decode(errors='replace')
def key(*ks):
    for k in ks: p.write(b'ui key %d\r'%k); time.sleep(.12); p.read(4096)
def turn(n): p.write(b'ui turn %d\r'%n); time.sleep(.12); p.read(4096)
def typ(v): key(*[10 if c=='.' else 16+int(c) for c in v])
def log(*a): print(time.strftime('%H:%M:%S'),*a,flush=True)
