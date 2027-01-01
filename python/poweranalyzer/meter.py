"""Connects a multimeter to the calibration window in the browser.

    python -m poweranalyzer.meter 192.168.1.50

Serves the unit's own page on http://localhost and reads the meter by serial port, network or VISA.
This file also works alone: python pa_meter.py 192.168.1.50
Serial ports need pyserial, VISA needs pyvisa.
"""
import argparse
import ipaddress
import json
import os
import re
import select
import socket
import sys
import threading
import time
import webbrowser

PORT = 8890
HEAD_MAX = 32768
BODY_MAX = 65536
NO_SERIAL = "Serial ports need pyserial. Run: python -m pip install pyserial"
NO_VISA = "VISA needs pyvisa. Run: python -m pip install pyvisa"


class MeterError(Exception):
    """Said to the user as it is."""


# ---------- The meter ----------

def _serial():
    try:
        import serial
        import serial.tools.list_ports
        return serial
    except ImportError:
        return None


def _visa():
    try:
        import pyvisa
        return pyvisa
    except ImportError:
        return None


class SerialWay:
    def __init__(self, port, baud=9600, frame="8N1"):
        serial = _serial()
        if serial is None:
            raise MeterError(NO_SERIAL)
        m = re.fullmatch(r"([78])([NEO])([12])", frame)
        if not m:
            raise MeterError("Unknown frame: %s" % frame)
        try:
            self._s = serial.Serial(port, int(baud), bytesize=int(m[1]), parity=m[2], stopbits=int(m[3]), timeout=0.02, write_timeout=2)
        except (serial.SerialException, ValueError, OSError) as e:
            text = str(e)
            if "PermissionError" in text or "Access is denied" in text or "busy" in text:
                raise MeterError("%s is open in another program." % port) from None
            raise MeterError("%s does not open." % port) from None

    def drop(self):
        self._s.reset_input_buffer()

    def write(self, data):
        self._s.write(data)

    def some(self):
        return self._s.read(self._s.in_waiting or 1)

    def close(self):
        self._s.close()


class NetWay:
    """A raw socket, one command a line. The meter must be in the user's own network."""

    def __init__(self, host, port=5025):
        try:
            ip = socket.getaddrinfo(host, int(port), type=socket.SOCK_STREAM)[0][4][0]
        except (OSError, ValueError, UnicodeError):
            raise MeterError("No meter at %s." % host) from None
        a = ipaddress.ip_address(ip.split("%")[0])
        if not (a.is_private or a.is_loopback or a.is_link_local):
            raise MeterError("%s is not in your network." % host)
        try:
            self._s = socket.create_connection((ip, int(port)), 4)
        except OSError:
            raise MeterError("No meter at %s, port %s." % (host, port)) from None
        self._s.settimeout(0.02)

    def drop(self):
        while self.some():
            pass

    def write(self, data):
        self._s.settimeout(2)
        try:
            self._s.sendall(data)
        finally:
            self._s.settimeout(0.02)

    def some(self):
        try:
            got = self._s.recv(4096)
        except (socket.timeout, BlockingIOError):
            return b""
        if not got:
            raise MeterError("The meter closed the connection.")
        return got

    def close(self):
        self._s.close()


class VisaWay:
    def __init__(self, name):
        pyvisa = _visa()
        if pyvisa is None:
            raise MeterError(NO_VISA)
        try:
            self._s = pyvisa.ResourceManager().open_resource(name)
            self._s.timeout = 200
        except Exception:  # every backend has its own
            raise MeterError("%s does not open." % name) from None
        self._left = b""

    def drop(self):
        pass

    def write(self, data):
        self._s.write_raw(data)

    def some(self):
        try:
            return self._s.read_raw()
        except Exception as e:
            if "TMO" in str(e) or "imeout" in str(e):
                return b""
            raise MeterError("The meter does not answer.") from None

    def close(self):
        self._s.close()


class Meter:
    """One meter at a time. Every call holds the lock: two pages never mix their answers."""

    def __init__(self):
        self._way, self._lock, self._eol, self._rest = None, threading.Lock(), b"\n", b""

    @staticmethod
    def ports(way="serial"):
        """VISA asks the whole network who is there, so only when the user picked it."""
        serial, visa, out = _serial(), _visa(), {"serial": [], "visa": []}
        out["noSerial"], out["noVisa"] = (None if serial else NO_SERIAL), (None if visa else NO_VISA)
        if serial:
            for p in sorted(serial.tools.list_ports.comports(), key=lambda p: p.device):
                text = (p.description or "").replace("(%s)" % p.device, "").strip()
                out["serial"].append({"id": p.device, "name": text if text and text != "n/a" else p.device})
        if visa and way == "visa":
            try:
                out["visa"] = [{"id": n, "name": n} for n in visa.ResourceManager().list_resources()]
            except Exception:
                out["noVisa"] = "VISA does not start. Run: python -m pip install pyvisa-py"
        return out

    def open(self, way, **o):
        with self._lock:
            self._shut()
            if way == "serial":
                self._way = SerialWay(str(o["port"]), o.get("baud", 9600), o.get("frame", "8N1"))
            elif way == "net":
                self._way = NetWay(str(o["host"]), o.get("port", 5025))
            elif way == "visa":
                self._way = VisaWay(str(o["port"]))
            else:
                raise MeterError("Unknown connection.")
            self._eol = {"lf": b"\n", "cr": b"\r", "crlf": b"\r\n"}.get(o.get("eol"), b"\n")
            self._rest = b""

    def _shut(self):
        way, self._way = self._way, None
        if way:
            try:
                way.close()
            except Exception:
                pass

    def close(self):
        with self._lock:
            self._shut()

    def _need(self):
        if self._way is None:
            raise MeterError("No meter connected.")
        return self._way

    def ask(self, text, answer, wait=5.0):
        """Sends a line. With `answer`: all that comes until the meter has been quiet for a moment, as it came."""
        with self._lock:
            way = self._need()
            try:
                way.drop()
                way.write(text.encode("latin-1", "replace") + self._eol)
                if not answer:
                    return ""
                got, end, quiet = b"", time.monotonic() + min(float(wait), 60), None
                while time.monotonic() < end:
                    new = way.some()
                    now = time.monotonic()
                    if new:
                        got += new
                        quiet = now
                    elif quiet and got.strip() and got[-1:] in b"\r\n" and now - quiet > 0.06:
                        break
                return got.decode("latin-1")
            except MeterError:
                self._shut()
                raise
            except Exception:
                self._shut()
                raise MeterError("The meter is gone.") from None

    def listen(self, wait=2.0):
        """Whole lines of a meter that sends by itself."""
        with self._lock:
            way = self._need()
            try:
                end = time.monotonic() + min(float(wait), 10)
                while time.monotonic() < end:
                    self._rest = (self._rest + way.some())[-BODY_MAX:]
                    lines = re.split(rb"[\r\n]+", self._rest)
                    if len(lines) > 1:
                        self._rest = lines.pop()
                        whole = [x.decode("latin-1") for x in lines if x.strip()]
                        if whole:
                            return whole
                return []
            except MeterError:
                self._shut()
                raise
            except Exception:
                self._shut()
                raise MeterError("The meter is gone.") from None


# ---------- The page ----------

def split_unit(address):
    """'192.168.1.50', 'http://192.168.1.50/', 'unit.local:8080' as host and port."""
    a = re.sub(r"^https?://", "", address.strip()).split("/")[0]
    m = re.fullmatch(r"([A-Za-z0-9._-]+)(?::(\d{1,5}))?", a)
    if not m or int(m[2] or 80) not in range(1, 65536):
        raise ValueError("Not an address: %s" % address)
    return m[1], int(m[2] or 80)


class Bridge:
    """Listens on this PC only. What it gets goes to the one unit it was started with, or to the meter."""

    def __init__(self, unit, port=PORT, tries=20):
        self.unit = split_unit(unit)
        self.meter = Meter()
        self._sock = None
        for p in ([0] if port == 0 else range(port, port + tries)):
            s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
            if os.name == "nt":
                s.setsockopt(socket.SOL_SOCKET, socket.SO_EXCLUSIVEADDRUSE, 1)
            else:
                s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            try:
                s.bind(("127.0.0.1", p))
                s.listen(32)
                self._sock = s
                break
            except OSError:
                s.close()
        if self._sock is None:
            raise OSError("No free port from %d on." % port)
        self.port = self._sock.getsockname()[1]
        self.url = "http://localhost:%d/" % self.port
        self._hosts = {"localhost:%d" % self.port, "127.0.0.1:%d" % self.port}

    def serve(self):
        while True:
            try:
                c, _ = self._sock.accept()
            except OSError:
                return
            threading.Thread(target=self._one, args=(c,), daemon=True).start()

    def close(self):
        self._sock.close()
        self.meter.close()

    def _one(self, c):
        try:
            c.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            c.settimeout(30)
            self._request(c)
        except OSError:
            pass
        finally:
            c.close()

    @staticmethod
    def _say(c, code, body, kind="text/plain; charset=utf-8"):
        names = {200: "OK", 400: "Bad Request", 403: "Forbidden", 404: "Not Found", 411: "Length Required", 502: "Bad Gateway"}
        data = body.encode("utf-8")
        c.sendall(("HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %d\r\nCache-Control: no-store\r\n"
                   "X-Content-Type-Options: nosniff\r\nConnection: close\r\n\r\n" % (code, names[code], kind, len(data))).encode("latin-1") + data)

    def _request(self, c):
        raw = b""
        while b"\r\n\r\n" not in raw:
            got = c.recv(8192)
            if not got:
                return
            raw += got
            if len(raw) > HEAD_MAX:
                return self._say(c, 400, "Too long.")
        head, _, body = raw.partition(b"\r\n\r\n")
        lines = head.decode("latin-1").split("\r\n")
        m = re.fullmatch(r"([A-Z]+) (/[^\s]*) HTTP/1\.1", lines[0])
        pairs = [x.partition(":") for x in lines[1:]]
        if not m or any(not s or not re.fullmatch(r"[!#$%&'*+.^_`|~0-9A-Za-z-]+", k) for k, s, _ in pairs):
            return self._say(c, 400, "Bad request.")
        heads = [(k, v.strip()) for k, _, v in pairs]
        of = {}
        for k, v in heads:
            of.setdefault(k.lower(), []).append(v)
        # Another page in the browser, or a name that was pointed at this PC, gets nothing.
        host, origin, site = of.get("host", []), of.get("origin", []), of.get("sec-fetch-site", [])
        if len(host) != 1 or host[0].lower() not in self._hosts or any(o.lower() not in {"http://" + h for h in self._hosts} for o in origin) \
                or any(s not in ("same-origin", "none") for s in site if not (m[1] == "GET" and of.get("sec-fetch-mode") == ["navigate"])):
            return self._say(c, 403, "Not from this page.")
        if "transfer-encoding" in of or len(of.get("content-length", [])) > 1 or not all(re.fullmatch(r"\d{1,10}", x) for x in of.get("content-length", [])):
            return self._say(c, 411, "Length needed.")
        size = int(of.get("content-length", ["0"])[0])
        if m[2].split("?")[0].startswith("/_meter/"):
            return self._local(c, m[1], m[2].split("?")[0][8:], of, body, size)
        self._pass(c, m[1], m[2], heads, of, body, size)

    def _local(self, c, method, what, of, body, size):
        # A header of our own: no foreign page can send it without asking first, and nobody answers that question.
        if method != "POST" or of.get("x-pa-meter") != ["1"]:
            return self._say(c, 403, "Not from this page.")
        if size > BODY_MAX:
            return self._say(c, 400, "Too long.")
        while len(body) < size:
            got = c.recv(size - len(body))
            if not got:
                return
            body += got
        try:
            o = json.loads(body or b"{}")
            if not isinstance(o, dict):
                raise ValueError
            if what == "hello":
                r = {"meter": 1, "unit": "%s:%d" % self.unit if self.unit[1] != 80 else self.unit[0]}
            elif what == "ports":
                r = self.meter.ports(str(o.get("way", "serial")))
            elif what == "open":
                self.meter.open(**o)
                r = {}
            elif what == "ask":
                r = {"answer": self.meter.ask(str(o["text"]), bool(o.get("answer", True)), o.get("wait", 5))}
            elif what == "listen":
                r = {"lines": self.meter.listen(o.get("wait", 2))}
            elif what == "close":
                self.meter.close()
                r = {}
            else:
                return self._say(c, 404, "Unknown.")
        except MeterError as e:
            r = {"error": str(e)}
        except (KeyError, TypeError, ValueError):
            return self._say(c, 400, "Bad request.")
        self._say(c, 200, json.dumps(r), "application/json")

    def _pass(self, c, method, path, heads, of, body, size):
        name = self.unit[0] if self.unit[1] == 80 else "%s:%d" % self.unit
        try:
            u = socket.create_connection(self.unit, 15)
        except OSError:
            return self._say(c, 502, "No unit at %s." % name)
        up = [v.lower() for v in of.get("upgrade", [])] == ["websocket"]
        out = ["%s %s HTTP/1.1" % (method, path), "Host: " + name]
        for k, v in heads:
            low = k.lower()
            if low in ("host", "referer", "cookie", "keep-alive", "proxy-connection") or (low == "connection" and not up):
                continue
            out.append("%s: %s" % (k, "http://" + name if low == "origin" else v))
        if not up:
            out.append("Connection: close")
        try:
            u.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            u.sendall(("\r\n".join(out) + "\r\n\r\n").encode("latin-1"))
            if up:
                if body:
                    u.sendall(body)
                self._both(c, u)
            else:
                # No more than this one request: a second one on the line would pass without the checks above.
                threading.Thread(target=self._body, args=(c, u, body[:size], size), daemon=True).start()
                self._answer(c, u)
        finally:
            u.close()

    @staticmethod
    def _body(c, u, first, size):
        try:
            if first:
                u.sendall(first)
            left = size - len(first)
            while left > 0:
                got = c.recv(min(left, 65536))
                if not got:
                    return u.shutdown(socket.SHUT_RDWR)
                u.sendall(got)
                left -= len(got)
        except OSError:
            pass

    @staticmethod
    def _answer(c, u):
        u.settimeout(600)   # an update of the firmware answers after minutes
        c.settimeout(600)
        raw = b""
        while b"\r\n\r\n" not in raw:
            got = u.recv(8192)
            if not got or len(raw) > HEAD_MAX:
                return
            raw += got
        head, _, rest = raw.partition(b"\r\n\r\n")
        lines = [x for x in head.split(b"\r\n") if not x.lower().startswith((b"connection:", b"keep-alive:"))]
        m = re.search(rb"(?im)^content-length:\s*(\d+)\s*$", b"\n".join(lines))
        left = int(m[1]) if m else None
        c.sendall(b"\r\n".join(lines) + b"\r\nConnection: close\r\n\r\n" + rest)
        if left is not None:
            left -= len(rest)
        while left is None or left > 0:
            got = u.recv(65536)
            if not got:
                return
            c.sendall(got)
            if left is not None:
                left -= len(got)

    @staticmethod
    def _both(c, u):
        c.settimeout(60)
        u.settimeout(60)
        other = {c: u, u: c}
        while True:
            for s in select.select([c, u], [], [])[0]:
                got = s.recv(262144)
                if not got:
                    return
                other[s].sendall(got)


def main(argv=None):
    p = argparse.ArgumentParser(prog="poweranalyzer.meter", description="Connects a multimeter to the calibration window.")
    p.add_argument("unit", help="address of the unit, as in the browser")
    p.add_argument("--port", type=int, default=PORT, help="port on this PC, default %d" % PORT)
    p.add_argument("--no-browser", action="store_true", help="do not open the page")
    a = p.parse_args(argv)
    try:
        b = Bridge(a.unit, a.port)
    except (ValueError, OSError) as e:
        print(e, file=sys.stderr)
        return 1
    try:
        socket.create_connection(b.unit, 5).close()
    except OSError:
        print("No unit at %s." % a.unit, file=sys.stderr)
        b.close()
        return 1
    print("Open %s" % b.url, flush=True)
    if _serial() is None:
        print(NO_SERIAL, flush=True)
    print("Keep this window open. Ctrl+C ends it.", flush=True)
    t = threading.Thread(target=b.serve, daemon=True)
    t.start()
    if not a.no_browser:
        webbrowser.open(b.url)
    try:
        while t.is_alive():
            t.join(0.5)
    except KeyboardInterrupt:
        pass
    b.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
