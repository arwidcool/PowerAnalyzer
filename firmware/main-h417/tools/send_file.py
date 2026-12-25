#!/usr/bin/env python3
"""send_file.py - a clip onto the unit's SD card over Ethernet. Plain sockets, nothing to install.

  python -u tools/send_file.py D:/pio-build/bootclip/INTRO.PAV
  python -u tools/send_file.py CLIP.PAV --name DEMO.PAV --ip 192.168.0.104

The unit is found by itself. An old clip of that name is replaced only once the new one is complete.
Play it: python -u tools/eth_test.py cmd "lcd play INTRO once"
"""
import argparse
import hashlib
import json
import os
import re
import socket
import sys
import time

from eth_test import address, out


def reply(s, buf=b""):
    """one HTTP answer: (status, body)"""
    while b"\r\n\r\n" not in buf:
        d = s.recv(4096)
        if not d:
            sys.exit("the unit closed the connection")
        buf += d
    head, body = buf.split(b"\r\n\r\n", 1)
    m = re.search(rb"content-length: *(\d+)", head, re.I)
    n = int(m.group(1)) if m else 0
    while len(body) < n:
        d = s.recv(4096)
        if not d:
            break
        body += d
    return int(head.split()[1]), body


def refused(st, body):
    try:
        why = json.loads(body)["error"]
    except (ValueError, KeyError):
        why = body.decode("utf-8", "replace")
    sys.exit(f"refused, {st}: {why}")


def main():
    p = argparse.ArgumentParser(description="Send a clip to the unit's SD card.")
    p.add_argument("file")
    p.add_argument("--name", help="name on the card, 8.3")
    p.add_argument("--ip")
    a = p.parse_args()
    name = (a.name or os.path.basename(a.file)).upper()
    if not re.fullmatch(r"[A-Z0-9_-]{1,8}\.PAV", name):
        sys.exit(f"{name}: the name must be 8 characters at most and end in .PAV")
    size = os.path.getsize(a.file)
    ip = address(a)
    s = socket.create_connection((ip, 80), 5)
    s.settimeout(30)
    s.sendall(f"PUT /api/file/{name} HTTP/1.1\r\nHost: {ip}\r\nContent-Length: {size}\r\n"
              "Expect: 100-continue\r\nConnection: close\r\n\r\n".encode())
    st, body = reply(s)
    if st != 100:
        refused(st, body)
    out(f"{name}: {size / 1e6:.1f} MB to {ip}")
    sha, sent, t0 = hashlib.sha256(), 0, time.monotonic()
    said = t0
    with open(a.file, "rb") as f:
        while d := f.read(16384):
            sha.update(d)
            try:
                s.sendall(d)
            except OSError as e:
                try:
                    st, body = reply(s)
                except OSError:
                    sys.exit(f"stopped at {sent / 1e6:.1f} MB: {e}")
                refused(st, body)
            sent += len(d)
            now = time.monotonic()
            if now - said >= 2:
                said = now
                out(f"  {100 * sent / size:5.1f} %  {sent / 1e6:6.1f} MB  {sent / (now - t0) / 1e6:.2f} MB/s")
    out("sent, the unit reads it back")
    s.settimeout(180)
    st, body = reply(s)
    if st != 200:
        refused(st, body)
    r = json.loads(body)
    dt = time.monotonic() - t0
    if r["size"] != size or r["sha256"] != sha.hexdigest():
        sys.exit(f"{name}: the unit received different data. Send it again")
    out(f"{name} is on the card, checksum matches. {dt:.0f} s, {size / dt / 1e6:.2f} MB/s")


if __name__ == "__main__":
    main()
