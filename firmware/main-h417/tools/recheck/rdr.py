# plain reader of the stream: frames missing, longest wait between data. argv: seconds, receive buffer in KB (0 = Windows' own)
import socket,time,struct,sys
S=float(sys.argv[1]); kb=int(sys.argv[2]); st=socket.socket()
if kb: st.setsockopt(socket.SOL_SOCKET,socket.SO_RCVBUF,kb<<10)
st.settimeout(5); st.connect((__import__("os").environ["PA_IP"],5026)); t0=time.time(); buf=bytearray(); last=None; miss=0; n=0; ev=[]; tl=t0; gap=0
while time.time()-t0<S:
    b=st.recv(1<<16); t=time.time(); g=t-tl; tl=t
    if g>.05: ev.append("wait %.0f ms at %.1f s"%(g*1e3,t-t0))
    gap=max(gap,g); buf+=b
    while len(buf)>=6232:
        q=struct.unpack_from("<I",buf,12)[0]; n+=1
        if last is not None and q!=last+1: miss+=q-last-1; ev.append("missing %d at %.1f s"%(q-last-1,t-t0))
        last=q; del buf[:6232]
print("buffer",kb,"KB: frames",n,"missing",miss,"longest wait %.0f ms"%(gap*1e3),ev[:12])
