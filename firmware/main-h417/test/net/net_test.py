"""test/net/net_test.py - the PC side of the network test: Linux TCP, ping, DHCP, mDNS and PyVISA against net_tap."""
import os, socket, struct, subprocess, sys, threading, time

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
        end = time.time() + t
        while time.time() < end:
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
        log.append((time.time(), t, o.get(12), d[12:16], a[0]))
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
    t = time.time()
    ip = u.ip(15)
    check("no DHCP server: link-local address", ip is not None and ip.startswith("169.254."), f"{ip} after {time.time() - t:.1f} s")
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
        s.connect((ip, 80))
        check("closed port refused", False)
    except ConnectionRefusedError:
        check("closed port refused", True)
    a = mdns(ip, "PowerAnalyzer-1A2B.local", 1)
    check("mDNS host name", a and any(x[1] == 1 and x[2] == socket.inet_aton(ip) for x in a))
    a = mdns(ip, "_hislip._tcp.local", 12)
    check("mDNS VISA service", a and any(x[1] == 33 and x[0].endswith("_hislip._tcp.local") and struct.unpack(">H", x[2][4:6])[0] == 4880 for x in a),
          f"{len(a or [])} records")
    check("mDNS other names not answered", mdns(ip, "other.local", 1) is None)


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
    t = time.time()
    eq("VOLT 5;CURR 1;OUTP ON;OUTP?", "1")
    check("OUTP ON waits for the output", 0.04 < time.time() - t < 0.5, f"{time.time() - t:.3f} s")
    eq("MEAS:VOLT?", "5.000000")
    eq("MEAS:CURR?", "0.999999999")
    eq("MEAS?", "5.000000,0.999999999,4.999999")
    eq("MEAS:POW?", "4.999999")
    eq("VOLT 6;*OPC?", "1")
    eq("OUTP OFF;MEAS:VOLT?;MEAS:CURR?", "-0.001234;-0.000000005")
    eq("VOLT 15.1;OUTP ON;OUTP?;:SYST:ERR?", '0;-200,"Execution error; self-test not passed"')
    eq("SENS:CURR:RANG 0.0005;RANG?;:CURR:RANG:AUTO?", "0.000600;0")
    eq("CURR:RANG:AUTO ON;AUTO?", "1")
    eq("SYST:FAUL?", '33,"OVP",34,"fonts"')
    eq("SYST:HARD?", "5,24000,8400")
    eq("SENS:APER 0.02;APER?", "0.020000")
    eq("*ESE 255;*SRE 32;*ESE?;*SRE?", "255;32")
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
    t = time.time()
    n = 300
    for _ in range(n):
        r.q("*IDN?")
    check("300 queries", True, f"{(time.time() - t) / n * 1000:.2f} ms each")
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


def t_visa(ip):
    import pyvisa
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
    t = time.time()
    for _ in range(200):
        h.query("*OPC?")
    check("200 HiSLIP queries", True, f"{(time.time() - t) / 200 * 1000:.2f} ms each")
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


def stream(ip, sec, stall=0.0):
    s = socket.create_connection((ip, 5026), 5)
    s.settimeout(5)
    f = s.makefile("rb", 1 << 16)
    n = lost = frames = 0
    seq = cur = run = None
    t0 = time.time()
    total = 0
    while time.time() - t0 < sec:
        h = f.read(64)
        magic, proto, hb, fb, sq, rn, first, cnt, fl, gap, ltot, *_ = struct.unpack("<IHHIIIIHHII", h[:36])
        assert magic == 0x31534150 and hb == 64, "header"
        assert seq is None or sq == seq + 1, "sequence"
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
    dt = time.time() - t0
    s.close()
    return n, lost, total / dt / 1e6, dt


def t_stream(ip):
    r = Raw(ip)
    s = socket.create_connection((ip, 5026), 5)
    s.settimeout(3)
    d = s.recv(64)
    check("stream idle header", len(d) == 64 and struct.unpack("<IHHI", d[:12])[2:] == (64, 64))
    s.close()
    time.sleep(0.2)
    check("ACQ ON", r.q("ACQ ON;ACQ?") == "1")
    n, lost, mbs, dt = stream(ip, 6)
    check("stream 800 kSPS, every sample right", n / dt > 790e3 and lost == 0, f"{n / dt / 1e3:.1f} kSPS, {mbs:.2f} MB/s, lost {lost}")
    stopq = threading.Event()
    cnt = [0]
    def ask():
        while not stopq.is_set():
            cnt[0] += r.q("MEAS?") != ""
    th = threading.Thread(target=ask)
    th.start()
    n, lost, mbs, dt = stream(ip, 4)
    stopq.set()
    th.join()
    check("stream with MEAS? beside it", n / dt > 790e3 and lost == 0, f"{n / dt / 1e3:.1f} kSPS, {cnt[0] / dt:.0f} MEAS?/s")
    n, lost, mbs, dt = stream(ip, 5, stall=1.0)
    check("PC stalls 1 s: the gap is counted, then it goes on", lost > 0 and n > 2.5e6, f"lost {lost}")
    r.w("ACQ OFF")
    r.close()


def t_loss(ip, pct):
    r = Raw(ip)
    t = time.time()
    ok = all(r.q("*IDN?") == "PowerAnalyzer,SMU,TEST,0.0" for _ in range(60))
    check(f"{pct} % packets lost: 60 queries", ok, f"{time.time() - t:.1f} s")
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
    check("eth_test stream", any("0 lost" in x and "0 seq gaps, 0 resyncs" in x for x in r), " | ".join(r[-2:]))


if __name__ == "__main__":
    t_address()
    u = Unit("10.9.0.50")
    ip = u.ip()
    t_basic(ip)
    t_scpi(ip)
    t_console(ip)
    t_visa(ip)
    t_stream(ip)
    t_tool(ip)
    t_fuzz(ip)
    u.stop("services")
    for pct in (1, 5):
        u = Unit("10.9.0.50", pct)
        t_loss(u.ip(), pct)
        u.stop(f"{pct} % loss")
    print("NET TEST", "PASS" if not bad else f"FAIL ({bad})")
    sys.exit(1 if bad else 0)
