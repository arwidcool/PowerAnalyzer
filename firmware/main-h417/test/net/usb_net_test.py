"""test/net/usb_net_test.py - the USB cable as a second network (Net::usb), on the PC: two TAP devices, t0 the Ethernet port and
u0 the cable. Address from the unit, page, SCPI, both cables at once, cable pulled. Run by test/net/usb.sh, no unit needed."""
import os, socket, struct, subprocess, sys, threading, time

BIN, USB_IP, OFF = sys.argv[1], "10.77.0.1", "/tmp/pa-net/usb-off"
bad = 0


def sh(c):
    return subprocess.run(c, shell=True, capture_output=True, text=True, timeout=30)


def check(name, ok, info=""):
    global bad
    bad += 0 if ok else 1
    print(f"{'PASS' if ok else 'FAIL'}  {name}  {info}", flush=True)


class Unit:
    def __init__(self, mode, *args):
        self.p = subprocess.Popen([BIN, "t0", *args], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, env=dict(os.environ, PA_USB=mode))
        self.lines = []
        threading.Thread(target=lambda: [self.lines.append(l.rstrip()) for l in self.p.stdout], daemon=True).start()
        time.sleep(0.15)
        for c in ("ip link set lo up", "ip link set t0 up", "ip addr add 10.9.0.1/24 dev t0", "ip link set u0 up"):
            sh(c)
        time.sleep(1.0)

    def stop(self, name):
        alive = self.p.poll() is None
        self.p.kill()
        self.p.wait()
        check(f"{name}: program alive, no sanitizer report", alive and not any("ERROR" in l or "runtime error" in l for l in self.lines),
              "" if alive else "\n".join(self.lines[-30:]))


class Scpi:
    def __init__(self, ip):
        self.s = socket.create_connection((ip, 5025), 8)
        self.s.settimeout(8)
        self.f = self.s.makefile("rb")

    def idn(self):
        self.s.sendall(b"*IDN?\n")
        return b"PowerAnalyzer" in self.f.readline()


def dhcp(s, mac, kind, want=None, srv=None):
    """one question as a PC asks it: (message type, address offered, options)"""
    b = struct.pack("!BBBBIHH4s4s4s4s16s64s128sI", 1, 1, 6, 0, 0x1234, 0, 0x8000, b"", b"", b"", b"", mac, b"", b"", 0x63825363)
    b += bytes([53, 1, kind]) + (bytes([50, 4]) + socket.inet_aton(want) if want else b"") + (bytes([54, 4]) + socket.inet_aton(srv) if srv else b"") + b"\xff"
    udp = struct.pack("!HHHH", 68, 67, 8 + len(b), 0) + b
    h = struct.pack("!BBHHHBBH4s4s", 0x45, 0, 20 + len(udp), 1, 0, 64, 17, 0, b"\0" * 4, b"\xff" * 4)
    c = sum(struct.unpack("!10H", h))
    c = 0xFFFF - ((c & 0xFFFF) + (c >> 16))
    s.send(b"\xff" * 6 + mac + b"\x08\x00" + h[:10] + struct.pack("!H", c) + h[12:] + udp)
    end = time.monotonic() + 1.5
    while True:
        try:
            f = s.recv(1600)
        except OSError:
            return None, None, {}
        if f[12:14] == b"\x08\x00" and f[23] == 17 and f[34:38] == struct.pack("!HH", 67, 68):
            d = f[42:]
            break
        if time.monotonic() > end:
            return None, None, {}
    o, i = {}, 240
    while d[i] != 255:
        o[d[i]] = d[i + 2:i + 2 + d[i + 1]]
        i += 2 + d[i + 1]
    return o[53][0], socket.inet_ntoa(d[16:20]), o


def get(ip, path):
    s = socket.create_connection((ip, 80), 10)
    s.settimeout(10)
    s.sendall(f"GET {path} HTTP/1.1\r\nHost: {ip}\r\nConnection: close\r\n\r\n".encode())
    b = b""
    while b"\r\n\r\n" not in b:
        d = s.recv(65536)
        if not d:
            break
        b += d
    s.close()
    return b.split(b"\r\n", 1)[0].decode()


def address():
    mac = bytes.fromhex(sh("ip -o link show u0").stdout.split("link/ether ")[1][:17].replace(":", ""))
    s = socket.socket(socket.AF_PACKET, socket.SOCK_RAW, socket.htons(3))
    s.bind(("u0", 0))
    s.settimeout(1.5)
    k, a, o = dhcp(s, mac, 1)
    check("address offered", k == 2 and a == "10.77.0.2" and o.get(54) == socket.inet_aton(USB_IP), f"{k} {a}")
    check("no gateway and no name server in it", 3 not in o and 6 not in o, str(sorted(o)))
    k, a, o = dhcp(s, mac, 3, "10.77.0.2", USB_IP)
    check("address given", k == 5 and a == "10.77.0.2", f"{k} {a}")
    k, a, o = dhcp(s, mac, 3, "192.168.0.44")
    check("an address of another network refused", k == 6, f"{k}")
    k, a, o = dhcp(s, mac, 3, "10.77.0.2", "10.77.0.9")
    check("an answer meant for another server ignored", k is None, f"{k}")
    s.close()
    sh("ip addr add 10.77.0.2/24 dev u0")


def basic():
    r = sh(f"ping -c 20 -i 0.05 -s 1400 {USB_IP}")
    check("ping, 1400 bytes", " 0% packet loss" in r.stdout, r.stdout.strip().splitlines()[-1] if r.stdout.strip() else r.stderr[:80])
    st = get(USB_IP, "/PA.VER")
    check("web server answers", st.startswith("HTTP/1.1 "), st)
    check("SCPI", Scpi(USB_IP).idn())


if os.path.exists(OFF):
    os.remove(OFF)
u = Unit("both", "10.9.0.50")
address()
basic()
a, b = Scpi(USB_IP), Scpi("10.9.0.50")
n = sum(a.idn() + b.idn() for _ in range(300))
check("both cables at once: 600 answers", n == 600, str(n))
open(OFF, "w").close()
time.sleep(0.5)
check("USB pulled: Ethernet goes on", b.idn())
os.remove(OFF)
time.sleep(0.5)
check("USB in again: a new connection works", Scpi(USB_IP).idn())
check("... and Ethernet still", b.idn())
u.stop("both")
u = Unit("only")
address()
basic()
u.stop("USB alone")
print("USB NET TEST", "PASS" if not bad else f"FAIL ({bad})")
sys.exit(1 if bad else 0)
