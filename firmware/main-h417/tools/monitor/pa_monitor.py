#!/usr/bin/env python3
"""pa_monitor.py - live view of the unit over Ethernet, in the browser.

  python -u tools/monitor/pa_monitor.py [--ip ADDRESS] [--port 5320] [--note FILE] [--spool FOLDER]

Readings: SCPI port 5025, ten a second. Log: console port 5024, everything the unit prints.
--note FILE: its first line shows at the top of the page. The page is served to this PC only.
--spool FOLDER: bench scripts work through the page, so it stays up (the console takes one connection). Every line of a
  file NAME.scpi or NAME.con put there is sent and the file removed. readings.log gets every reading "time V nA" and every
  line sent "time E text"; console.log gets every line the unit prints.
"""
import argparse
import collections
import json
import re
import os
import socket
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
from eth_test import find  # noqa: E402

ASK = ("MEAS?", "VOLT?", "CURR?", "OUTP?", "SENS:CURR:RANG?", "SENS:CURR:RANG:AUTO?", "STAT:OPER:COND?", "STAT:QUES:COND?")
PERIOD = 0.1
lock = threading.Condition()
hist = collections.deque(maxlen=6000)      # [time, V, A]: 10 minutes
log = collections.deque(maxlen=400)        # [number, time, text]
state = {"link": False, "ip": "", "id": "", "faults": "", "n": 0}
logn = 0


def add_log(text):
    global logn
    with lock:
        logn += 1
        log.append([logn, time.time(), text])
        lock.notify_all()


def ask(s, f, lines):
    s.sendall(("\n".join(lines) + "\n").encode())
    r = [f.readline() for _ in lines]
    if not all(r):
        raise OSError("closed")
    return [x.decode("utf-8", "replace").strip() for x in r]


def locate(ip):
    if ip:
        return ip
    u = find(1.0)
    return u[0][0] if u else None


cmdq = []          # SCPI lines from the page, sent by the readings thread
con_sock = [None]  # console socket (port 5024), for relay lines
SPOOL = [None, None, None]   # folder, readings.log, console.log


def spool_take(ext):
    """Lines of every spool file with this ending, oldest name first. The files are removed."""
    out = []
    if not SPOOL[0]:
        return out
    try:
        names = sorted(n for n in os.listdir(SPOOL[0]) if n.endswith(ext))
    except OSError:
        return out
    for n in names:
        p = os.path.join(SPOOL[0], n)
        try:
            with open(p, encoding="utf-8") as f:
                out += [x.strip() for x in f if x.strip()]
            os.remove(p)
        except OSError:
            pass
    return out


def spool_log(i, text):
    if SPOOL[i]:
        SPOOL[i].write(f"{time.time():.3f} {text}\n")


def readings(fixed):
    while True:
        s = None
        try:
            ip = locate(fixed)
            if not ip:
                time.sleep(1)
                continue
            s = socket.create_connection((ip, 5025), 2)
            s.settimeout(2)
            s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            f = s.makefile("rb")
            idn = ask(s, f, ["*IDN?"])[0].split(",")
            with lock:
                state.update(ip=ip, id=idn[-1], link=True)
            add_log("-- connected to " + ip)
            s.sendall(b"SENS:APER 0.1\n")   # each reading = the mean of every sample since the last one
            s.sendall(b"SYST:HARD?;:SYST:VERS?\n")   # older firmware answers the version only
            has = f.readline().count(b",") == 2
            k = 0
            while True:
                t = time.monotonic()
                with lock:
                    todo, cmdq[:] = cmdq[:], []
                for c in todo:
                    s.sendall((c + "\n").encode())
                    add_log("-- page: " + c)
                    spool_log(1, "E " + c)
                if todo:   # a refused command says why on the page
                    e = ask(s, f, ["SYST:ERR?"])[0]
                    if not e.startswith("0"):
                        why = e.split(",", 1)[-1].strip().strip('"').split(";")[-1]
                        add_log("-- refused: " + ("set the current limit first" if "CURR" in why else why))
                for c in spool_take(".scpi"):
                    s.sendall((c + "\n").encode())
                    spool_log(1, "E " + c)
                r = ask(s, f, ASK)
                if r[0].startswith("9.91E+37"):   # no reading yet: skip, keep the link
                    time.sleep(PERIOD)
                    continue
                v, a, w = (float(x) for x in r[0].split(","))
                spool_log(1, f"{v:.6f} {a * 1e9:.2f}")
                flt = ask(s, f, ["SYST:FAUL?"])[0] if k % 10 == 0 else None
                hw = ask(s, f, ["SYST:HARD?"])[0] if has and k % 3 == 0 else None
                k += 1
                with lock:
                    now = time.time()
                    hist.append([now, v, a])
                    state.update(t=now, v=v, a=a, w=w, vset=float(r[1]), aset=float(r[2]), out=r[3] == "1", range=float(r[4]),
                                 auto=r[5] == "1", acq=bool(int(r[6]) & 512), oper=int(r[6]), ques=int(r[7]), n=state["n"] + 1)
                    if flt is not None:
                        state["faults"] = flt
                    if hw is not None:
                        state["hw"] = [int(x) for x in hw.split(",")]
                    lock.notify_all()
                time.sleep(max(0.0, PERIOD - (time.monotonic() - t)))
        except (OSError, ValueError, IndexError) as e:
            with lock:
                was, state["link"] = state["link"], False
                lock.notify_all()
            if was:
                add_log(f"-- connection lost: {e or type(e).__name__}")
            time.sleep(1)
        finally:
            if s:
                s.close()


def console():
    while True:
        with lock:
            lock.wait_for(lambda: state["link"], 1)
            ip = state["ip"] if state["link"] else ""
        if not ip:
            continue
        try:
            with socket.create_connection((ip, 5024), 2) as s:
                s.settimeout(0.1)
                con_sock[0] = s
                buf = b""
                while True:
                    for c in spool_take(".con"):
                        s.sendall((c + "\r").encode())
                        spool_log(2, "> " + c)
                    try:
                        d = s.recv(4096)
                    except socket.timeout:
                        if not state["link"]:
                            break
                        continue
                    if not d:
                        break
                    buf += d
                    *done, buf = buf.replace(b"\r", b"").split(b"\n")
                    for x in done:
                        x = x.decode("utf-8", "replace").rstrip()
                        if x.strip(" >"):
                            add_log(x)
                            spool_log(2, x)
        except OSError:
            pass
        time.sleep(1)


class Page(BaseHTTPRequestHandler):
    note = None
    protocol_version = "HTTP/1.1"
    types = {".html": "text/html; charset=utf-8", ".woff2": "font/woff2"}

    def log_message(self, *a):
        pass

    def do_POST(self):
        if self.headers.get("Host", "").split(":")[0] not in ("localhost", "127.0.0.1") or self.path != "/cmd":
            return self.send_error(403)
        if self.headers.get("Origin", "http://" + self.headers["Host"]) != "http://" + self.headers["Host"]:   # another web page
            return self.send_error(403)
        m = json.loads(self.rfile.read(int(self.headers.get("Content-Length", 0)) or 0) or b"{}")
        ok = True
        if m.get("scpi") in ("OUTP ON", "OUTP OFF") or re.fullmatch(r"(VOLT|CURR) [0-9.]+", m.get("scpi", "")):
            with lock:
                cmdq.append(m["scpi"])
        elif m.get("con") in ("k1 1", "k1 0", "cal uz") and con_sock[0]:
            try:
                con_sock[0].sendall((m["con"] + "\r").encode())
                add_log("-- page: " + m["con"])
            except OSError:
                ok = False
        else:
            ok = False
        self.send_response(200 if ok else 400)
        self.send_header("Content-Length", "0")
        self.end_headers()

    def do_GET(self):
        if self.headers.get("Host", "").split(":")[0] not in ("localhost", "127.0.0.1"):
            return self.send_error(403)
        if self.path == "/live":
            return self.live()
        name = "index.html" if self.path == "/" else self.path.lstrip("/")
        if name != "index.html" and name not in {"fonts/" + x for x in os.listdir(os.path.join(HERE, "fonts"))}:
            return self.send_error(404)
        with open(os.path.join(HERE, name), "rb") as f:
            d = f.read()
        self.send_response(200)
        self.send_header("Content-Type", self.types[os.path.splitext(name)[1]])
        self.send_header("Content-Length", str(len(d)))
        self.send_header("Cache-Control", "no-cache")
        self.end_headers()
        self.wfile.write(d)

    def live(self):
        self.send_response(200)
        self.send_header("Content-Type", "text/event-stream")
        self.send_header("Cache-Control", "no-cache")
        self.send_header("Connection", "close")
        self.end_headers()
        self.close_connection = True
        t_seen, l_seen = 0.0, 0
        try:
            while True:
                with lock:
                    lock.wait(1.0)
                    m = {"s": dict(state), "h": [x for x in hist if x[0] > t_seen] if not hist or hist[-1][0] > t_seen else [],
                         "l": [x for x in log if x[0] > l_seen], "now": time.time()}
                if m["h"]:
                    t_seen = m["h"][-1][0]
                if m["l"]:
                    l_seen = m["l"][-1][0]
                try:
                    with open(self.note, encoding="utf-8") as f:
                        m["note"] = f.readline().strip()[:200]
                except (OSError, TypeError):
                    m["note"] = ""
                self.wfile.write(b"data: " + json.dumps(m).encode() + b"\n\n")
                self.wfile.flush()
        except OSError:
            pass


def main():
    ap = argparse.ArgumentParser(description="Live view of the PowerAnalyzer over Ethernet")
    ap.add_argument("--ip")
    ap.add_argument("--port", type=int, default=5320)
    ap.add_argument("--note")
    ap.add_argument("--spool")
    a = ap.parse_args()
    Page.note = a.note
    if a.spool:
        os.makedirs(a.spool, exist_ok=True)
        SPOOL[:] = [a.spool] + [open(os.path.join(a.spool, n), "a", buffering=1, encoding="utf-8") for n in ("readings.log", "console.log")]
    for fn, arg in ((readings, (a.ip,)), (console, ())):
        threading.Thread(target=fn, args=arg, daemon=True).start()
    srv = ThreadingHTTPServer(("127.0.0.1", a.port), Page)
    srv.daemon_threads = True
    print(f"http://localhost:{a.port}/", flush=True)
    srv.serve_forever()


if __name__ == "__main__":
    main()
