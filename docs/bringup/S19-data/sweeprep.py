# sweeprep.py OUT.txt z z r r ... : z = 'zsweep', r = plain MCU reset, then the start-up sweep. One line per sweep: level, slope and stops. Output stays off.
import serial,time,re,sys
s=serial.Serial("COM17",921600,timeout=.1); f=open(sys.argv[1],"a")
def say(t): print(t,flush=True); f.write(t+"\n"); f.flush()
def rd(until,t):
    b=""; e=time.time()+t
    while time.time()<e:
        b+=s.read(4096).decode("utf-8","replace")
        if until and re.search(until,b): time.sleep(.2); return b+s.read(9000).decode("utf-8","replace")
    return b
for a in sys.argv[2:]:
    s.reset_input_buffer(); s.write(b"reboot\r" if a=="r" else b"zsweep\r"); b=rd(r"zero sweep: .*\n",60); boot="BOOT  PASS" in b
    s.write(b"cal show zl\r"); c=rd(r"jump seg.*\n",4)
    l=re.search(r"low line (-?\d+) nA at 7 V, (-?\d+)",c); z=re.search(r"auto-zero: low (-?\d+)",c); q=re.search(r"last: (.*)",c); v=re.search(r"live low (-?\d+)",c)
    say("%s %s boot %d az %s line %s nA %.1f nA/V live %s | %s"%(time.strftime("%H:%M:%S"),a,boot,z and z[1],l and l[1],int(l[2])/10 if l else 9e9,v and v[1],q and q[1].strip()))
