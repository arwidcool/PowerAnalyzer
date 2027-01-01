"""The meter helper against a pretend meter and a pretend unit on 127.0.0.1."""
import json
import os
import socket
import threading
import unittest

from poweranalyzer import meter


class Server:
    """One thread a connection. `talk(conn)` is the other side."""

    def __init__(self, talk):
        self._s = socket.create_server(("127.0.0.1", 0))
        self.port, self._talk = self._s.getsockname()[1], talk
        threading.Thread(target=self._run, daemon=True).start()

    def _run(self):
        while True:
            try:
                c, _ = self._s.accept()
            except OSError:
                return
            threading.Thread(target=self._one, args=(c,), daemon=True).start()

    def _one(self, c):
        with c:
            try:
                self._talk(c)
            except OSError:
                pass

    def close(self):
        self._s.close()


def scpi_meter(c):
    f = c.makefile("rb")
    amps = False
    for line in f:
        t = line.decode().strip().upper()
        if t.startswith("CONF:CURR"):
            amps = True
        elif t.startswith("CONF:VOLT"):
            amps = False
        elif t == "READ?":
            c.sendall(b"+1.23456E-02\n" if amps else b"+3.30010000E+00\n")
        elif t == "TWO?":
            c.sendall(b"+1.0E+00\r\n")
            c.sendall(b"+2.0E+00\r\n")
        elif t == "END":
            return


def talker(c):
    c.sendall(b"DC 3.3")
    c.sendall(b"001 V\r\nDC 3.3002 V\r\nDC 3.")
    c.recv(1)


class Unit:
    """Keeps what it was sent. Keeps the connection open, as the unit's own server does."""

    def __init__(self):
        self.got = []
        self.srv = Server(self._talk)

    def _talk(self, c):
        while True:
            raw = b""
            while b"\r\n\r\n" not in raw:
                x = c.recv(4096)
                if not x:
                    return
                raw += x
            head, _, body = raw.partition(b"\r\n\r\n")
            h = head.decode()
            n = next((int(x.split(":")[1]) for x in h.split("\r\n") if x.lower().startswith("content-length:")), 0)
            while len(body) < n:
                body += c.recv(4096)
            self.got.append((h, body))
            if "websocket" in h.lower():
                c.sendall(b"HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n\r\n")
                while True:
                    x = c.recv(4096)
                    if not x:
                        return
                    c.sendall(x[::-1])
            c.sendall(b"HTTP/1.1 200 OK\r\nContent-Length: 5\r\nConnection: keep-alive\r\n\r\nhello")


class Bridged(unittest.TestCase):
    def setUp(self):
        self.unit = Unit()
        self.b = meter.Bridge("127.0.0.1:%d" % self.unit.srv.port, 0)
        threading.Thread(target=self.b.serve, daemon=True).start()
        self.addCleanup(self.unit.srv.close)
        self.addCleanup(self.b.close)
        self.host = "localhost:%d" % self.b.port

    def raw(self, text, body=b""):
        s = socket.create_connection(("127.0.0.1", self.b.port), 5)
        self.addCleanup(s.close)
        s.settimeout(5)
        s.sendall(text.replace("\n", "\r\n").encode() + b"\r\n\r\n" + body)
        return s

    def all(self, s):
        got = b""
        while True:
            x = s.recv(4096)
            if not x:
                return got
            got += x

    def call(self, what, head="", **o):
        body = json.dumps(o).encode()
        got = self.all(self.raw("POST /_meter/%s HTTP/1.1\nHost: %s\nOrigin: http://%s\nX-PA-Meter: 1%s\nContent-Length: %d" % (what, self.host, self.host, head, len(body)), body))
        return json.loads(got.partition(b"\r\n\r\n")[2])


class Page(Bridged):
    def test_only_this_pc(self):
        self.assertEqual(self.b._sock.getsockname()[0], "127.0.0.1")

    def test_passes_the_page_on_under_the_units_own_name(self):
        got = self.all(self.raw("GET /app.js?x=1 HTTP/1.1\nHost: %s\nOrigin: http://%s\nReferer: http://%s/\nCookie: a=b\nConnection: keep-alive" % ((self.host,) * 3)))
        self.assertTrue(got.endswith(b"hello"))
        self.assertIn(b"Connection: close", got)
        self.assertNotIn(b"keep-alive", got)
        h = self.unit.got[0][0]
        own = "127.0.0.1:%d" % self.unit.srv.port
        self.assertIn("GET /app.js?x=1 HTTP/1.1", h)
        self.assertIn("Host: %s\r\n" % own, h)
        self.assertIn("Origin: http://%s\r\n" % own, h)
        self.assertNotIn("localhost", h)
        self.assertNotIn("Cookie", h)

    def test_a_body_arrives_whole(self):
        data = bytes(range(256)) * 1000
        got = self.all(self.raw("POST /upd HTTP/1.1\nHost: %s\nContent-Length: %d" % (self.host, len(data)), data))
        self.assertTrue(got.endswith(b"hello"))
        self.assertEqual(self.unit.got[0][1], data)

    def test_a_second_request_behind_the_first_goes_nowhere(self):
        s = self.raw("GET /a HTTP/1.1\nHost: %s" % self.host, b"GET /b HTTP/1.1\r\nHost: evil\r\n\r\n")
        self.all(s)
        self.assertEqual([h.split(" ")[1] for h, _ in self.unit.got], ["/a"])

    def test_websocket_both_ways(self):
        s = self.raw("GET /ws/scpi HTTP/1.1\nHost: %s\nOrigin: http://%s\nUpgrade: websocket\nConnection: Upgrade" % (self.host, self.host))
        got = b""
        while b"\r\n\r\n" not in got:
            got += s.recv(4096)
        self.assertIn(b" 101 ", got)
        s.sendall(b"abc")
        self.assertEqual(s.recv(10), b"cba")

    def test_strangers_are_refused(self):
        for head in ("Host: evil.example", "Host: evil.example:%d" % self.b.port, "Host: %s\nOrigin: http://evil.example" % self.host, "Host: %s\nOrigin: null" % self.host,
                     "Host: %s\nSec-Fetch-Site: cross-site" % self.host, "Host: %s\nHost: evil" % self.host, "X: 1"):
            for first in ("GET /", "POST /_meter/ports"):
                with self.subTest(head=head, first=first):
                    self.assertIn(b" 403 ", self.all(self.raw("%s HTTP/1.1\n%s" % (first, head))))
        self.assertEqual(self.unit.got, [])

    def test_the_meter_needs_our_header(self):
        self.assertIn(b" 403 ", self.all(self.raw("POST /_meter/ports HTTP/1.1\nHost: %s" % self.host)))
        self.assertIn(b" 403 ", self.all(self.raw("GET /_meter/ports HTTP/1.1\nHost: %s\nX-PA-Meter: 1" % self.host)))

    def test_no_other_address_by_the_request_line(self):
        for line in ("GET http://evil.example/ HTTP/1.1", "CONNECT evil.example:80 HTTP/1.1"):
            self.assertIn(b" 400 ", self.all(self.raw("%s\nHost: %s" % (line, self.host))))
        self.assertEqual(self.unit.got, [])

    def test_length_tricks(self):
        for h in ("Transfer-Encoding: chunked", "Content-Length: 1\nContent-Length: 2", "Content-Length: -1"):
            self.assertIn(b" 411 ", self.all(self.raw("POST /x HTTP/1.1\nHost: %s\n%s" % (self.host, h))))


class NoVisa:
    """Stands in for pyvisa: no test may search the network."""
    looked = 0

    class ResourceManager:
        def list_resources(self):
            NoVisa.looked += 1
            return ("GPIB0::1::INSTR",)


class WithMeter(Bridged):
    def setUp(self):
        super().setUp()
        was, meter._visa = meter._visa, lambda: NoVisa
        self.addCleanup(setattr, meter, "_visa", was)
        NoVisa.looked = 0

    def test_visa_is_searched_only_when_picked(self):
        self.assertEqual(self.call("ports")["visa"], [])
        self.assertEqual(NoVisa.looked, 0)
        self.assertEqual(self.call("ports", way="visa")["visa"], [{"id": "GPIB0::1::INSTR", "name": "GPIB0::1::INSTR"}])

    def meter(self, talk):
        m = Server(talk)
        self.addCleanup(m.close)
        return m.port

    def test_a_body_that_is_no_object(self):
        for body in (b"[]", b"5", b'"x"', b"null", b"{", b"\xff"):
            for what in ("hello", "ports", "open", "ask", "listen"):
                with self.subTest(body=body, what=what):
                    got = self.all(self.raw("POST /_meter/%s HTTP/1.1\nHost: %s\nX-PA-Meter: 1\nContent-Length: %d" % (what, self.host, len(body)), body))
                    self.assertIn(b" 400 ", got)

    def test_hello_names_the_unit(self):
        self.assertEqual(self.call("hello"), {"meter": 1, "unit": "127.0.0.1:%d" % self.unit.srv.port})

    def test_network_meter(self):
        self.assertEqual(self.call("open", way="net", host="127.0.0.1", port=self.meter(scpi_meter)), {})
        self.assertEqual(self.call("ask", text="CONF:VOLT:DC", answer=False), {"answer": ""})
        self.assertEqual(self.call("ask", text="READ?"), {"answer": "+3.30010000E+00\n"})
        self.call("ask", text="CONF:CURR:DC", answer=False)
        self.assertEqual(self.call("ask", text="READ?"), {"answer": "+1.23456E-02\n"})

    def test_two_lines_at_once_come_as_they_are(self):
        self.call("open", way="net", host="127.0.0.1", port=self.meter(scpi_meter))
        self.assertEqual(self.call("ask", text="TWO?"), {"answer": "+1.0E+00\r\n+2.0E+00\r\n"})

    def test_no_answer_is_empty(self):
        self.call("open", way="net", host="127.0.0.1", port=self.meter(scpi_meter))
        self.assertEqual(self.call("ask", text="WHAT?", wait=0.2), {"answer": ""})

    def test_a_meter_that_leaves(self):
        self.call("open", way="net", host="127.0.0.1", port=self.meter(scpi_meter))
        self.assertEqual(self.call("ask", text="END"), {"error": "The meter closed the connection."})
        self.assertEqual(self.call("ask", text="READ?"), {"error": "No meter connected."})

    def test_a_meter_that_talks_by_itself(self):
        self.call("open", way="net", host="127.0.0.1", port=self.meter(talker))
        got = []
        while len(got) < 2:
            got += self.call("listen")["lines"]
        self.assertEqual(got, ["DC 3.3001 V", "DC 3.3002 V"])

    def test_not_outside_the_own_network(self):
        self.assertEqual(self.call("open", way="net", host="8.8.8.8", port=5025), {"error": "8.8.8.8 is not in your network."})

    def test_plain_words_without_pyserial(self):
        was, meter._serial = meter._serial, lambda: None
        self.addCleanup(setattr, meter, "_serial", was)
        self.assertEqual(self.call("open", way="serial", port="COM99"), {"error": meter.NO_SERIAL})
        self.assertEqual(self.call("ports")["noSerial"], meter.NO_SERIAL)

    def test_wrong_calls(self):
        self.assertEqual(self.call("open", way="smoke"), {"error": "Unknown connection."})


class OneFile(unittest.TestCase):
    def test_the_app_gives_out_this_very_file(self):
        here = os.path.dirname(os.path.abspath(__file__))
        copy = os.path.join(here, "..", "..", "app", "ui", "src", "assets", "pa_meter.py")
        if not os.path.exists(copy):
            self.skipTest("only the package is here")
        with open(copy, encoding="utf-8") as a, open(meter.__file__, encoding="utf-8") as b:
            self.assertEqual(a.read(), b.read())


class Address(unittest.TestCase):
    def test_as_in_the_browser(self):
        for a in ("192.168.1.50", "http://192.168.1.50/", "192.168.1.50:80", " http://192.168.1.50/index.htm "):
            self.assertEqual(meter.split_unit(a), ("192.168.1.50", 80))
        self.assertEqual(meter.split_unit("poweranalyzer.local:81"), ("poweranalyzer.local", 81))
        for a in ("", "a b", "x:99999", "x\r\nHost: y"):
            with self.assertRaises(ValueError):
                meter.split_unit(a)


if __name__ == "__main__":
    unittest.main()
