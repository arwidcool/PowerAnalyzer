# the PC stops reading for a while: what does the unit lose? output stays off
import socket,time,struct
def q(x):
    s=socket.create_connection(("192.168.0.104",5025),4); s.settimeout(3); s.sendall((x+"\n").encode()); r=s.recv(200).decode().strip() if "?" in x else ""; s.close(); return r
print(q("SYST:FAUL?"),q("OUTP?"),flush=True); 
for buf in(0,8<<20):
    for stall in(.1,.4,1.0):
        s=socket.socket()
        if buf: s.setsockopt(socket.SOL_SOCKET,socket.SO_RCVBUF,buf)
        s.settimeout(5); s.connect(("192.168.0.104",5026)); q("ACQ ON"); d=bytearray(); t=time.time(); done=False
        while time.time()-t<4+stall:
            d+=s.recv(1<<16)
            if not done and time.time()-t>1.5: time.sleep(stall); done=True
        s.close(); o=0; g=[]; n=0
        while o+88<=len(d) and d[o:o+4]==b"PAS1":
            fb,=struct.unpack_from("<I",d,o+8); l,=struct.unpack_from("<I",d,o+28); n+=1
            if l: g.append(l)
            o+=fb
        print("buffer %d MB, stall %.1f s: frames %d, lost %d samples in %d places"%(buf>>20,stall,n,sum(g),len(g)),flush=True); time.sleep(.7)
print(q("SYST:FAUL?"),flush=True)
