"""test/net/net_test.py - the PC side of the network test: Linux TCP, ping, DHCP, mDNS and PyVISA against net_tap."""
import hashlib, json, os, re, socket, struct, subprocess, sys, threading, time

BIN = sys.argv[1]
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "../../tools"))
bad = 0


def sh(c):
    return subprocess.run(c, shell=True, capture_output=True, text=True, timeout=30)


def check(name, ok, info=""):
    global bad
    bad += 0 if ok else 1
    print(f"{'PASS' if ok else 'FAIL'}  {name}  {info}", flush=True)


class Unit:
    def __init__(self, *args):
        self.p = subprocess.Popen([BIN, "t0", *map(str, args)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        self.lines = []
        threading.Thread(target=self.read, daemon=True).start()
        time.sleep(0.15)
        for c in ("ip link set lo up", "ip link set t0 up", "ip addr add 10.9.0.1/24 dev t0", "ip addr add 169.254.0.1/16 dev t0",
                  "ip route add 224.0.0.0/4 dev t0 src 10.9.0.1"):
            sh(c)

    def read(self):
        for l in self.p.stdout:
            self.lines.append(l.rstrip())

    def ip(self, t=20, kind=None):
        end = time.monotonic() + t
        while time.monotonic() < end:
            for l in reversed(self.lines):
                if l.startswith("ip ") and not l.startswith("ip 0.") and (kind is None or l.endswith(f"kind {kind}")):
                    return l.split()[1]
            if self.p.poll() is not None:
                raise SystemExit("net_tap died:\n" + "\n".join(self.lines))
            time.sleep(0.05)
        return None

    def stop(self, name):
        alive = self.p.poll() is None
        self.p.kill()
        self.p.wait()
        check(f"{name}: program alive, no sanitizer report", alive and not any("ERROR" in l or "runtime error" in l for l in self.lines),
              "" if alive else "\n".join(self.lines[-30:]))


class Raw:
    def __init__(self, ip, port=5025):
        self.s = socket.create_connection((ip, port), 8)
        self.s.settimeout(8)
        self.f = self.s.makefile("rb")

    def w(self, t):
        self.s.sendall(t.encode() + b"\n")

    def r(self):
        return self.f.readline().decode().rstrip("\n")

    def q(self, t):
        self.w(t)
        return self.r()

    def close(self):
        self.f.close()
        self.s.close()


def dhcp_server(stop, log, lease=8):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_BINDTODEVICE, b"t0")
    s.bind(("", 67))
    s.settimeout(0.2)
    me, you = socket.inet_aton("10.9.0.1"), socket.inet_aton("10.9.0.77")
    while not stop.is_set():
        try:
            d, a = s.recvfrom(2000)
        except socket.timeout:
            continue
        o, i = {}, 240
        while d[i] != 255:
            if d[i] == 0:
                i += 1
                continue
            o[d[i]] = d[i + 2:i + 2 + d[i + 1]]
            i += 2 + d[i + 1]
        t = o[53][0]
        log.append((time.monotonic(), t, o.get(12), d[12:16], a[0]))
        rep = bytes([2, 1, 6, 0]) + d[4:8] + bytes(8) + you + me + bytes(4) + d[28:44] + bytes(192) + d[236:240]
        rep += bytes([53, 1, 2 if t == 1 else 5, 54, 4]) + me + bytes([51, 4]) + struct.pack(">I", lease) + bytes([1, 4, 255, 255, 255, 0, 255])
        s.sendto(rep, ("255.255.255.255", 68))


def mdns(ip, name, qt):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.settimeout(2)
    q = struct.pack(">6H", 0x1234, 0, 1, 0, 0, 0) + b"".join(bytes([len(l)]) + l.encode() for l in name.split(".")) + b"\0" + struct.pack(">2H", qt, 1)
    s.sendto(q, (ip, 5353))
    try:
        d = s.recv(4000)
    except socket.timeout:
        return None
    def nm(i):
        r = []
        while d[i]:
            r.append(d[i + 1:i + 1 + d[i]].decode())
            i += 1 + d[i]
        return ".".join(r), i + 1
    i, out = 12, []
    for _ in range(struct.unpack(">H", d[4:6])[0]):
        _, i = nm(i)
        i += 4
    for _ in range(struct.unpack(">H", d[6:8])[0]):
        n, i = nm(i)
        t, c, ttl, l = struct.unpack(">2HIH", d[i:i + 10])
        i += 10
        out.append((n, t, d[i:i + l]))
        i += l
    assert i == len(d) and d[:2] == b"\x12\x34"
    return out


def t_address():
    u = Unit()
    t = time.monotonic()
    ip = u.ip(15)
    check("no DHCP server: link-local address", ip is not None and ip.startswith("169.254."), f"{ip} after {time.monotonic() - t:.1f} s")
    stop, log = threading.Event(), []
    th = threading.Thread(target=dhcp_server, args=(stop, log))
    th.start()
    ip2 = u.ip(40, kind=1)
    check("DHCP server appears: its address is taken", ip2 == "10.9.0.77", f"{ip2}, host name {log and log[-1][2]}")
    time.sleep(5.5)
    check("lease renewed at half time", any(l[3] == socket.inet_aton("10.9.0.77") for l in log), f"{len(log)} DHCP messages")
    check("still the same address", u.ip() == "10.9.0.77")
    stop.set()
    th.join()
    time.sleep(0.3)
    u.stop("address")


def t_basic(ip):
    r = sh(f"ping -c 20 -i 0.05 -s 1400 {ip}")
    check("ping, 1400 bytes", " 0% packet loss" in r.stdout, r.stdout.strip().splitlines()[-1])
    s = socket.socket()
    s.settimeout(3)
    try:
        s.connect((ip, 81))
        check("closed port refused", False)
    except ConnectionRefusedError:
        check("closed port refused", True)
    a = mdns(ip, "PowerAnalyzer-1A2B.local", 1)
    check("mDNS host name", a and any(x[1] == 1 and x[2] == socket.inet_aton(ip) for x in a))
    a = mdns(ip, "_hislip._tcp.local", 12)
    check("mDNS VISA service", a and any(x[1] == 33 and x[0].endswith("_hislip._tcp.local") and struct.unpack(">H", x[2][4:6])[0] == 4880 for x in a),
          f"{len(a or [])} records")
    check("mDNS other names not answered", mdns(ip, "other.local", 1) is None)


def t_commands(eq, r):
    """The PC app's commands (docs/history/app/BUILD-55-66.md): every name, format and refusal."""
    E = ";:SYST:ERR?"
    NO, RANGE, MISS, EXTRA, ILL, TYPE, SUF = ('0,"No error"', '-222,"Data out of range"', '-109,"Missing parameter"', '-108,"Parameter not allowed"',
                                              '-224,"Illegal parameter value"', '-104,"Data type error"', '-131,"Invalid suffix"')
    no = lambda why: f'-221,"Settings conflict; {why}"'
    r.w("*CLS;*RST")
    eq("SYST:CAP?", "BATT,SEQ,RELAY,PROT,ARANGE,CV,CAL,PANEL,CLOCK,LAN,TRIG,LOGIC,RESTART,SUPPLY,FAULTLOG,DRIVER,STARTZERO,FILES,FACTORY,LIMITS,DIGIO,DIGLIST,DIGOUT,DIGBUS,DIGTIME,SEQSTART,ATLIMIT,RSTAT,CURCAL,QZERO,UNZERO,WSGROUP,PACK,CHARGE1,NOTIFY,ZSWEEP,TRIGIN,USBNET")
    eq("MMEM:CARD?" + E, '-113,"Undefined header"')
    # battery
    eq("SOUR:BATT:STAT ON" + E, no("set the curve first"))
    c = [3.0 + 0.06 * i for i in range(21)]
    want = ",".join(f"{v:.6f}" for v in c)
    eq("SOUR:BATT:CURV " + ",".join(f"{v:.6f}" for v in c) + E, NO)
    eq("SOUR:BATT:CURV?", want)
    eq("SOUR:BATT:CURV " + ", ".join(f"{v:.12f}" for v in c) + E, NO)   # 16 characters a value: the longest line
    eq("BATT:CURV?", want)
    eq("SOUR:BATT:CURV " + ",".join("3" for _ in range(20)) + E, MISS)
    eq("SOUR:BATT:CURV " + ",".join("3" for _ in range(22)) + E, EXTRA)
    eq("SOUR:BATT:CURV " + ",".join(["3", "2.9"] + ["3"] * 19) + E, RANGE)
    eq("SOUR:BATT:CURV " + ",".join(["3"] * 20 + ["15.1"]) + E, RANGE)
    eq("SOUR:BATT:CURV " + ",".join(["0"] * 21) + E, RANGE)
    eq("SOUR:BATT:CURV?", want)
    eq("SOUR:BATT:CAP 2.5;CAP?;SOC 80;SOC?;RES 0.15;RES?;CUT 3.1;CUT?", "2.500000;80.000000;0.150000;3.100000")
    eq("SOUR:BATT:CAP 500 mAh;CAP?;RES 2 OHM;RES?;SOC 12.5 %;SOC?", "0.500000;2.000000;12.500000")
    for bad in ("CAP 0", "CAP 1001", "SOC 100.1", "SOC -1", "RES 201", "CUT 15.1", "SPE 5", "SPE 0"):
        eq(f"SOUR:BATT:{bad}" + E, RANGE)
    eq("SOUR:BATT:RES 2 MOHM" + E, SUF)
    eq("SOUR:BATT:SPE 10;SPE?;SPE 100;SPE?;SPE 1;SPE?", "10;100;1")
    eq("SOUR:BATT:EMPT HOLD;EMPT?;EMPT off;EMPT?", "HOLD;OFF")
    eq("SOUR:BATT:EMPT 1" + E, ILL)
    eq("SOUR:BATT:STAT ON;STAT?;STAT PAUS;STAT?", "ON;PAUS")
    eq("VOLT 3" + E, no("battery on"))
    eq("SOUR:BATT?", "1,79.998000,0.000040,3.970000,3.966500,0.003500")
    eq("SOUR:BATT:STAT OFF;STAT?;STAT PAUSE;STAT?;STAT OFF", "OFF;PAUS")
    # sequence
    eq("SOUR:SEQ:CLE" + E, NO)
    eq("SOUR:SEQ:ADD STEP,3.3,0.5,0,1.5,0" + E, NO)
    eq("SOUR:SEQ:ADD ramp, 5, 0.5, 36000, 0.0001, 0.02" + E, NO)
    eq("SOUR:SEQ:ADD SIN,4,1,0.001,36000,0" + E, NO)
    eq("SOUR:SEQ:ADD SQU,4 V,250 mA,20 ms,1 s,1 A" + E, NO)
    eq("SOUR:SEQ:ADD HOLD,0,0.1,0,0,0" + E, NO)
    eq("SOUR:SEQ:ADD? 1", "STEP,3.300000,0.500000,0.0000,1.5000,0.000000")
    eq("SOUR:SEQ:ADD? 2", "RAMP,5.000000,0.500000,36000.0000,0.0001,0.020000")
    eq("SOUR:SEQ:ADD? 4", "SQU,4.000000,0.250000,0.0200,1.0000,1.000000")
    eq("SOUR:SEQ:ADD? 6" + E, RANGE)
    for bad, e in (("TRI,1,1,0,1,0", ILL), ("STEP,1,1,0,1", MISS), ("STEP,1,1,0,1,0,0", EXTRA), ("STEP,16,1,0,1,0", RANGE), ("STEP,1,3.4,0,1,0", RANGE),
                   ("STEP,1,0,0,1,0", RANGE), ("SIN,1,1,0.0009,1,0", RANGE), ("SQU,1,1,0.01,0,0", RANGE), ("STEP,1,1,0,36001,0", RANGE), ("STEP,x,1,0,1,0", TYPE)):
        eq(f"SOUR:SEQ:ADD {bad}" + E, e)
    eq("SOUR:SEQ:ADD? 5;:SOUR:SEQ:REP 10;REP?", "HOLD,0.000000,0.100000,0.0000,0.0000,0.000000;10")
    eq("SOUR:SEQ:REP 0" + E, RANGE)
    eq("SOUR:SEQ:STAT ON;STAT?;STAT OFF;STAT?", "1;0")
    eq("SOUR:SEQ?", "1,3,2,4.2150")
    # relays, protection, ceilings
    eq("OUTP:REL OPEN;REL?;REL CLOSED;REL?;REL AUTO;REL?", "OPEN;CLOS;AUTO")
    eq("OUTP:REL HALF" + E, ILL)
    eq("OUTP:DISC:AUTO ON;AUTO?;TIME 2.5;TIME?", "1;2.500000")
    eq("OUTP:DISC:TIME 11" + E, RANGE)
    eq("CURR:PROT 0.5;PROT?;PROT:DEL 0.02;DEL?", "0.500000;0.020000")
    eq("CURR:PROT 0" + E, RANGE)
    eq("CURR:PROT:DEL 1.1" + E, RANGE)
    eq("OUTP:PROT:SHOR OFF;SHOR?;SHOR ON;SHOR?", "0;1")
    eq("POW:LIM 3 W;LIM?", "3.000000")
    eq("CURR:LIM:MODE?;DEL?;STAT?", "HOLD;0.100000;NONE")
    eq("SOUR:CURR:LIM:MODE FOLD;MODE?;MODE TRIP;MODE?;:CURR:LIM:DEL 20 ms;DEL?;DEL DEF;MODE HOLD", "FOLD;TRIP;0.020000")
    eq("CURR:LIM:DEL 11" + E, RANGE)
    eq("CURR:LIM 0.25;LIM?;:CURR?", "0.250000;0.250000")
    eq("POW:LIM 5.1" + E, RANGE)
    eq("VOLT:MAX 5;MAX?;:VOLT? MAX;:CURR:MAX 1;MAX?;:CURR? MAX", "5.000000;5.000000;1.000000;1.000000")
    eq("VOLT 5.001" + E, RANGE)
    eq("CURR 1.001" + E, RANGE)
    eq("SOUR:SEQ:ADD STEP,5.001,1,0,1,0" + E, RANGE)
    eq("SOUR:SEQ:ADD STEP,5,1.001,0,1,0" + E, RANGE)
    eq("VOLT:MAX MAX;MAX?;:CURR:MAX MAX;MAX?", "15.200000;3.300000")
    # range, mode
    eq("CURR:RANG:MODE SOFT;MODE?", "SOFT")
    eq("CURR:RANG:PART?;PART NEW;PART?;PART OLD;PART?", "OLD;NEW;OLD")   # the gate resistors fitted
    eq("CURR:RANG:LOW 300uA;MID 0.03;LOW?;MID?;TIME?", "0.000300;0.030000;0.000012860")   # the second waits for the memory
    eq("SENS:CURR:RANG:LOW 0.0005" + E, RANGE)
    eq("OUTP:MODE?", "OFF")
    # calibration
    eq("CAL:STAT?", "0,NONE,0,0.000000,0,20261216,41")
    eq("CAL:POIN LDO,1,3.0" + E, no("take this point first"))
    eq("CAL:POIN LDO,1" + E, NO)
    eq("CAL:STAT?", "2,LDO,1,2.999870,0,20261216,41")
    eq("CAL:POIN LDO,1,2.99990" + E, NO)
    eq("CAL:POIN LOW,2;POIN LOW,2,0.000123456" + E, NO)
    eq("CAL:POIN ISET,5;POIN ISET,5,2.998765" + E, NO)
    for bad, e in (("FOO,1", ILL), ("LDO,3", RANGE), ("LDO", MISS), ("LDO,1,2,3", EXTRA)):
        eq(f"CAL:POIN {bad}" + E, e)
    eq("CAL:SAVE;ABOR" + E, NO)
    # with a meter, step by step (net/ScpiCal.cpp)
    eq("CAL:GUID:STAT?", "IDLE,NONE,0,0,0,0.000,0.000000,0.000000,0.000000,0,0,0,NONE")
    eq("CAL:GUID:STAR LOW,FEW,10000,0.25" + E, NO)
    eq("calibration:guide:state?", "WIRE,LOW,0,2,1,0.000,0.000000000,0.000000,0.000000000,0,0,0,OFF")
    eq("CAL:GUID:NEXT;:CAL:GUID:STAT?", "READ,LOW,1,2,1,3.300,0.000330000,3.300120,-0.000329990,0,4,0,NONE")
    eq("CAL:GUID:VAL 0.00032871,3.2998" + E, NO)
    eq("CAL:GUID:VAL -3.2e-4" + E, no("negative"))
    eq("CAL:GUID:VAL 328.71" + E, no("a thousand times off"))
    eq("CAL:GUID:POIN? 1", "1,3.300,0.000330000,0.000328710,3.299800,0.000330120,0.000328705")
    for bad, e in (("VAL", MISS), ("VAL 1,2,3", EXTRA), ("NEXT 1", EXTRA), ("STAR FOO,FEW", ILL), ("STAR VOLT,ALL", ILL), ("STAR MID,FEW,330,0", RANGE),
                   ("STAR LOW,FEW,0,1", no("use a resistor")), ("BACK", no("no point")), ("SAVE", no("nothing to save"))):
        eq(f"CAL:GUID:{bad}" + E, e)
    eq("CAL:GUID:DATA? 0", '"PACAL1",1A2B3C4D5E6F7788,3,600,00000000')
    eq("CAL:GUID:DATA? 1", '"' + "0" * 512 + '"')
    eq("CAL:GUID:DATA? 3", '"' + "0" * 176 + '"')
    eq("CAL:GUID:DATA 1," + "0" * 512 + E, NO)
    eq("CAL:GUID:DATA 0,1A2B3C4D5E6F7788,600,00000000" + E, NO)
    eq("CAL:GUID:DATA 0,1A2B3C4D5E6F7789,600,00000000" + E, no("another unit"))
    eq("CAL:GUID:DATA 0,1A2B3C4D5E6F7788,601,00000000" + E, no("other firmware"))
    eq("CAL:GUID:DATA 0,1A2B3C4D5E6F7788,600,00000001" + E, no("damaged"))
    # panel, clock, network, trigger, logic
    eq("SYST:PAN:BRIG 40;BRIG?;STAR HOME;STAR?", "40;HOME")
    eq("SYST:PAN:STAR GRAPH" + E, no("no graph screen yet"))
    eq("SYST:TIME?" + E, no("clock not set"))
    eq("SYST:TIME 1,2,3" + E, no("set the date first"))
    eq("SYST:DATE 2028,2,29;DATE?;TIME 23,59,58;TIME?;DATE?", "2028,2,29;23,59,58;2028,2,29")
    for y, m, d in ((2026, 12, 22), (2026, 1, 1), (2099, 12, 31), (2024, 2, 29), (2027, 3, 1)):
        eq(f"SYST:DATE {y},{m},{d};DATE?;TIME?", f"{y},{m},{d};23,59,58")
    for bad in ("DATE 2027,2,29", "DATE 2026,13,1", "DATE 2019,1,1", "TIME 24,0,0", "TIME 1,60,0"):
        eq(f"SYST:{bad}" + E, RANGE)
    eq("SYST:TIME 1,2" + E, MISS)
    eq("SYST:COMM:LAN:DHCP OFF;DHCP?;MASK '255.255.0.0';MASK?;LINK?", '0;"255.255.0.0";100,FULL')
    eq('SYST:COMM:LAN:ADDR "10.9.0.77"' + E, NO)
    for bad, e in (('ADDR "10.9.0"', TYPE), ('ADDR "10.9.0.256"', TYPE), ('ADDR "0.1.2.3"', RANGE), ('ADDR "224.0.0.1"', RANGE), ('MASK "255.0.255.0"', RANGE), ('MASK "255.255.255.255"', RANGE)):
        eq(f"SYST:COMM:LAN:{bad}" + E, e)
    eq("TRIG:PORT IN;PORT?;EDGE FALL;EDGE?;PULS 0.001,20us;PULS?;PORT OFF;PORT?", "IN;FALL;0.001000,0.000020;OFF")
    eq("*TRG" + E, NO)
    eq("TRIG:ACT?;ACT SEQ;ACT?;ACT NONE;WHEN?;WHEN STEP;WHEN?;WHEN FAULT;WHEN?;WHEN BUS;EVEN?", "NONE;SEQ;BUS;STEP;FAUL;3,20,4000000000,7")
    eq("TRIG:PORT OUT;PORT?;*TRG" + E, "OUT;" + no("pulse still running"))
    eq("TRIG:PORT OFF" + E, NO)
    eq("TRIG:PULS 0.2,0.001" + E, RANGE)
    eq("TRIG:PULS 0.001" + E, MISS)
    eq("DIG:LEV?" + E, "193;" + NO)
    eq("DIG:STAT?" + E, no("logic port off"))
    eq("DIG:ENAB ON;ENAB?;STAT?", "1;165")
    # restart, supply, fault log, driver, auto-zero at start, factory reset, limit events. The card files: t_files()
    n = len([l for l in u.lines if l == "restart"])
    eq("CURR 0.1;:OUTP ON;:SYST:REB;:OUTP?" + E, "0;" + NO)
    time.sleep(0.1)
    check("SCPI SYST:REB reaches the unit once", len([l for l in u.lines if l == "restart"]) == n + 1)
    eq("SYST:REB?" + E, '-113,"Undefined header"')
    eq("SYST:POW:SOUR?;:CURR 0.555;:SYST:POW:SOUR?", "DC,23.970;USB,20.980")
    eq("SYST:FAUL:LOG?", '33,"OVP",12,15200,34,"fonts",4000,1,33,"OVP",9.91E+37,65535')
    eq("SYST:FAUL:LOG?;LOG?" + E, '33,"OVP",12,15200,34,"fonts",4000,1,33,"OVP",9.91E+37,65535;33,"OVP",12,15200,34,"fonts",4000,1,33,"OVP",9.91E+37,65535;' + NO)
    eq("SYST:CAP?;CAP?;CAP?;:SYST:FAUL:LOG?" + E, ";".join([r.q("SYST:CAP?")] * 3) + ";" + no("ask for this list alone"))
    eq("SYST:COMM:DRIV?", "0")
    eq("CURR:ZERO:AUTO?;AUTO OFF;AUTO?;AUTO ON;AUTO?", "1;0;1")
    eq("SENS:CURR:ZERO:AUTO 3 V" + E, SUF)
    r.q("OUTP:MODE:EVEN?")
    eq("OUTP:MODE:EVEN?;EVEN?", "0,0.000000;0,0.000000")
    eq("CURR 0.777;CURR 0.777;:OUTP:MODE:EVEN?;EVEN?", "2,0.003000;0,0.000000")
    r2 = Raw(ip)
    eq("CURR 0.777;:OUTP:MODE:EVEN?", "1,0.001500")
    g = r2.q("OUTP:MODE:EVEN?")
    check("SCPI OUTP:MODE:EVEN? counts for each connection by itself", g == "1,0.001500", g)
    r2.close()
    eq("CURR 0.666;:SYST:FACT" + E, '-200,"Execution error; settings not saved"')
    n = len([l for l in u.lines if l == "restart"])
    eq("CURR 0.1;:OUTP ON;:SYST:FACT;:OUTP?" + E, "0;" + NO)
    time.sleep(0.1)
    check("SCPI SYST:FACT restarts the unit once", len([l for l in u.lines if l == "restart"]) == n + 1)
    eq("SYST:ERR?", NO)


def t_scpi(ip):
    r = Raw(ip)
    def eq(q, want):
        g = r.q(q)
        check(f"SCPI {q}", g == want, g if g == want else f"got {g!r}, want {want!r}")
    eq("*IDN?", "PowerAnalyzer,SMU,TEST,0.0")
    eq("SYST:ERR?", '0,"No error"')
    eq("VOLT 3.3;CURR 0.1;VOLT?;CURR?", "3.300000;0.100000")
    eq("source:voltage:level:immediate:amplitude 5E0;:sour:volt?", "5.000000")
    eq("VOLT 1500 mV;VOLT?", "1.500000")
    eq("CURR 250uA;CURR?", "0.000250")
    eq("VOLT 2.5e-1 V;VOLT?", "0.250000")
    eq("VOLT? MAX;VOLT? MIN", "15.200000;0.000000")
    eq("VOLT 99;:SYST:ERR?", '-222,"Data out of range"')
    eq("VOLT -1;:SYST:ERR?", '-222,"Data out of range"')
    eq("VOLT abc;:SYST:ERR?", '-104,"Data type error"')
    eq("VOLT;:SYST:ERR?", '-109,"Missing parameter"')
    eq("VOLT 1 A;:SYST:ERR?", '-131,"Invalid suffix"')
    eq("FOO:BAR 1;:SYST:ERR?", '-113,"Undefined header"')
    eq("VOLTA 1;:SYST:ERR?", '-113,"Undefined header"')
    eq("VOLT:PROT 12;PROT?", "12.000000")
    eq("SYST:ERR?", '0,"No error"')
    eq("*RST;OUTP ON;:SYST:ERR?", '-221,"Settings conflict; set CURR first"')
    eq("*ESR?", str(128 + 16 + 32))
    eq("*ESR?", "0")
    t = time.monotonic()
    eq("VOLT 5;CURR 1;OUTP ON;OUTP?", "1")
    check("OUTP ON waits for the output", 0.04 < time.monotonic() - t < 0.5, f"{time.monotonic() - t:.3f} s")
    eq("MEAS:VOLT?", "5.000000")
    eq("MEAS:CURR?", "0.999999999")
    eq("MEAS?", "5.000000,0.999999999,4.999999")
    eq("MEAS:POW?", "4.999999")
    eq("VOLT 6;*OPC?", "1")
    eq("OUTP OFF;MEAS:VOLT?;MEAS:CURR?", "-0.001234;-0.000000005")
    eq("VOLT 15.1;OUTP ON;OUTP?;:SYST:ERR?", '0;-200,"Execution error; self-test not passed"')
    eq("SENS:CURR:RANG 0.0005;RANG?;:CURR:RANG:AUTO?", "0.000600;0")
    eq("CURR:RANG:AUTO ON;AUTO?", "1")
    eq("SENS:CURR:ZERO;ZERO?", "0")
    eq("CURR:ZERO:IMM;:SYST:ERR?", "0,\"No error\"")
    eq("SYST:FAUL?", '33,"OVP",34,"fonts"')
    eq("SYST:HARD?", "5,24000,8400")
    eq("SYST:REC?;:SYST:REC 1;REC?;:SYSTEM:RECORD OFF;:SYST:REC?", "0;1;0")
    eq("SYST:SETT:COUN?;:SOUR:SEQ?;:SEQ?", "7;1,3,2,4.2150;1,3,2,4.2150")
    was = r.q("VOLT?")
    old = r.q("CURR?")
    r.w("CURR 1.234;:VOLT 2.5")
    eq("SEQ?;:SYST:ERR?", '1,2,1,3.0500;-221,"Settings conflict; sweep running"')
    eq("VOLT?", was)
    r.w(f"CURR {old}")
    eq("SENS:APER 0.02;APER?", "0.020000")
    # the logic port as a bus and as outputs (net/ScpiDig.cpp)
    E1 = ";:SYST:ERR?"
    def err(line, code): check("SCPI " + line, r.q(line + E1).startswith(str(code) + ","), r.q("*OPC?"))
    r.q("DIG:ENAB ON;*OPC?")
    eq("DIG:DIR 1;OUTP 1,1;DIR?;OUTP?", "1;1"); err("DIG:PULS 0,100", 0); err("DIG:PULS 1,100", -221); err("DIG:PULS 0,0", -222); err("DIG:DIR 256", -222); err("DIG:DIR 0", 0)
    eq("DIG:MODE?", "OFF"); err("DIG:SPI:TRAN? 9F", -221); err("DIG:UART:READ?", -221)
    eq("DIG:SPI:CONF 1000000,3,LSB,NONE;CONF?", "1000000,3,LSB,NONE"); eq("DIGITAL:SPI:CONFIGURE 781250,0,MSB,LOW;:dig:spi:conf?", "781250,0,MSB,LOW")
    err("DIG:SPI:CONF 100000,0,MSB,LOW", -222); err("DIG:SPI:CONF 1000000,4,MSB,LOW", -222); err("DIG:SPI:CONF 1000000,0,XXX,LOW", -224); err("DIG:SPI:CONF 1000000,0,MSB", -109); err("DIG:SPI:CONF 1000000,0,MSB,LOW,1", -108)
    eq("DIG:MODE SPI;MODE?", "SPI"); eq("DIG:SPI:TRAN? 9f00A5", "9F00A5"); eq("DIG:SPI:TRAN? " + "5A" * 264, "5A" * 264); err("DIG:SPI:TRAN? " + "5A" * 265, -222); err("DIG:SPI:CONF 50000001,0,MSB,LOW", -222); err("DIG:SPI:TRAN? 9", -104); err("DIG:SPI:TRAN? XY", -104); err("DIG:SPI:TRAN?", -109)
    eq("DIG:SPI:TRAN? 01;:DIG:SPI:TRAN? 02;:DIG:MODE?", "01;02;SPI"); err("DIG:DIR 1", -221)
    eq("DIG:MODE I2C;:DIG:I2C:SCAN?", "72,80"); eq("DIG:I2C:CONF 1000000;CONF?", "1000000"); err("DIG:I2C:CONF 9999", -222); err("DIG:I2C:CONF 1000001", -222); err("DIG:I2C:FREE", 0); eq("DIG:I2C:FREE?", "0"); err("DIG:I2C:FREE 1", -108)
    err("DIG:I2C:WRIT 80,10AABBCC", 0); eq("DIG:I2C:WRRD? 80,3,10", "AABBCC"); err("DIG:I2C:WRIT 0x50,10", 0); eq("DIG:I2C:READ? 80,2", "AABB"); err("DIG:I2C:READ? 80,0", -222); err("DIG:I2C:READ? 128,1", -222); err("DIG:I2C:WRIT 80", -109); err("DIG:I2C:WRIT", -109); err("DIG:I2C:WRIT 80,3,10", -108); err("DIG:I2C:WRRD? 80,3", -109); err("DIG:I2C:WRRD? 80,265,10", -222); err("DIG:I2C:WRIT 80, 00" + "A5" * 255, 0); eq("DIG:I2C:WRRD? 80 , 255 , 00", "A5" * 255)
    check("SCPI no answer", "No answer from 0x3C" in r.q("DIG:I2C:WRIT 60,00" + E1), "")
    eq("DIG:MODE UART;:DIG:UART:CONF 9600,7,E,2;CONF?", "9600,7,E,2"); err("DIG:UART:CONF 1200,8,N,1", -222); err("DIG:UART:CONF 9600,9,N,1", -222)
    eq("DIG:TIME?", "7,2,2000,2001,2002,2003,1000,1001,1002,1003"); eq("DIG:UART:WRIT 4142;:DIG:UART:TREAD?", "0,0,7,1,2,5000,4142"); eq("DIG:UART:TREAD?", "0,0,7,0,"); eq("DIG:UART:READ?", "0,0,"); eq("DIG:UART:WRIT 48656C6C6F;WRIT 21;:DIG:UART:READ?", "0,0,48656C6C6F21"); err("DIG:NOPE?", -113); err("DIG:PULS?", -113); err("DIG:I2C:SCAN", -113)
    eq("DIG:MODE OFF;OUTP 255,0;MODE?;OUTP?", "OFF;0"); r.q("DIG:ENAB OFF;*OPC?")
    eq("SENS:CURR:HIDE 0.3;HIDE?", "0.300000")
    eq("SENS:CURR:HIDE 0;HIDE?", "0.000000")
    eq("SENS:CURR:RANG:LOW 0.0003;:SENS:CURR:HIDE 0.1;HIDE?", "0.100000")   # the memory still writes: it waits
    eq("SYST:ERR?", '0,"No error"')
    eq("SENS:CURR:RANG:LOW 0.0004;:SENS:CURR:HIDE 0;HIDE?", "0.000000")
    eq("*ESE 255;*SRE 32;*ESE?;*SRE?", "255;32")
    t_commands(eq, r)
    r.w("*RST;*CLS")
    r.w("X" * 1000)
    eq("SYST:ERR?", '-363,"Input buffer overrun"')
    for _ in range(12):
        r.w("BAD")
    e = r.q("SYST:ERR:ALL?")
    check("SCPI error queue", e.count("-113") == 7 and e.endswith('-350,"Queue overflow"'), f"{len(e)} characters")
    for c in (b"\x00\xff\xfe;;;::\n", b"*\n", b":?\n", b"VOLT 1,2\n", b'"unclosed;\n', b"VOLT 9999999999999999999999e99\n", b"VOLT 1e-99\n"):
        r.s.sendall(c)
    r.w("*CLS")
    eq("*IDN?", "PowerAnalyzer,SMU,TEST,0.0")
    r.s.sendall(b"*IDN?\r\n*OPC?\r\nVOLT?\r\n")
    check("three lines at once", [r.r(), r.r(), r.r()] == ["PowerAnalyzer,SMU,TEST,0.0", "1", "0.000000"])
    t = time.monotonic()
    n = 300
    for _ in range(n):
        r.q("*IDN?")
    check("300 queries", True, f"{(time.monotonic() - t) / n * 1000:.2f} ms each")
    more = [Raw(ip), Raw(ip)]
    check("three connections at once", all(m.q("*IDN?") for m in more))
    try:
        x = Raw(ip)
        x.q("*IDN?")
        check("a fourth is refused", False)
    except (ConnectionError, OSError) as e:
        check("a fourth is refused", True, type(e).__name__)
    for m in more:
        m.close()
    r.s.sendall(b"*IDN?\n")
    r.s.shutdown(socket.SHUT_WR)
    check("answer after the PC closed its side", r.r().startswith("PowerAnalyzer") and r.r() == "")
    r.close()
    time.sleep(0.3)
    for _ in range(40):
        r = Raw(ip)
        r.q("*IDN?")
        r.close()
    check("40 connections one after another", True)


def t_console(ip):
    r = Raw(ip, 5024)
    check("console", r.q("pins 1") == "ran: pins 1\r")
    r.close()


def t_webguard(ip):
    """A web page can send a request to any port: on the command ports it closes the connection and nothing of it runs."""
    def ask(port, data, cuts=()):
        """sends data in pieces; what came back, whether the unit closed it, and after how long"""
        s = socket.create_connection((ip, port), 8)
        s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        s.settimeout(1.5)
        t0, got, closed = time.monotonic(), b"", False
        try:
            for a, b in zip((0,) + tuple(cuts), tuple(cuts) + (len(data),)):
                s.sendall(data[a:b])
                if cuts:
                    time.sleep(0.01)
            while time.monotonic() - t0 < 4.0:   # the stream port goes on sending
                d = s.recv(4096)
                if not d:
                    closed = True
                    break
                got += d
        except ConnectionError:
            closed = True
        except socket.timeout:
            pass
        s.close()
        return got, closed, time.monotonic() - t0
    def volt(cmd="VOLT?"):
        r = Raw(ip)
        v = r.q(cmd)
        r.close()
        return v
    fresh = lambda: volt("VOLT 1.5;:ACQ OFF;:VOLT?")   # each case starts from here
    check("webguard: start", fresh() == "1.500000")
    end = f" HTTP/1.1\r\nHost: {ip}\r\nOrigin: http://evil.example\r\nContent-Type: text/plain\r\nContent-Length: 40\r\n\r\n".encode()
    body = {5025: b"VOLT 2.5\nVOLT 2.5\r\n", 5024: b"pins 1\npins 1\r\n"}
    for port in (5025, 5024):
        def bad(head, cuts=()):
            fresh()
            got, closed, dt = ask(port, head + end + body[port], cuts)
            v = volt()
            return [] if closed and got == b"" and v == "1.500000" and (cuts or dt < 1.0) else [(head[:30], got[:60], closed, v, round(dt, 2))]
        b = sum((bad(m + b" /") for m in (b"POST", b"GET", b"HEAD", b"OPTIONS", b"PUT", b"own-method")), [])
        check(f"webguard {port}: a request with commands in its body: closed, nothing runs", not b, str(b))
        b = bad(b"POST /;*RST;:VOLT?;") + bad(b"GET /;*RST;")
        check(f"webguard {port}: commands in its target: closed, nothing runs", not b, str(b))
        b = sum((bad(b"POST /" + b"a" * n) for n in (55, 56, 57, 58, 59, 63, 64, 245, 249, 250, 255, 256, 2040, 2048, 9000)), [])
        check(f"webguard {port}: a target longer than the line buffer and the receive ring", not b, str(b))
        b = sum((bad(b"POST /x", (k,)) for k in range(1, 18)), []) + bad(b"POST /x", tuple(range(1, 60)))
        b += bad(b"POST /" + b"a" * 700, (3, 100, 300, 600, 708, 711))
        check(f"webguard {port}: split over segments", not b, str(b))
    # normal clients
    fresh()
    a = [volt() for _ in range(8)]
    check("webguard: the ports are free again", a == ["1.500000"] * 8, str(a))
    s = socket.create_connection((ip, 5025), 8)
    s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
    s.settimeout(8)
    for c in b"\r\n*IDN?\n":
        s.sendall(bytes([c]))
        time.sleep(0.005)
    d = s.recv(200)
    check("webguard: a command in one-byte segments after an empty line", d.startswith(b"PowerAnalyzer"), repr(d))
    s.close()
    r = Raw(ip)
    check("webguard: a first line too long is still -363", r.q("VOLT " + "1" * 600 + "\nSYST:ERR?").startswith("-363"))
    g = r.q("GET / HTTP/1.1\nSYST:ERR?")
    check("webguard: only the first line counts", g.startswith("-1") and r.q("VOLT?") == "1.500000", g)
    r.close()
    r = Raw(ip, 5024)
    check("webguard: console as before", r.q("pins 1") == "ran: pins 1\r" and r.q("pins 2") == "ran: pins 2\r")
    r.close()
    # ports that take nothing from a request
    fresh()
    hs = lambda t, c, p, d=b"": b"HS" + bytes([t, c]) + struct.pack(">IQ", p, len(d)) + d
    got, closed, _ = ask(4880, b"POST /" + end + hs(0, 0, 0x01005858, b"hislip0") + hs(7, 0, 0xFFFFFF00, b"VOLT 2.5\n"))
    check("webguard: HiSLIP closes it at the first 16 bytes", closed and got[:3] == b"HS\x02" and volt() == "1.500000", repr(got[:40]))
    fresh()
    got, closed, _ = ask(5026, b"POST /" + end + b"VOLT 2.5\nACQ ON\n")
    r = Raw(ip)
    check("webguard: the stream port reads and runs nothing", got[:4] == b"PAS1" and r.q("ACQ?;:VOLT?") == "0;1.500000", repr(got[:8]))
    r.close()


def t_visa(ip):
    try:
        import pyvisa
    except ImportError:
        print("SKIP  PyVISA tests: pyvisa is not installed in this Linux (pip install pyvisa pyvisa-py)", flush=True)
        return
    from pyvisa_py.protocols import hislip
    rm = pyvisa.ResourceManager("@py")
    s = rm.open_resource(f"TCPIP::{ip}::5025::SOCKET", read_termination="\n", write_termination="\n")
    check("VISA socket", s.query("*IDN?") == "PowerAnalyzer,SMU,TEST,0.0")
    s.close()
    h = rm.open_resource(f"TCPIP::{ip}::hislip0::INSTR")
    h.timeout = 4000
    check("VISA HiSLIP", h.query("*IDN?").strip() == "PowerAnalyzer,SMU,TEST,0.0")
    h.write("VOLT 2.5;CURR 0.2;OUTP ON")
    check("HiSLIP set and measure", h.query("MEAS:VOLT?").strip() == "2.500000")
    p = [h.read_stb(), h.read_stb()]
    check("HiSLIP serial poll, twice", p[0] & 0x10 == 0 and p[1] & 0x10 == 0, str(p))
    h2 = rm.open_resource(f"TCPIP::{ip}::hislip0::INSTR")
    check("second HiSLIP session", h2.query("VOLT?").strip() == "2.500000")
    h2.close()
    t = time.monotonic()
    for _ in range(200):
        h.query("*OPC?")
    check("200 HiSLIP queries", True, f"{(time.monotonic() - t) / 200 * 1000:.2f} ms each")
    h.close()
    time.sleep(0.2)
    # the protocol itself
    a = hislip.Instrument(ip, timeout=3)
    b = hislip.Instrument(ip, timeout=3)
    try:
        hislip.Instrument(ip, timeout=3)
        check("third HiSLIP session refused", False)
    except Exception as e:
        check("third HiSLIP session refused", True, str(e)[:60])
    r = a.async_lock_request(0, "")
    check("exclusive lock", r == "success", r)
    r = b.async_lock_request(0.3, "")
    check("second lock times out", r == "failure", r)
    b.send(b"*IDN?")
    b.timeout = 0.5
    try:
        b.receive()
        check("locked out", False)
    except socket.timeout:
        check("locked out", True)
    b.timeout = 3
    a.async_lock_release()
    check("goes on after the release", b.receive().startswith(b"PowerAnalyzer"))
    a.send(b"VOLT?")
    time.sleep(0.2)
    check("status: answer waiting", a.async_status_query() & 0x10)
    # IVI-6.1: the client throws data away until the acknowledge (pyvisa-py's device_clear() does not)
    feature = a.async_device_clear()
    hislip.send_msg(a._sync, "DeviceClearComplete", getattr(feature, "feature_bitmap", 0), 0)
    while (m := hislip.RxHeader(a._sync)).msg_type != "DeviceClearAcknowledge":
        hislip.receive_flush(a._sync, m.payload_length)
    a._message_id, a._rmt, a._msg_type, a._payload_remaining = 0xFFFF_FF00, 0, "", 0
    a.send(b"*IDN?")
    check("after device clear", a.receive().startswith(b"PowerAnalyzer"))
    a.send(b"VOLT?")
    time.sleep(0.1)
    a.send(b"CURR?")
    check("unread answer dropped, the new one read", a.receive() == b"0.200000\n")
    a.close()
    b.send(b"*SRE 32;*ESE 32;BAD:CMD")
    h = hislip.RxHeader(b._async)
    check("service request", h.msg_type == "AsyncServiceRequest" and h.control_code & 0x40, hex(h.control_code))
    b.close()
    time.sleep(0.2)
    s = socket.create_connection((ip, 4880), 3)
    s.settimeout(3)
    s.sendall(b"GET / HTTP/1.1\r\nHost: x\r\n\r\n")
    d = s.recv(100)
    check("not HiSLIP: fatal error and closed", d[:3] == b"HS\x02" and s.recv(100) == b"", d[:4])
    s.close()


def corr_ok(h, sq, first, cnt, fl):
    """The correction fields as net_tap.cpp's corr() gives them; both 0 and no flag without one."""
    na, g = struct.unpack("<i", h[60:64])[0], int.from_bytes(h[49:52], "little", signed=True)
    f = first // 2048
    ends = struct.unpack("<6i", h[64:88])
    if not cnt or f % 5 == 0:
        return not fl & 0x40 and na == 0 and g == 0 and not any(ends)
    k = first % 1000003
    return bool(fl & 0x40) and na == (-2**31 if f % 7 == 0 else -(first % 1000003)) and g == -(sq % 8388608) and ends == (k, k + 1, k + 2, k + 3, k + 4, -k)


def logic_line(f, bus):
    """the byte of frame f as net_tap.cpp makes the port words"""
    a, b = (f * 40503 & 0xFFFFFFFF) >> 3, (f * 30011 & 0xFFFFFFFF) >> 2
    return {"SPI": a >> 11 & 15, "I2C": (a >> 1 & 1) << 4 | (b >> 10 & 1) << 5, "UART": (a & 3) << 6}[bus]


MASK = {"SPI": 0x0F, "I2C": 0x30, "UART": 0xC0}


def frame_ok(d, cnt, mask, first, bus):
    """one whole frame: 88 B header, codes, flags, then the lines when the mask is there"""
    fb = struct.unpack_from("<I", d, 8)[0]
    if fb != len(d) or fb != 88 + cnt * 3 + (cnt // 2 if mask else 0):
        return False
    return not mask or (mask == MASK[bus] and all(d[88 + cnt * 3 + i] == logic_line(first + 2 * i, bus) for i in range(cnt // 2)))


def pc_held(con):
    """us since the last call that the PC held up the unit's program, and that it gave no ACK with over two segments sent to it.
    Over 4 ms of the first or 10 ms of the second says nothing about the stack: with no PC in it (net_tap sim) the stream loses
    nothing up to 20 ms without an ACK."""
    loop, silent = (int(x) for x in con.q("held").split())
    return loop, silent, loop > 4000 or silent > 10000


def t_logic(ip):
    """the lines of one bus after the flags, on 5026 and /ws/stream; off = the frame as before"""
    r = Raw(ip)
    check("SYST:CAP?", r.q("SYST:CAP?").endswith(",WSGROUP,PACK,CHARGE1,NOTIFY,ZSWEEP,TRIGIN,USBNET"))
    check("DIG:LIST with the port off", r.q("DIG:ENAB OFF;LIST SPI;:SYST:ERR?") == '-365,"Port is off"')
    check("the app's port query", r.q("DIG:ENAB ON;ENAB?;LEV?;DIR?;OUTP?;LIST?") == "1;193;0;0;OFF")
    check("DIG:LIST", r.q("DIG:LIST SPI;LIST?;:SYST:ERR?") == 'SPI;0,"No error"')
    check("DIG:DIR", r.q("DIG:DIR 64;DIR?;DIR 0;DIR?;:SYST:ERR?") == '64;0;0,"No error"')
    check("DIG errors", [r.q(f"DIG:{x};:SYST:ERR?")[:4] for x in ("LIST CAN", "DIR 256", "LEV 1")] == ["-224", "-222", "-113"])
    r.w("DIG:LIST OFF;:ACQ ON")
    s = socket.create_connection((ip, 5026), 5)
    s.settimeout(5)
    f = s.makefile("rb", 1 << 16)
    ws, ok, rest = ws_open(ip, "/ws/stream")
    check("ws/stream opens for the lines", ok)

    def take(sec):
        """whole frames of both, as they come: nothing is checked meanwhile, or the reader is the slow one"""
        nonlocal rest
        got = {"5026": [], "ws": []}
        t0 = time.monotonic()
        while time.monotonic() - t0 < sec:
            h = f.read(88)
            got["5026"].append(h + f.read(struct.unpack_from("<I", h, 8)[0] - 88))
            _, d, rest = ws_recv(ws, rest)
            got["ws"].append(d)
        return got

    # Every capture first, the checks after: frames checked in between are seconds without a read, and the stream loses then.
    # A capture in which the PC itself stood still (held) is taken again. The gap allowed stays 0.
    con, caps = Raw(ip, 5024), []
    for bus in ("OFF", "SPI", "I2C", "UART"):
        r.w(f"DIG:LIST {bus}")
        take(1.0)   # what was cut before the change
        for _ in range(12):
            pc_held(con)
            a, got = r.q("SYST:STR?"), take(1.5)
            pc = pc_held(con)
            caps.append((bus, pc, f"{a} to {r.q('SYST:STR?')}", got))
            if not pc[2]:
                break
    con.close()
    for bus, pc, why, both in caps:
        for k, got in both.items():
            n = w = wrong = gap = 0
            for d in got:
                first, cnt, fl, g = struct.unpack_from("<IHHI", d, 20)
                n += cnt != 0
                w += fl >> 8 != 0
                wrong += cnt != 0 and not frame_ok(d, cnt, fl >> 8, first, bus)
                gap += g
            txt = f"{n} frames, {w} with lines, {wrong} wrong, gap {gap}; PC held program {pc[0]} us, ACKs {pc[1]} us; {why}"
            if pc[2]:   # says nothing about losses, but no byte may be wrong
                check(f"logic {bus} on {k}: held by the PC, no wrong byte", wrong == 0, txt)
            else:
                check(f"logic {bus} on {k}: length, mask, every byte its own frame's", n > 500 and w == (0 if bus == "OFF" else n)
                      and wrong == 0 and gap == 0, txt)
    check("logic: each bus captured with the PC not standing still", len([c for c in caps if not c[1][2]]) == 4)
    r.w("DIG:ENAB OFF")
    check("port off: listening off", r.q("DIG:LIST?") == "OFF")
    r.w("ACQ OFF")
    r.close()
    s.close()
    ws.close()


def stream(ip, sec, stall=0.0):
    s = socket.create_connection((ip, 5026), 5)
    s.settimeout(5)
    f = s.makefile("rb", 1 << 16)
    n = lost = frames = 0
    seq = cur = run = None
    t0 = time.monotonic()
    total = 0
    while time.monotonic() - t0 < sec:
        h = f.read(88)
        magic, proto, hb, fb, sq, rn, first, cnt, fl, gap, ltot, *_ = struct.unpack("<IHHIIIIHHII", h[:36])
        assert magic == 0x31534150 and hb == 88, "header"
        assert seq is None or sq == seq + 1, "sequence"
        assert corr_ok(h, sq, first, cnt, fl), f"correction {sq} {first} {cnt} {fl:x} {h[48:52].hex()} {h[52:64].hex()}"
        seq = sq
        total += fb
        if not cnt:
            continue
        codes = memoryview(f.read(cnt * 2)).cast("H")
        flags = f.read(cnt)
        assert codes[0] == first * 7 & 0xFFFF and codes[cnt - 1] == (first + cnt - 1) * 7 & 0xFFFF and codes[999] == (first + 999) * 7 & 0xFFFF, "codes"
        assert flags[0] == 0 and flags[1] == 3, "flags"
        if cur is not None and run == rn:
            assert first - cur == gap, f"gap {first - cur} {gap}"
        cur, run = first + cnt, rn
        n += cnt
        lost = ltot
        frames += 1
        if stall and frames == 100:
            time.sleep(stall)
    dt = time.monotonic() - t0
    s.close()
    return n, lost, total / dt / 1e6, dt


def stream_held(ip, sec):
    """stream(), again when it lost samples while the PC itself stood still. A loss without that is returned at once."""
    con = Raw(ip, 5024)
    for _ in range(12):
        pc_held(con)
        x = stream(ip, sec)
        pc = pc_held(con)
        if x[1] == 0 and x[0] / x[3] > 790e3 or not pc[2]:
            break
        print(f"INFO  stream: PC held program {pc[0]} us, ACKs {pc[1]} us: {x[1]} lost, again", flush=True)
    con.close()
    return x


def t_stream(ip):
    r = Raw(ip)
    s = socket.create_connection((ip, 5026), 5)
    s.settimeout(3)
    d = s.recv(88)
    check("stream idle header", len(d) == 88 and struct.unpack("<IHHI", d[:12])[2:] == (88, 88))
    s.close()
    time.sleep(0.2)
    check("ACQ ON", r.q("ACQ ON;ACQ?") == "1")
    n, lost, mbs, dt = stream_held(ip, 6)
    check("stream 800 kSPS, every sample right", n / dt > 790e3 and lost == 0, f"{n / dt / 1e3:.1f} kSPS, {mbs:.2f} MB/s, lost {lost}")
    stopq = threading.Event()
    cnt = [0]
    def ask():
        while not stopq.is_set():
            cnt[0] += r.q("MEAS?") != ""
    th = threading.Thread(target=ask)
    th.start()
    n, lost, mbs, dt = stream_held(ip, 4)
    stopq.set()
    th.join()
    check("stream with MEAS? beside it", n / dt > 790e3 and lost == 0, f"{n / dt / 1e3:.1f} kSPS, {cnt[0]} MEAS?")
    refused, worst = 0, 0.0
    for _ in range(60):   # close with data under way and connect again at once
        t0 = time.monotonic()
        x = socket.socket()
        x.settimeout(3)
        try:
            x.connect((ip, 5026))
            x.recv(1 << 16)
        except ConnectionRefusedError:
            refused += 1
        worst = max(worst, time.monotonic() - t0)
        x.close()
    check("60 quick reconnects: none refused", refused == 0 and worst < 0.4, f"{refused} refused, worst {worst * 1e3:.0f} ms")
    rule = ["OUTPUT", "-p", "tcp", "--dport", "5026", "--tcp-flags", "RST", "RST", "-j", "DROP"]
    subprocess.run(["iptables", "-A"] + rule, check=True)   # the PC's reset gets lost and it answers nothing after it
    x = socket.create_connection((ip, 5026), 5)
    x.recv(1000)
    time.sleep(0.05)
    x.close()
    t0 = time.monotonic()
    x = socket.socket()
    x.settimeout(5)
    try:
        x.connect((ip, 5026))
        x.recv(1000)
        took = time.monotonic() - t0
    except OSError as e:
        took = 99.0
    subprocess.run(["iptables", "-D"] + rule, check=True)
    x.close()
    check("the PC's reset lost: its next stream comes in 0.6 s", took < 0.6, f"{took:.2f} s")
    time.sleep(0.5)
    a = socket.create_connection((ip, 5026), 5)
    b = socket.socket()
    b.settimeout(4)
    try:
        b.connect((ip, 5026))
        two = "connected"
    except ConnectionRefusedError:
        two = "refused"
    except OSError:
        two = "no answer"
    check("a second program on the stream is refused", two == "refused", two)
    b.close()
    a.close()
    time.sleep(0.2)
    n, lost, mbs, dt = stream(ip, 5, stall=1.0)
    check("PC stalls 1 s: the gap is counted, then it goes on", lost > 0 and n > 2.5e6, f"lost {lost}")
    r.w("ACQ OFF")
    r.close()


def t_loss(ip, pct):
    r = Raw(ip)
    t = time.monotonic()
    ok = all(r.q("*IDN?") == "PowerAnalyzer,SMU,TEST,0.0" for _ in range(60))
    check(f"{pct} % packets lost: 60 queries", ok, f"{time.monotonic() - t:.1f} s")
    r.w("ACQ ON")
    n, lost, mbs, dt = stream(ip, 8)
    check(f"{pct} % packets lost: stream stays right", n > 100000, f"{n / dt / 1e3:.0f} kSPS, lost {lost}")
    r.w("ACQ OFF")
    r.close()


def t_fuzz(ip):
    """Random and broken frames straight onto the wire, then a normal query."""
    import random
    random.seed(1)
    s = socket.socket(socket.AF_PACKET, socket.SOCK_RAW)
    s.bind(("t0", 0))
    mac = bytes.fromhex("021122331a2b")
    src = bytes.fromhex("02aabbccddee")
    me, it = socket.inet_aton("10.9.0.9"), socket.inet_aton(ip)
    def csum(b):
        b += b"\0" * (len(b) & 1)
        x = sum(struct.unpack(f">{len(b) // 2}H", b))
        while x >> 16:
            x = (x & 0xFFFF) + (x >> 16)
        return ~x & 0xFFFF
    for i in range(30000):
        kind = i % 4
        if kind == 0:
            f = mac + src + random.choice([b"\x08\x00", b"\x08\x06", b"\x86\xdd"]) + random.randbytes(random.randrange(0, 1400))
        else:
            proto = {1: 6, 2: 17, 3: 1}[kind]
            if kind == 1:
                opts = random.randbytes(random.choice([0, 4, 8, 40]))
                body = struct.pack(">HHIIBBHHH", random.randrange(1024, 1030), random.choice([4880, 5024, 5025, 5026, 80]), random.getrandbits(32),
                                   random.getrandbits(32), (random.choice([5, 5, 5 + len(opts) // 4, 15, 0])) << 4, random.choice([2, 2, 16, 24, 17, 4, 1, 63]),
                                   random.getrandbits(16), 0, 0) + opts + random.randbytes(random.randrange(0, 60))
                co = 16
            elif kind == 2:
                q = struct.pack(">6H", 1, 0, random.randrange(0, 4), 0, 0, 0) + random.randbytes(random.randrange(0, 80))
                if random.random() < 0.5:
                    q = q[:12] + b"\xc0\x0c" + q[12:]
                body = struct.pack(">4H", 5353, random.choice([5353, 5353, 68]), 8 + len(q), 0) + q
                co = None
            else:
                body = bytes([8, 0, 0, 0]) + random.randbytes(random.randrange(0, 600))
                co = 2
            if co:
                ph = me + it + struct.pack(">HH", proto, len(body)) if proto == 6 else b""
                body = body[:co] + struct.pack(">H", csum(ph + body)) + body[co + 2:]
            h = struct.pack(">BBHHHBBH", 0x45, 0, 20 + len(body), i & 0xFFFF, 0, 64, proto, 0) + me + it
            h = h[:10] + struct.pack(">H", csum(h)) + h[12:]
            f = mac + src + b"\x08\x00" + h + body
        s.send(f[:1514])
        if i % 8 == 0:
            time.sleep(0.0005)
    time.sleep(8)    # half-open ones time out
    r = Raw(ip)
    check("30000 broken frames, then a query", r.q("*IDN?").startswith("PowerAnalyzer"))
    r.close()


def t_tool(ip):
    def tool(*a):
        r = subprocess.run([sys.executable, "-u", "tools/eth_test.py", *a], capture_output=True, text=True, timeout=60)
        return r.stdout + r.stderr
    check("eth_test find", ip in tool("find"), tool("find").strip())
    r = tool("scpi", "*IDN?", "VOLT 1", "VOLT?", "NOPE")
    check("eth_test scpi", "PowerAnalyzer" in r and "-113" in r, r.strip().replace("\n", " | "))
    check("eth_test cmd", "ran: pins 1" in tool("--ip", ip, "cmd", "pins 1"))
    r = tool("--ip", ip, "stream", "3", "--acq").strip().splitlines()
    check("eth_test stream", any(re.search(r"(?<!\d)0 lost", x) and re.search(r"(?<!\d)0 seq gaps, 0 resyncs", x) for x in r), " | ".join(r[-2:]))


# ---------------------------------------------------------------- port 80 (net/Http)

def http(ip, method, path, body=b"", headers=None, sock=None):
    """one request; returns (status, headers dict, body). sock: a kept-alive socket"""
    s = sock or socket.create_connection((ip, 80), 10)
    s.settimeout(15)
    h = {"Host": ip, "Content-Length": str(len(body))} if method in ("POST", "PUT") else {"Host": ip}
    h.update(headers or {})
    s.sendall((f"{method} {path} HTTP/1.1\r\n" + "".join(f"{k}: {v}\r\n" for k, v in h.items()) + "\r\n").encode() + body)
    buf = b""
    while b"\r\n\r\n" not in buf:
        d = s.recv(65536)
        if not d:
            raise ConnectionError("closed before the header")
        buf += d
    head, rest = buf.split(b"\r\n\r\n", 1)
    lines = head.decode().split("\r\n")
    st = int(lines[0].split()[1])
    hd = {l.split(":", 1)[0].lower(): l.split(":", 1)[1].strip() for l in lines[1:]}
    n = int(hd.get("content-length", "0")) if method != "HEAD" else 0
    while len(rest) < n:
        d = s.recv(65536)
        if not d:
            break
        rest += d
    if not sock:
        s.close()
    return st, hd, rest[:n]


def ws_open(ip, path, rcvbuf=0):
    import base64
    s = socket.socket()
    if rcvbuf:
        s.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, rcvbuf)
    s.settimeout(10)
    s.connect((ip, 80))
    s.settimeout(10)
    key = base64.b64encode(os.urandom(16)).decode()
    s.sendall((f"GET {path} HTTP/1.1\r\nHost: {ip}\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
               f"Sec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\n\r\n").encode())
    buf = b""
    while b"\r\n\r\n" not in buf:
        buf += s.recv(4096)
    head, rest = buf.split(b"\r\n\r\n", 1)
    import hashlib
    want = base64.b64encode(hashlib.sha1((key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").encode()).digest()).decode()
    ok = head.startswith(b"HTTP/1.1 101") and want.encode() in head
    return s, ok, rest


def ws_send(s, op, data):
    m = os.urandom(4)
    n = len(data)
    hd = bytes([0x80 | op]) + (bytes([0x80 | n]) if n < 126 else bytes([0xFE]) + struct.pack(">H", n))
    s.sendall(hd + m + bytes(b ^ m[i & 3] for i, b in enumerate(data)))


def ws_recv(s, rest=b""):
    buf = rest
    def need(k):
        nonlocal buf
        while len(buf) < k:
            d = s.recv(65536)
            if not d:
                raise ConnectionError("closed")
            buf += d
    need(2)
    op, n, at = buf[0] & 15, buf[1] & 127, 2
    if n == 126:
        need(4)
        n, at = struct.unpack(">H", buf[2:4])[0], 4
    need(at + n)
    return op, buf[at:at + n], buf[at + n:]


def ws_reader(s, rest, out, stop, pause):
    """Reads /ws/stream until stop: (time, first, count, gap) per frame into out. pause: [seconds] to stop reading once."""
    seq = cur = run = None
    buf = bytearray(rest)
    s.settimeout(3)
    while not stop.is_set():
        if pause:
            time.sleep(pause.pop())
        try:
            d = s.recv(1 << 18)
        except socket.timeout:
            continue
        if not d:
            break
        buf += d
        at = 0
        while len(buf) - at >= 4:
            n, h = buf[at + 1] & 127, 2
            if n == 126:
                n, h = buf[at + 2] << 8 | buf[at + 3], 4
            if len(buf) - at < h + n:
                break
            f = bytes(buf[at + h:at + h + n])
            at += h + n
            magic, proto, hb, fb, sq, rn, first, cnt, fl, gap, ltot = struct.unpack("<IHHIIIIHHII", f[:36])
            assert magic == 0x31534150 and fb == n and (seq is None or sq == seq + 1), "frame order"
            seq = sq
            if not cnt:
                continue
            c = memoryview(f[88:88 + cnt * 2]).cast("H")
            assert all(c[i] == (first + i) * 7 & 0xFFFF for i in (0, 511, 1024, cnt - 1)), "codes"
            assert cur is None or run != rn or first - cur == gap, "gap not told"
            cur, run = first + cnt, rn
            out.append((time.monotonic(), first, cnt, gap))
        del buf[:at]


# kind, n, what it is, repeats, 0 lost expected
DROPS = [("mid", 1, "one segment inside a burst", 20, True), ("tail", 1, "the last segment queued", 20, True),
         ("tail", 2, "the last segment and its first resend", 20, True), ("tail", 3, "the last segment and two resends", 10, True),
         ("pair", 1, "two segments, 1 ms apart", 20, True), ("pair", 3, "two segments, 3 ms apart", 20, True),
         *[("burst", n, f"{n} segments in a row", 10, True) for n in (2, 3, 4, 6, 8, 11)],
         *[("bre", n, f"{n} segments in a row and the first resend", 10, True) for n in (1, 2, 4, 8, 11)],
         ("out", 2, "all we send for 2 ms", 20, True), ("out", 8, "all we send for 8 ms", 10, True),
         ("in", 8, "all ACKs for 8 ms", 10, True), ("loop", 8, "main loop stands still 8 ms", 10, True),
         ("read", 30, "the page reads nothing for 30 ms", 8, None), ("read", 60, "... 60 ms", 8, None),
         ("read", 100, "... 100 ms", 8, None), ("read", 200, "... 200 ms", 5, None), ("read", 300, "... 300 ms", 5, None)]


def t_drop(ip):
    """Losses at a chosen place while /ws/stream runs: what the page loses. The gap in the header must tell every one."""
    import random
    random.seed(3)
    r, con = Raw(ip), Raw(ip, 5024)
    check("drop: ACQ ON", r.q("ACQ ON;ACQ?") == "1")
    s, ok, rest = ws_open(ip, "/ws/stream")
    out, stop, pause = [], threading.Event(), []
    th = threading.Thread(target=ws_reader, args=(s, rest, out, stop, pause), daemon=True)
    th.start()
    time.sleep(1.0)
    ask = (lambda: "") if os.environ.get("PA_NET_OLD") else (lambda: r.q("SYST:STR?"))   # PA_NET_OLD: a stack without the counters

    def counts():
        """the unit's count and the reader's, with nothing lost between two looks: every loss has its header by then"""
        for _ in range(40):
            a = ask()
            time.sleep(0.5)
            n = sum(g for _, _, _, g in out) // 2048
            if ask() == a:
                return [int(x) for x in a.split(",") if x], n
        return [], 0

    base, narrow = ask(), False
    t0, spans = counts(), []
    print(f"      first second: {sum(g for _, _, _, g in out)} samples lost, longest pause of the test program {con.q('pass')} us; {base}", flush=True)
    only = os.environ.get("PA_DROP", "").split(",")   # e.g. bre11,tail3: these alone, 5 times as often
    for kind, n, what, reps, want in DROPS:
        if only != [""]:
            if f"{kind}{n}" not in only:
                continue
            reps *= 5
        if kind == "read" and not narrow:   # stalls on a new connection with a fixed 64 KB buffer: Linux grows its own to megabytes
            spans.append((t0, counts()))
            stop.set()
            th.join()
            s.close()
            time.sleep(0.5)
            narrow, stop = True, threading.Event()
            s, ok, rest = ws_open(ip, "/ws/stream", 65536)
            out = []
            th = threading.Thread(target=ws_reader, args=(s, rest, out, stop, pause), daemon=True)
            th.start()
            time.sleep(1.0)
            t0 = counts()
        lost, void = [], 0
        while len(lost) < reps and void < 5 * reps:
            pc_held(con)
            k = len(out)
            if kind == "read":
                pause.append(n / 1000)
            else:
                con.q(f"drop {kind} {n}")
            time.sleep(0.5 + n / 1000 + random.random() * 0.02)
            pc = pc_held(con)
            if pc[0] > 4000 if kind == "read" else pc[2]:   # again. "read" makes the silence itself
                void += 1
                continue
            lost.append(sum(g for _, _, _, g in out[k:]))
        hit = sum(x > 0 for x in lost)
        told = ask()
        check(f"drop: {what}", len(lost) == reps and (want is None or hit == 0),
              f"{hit} of {reps} lost samples, worst {max(lost, default=0)} ({max(lost, default=0) / 800:.1f} ms), mean {sum(lost) / reps:.0f}; {void} void, {told}")
    spans.append((t0, counts()))
    stop.set()
    th.join()
    if base.count(",") == 4:
        full = all(len(a[0]) == 5 and len(b[0]) == 5 for a, b in spans)
        d = [sum(b[0][k] - a[0][k] for a, b in spans) for k in range(5)] if full else []
        total = sum(b[1] - a[1] for a, b in spans)
        check("drop: SYST:STR? = the gaps in the headers, by reason", full and d[0] == total and sum(d[1:]) == d[0], f"{d}, headers {total}")
    s.close()
    r.w("ACQ OFF")
    r.close()
    con.close()


def t_web(ip):
    import hashlib, json
    st, hd, b = http(ip, "GET", "/")
    check("web: no app yet, / is 404", st == 404, str(st))
    files = {"INDEX.HTM": b"<!doctype html><title>PA</title>", "APP.JS": os.urandom(115650), "APP.CSS": b"body{}" * 300,
             "ENGINE.WSM": os.urandom(28600), "BAR400.WF2": os.urandom(20000)}
    ver = {"app": "PowerAnalyzer", "version": "1.2.3", "built": "2026-12-21",
           "files": [{"file": k, "bytes": len(v), "sha256": hashlib.sha256(v).hexdigest()} for k, v in files.items()]}
    vb = json.dumps(ver).encode()
    st, _, b = http(ip, "POST", "/api/update/begin", vb)
    check("web update: begin", st == 200 and json.loads(b)["ok"], f"{st} {b}")
    s = socket.create_connection((ip, 80), 10)
    good = True
    for k, v in files.items():
        st, _, b = http(ip, "PUT", f"/api/update/file/{k.lower()}", v, sock=s)
        j = json.loads(b)
        good = good and st == 200 and j["sha256"] == hashlib.sha256(v).hexdigest() and j["size"] == len(v)
    s.close()
    check("web update: 5 files on one keep-alive connection, sha256 and size back", good, f"{st} {b}")
    st, _, b = http(ip, "POST", "/api/update/commit")
    check("web update: commit", st == 200 and json.loads(b)["ok"], f"{st} {b}")
    st, hd, b = http(ip, "GET", "/")
    check("web: / is INDEX.HTM, text/html, no-cache", st == 200 and b == files["INDEX.HTM"] and hd["content-type"].startswith("text/html")
          and hd["cache-control"] == "no-cache", f"{st} {hd}")
    t0 = time.monotonic()
    st, hd, b = http(ip, "GET", "/app.js?v=1.2.3")
    dt = time.monotonic() - t0
    check("web: APP.JS in any case, query ignored, cached by version", st == 200 and b == files["APP.JS"] and
          hd["content-type"] == "text/javascript" and "immutable" in hd["cache-control"], f"{st} {len(b)} B {dt:.2f} s")
    st, hd, b = http(ip, "GET", "/ENGINE.WSM")
    check("web: wasm type", st == 200 and b == files["ENGINE.WSM"] and hd["content-type"] == "application/wasm", str(st))
    st, hd, b = http(ip, "GET", "/PA.VER")
    check("web: PA.VER is the new version, no-cache", st == 200 and json.loads(b)["version"] == "1.2.3" and hd["cache-control"] == "no-cache", str(st))
    st, hd, b = http(ip, "HEAD", "/APP.CSS")
    check("web: HEAD gives the length only", st == 200 and hd["content-length"] == str(len(files["APP.CSS"])) and b == b"", str(hd))
    check("web: other names 404", http(ip, "GET", "/FONTS.BIN")[0] == 404 and http(ip, "GET", "/UPD/APP.JS")[0] == 404 and
          http(ip, "GET", "/nope.htm")[0] == 404)
    check("web: DELETE is 501, POST to a file 405", http(ip, "DELETE", "/APP.JS")[0] == 501 and http(ip, "POST", "/APP.JS")[0] == 405)
    check("web update: GET on a step is 405, an unknown step 404", http(ip, "GET", "/api/update/begin")[0] == 405 and
          http(ip, "POST", "/api/update/nope")[0] == 404)
    check("web update: commit without begin is 400", http(ip, "POST", "/api/update/commit")[0] == 400)

    # a corrupt upload is refused at commit and the old app stays
    files2 = dict(files, **{"APP.JS": os.urandom(5000)})
    ver2 = dict(ver, version="1.2.4", files=[{"file": k, "bytes": len(v), "sha256": hashlib.sha256(v).hexdigest()} for k, v in files2.items()])
    http(ip, "POST", "/api/update/begin", json.dumps(ver2).encode())
    for k, v in files2.items():
        http(ip, "PUT", f"/api/update/file/{k}", v if k != "APP.JS" else v[:-1] + bytes([v[-1] ^ 1]))
    st, _, b = http(ip, "POST", "/api/update/commit")
    check("web update: a corrupt file is refused at commit", st == 400 and not json.loads(b)["ok"], f"{st} {b}")
    check("web update: the old app stays", http(ip, "GET", "/APP.JS")[2] == files["APP.JS"] and
          json.loads(http(ip, "GET", "/PA.VER")[2])["version"] == "1.2.3")
    st, _, b = http(ip, "POST", "/api/update/abort")
    check("web update: abort", st == 200, f"{st} {b}")

    # one clip
    clip = os.urandom(150001)
    st, _, b = http(ip, "PUT", "/api/file/intro.pav", clip)
    check("clip upload: stored, sha256 and size back", st == 200 and json.loads(b)["size"] == len(clip) and
          json.loads(b)["sha256"] == hashlib.sha256(clip).hexdigest(), f"{st} {b}")
    check("clip upload: only .PAV, only PUT", http(ip, "PUT", "/api/file/FONTS.BIN", b"x")[0] == 400 and
          http(ip, "POST", "/api/file/INTRO.PAV", b"x")[0] == 405)
    r = [http(ip, "PUT", "/api/file/FONTS.BIN", b"x")[0] for _ in range(12)]
    check("refused bodies leave every slot working (12 in a row)", r == [400] * 12, str(r))
    check("clip upload: the app still answers", http(ip, "GET", "/APP.JS")[2] == files["APP.JS"])

    # WebSockets
    s, ok, rest = ws_open(ip, "/ws/scpi")
    check("ws/scpi: handshake, accept key", ok)
    ws_send(s, 1, b"*IDN?")
    op, d, rest = ws_recv(s, rest)
    check("ws/scpi: *IDN? answered in one text message", op == 1 and d.startswith(b"PowerAnalyzer"), repr(d[:60]))
    s2, ok2, rest2 = ws_open(ip, "/ws/scpi")
    ws_send(s2, 1, b"VOLT 1")
    ws_send(s2, 1, b"SYST:ERR?")
    op, d, rest2 = ws_recv(s2, rest2)
    check("ws/scpi: a second page is query-only (-203)", ok2 and d.startswith(b"-203"), repr(d))
    # a changed setting is told to who asked for it, without a question, and only to them
    ws_send(s2, 1, b"NOTIFY")
    ws_send(s2, 1, b"SYST:RSEN?")
    op, d, rest2 = ws_recv(s2, rest2)
    check("ws/scpi: NOTIFY has no answer of its own, also for the second page", d == b"0", repr(d))
    t0 = time.time()
    ws_send(s, 1, b"SYST:RSEN ON")
    op, d, rest2 = ws_recv(s2, rest2)
    check("ws/scpi: another client's setting is told at once", op == 1 and d == b"!" and time.time() - t0 < 0.3, f"{d!r} {time.time() - t0:.3f} s")
    ws_send(s2, 1, b"SYST:RSEN?")
    op, d, rest2 = ws_recv(s2, rest2)
    check("ws/scpi: and read back, told once", d == b"1", repr(d))
    ws_send(s, 1, b"SYST:RSEN OFF;:SYST:RSEN?")
    op, d, rest = ws_recv(s, rest)
    check("ws/scpi: who did not ask is told nothing", d == b"0", repr(d))
    op, d, rest2 = ws_recv(s2, rest2)
    check("ws/scpi: told again for the next change", d == b"!", repr(d))
    st, _, b = http(ip, "POST", "/api/update/begin", vb, headers={})
    check("web update: allowed from the driver's PC (same address here)", st == 200, f"{st} {b}")
    http(ip, "POST", "/api/update/abort")
    ws_send(s, 9, b"hi")
    op, d, rest = ws_recv(s, rest)
    check("ws: ping answered with pong", op == 10 and d == b"hi")
    ws_send(s, 8, struct.pack(">H", 1000))
    op, d, rest = ws_recv(s, rest)
    check("ws: close answered", op == 8)
    s.close()
    time.sleep(0.3)
    ws_send(s2, 1, b"VOLT 1")
    ws_send(s2, 1, b"SYST:ERR?")
    op, d, rest2 = ws_recv(s2, rest2)
    check("ws/scpi: the second page drives once the first is gone", d.startswith(b"0") or d.startswith(b"+0"), repr(d))
    s2.close()

    s, ok, rest = ws_open(ip, "/ws/stream")
    sb, okb, _ = ws_open(ip, "/ws/stream")
    check("ws/stream: a second one is refused", not okb)
    sb.close()
    r = Raw(ip)
    check("ws/stream: ACQ ON", r.q("ACQ ON;ACQ?") == "1")
    con = Raw(ip, 5024)
    seq, base = None, 0
    for _ in range(12):   # the PC stood still: again
        pc_held(con)
        n = lost = msgs = bad = 0
        t0 = time.monotonic()
        while time.monotonic() - t0 < 4.0:
            op, d, rest = ws_recv(s, rest)
            msgs += 1
            magic, proto, hb, fb, sq, rn, first, cnt, fl, gap, ltot = struct.unpack("<IHHIIIIHHII", d[:36])
            ok = op == 2 and magic == 0x31534150 and hb == 88 and fb == len(d) and (seq is None or sq == seq + 1) and corr_ok(d, sq, first, cnt, fl)
            seq = sq
            if ok and cnt:
                codes = memoryview(d[88:88 + cnt * 2]).cast("H")
                ok = codes[0] == first * 7 & 0xFFFF and codes[cnt - 1] == (first + cnt - 1) * 7 & 0xFFFF
                n += cnt
                lost = ltot - base
            bad += 0 if ok else 1
        dt, pc = time.monotonic() - t0, pc_held(con)
        base += lost
        if not pc[2] or bad or lost == 0 and n / dt > 790e3:
            break
        print(f"INFO  ws/stream: PC held program {pc[0]} us, ACKs {pc[1]} us: {lost} lost, again", flush=True)
    con.close()
    r.w("ACQ OFF")
    r.close()
    check("ws/stream: PAS1 frames as on 5026, one a message, every sample right", bad == 0 and n / dt > 790e3 and lost == 0,
          f"{msgs} messages, {n / dt / 1e3:.1f} kSPS, lost {lost}, bad {bad}")
    s.close()


def unpack(f):
    """a frame of /ws/stream6 (net/Pack.h) back to a plain one"""
    n, co, fo = struct.unpack_from("<H", f, 24)[0], *struct.unpack_from("<II", f, 52)
    w, r = [], fo
    for k in range(0, n // 4, 32):
        m = struct.unpack_from("<I", f, r)[0]; r += 4
        for j in range(32):
            x = w[k + j - 25] if k + j >= 25 else 0
            if m >> j & 1: x = struct.unpack_from("<I", f, r)[0]; r += 4
            w.append(x)
    fl = struct.pack(f"<{n // 4}I", *w)
    was, c, r, k = [0] * 8, [], co, 0
    while k < n:
        ws = f[r]; r += 1
        for b in (ws & 15, ws >> 4):
            b = 16 if b == 15 else b
            v = int.from_bytes(f[r:r + b], "little"); r += b
            for j in range(8):
                z, q = v >> (j * b) & (1 << b) - 1, fl[k] & 7
                was[q] = was[q] + (z >> 1 ^ -(z & 1)) & 0xFFFF; c.append(was[q]); k += 1
    assert r == fo
    return b"PAS1" + f[4:8] + struct.pack("<I", 88 + 3 * n) + f[12:88] + struct.pack(f"<{n}H", *c) + fl


def t_group(ip, name="stream5"):
    """/ws/stream5: up to 5 frames a message, each sent at once as a piece, 10 ms at most, nothing lost"""
    s, ok, rest = ws_open(ip, "/ws/" + name)
    check(f"ws/{name} opens", ok)
    r = Raw(ip)
    check(f"ws/{name}: ACQ ON", r.q("ACQ ON;ACQ?") == "1")
    buf, seq, msg, fr, long_, bad, sizes = bytearray(rest), None, bytearray(), 0, 0., 0, {}
    raw = []
    t0, t1, n, lost, base = time.monotonic(), 0., 0, 0, None
    def frames(m):
        nonlocal seq, n, lost, base, bad
        at = k = 0
        while at < len(m):
            magic, proto, hb, fb, sq, rn, first, cnt, fl, gap, ltot = struct.unpack("<IHHIIIIHHII", m[at:at + 36])
            f = bytes(m[at:at + fb])
            if name == "stream6" and magic == 0x31534150 and cnt: hb -= 4; f = f[:88] + f[92:]   # behind: sent plain, its header as long as the others
            if magic == 0x315A4150 and cnt and len(f) == fb: raw.append(f); hb -= 4; f = unpack(f); magic = struct.unpack("<I", f[:4])[0]
            good = magic == 0x31534150 and hb == 88 and len(f) == (88 + cnt * 3 if cnt else fb) and (seq is None or sq == seq + 1)
            if good and cnt:
                c = memoryview(f[88:88 + cnt * 2]).cast("H")
                good = c[0] == first * 7 & 0xFFFF and c[cnt - 1] == (first + cnt - 1) * 7 & 0xFFFF
                n += cnt; base = ltot if base is None else base; lost = ltot - base
            seq, at, k = sq, at + fb, k + 1
            bad += not good
        return k
    def read(until):
        nonlocal msg, fr, long_, t1, bad
        while time.monotonic() < until:
            try: d = s.recv(1 << 18)
            except socket.timeout: return
            if not d: bad += 1; return
            buf.extend(d); at = 0; now = time.monotonic()
            while len(buf) - at >= 2:
                op, k, h = buf[at] & 15, buf[at + 1] & 127, 2
                if k == 126:
                    if len(buf) - at < 4: break
                    k, h = buf[at + 2] << 8 | buf[at + 3], 4
                if len(buf) - at < h + k: break
                if op in (0, 2):
                    bad += (op == 2) != (fr == 0)
                    if fr == 0: t1 = now
                    msg += buf[at + h:at + h + k]; fr += 1
                    if buf[at] & 128:
                        c = frames(msg); sizes[c] = sizes.get(c, 0) + 1; long_ = max(long_, now - t1); msg = bytearray(); fr = 0
                else: bad += 1
                at += h + k
            del buf[:at]
    s.settimeout(.5)
    read(t0 + 4); dt = time.monotonic() - t0
    r.w("ACQ OFF"); read(time.monotonic() + .6)
    check(f"ws/{name}: whole messages, frames in order, every sample right", bad == 0 and lost == 0 and n / dt > 790e3, f"{n / dt / 1e3:.1f} kSPS, lost {lost}, bad {bad}, frames a message {sizes}")
    check(f"ws/{name}: 4 of 5 messages hold 5 frames, none more", sizes.get(5, 0) > .8 * sum(v for k, v in sizes.items() if k > 1) and max(sizes) == 5, sizes)
    check(f"ws/{name}: nothing is left open when it stops", fr == 0, f"{fr} pieces open, longest message {long_ * 1e3:.1f} ms")
    if raw: check("ws/stream6: packed", max(map(len, raw)) < 4000, f"{len(raw)} frames, {sum(map(len, raw)) // len(raw)} bytes each")
    r.close(); s.close()


def t_files(ip):
    """MMEM:CAT?, MMEM:DEL and SYST:COMM:DRIV?, on the card t_web left behind."""
    def eq(r, q, want):
        g = r.q(q)
        check(f"SCPI {q}", g == want, g if g == want else f"got {g!r}, want {want!r}")
    E, NO = ";:SYST:ERR?", '0,"No error"'
    r = Raw(ip)
    def files(frm=""):
        g = r.q("MMEM:CAT?" + frm).split(",")
        return [tuple(g[i:i + 3]) for i in range(0, len(g), 3)]
    f = files()
    names = [x[0].strip('"') for x in f]
    check("SCPI MMEM:CAT? names, sizes, dates", {"INDEX.HTM", "APP.JS", "PA.VER", "INTRO.PAV"} <= set(names) and
          dict((a.strip('"'), b) for a, b, _ in f)["INTRO.PAV"] == "150001" and all(d == "2026-12-21" for _, _, d in f), str(f))
    check("SCPI MMEM:CAT? 1: from the second on", files(" 1") == f[1:])
    eq(r, "MMEM:CAT? 99", '"",0,0')
    eq(r, "MMEM:CAT? 1 V" + E, '-131,"Invalid suffix"')
    for k in range(25):
        http(ip, "PUT", f"/api/file/C{k}.PAV", b"x" * (k + 1))
    a, b = files(), files(" 20")
    check("SCPI MMEM:CAT? 20 files an answer, the rest from 20 on", len(a) == 20 and len(b) == len(f) + 25 - 20 and
          len(set(x[0] for x in a + b)) == len(f) + 25, f"{len(a)} + {len(b)}")
    for k in range(25):
        r.w(f'MMEM:DEL "C{k}.PAV"')
    eq(r, "SYST:ERR?", NO)
    check("SCPI MMEM:DEL: gone, the others stay", files() == f)
    eq(r, 'MMEM:DEL "C1.PAV"' + E, '-256,"File name not found"')
    eq(r, "MMEM:DEL 'intro.pav'" + E, NO)
    check("SCPI MMEM:DEL in any case, with ' too", "INTRO.PAV" not in [x[0].strip('"') for x in files()])
    for n in ("APP.JS", "PA.VER", "fonts.bin", "PANEL.BIN"):
        eq(r, f'MMEM:DEL "{n}"' + E, '-221,"Settings conflict; the unit needs this file"')
    eq(r, 'MMEM:DEL "UPD/APP.JS"' + E, '-257,"File name error"')
    r.w('MMEM:DEL "C1.PAV')
    eq(r, "SYST:ERR?", '-102,"Syntax error"')
    eq(r, 'MMEM:DEL' + E, '-109,"Missing parameter"')
    # the card in use by a clip: given up after 3 s, the next one works, and so do the pages
    c = socket.create_connection((ip, 5024), 5)
    c.sendall(b"cardbusy 4500\n")
    time.sleep(0.2)
    t0 = time.monotonic()
    eq(r, "MMEM:CAT?" + E, '-250,"Mass storage error; SD card in use"')
    dt = time.monotonic() - t0
    check("SCPI MMEM:CAT? gives up after 3 s", 2.5 < dt < 4, f"{dt:.1f} s")
    # a client that goes away in the middle does not keep the card
    r2 = Raw(ip)
    r2.w("MMEM:CAT?")
    time.sleep(0.1)
    r2.close()
    time.sleep(2.5)
    check("SCPI MMEM:CAT?: a closed connection gives the card back", len(files()) == len(f) - 1 and http(ip, "GET", "/APP.JS")[0] == 200)
    c.close()
    # two clients at once: both answered, never mixed
    r3 = Raw(ip)
    bad = 0
    for _ in range(20):
        r.w("MMEM:CAT?" + E)
        r3.w("MMEM:CAT?" + E)
        for g in (r.r(), r3.r()):
            bad += 0 if g.endswith(NO) and g.startswith('"') or g == '-250,"Mass storage error; SD card in use"' else 1
    check("SCPI MMEM:CAT? from two clients", bad == 0, f"{bad} bad")
    r3.close()
    # who drives
    eq(r, "SYST:COMM:DRIV?", "0")
    s, _, rest = ws_open(ip, "/ws/scpi")
    s2, _, rest2 = ws_open(ip, "/ws/scpi")
    def ask(s, rest, q):
        ws_send(s, 1, q)
        _, d, rest = ws_recv(s, rest)
        return d.decode().strip(), rest
    a, rest = ask(s, rest, b"SYST:COMM:DRIV?")
    b, rest2 = ask(s2, rest2, b"SYST:COMM:DRIV?")
    check("SYST:COMM:DRIV?: 1 for the page that drives, 2 for the next, 2 for port 5025", (a, b, r.q("SYST:COMM:DRIV?")) == ("1", "2", "2"), f"{a} {b}")
    ws_send(s2, 1, b"SYST:REB")
    a, rest2 = ask(s2, rest2, b"SYST:ERR?")
    ws_send(s2, 1, b'MMEM:DEL "APP.CSS"')
    b, rest2 = ask(s2, rest2, b"SYST:ERR?")
    check("SYST:REB and MMEM:DEL refused for a page that does not drive", a.startswith("-203") and b.startswith("-203"), f"{a} {b}")
    a, rest2 = ask(s2, rest2, b"MMEM:CAT?")
    check("MMEM:CAT? works for it", a.startswith('"'), a[:60])
    s.close()
    time.sleep(0.4)
    a, rest2 = ask(s2, rest2, b"SYST:COMM:DRIV?")
    check("SYST:COMM:DRIV?: the next page has it once the first is gone", a == "1", a)
    s2.close()
    time.sleep(0.3)
    eq(r, "SYST:COMM:DRIV?", "0")
    r.close()


def t_fw(ip):
    """the firmware update over real HTTP: PA_PAFW, a real file (tools/fw_file.py)"""
    f = open(os.environ["PA_PAFW"], "rb").read()
    api = lambda m, p="", h=None: (lambda r: (r[0], json.loads(r[2])))(http(ip, m, "/api/fw" + p, headers=h))
    st, j = api("GET")
    check("fw: status", st == 200 and j["stage"] == "idle" and j["flash"] == 960 and j["panel"] == "0.1", j)
    old = j["fw"]
    check("fw: refusals", api("POST", "/start/3")[1] == {"ok": False, "error": "No checked file."} and api("GET", "/check")[0] == 405 and
          api("POST", "/nope")[0] == 404 and api("POST", "/start/9")[0] == 404 and api("POST", "/back")[0] == 409)
    check("fw: a page of another site is refused", api("GET", "", {"Origin": "http://evil.example"})[0] == 403 and
          api("POST", "/check", {"Origin": "http://evil.example"})[0] == 403)
    st, _, b = http(ip, "PUT", "/api/file/FW.PAF", f)
    check("fw: file on the card", st == 200 and json.loads(b)["sha256"] == hashlib.sha256(f).hexdigest(), b[:100])
    check("fw: not served to anyone", http(ip, "GET", "/FW.PAF")[0] == 404)

    def until(*want, sec=60):
        end, seen = time.monotonic() + sec, []
        while time.monotonic() < end:
            j = api("GET")[1]
            if not seen or seen[-1] != j["stage"]:
                seen.append(j["stage"])
            if j["stage"] in want:
                return j, seen
            time.sleep(0.05)
        return j, seen
    check("fw: check", api("POST", "/check")[0] == 200 and until("ready", "failed")[0]["stage"] == "ready", api("GET")[1])
    open("/tmp/pa-net/out-on", "w").close()
    time.sleep(0.1)
    check("fw: output on, refused", api("POST", "/start/3") == (409, {"ok": False, "error": "Output is on."}) and api("GET")[1]["hold"] == "Output is on.")
    os.remove("/tmp/pa-net/out-on")
    time.sleep(0.1)
    check("fw: start", api("POST", "/start/3")[0] == 200)
    check("fw: no other file meanwhile", http(ip, "PUT", "/api/file/FW.PAF", f[:200])[0] == 409 and api("POST", "/start/3")[0] == 409)
    j, seen = until("done", "failed")
    check("fw: to the end over the restart", j["stage"] == "done" and j["what"] == "panel" and j["back"] == old and
          [s for s in seen if s in ("trial", "panel", "done")] == ["trial", "panel", "done"], (j, seen))
    d = http(ip, "PUT", "/api/file/FW.PAF", f[:-512] + b"\0" * 0)
    api("POST", "/check")
    check("fw: a file cut short", until("ready", "failed")[0]["err"] == "File cut short.", d[0])


def t_web_slots(ip, pid):
    """a browser opens connections ahead: a 5th closes the one idle after its answer, never one that has not asked yet"""
    import select
    import signal
    import threading
    k = socket.create_connection((ip, 80), 10)
    st0 = http(ip, "GET", "/PA.VER", sock=k)[0]
    new = [socket.create_connection((ip, 80), 10) for _ in range(3)]
    time.sleep(0.2)
    got = []

    def fifth():
        t0 = time.monotonic()
        try:
            got.append((http(ip, "GET", "/PA.VER")[0], time.monotonic() - t0))
        except OSError as e:
            got.append((str(e), time.monotonic() - t0))
    th = threading.Thread(target=fifth)
    th.start()
    time.sleep(0.4)   # its first SYN is held by now
    res = []
    for x in new:
        try:
            res.append(http(ip, "GET", "/APP.CSS", sock=x)[0])
        except OSError as e:
            res.append(type(e).__name__)
        x.close()
    th.join()
    k.settimeout(2)
    try:
        end = k.recv(10) == b""
    except OSError:
        end = False
    k.close()
    check("web slots full: connections that have not asked yet stay, their files come", st0 == 200 and res == [200] * 3, str(res))
    check("web slots full: the one idle after an answer goes, the 5th is served", end and got[0][0] == 200 and got[0][1] < 4, f"{end} {got}")
    time.sleep(0.3)

    def like_browser(ss, stop):   # closes its side as soon as the unit closes
        ss = list(ss)
        while ss and not stop.is_set():
            for y in select.select(ss, [], [], 0.05)[0]:
                ss.remove(y)
                y.close()

    # nobody has asked: a new one still gets in
    new = [socket.create_connection((ip, 80), 10) for _ in range(4)]
    stop = threading.Event()
    br = threading.Thread(target=like_browser, args=(new, stop))
    br.start()
    t0 = time.monotonic()
    try:
        st = http(ip, "GET", "/PA.VER")[0]
    except OSError as e:
        st = str(e)
    dt = time.monotonic() - t0
    stop.set()
    br.join()
    for x in new:
        x.close()
    check("web slots full of connections that never ask: a new one gets in", st == 200 and dt < 8, f"{st} {dt:.1f} s")
    time.sleep(0.3)

    # two SYNs between two passes (the program is held meanwhile): two make room, not more
    ks = [socket.create_connection((ip, 80), 10) for _ in range(4)]
    st0 = [http(ip, "GET", "/PA.VER", sock=x)[0] for x in ks]
    got = []
    stop = threading.Event()
    br = threading.Thread(target=like_browser, args=(ks, stop))
    br.start()
    ts = [threading.Thread(target=fifth) for _ in range(2)]
    os.kill(pid, signal.SIGSTOP)
    for x in ts:
        x.start()
    time.sleep(0.2)
    os.kill(pid, signal.SIGCONT)
    for x in ts:
        x.join()
    stop.set()
    br.join()
    left = 0
    for x in ks:
        try:
            left += 1 if http(ip, "GET", "/PA.VER", sock=x)[0] == 200 else 0
        except OSError:
            pass
        x.close()
    check("two new ones at once: both in at once, two others stay", st0 == [200] * 4 and [g[0] for g in got] == [200, 200]
          and max(g[1] for g in got) < 0.7 and left == 2, f"{got} {left} left")
    time.sleep(0.3)

    # the page's load: /ws/scpi, 3 idle after their files, 2 the browser opened ahead that never ask, then /ws/stream
    w = ws_open(ip, "/ws/scpi")
    w = w[0] if isinstance(w, tuple) else w
    ks = [socket.create_connection((ip, 80), 10) for _ in range(3)]
    st0 = [http(ip, "GET", "/PA.VER", sock=x)[0] for x in ks]
    stop = threading.Event()
    br = threading.Thread(target=like_browser, args=(ks, stop))
    br.start()
    ahead = []
    os.kill(pid, signal.SIGSTOP)
    for _ in range(2):
        x = socket.socket()
        x.setblocking(False)
        x.connect_ex((ip, 80))
        ahead.append(x)
        time.sleep(0.02)
    got = []

    def page():
        t0 = time.monotonic()
        try:
            v = ws_open(ip, "/ws/stream")
            got.append(("ok", time.monotonic() - t0))
            (v[0] if isinstance(v, tuple) else v).close()
        except (OSError, AssertionError) as e:
            got.append((str(e), time.monotonic() - t0))
    th = threading.Thread(target=page)
    th.start()
    time.sleep(0.1)
    os.kill(pid, signal.SIGCONT)
    th.join()
    stop.set()
    br.join()
    for x in ks + ahead + [w]:
        x.close()
    check("the stream gets its slot behind connections opened ahead, no SYN again", st0 == [200] * 3 and got[0][0] == "ok" and got[0][1] < 0.7, str(got))


def t_origin(ip):
    """A page of another site may not open a WebSocket nor change anything; a foreign name that points here neither. Programs send no Origin."""
    import json
    name = "poweranalyzer-1a2b"
    def ask(method, path, headers, body=b"", cut=None):
        s = socket.create_connection((ip, 80), 10)
        s.settimeout(10)
        s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        extra = ["Upgrade: websocket", "Connection: Upgrade", "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==", "Sec-WebSocket-Version: 13"] \
            if path.startswith("/ws/") else [f"Content-Length: {len(body)}"]
        m = (f"{method} {path} HTTP/1.1\r\n" + "".join(h + "\r\n" for h in headers + extra) + "\r\n").encode() + body
        for part in ([m] if cut is None else [m[:cut], m[cut:]]):
            s.sendall(part)
            if cut is not None:
                time.sleep(0.05)   # two segments
        b = b""
        while b"\r\n\r\n" not in b:
            d = s.recv(4096)
            if not d:
                break
            b += d
        s.close()
        return int(b.split()[1]) if b else 0
    both = lambda h: [f"Host: {h}", f"Origin: http://{h}"]
    good = [both(ip), [f"Host: {ip}:80", f"Origin: http://{ip}"], [f"Origin: http://{ip}:80", f"Host: {ip}"], [f"Host: {ip}", f"Origin: ws://{ip}"],
            both(name), both(name + ".local"), ["Host: PowerAnalyzer-1A2B.local", "Origin: http://poweranalyzer-1a2b.LOCAL"]]
    program = [[f"Host: {ip}"], [], ["Host: any.example"]]
    evil = [[f"Host: {ip}", "Origin: http://evil.example"], [f"Host: {ip}", "Origin: null"], [f"Origin: http://{ip}"],
            [f"Host: {ip}", "Origin: http://localhost:5320"], [f"Host: {ip}", "Origin: http://10.9.0.51"], [f"Host: {ip}", f"Origin: http://{ip}:8080"]]
    foreign = [both(h) for h in ("evil.example", "x" + name, "x." + name + ".local", name + "x", name + ".evil.example", name + ".local.evil.example",
                                 "1.2.3", "1.2.3.4.5", "1.2.3.256", "10.9.0.050", "1.2.3.4.evil.example", ip + ":8080")]
    ver = json.dumps({"app": "PowerAnalyzer", "version": "6.6.6", "built": "2026-12-23",
                      "files": [{"file": "INDEX.HTM", "bytes": 1, "sha256": "0" * 64}]}).encode()
    for path in ("/ws/scpi", "/ws/stream"):
        g = [ask("GET", path, h) for h in program + good]
        check(f"origin {path}: a program, or the unit's own page: opens", g == [101] * len(g), str(g))
        g = [ask("GET", path, h) for h in evil]
        check(f"origin {path}: another site, null, no Host, localhost, another unit, another port: 403", g == [403] * len(g), str(g))
        g = [ask("GET", path, h) for h in foreign]
        check(f"origin {path}: a foreign name on both Host and Origin: 403", g == [403] * len(g), str(g))
    old = http(ip, "GET", "/PA.VER")[2]
    change = [("POST", "/api/update/begin", ver), ("PUT", "/api/update/file/INDEX.HTM", b"x"), ("POST", "/api/update/file/INDEX.HTM", b"x"),
              ("POST", "/api/update/commit", b""), ("POST", "/api/update/abort", b""), ("PUT", "/api/file/EVIL.PAV", b"x")]
    for m, p, body in change:
        g = [ask(m, p, h, body) for h in evil + foreign]
        check(f"origin {m} {p}: another site or a foreign name: 403", g == [403] * len(g), str(g))
    check("origin: no refused update began", ask("POST", "/api/update/commit", [f"Host: {ip}"]) == 400)
    g = [(ask("POST", "/api/update/begin", h, ver), ask("POST", "/api/update/abort", evil[0]), ask("PUT", "/api/file/A.TXT", h, b"x"),
          ask("POST", "/api/update/abort", h)) for h in program + good]
    check("origin: a program or the own page begins and aborts, another site's abort is refused", g == [(200, 403, 400, 200)] * len(g), str(g))
    check("origin: the app on the card is the same", http(ip, "GET", "/PA.VER")[2] == old)
    check("origin: reading an app file stays open to all", [ask("GET", "/PA.VER", h) for h in (evil[0], foreign[0])] == [200, 200])
    for m, p, hs, want in (("GET", "/ws/scpi", good[0], 101), ("GET", "/ws/scpi", evil[0], 403), ("GET", "/ws/scpi", foreign[1], 403),
                           ("POST", "/api/update/abort", good[0], 200), ("POST", "/api/update/abort", evil[0], 403), ("POST", "/api/update/abort", foreign[1], 403)):
        a = len(f"{m} {p} HTTP/1.1\r\n")
        n = a + len(hs[0]) + 2
        g = [ask(m, p, hs, b"", k) for k in (5, a + 3, a + 9, n - 4, n - 1, n + 3, n + 12, n + 18, n + len(hs[1]) + 1)]
        check(f"origin {m} {p}: split over two segments, {want}", g == [want] * len(g), str(g))
    time.sleep(0.3)
    s, ok, rest = ws_open(ip, "/ws/scpi")
    ws_send(s, 1, b"VOLT 1")
    ws_send(s, 1, b"SYST:ERR?")
    op, d, rest = ws_recv(s, rest)
    check("origin: a refused page never drives the unit", ok and d.startswith(b"0"), repr(d))
    s.close()


def t_web_slow(ip):
    """review follow-up: card users ahead of the web, slow and silent clients"""
    import json
    con = Raw(ip, 5024)
    # a page file while a clip has the card: 503 with why after the queue time, then served
    check("card busy: console", con.q("cardbusy 6000").startswith("ran: cardbusy"))
    t0 = time.monotonic()
    st, hd, b = http(ip, "GET", "/APP.CSS")
    dt = time.monotonic() - t0
    check("card busy: a page file waits its turn, then 503 with the reason", st == 503 and b"clip" in b and
          hd.get("retry-after") == "2" and 2.5 < dt < 4.5, f"{st} {b} {dt:.1f} s")
    time.sleep(3.5)
    check("card busy: served once the clip is done", http(ip, "GET", "/APP.CSS")[0] == 200)
    # an update step waits for the card as long as it takes, no failure
    con.q("cardbusy 8000")
    t0 = time.monotonic()
    st, _, b = http(ip, "POST", "/api/update/abort")
    dt = time.monotonic() - t0
    check("card busy: an update step waits 8 s and succeeds", st == 200 and 7.0 < dt < 10.0, f"{st} {b} {dt:.1f} s")
    con.close()

    # headers that trickle in: 408 after the header time, the slot is free again
    s = socket.create_connection((ip, 80), 10)
    s.settimeout(1)
    s.sendall(b"GET / HTTP/1.1\r\n")
    t0, got = time.monotonic(), b""
    while time.monotonic() - t0 < 9 and not got:
        try:
            s.sendall(b"X")
        except OSError:
            break
        try:
            got = s.recv(4096)
        except socket.timeout:
            pass
    dt = time.monotonic() - t0
    check("slow headers: 408 within the header time", got.startswith(b"HTTP/1.1 408") and 4.0 < dt < 7.0, f"{got[:40]} {dt:.1f} s")
    s.close()

    # four GETs that read nothing: the card buffer goes to others at once, the slots after the stall time
    stuck = []
    for _ in range(4):
        x = socket.socket()
        x.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 2048)
        x.connect((ip, 80))
        x.sendall(f"GET /APP.JS HTTP/1.1\r\nHost: {ip}\r\n\r\n".encode())
        stuck.append(x)
    time.sleep(1.0)
    t0 = time.monotonic()
    try:
        y = socket.create_connection((ip, 80), 25)   # the SYN is held while the slots are full; Linux sends it again at 1, 3, 7, 15 s
        st = http(ip, "GET", "/PA.VER", sock=y)[0]
        y.close()
    except Exception as e:
        st = str(e)
    dt = time.monotonic() - t0
    check("stalled readers: all 4 slots held, a new page is served once they are dropped", st == 200 and dt < 16.0,
          f"{st} {dt:.1f} s")
    time.sleep(max(0.0, 13.0 - (time.monotonic() - t0)))   # past the stall time of all four: reading sooner keeps the last one
    gone = 0
    for x in stuck:
        x.settimeout(5)
        n = 0
        try:
            while True:
                d = x.recv(65536)
                if not d:
                    break
                n += len(d)
        except OSError:
            pass
        gone += 1 if n < 115650 + 100 else 0
        x.close()
    check("stalled readers: dropped before the file was out", gone == 4, f"{gone} of 4")

    # a /ws/scpi driver that reads nothing: closed, the next page drives
    s, ok, rest = ws_open(ip, "/ws/scpi")
    s.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 2048)
    s.settimeout(2)
    s2, ok2, rest2 = ws_open(ip, "/ws/scpi")
    try:
        for _ in range(4000):
            ws_send(s, 1, b"*IDN?")
    except OSError:
        pass
    t0 = time.monotonic()
    d = b""
    while time.monotonic() - t0 < 16:
        ws_send(s2, 1, b"VOLT 1")
        ws_send(s2, 1, b"SYST:ERR?")
        op, d, rest2 = ws_recv(s2, rest2)
        if d.startswith(b"0") or d.startswith(b"+0"):
            break
        time.sleep(1)
    dt = time.monotonic() - t0
    check("stalled /ws/scpi driver: closed, the next page drives", ok and ok2 and (d.startswith(b"0") or d.startswith(b"+0")) and dt < 15,
          f"{d!r} {dt:.1f} s")
    s.close()
    s2.close()


if __name__ == "__main__":
    if sys.argv[2:] == ["logic"]:
        u = Unit("10.9.0.50")
        t_logic(u.ip())
        u.stop("logic")
        sys.exit(1 if bad else 0)
    if sys.argv[2:] == ["group"]:
        u = Unit("10.9.0.50")
        ip = u.ip(); t_group(ip); t_group(ip, "stream6")
        u.stop("group")
        sys.exit(1 if bad else 0)
    if sys.argv[2:] == ["drop"]:
        u = Unit("10.9.0.50")
        t_drop(u.ip())
        u.stop("drop")
        print("\n".join(l for l in u.lines if l.startswith("T")))
        sys.exit(1 if bad else 0)
    t_address()
    if sys.argv[2:] in (["part1"], ["part2"], ["part3"], ["fw"]):   # the same tests in three parts, to run at the same time
        u = Unit("10.9.0.50")
        ip = u.ip()
        if sys.argv[2] == "fw":
            t_fw(ip)
        elif sys.argv[2] == "part1":
            for f in (t_basic, t_scpi, t_console, t_webguard, t_visa, t_stream, t_logic, t_tool):
                f(ip)
        elif sys.argv[2] == "part3":
            t_drop(ip)
        else:
            t_web(ip)
            t_group(ip)
            t_group(ip, "stream6")
            t_files(ip)
            t_web_slots(ip, u.p.pid)
            for f in (t_web_slow, t_origin, t_fuzz):
                f(ip)
        u.stop("services")
        print("NET TEST", sys.argv[2], "PASS" if not bad else f"FAIL ({bad})")
        sys.exit(1 if bad else 0)
    u = Unit("10.9.0.50")
    ip = u.ip()
    t_basic(ip)
    t_scpi(ip)
    t_console(ip)
    t_webguard(ip)
    t_visa(ip)
    t_stream(ip)
    t_web(ip)
    t_group(ip)
    t_group(ip, "stream6")
    t_files(ip)
    t_web_slots(ip, u.p.pid)
    t_web_slow(ip)
    t_logic(ip)
    t_drop(ip)
    t_tool(ip)
    t_origin(ip)
    t_fuzz(ip)
    u.stop("services")
    for pct in (1, 5):
        u = Unit("10.9.0.50", pct)
        t_loss(u.ip(), pct)
        u.stop(f"{pct} % loss")
    print("NET TEST", "PASS" if not bad else f"FAIL ({bad})")
    sys.exit(1 if bad else 0)
