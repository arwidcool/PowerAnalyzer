#!/usr/bin/env python3
"""eth_test.py - the unit over Ethernet. Plain sockets, nothing to install. Every line is printed as it comes.

  python -u tools/eth_test.py find                         units on the network
  python -u tools/eth_test.py scpi "*IDN?" "MEAS?"         SCPI lines, port 5025
  python -u tools/eth_test.py cmd "eth"                    console lines, port 5024
  python -u tools/eth_test.py stream 10 --acq              the sample stream, one line a second, port 5026
  python -u tools/eth_test.py visa "*IDN?"                 the same SCPI through VISA and HiSLIP (needs pyvisa)

The unit is found by itself; --ip ADDRESS picks one. From VISA: TCPIP::<address>::hislip0::INSTR.
"""
import argparse
import socket
import struct
import sys
import time

from pa_stream import K_ON, RANGE, Stream

SCPI, CONSOLE, STREAM = 5025, 5024, 5026
SERVICE = "_scpi-raw._tcp.local"


def out(s):
    print(s, flush=True)


def _name(d, i):
    r, end = [], None
    for _ in range(64):
        n = d[i]
        if n == 0:
            return ".".join(r), end or i + 1
        if n >= 0xC0:
            end = end or i + 2
            i = (n & 0x3F) << 8 | d[i + 1]
        else:
            r.append(d[i + 1:i + 1 + n].decode("utf-8", "replace"))
            i += 1 + n
    raise ValueError("name")


def find(seconds=1.5):
    """[(address, name)] of every unit that answers on any network card."""
    q = struct.pack(">6H", 0, 0, 1, 0, 0, 0) + b"".join(bytes([len(x)]) + x.encode() for x in SERVICE.split("."))
    q += b"\0" + struct.pack(">2H", 12, 0x8001)      # PTR, answer to us alone
    cards = {i[4][0] for i in socket.getaddrinfo(socket.gethostname(), None, socket.AF_INET)} | {""}
    socks = []
    for c in cards:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        try:
            s.bind((c, 0))
            if c:
                s.setsockopt(socket.IPPROTO_IP, socket.IP_MULTICAST_IF, socket.inet_aton(c))
            s.sendto(q, ("224.0.0.251", 5353))
            s.settimeout(0.05)
            socks.append(s)
        except OSError:
            s.close()
    got, end = {}, time.monotonic() + seconds
    while time.monotonic() < end and socks:
        for s in socks:
            try:
                d, who = s.recvfrom(4000)
                i = 12
                for _ in range(struct.unpack_from(">H", d, 4)[0]):
                    i = _name(d, i)[1] + 4
                for _ in range(sum(struct.unpack_from(">3H", d, 6))):
                    n, i = _name(d, i)
                    t, _c, _ttl, ln = struct.unpack_from(">2HIH", d, i)
                    i += 10
                    if t == 12 and n.lower() == SERVICE and "poweranalyzer" in _name(d, i)[0].lower():
                        got[who[0]] = _name(d, i)[0].split("._")[0]
                    i += ln
            except (socket.timeout, OSError, IndexError, ValueError, struct.error):
                pass
    for s in socks:
        s.close()
    return sorted(got.items())


def address(a):
    if a.ip:
        return a.ip
    u = find()
    if len(u) != 1:
        sys.exit("no unit found: give --ip" if not u else "more than one unit: give --ip " + " or ".join(x[0] for x in u))
    out(f"{u[0][1]} at {u[0][0]}")
    return u[0][0]


class Line:
    """A line protocol over TCP."""

    def __init__(self, ip, port):
        self.s = socket.create_connection((ip, port), 5)
        self.s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        self.f = self.s.makefile("rb")

    def send(self, t):
        self.s.sendall(t.encode() + b"\n")

    def query(self, t):
        self.send(t)
        r = self.f.readline()
        if not r:
            raise ConnectionError("the unit closed the connection")
        return r.decode("ascii", "replace").strip()

    def close(self):
        self.f.close()
        self.s.close()


def do_find(_a):
    u = find()
    for ip, name in u:
        out(f"{ip}  {name}  TCPIP::{ip}::hislip0::INSTR")
    if not u:
        sys.exit("no unit found")


def do_scpi(a):
    c = Line(address(a), SCPI)
    for x in a.line:
        if "?" in x:
            t = time.perf_counter()
            r = c.query(x)
            out(f"{x}  ->  {r}   ({(time.perf_counter() - t) * 1e3:.1f} ms)")
        else:
            c.send(x)
            out(f"{x}  ->  error queue: {c.query('SYST:ERR?')}")
    c.close()


def do_cmd(a):
    s = socket.create_connection((address(a), CONSOLE), 5)
    s.settimeout(a.wait / 1000)
    for x in a.line:
        s.sendall(x.encode() + b"\r\n")
        try:
            while True:
                d = s.recv(4096)
                if not d:
                    sys.exit("the unit closed the connection")
                sys.stdout.write(d.decode("utf-8", "replace").replace("\r", ""))
                sys.stdout.flush()
        except socket.timeout:
            pass
    s.close()


def do_stream(a):
    ip = address(a)
    c = Line(ip, SCPI) if a.acq else None
    if c:
        c.send("ACQ ON")
        out("ACQ ON  ->  " + c.query("SYST:ERR?"))
    s = socket.create_connection((ip, STREAM), 5)
    s.settimeout(2)
    st = Stream()
    t0 = tl = time.perf_counter()
    n = ln = lgood = llost = 0
    out("  t s     MB/s   samples/s   frames   lost  seqgap  resync  valid%  range")
    try:
        while time.perf_counter() - t0 < a.seconds:
            try:
                d = s.recv(1 << 16)
            except socket.timeout:
                out("  no data for 2 s")
                continue
            if not d:
                out("  the unit closed the stream")
                break
            n += len(d)
            st.feed(d)
            now = time.perf_counter()
            if now - tl >= 1:
                tot = st.valid + st.drop + st.blank
                rng = RANGE[st.last[8] & 3] if st.last and st.last[8] & K_ON else "off"
                out(f"{now - t0:5.1f}  {(n - ln) / (now - tl) / 1e6:7.2f}  {(st.good - lgood) / (now - tl):10.0f}  {st.frames:7d}  "
                    f"{st.lost - llost:5d}  {st.seqgap:6d}  {st.resync:6d}  {100 * st.valid / tot if tot else 0:6.2f}  {rng}")
                tl, ln, lgood, llost = now, n, st.good, st.lost
    finally:
        el = time.perf_counter() - t0
        out(f"total {el:.1f} s: {n / el / 1e6:.2f} MB/s, {st.good / el:.0f} samples/s good, {st.good} good, {st.lost} lost, "
            f"{st.bad} late frames, {st.seqgap} seq gaps, {st.resync} resyncs")
        s.close()
        if c:
            c.send("ACQ OFF")
            out("ACQ OFF  ->  " + c.query("SYST:ERR?"))
            c.close()


def do_visa(a):
    try:
        import pyvisa
    except ImportError:
        sys.exit("pyvisa is not installed; 'scpi' does the same without it")
    i = pyvisa.ResourceManager(a.backend).open_resource(f"TCPIP::{address(a)}::hislip0::INSTR")
    for x in a.line:
        out(f"{x}  ->  {i.query(x).strip() if '?' in x else i.write(x) and 'sent'}")
    i.close()


def main():
    ap = argparse.ArgumentParser(description="PowerAnalyzer over Ethernet")
    ap.add_argument("--ip", help="address of the unit; without it the unit is looked for")
    sp = ap.add_subparsers(dest="c", required=True)
    sp.add_parser("find").set_defaults(run=do_find)
    for name, run in (("scpi", do_scpi), ("cmd", do_cmd), ("visa", do_visa)):
        c = sp.add_parser(name)
        c.add_argument("line", nargs="+")
        c.set_defaults(run=run)
        if name == "cmd":
            c.add_argument("--wait", type=int, default=300, help="ms of quiet that ends a reply (300)")
        if name == "visa":
            c.add_argument("--backend", default="", help="'@py' for pyvisa-py")
    c = sp.add_parser("stream")
    c.add_argument("seconds", type=float)
    c.add_argument("--acq", action="store_true", help="ACQ ON before, ACQ OFF after")
    c.set_defaults(run=do_stream)
    a = ap.parse_args()
    a.run(a)


if __name__ == "__main__":
    main()
