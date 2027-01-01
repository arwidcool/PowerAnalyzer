"""PowerAnalyzer from Python or the command line. The desktop app must be running, with Agent access on. Python 3.8 or newer, nothing to install.

  import poweranalyzer
  pa = poweranalyzer.connect("my-script")
  pa.readout()            {'volts': 3.3, 'amps': 4.2e-06, ...}
  pa.window(2)            mean, min and max of the last 2 s
  pa.capture(10)          records 10 s, opens it in the app, returns its figures
  pa.scpi("VOLT?")        questions always, settings after Allow control in the app

  pa readout | window 2s | capture 10s | scpi "VOLT?"

A CSV exported by the app and a recording of means open the same way. They have figures, and a means file has its blocks:

  for b in poweranalyzer.open("long.pacap").blocks(): b.t, b.amps, b.amps_min, b.amps_max, b.volts, b.watts, b.samples ...

Raw samples and tests go straight to the file or the unit, without the app window:

  rec = poweranalyzer.open("rec.pacap")
  s = rec.samples(0, 0.5)          s.t, s.amps, s.volts: arrays, NaN where no value
  rec.figures()                    mean, peak, charge ... of every raw sample
  for s in poweranalyzer.live("192.168.1.50", seconds=5): ...
  rec = poweranalyzer.record("192.168.1.50", 10, "rec.pacap")
  r = poweranalyzer.test("limits.json", file="rec.pacap")      r.ok, r.checks

  pa test limits.json --file rec.pacap | --unit ADDRESS [--seconds 10] [--ref good.pacap]

A test prints one line per check and ends with 0 when all passed, else 1. limits.json:

  {"reference": "good.pacap", "checks": [
    {"measure": "mean", "max": "320 uA"},
    {"measure": "peak", "max": "120 mA", "from": 0, "to": 5},
    {"measure": "time", "above": "1 mA", "min": "9 ms", "max": "11 ms"},
    {"measure": "charge", "max_change": "5 %"}]}

  measure: mean, peak, lowest_voltage, charge, energy, time
"""
import base64
import io
import json
import os
import socket
import struct
import subprocess
import sys
from array import array
from collections import namedtuple

PORT = 47810


class PowerAnalyzerError(Exception):
    pass


class PowerAnalyzer:
    def __init__(self, name="python", port=PORT):
        try:
            self._s = socket.create_connection(("127.0.0.1", port), 5)
        except OSError:
            raise PowerAnalyzerError("No agent port. Start the PowerAnalyzer app and turn on Agent access.") from None
        self._buf, self._n = b"", 0
        key = base64.b64encode(os.urandom(16)).decode()
        self._s.sendall(("GET / HTTP/1.1\r\nHost: 127.0.0.1:%d\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                         "Sec-WebSocket-Key: %s\r\nSec-WebSocket-Version: 13\r\n\r\n" % (port, key)).encode())
        while b"\r\n\r\n" not in self._buf:
            self._more()
        head, self._buf = self._buf.split(b"\r\n\r\n", 1)
        if b" 101 " not in head.split(b"\r\n")[0]:
            raise PowerAnalyzerError("The app refused the connection.")
        self.info = self.call("hello", name=name)

    def _more(self):
        b = self._s.recv(65536)
        if not b:
            raise PowerAnalyzerError("The app closed the connection.")
        self._buf += b

    def _take(self, n):
        while len(self._buf) < n:
            self._more()
        b, self._buf = self._buf[:n], self._buf[n:]
        return b

    def _send(self, op, data):
        n, mask = len(data), os.urandom(4)
        size = bytes([0x80 | n]) if n < 126 else b"\xfe" + struct.pack(">H", n) if n < 65536 else b"\xff" + struct.pack(">Q", n)
        self._s.sendall(bytes([0x80 | op]) + size + mask + bytes(c ^ mask[i & 3] for i, c in enumerate(data)))

    def _text(self):
        out = b""
        while True:
            a, n = self._take(2)
            n &= 127
            if n > 125:
                n = struct.unpack(">H", self._take(2))[0] if n == 126 else struct.unpack(">Q", self._take(8))[0]
            data, op = self._take(n), a & 15
            if op == 8:
                raise PowerAnalyzerError("The app closed the connection.")
            if op == 9:
                self._send(10, data)
            if op in (0, 1):
                out += data
                if a & 128:
                    return out.decode()

    def call(self, method, **params):
        self._n += 1
        self._s.settimeout(float(params.get("seconds") or 0) + 15)
        self._send(1, json.dumps({"id": self._n, "method": method, "params": params}).encode())
        while True:
            try:
                m = json.loads(self._text())
            except socket.timeout:
                self.close()
                raise PowerAnalyzerError("The app did not answer.") from None
            if "error" in m and m.get("id") in (None, self._n):
                raise PowerAnalyzerError(m["error"])
            if m.get("id") == self._n:
                return m["result"]

    def readout(self):
        return self.call("get_readout")

    def window(self, seconds=2):
        return self.call("get_window", seconds=seconds)

    def capture(self, seconds=2):
        return self.call("capture", seconds=seconds)

    def scpi(self, line):
        return self.call("scpi", line=line)["answer"]

    def close(self):
        self._s.close()

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.close()


connect = PowerAnalyzer


def _exe():
    p = os.environ.get("PA_EXE") or os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "poweranalyzer.exe" if os.name == "nt" else "poweranalyzer")
    if not os.path.isfile(p):
        raise PowerAnalyzerError("No PowerAnalyzer program at %s. Set PA_EXE to it." % p)
    return p


def _start(args):
    return subprocess.Popen([_exe()] + [str(a) for a in args], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                            creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))


def _run(args, codes=(0,)):
    p = _start(args)
    out, err = p.communicate()
    if p.returncode not in codes or (p.returncode and not out):
        raise PowerAnalyzerError(err.decode("utf-8", "replace").strip() or "The program ended with %d." % p.returncode)
    return out.decode("utf-8")


def _span(t0, t1):
    return ([] if t0 is None else ["--from", t0]) + ([] if t1 is None else ["--to", t1])


class Samples:
    """Raw samples: t in seconds, amps, volts. NaN where the unit has no value."""

    def __init__(self, data=b""):
        a = array("d")
        a.frombytes(data)
        if sys.byteorder == "big":
            a.byteswap()
        self.t, self.amps, self.volts = a[0::3], a[1::3], a[2::3]

    def __len__(self):
        return len(self.t)

    def __iter__(self):
        return zip(self.t, self.amps, self.volts)


def _chunks(args, size=65536):
    p, done = _start(["samples"] + args), False
    try:
        p.stdout.readline()
        while True:
            b = p.stdout.read(size * 24)
            if not b:
                break
            yield Samples(b)
        done = True
    finally:
        if not done:
            p.kill()
        err = p.stderr.read().decode("utf-8", "replace").strip()
        p.stdout.close()
        p.stderr.close()
        code = p.wait()
    if code:
        raise PowerAnalyzerError(err)


_BLOCK = struct.Struct("<4d6f5HbB2d2H")
Block = namedtuple("Block", "t amps volts watts amps_min amps_max volts_min volts_max watts_min watts_max samples gap lost skipped not_measured pause_amps pause_watts")


class Recording:
    def __init__(self, path):
        self.path = path
        self.header = self.figures(0, 0)["header"]

    def chunks(self, t0=None, t1=None):
        """The samples in pieces, for long recordings."""
        return _chunks(["--file", self.path] + _span(t0, t1))

    def samples(self, t0=None, t1=None):
        s = Samples()
        for c in self.chunks(t0, t1):
            s.t.extend(c.t)
            s.amps.extend(c.amps)
            s.volts.extend(c.volts)
        return s

    def blocks(self):
        """The blocks of a recording of means, one by one. Times count from the first."""
        with io.open(self.path, "rb") as f:
            if f.readline() != b"PACAV1\n":
                raise PowerAnalyzerError("Not a recording of means.")
            f.readline()
            first = None
            while True:
                d = f.read(88 * 1024)
                for x in _BLOCK.iter_unpack(d[:len(d) // 88 * 88]):
                    first = x[0] if first is None else first
                    # the last two: what of the gap and the lost samples goes over 16 bits
                    yield Block((x[0] - first) / 400000, *x[1:11], x[11] + (x[19] << 16), x[12] + (x[20] << 16), *x[13:15], *x[17:19])
                if len(d) < 88 * 1024:
                    return

    def figures(self, t0=None, t1=None):
        return json.loads(_run(["figures", "--file", self.path] + _span(t0, t1)))


def live(unit, seconds=10):
    """The unit's samples as they come, about 10 pieces a second."""
    return _chunks(["--unit", unit, "--seconds", seconds], 40000)


def record(unit, seconds=10, path=None):
    return Recording(_run(["record", "--unit", unit, "--seconds", seconds] + (["--out", path] if path else [])).strip())


class Result:
    def __init__(self, d):
        self.ok, self.checks, self.file = d["ok"], d["checks"], d["file"]

    def __bool__(self):
        return self.ok


def test(limits, file=None, unit=None, seconds=None, reference=None, out=None):
    a = ["test", limits, "--json"]
    for k, v in (("--file", file), ("--unit", unit), ("--seconds", seconds), ("--ref", reference), ("--out", out)):
        a += [] if v is None else [k, v]
    return Result(json.loads(_run(a, (0, 1))))


def main(a):
    if a and a[0] == "test":
        try:
            p = _start(a)
        except PowerAnalyzerError as e:
            print(e, file=sys.stderr)
            return 1
        for line in p.stdout:
            print(line.decode("utf-8").rstrip(), flush=True)
        sys.stderr.write(p.stderr.read().decode("utf-8", "replace"))
        return p.wait()
    if not a or a[0] not in ("readout", "window", "capture", "scpi") or (a[0] == "scpi" and len(a) != 2):
        print('pa readout | window 2s | capture 10s | scpi "VOLT?" | test limits.json --file rec.pacap')
        return 2
    try:
        with connect("pa") as pa:
            if a[0] == "scpi":
                print(pa.scpi(a[1]))
            else:
                r = pa.readout() if a[0] == "readout" else getattr(pa, a[0])(float((a[1] if len(a) > 1 else "2").rstrip("s")))
                print(json.dumps(r, indent=1))
        return 0
    except (PowerAnalyzerError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1


open = Recording

if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
