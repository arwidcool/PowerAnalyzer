#!/usr/bin/env python
"""Receive a board screenshot over the console port and save it as PNG.

  python tools/shot_rx.py PORT [BAUD] OUT.png        board: sends 'shot' once per band, stitches the bands
  python tools/shot_rx.py --file stream.bin OUT.png  decode a saved stream (no port)
  --be: RGB565 high byte first (default low byte first)

Frame: 'SHOT <w> <h> <fmt> <nbytes> <crc32 hex>\\r\\n' + nbytes raw + '\\r\\nSHOT END\\r\\n'
fmt: RGB565 (2 bytes/px, little-endian: low byte first, as in the board frame buffer) or RGB666 (3 bytes/px, top 6 bits of each byte).
Since OPT-V3F (12-15) the board has no frame buffer: each 'shot' sends the next band of rows (h < screen height),
the next 'shot' the band below it. The screen is 480x320 landscape (320x480 portrait): bands are asked until full.
CRC-32 is zlib's, over the raw bytes. Colour rules match the ILI9488 model: 6 bit -> 8 bit is
(v<<2)|(v>>4); 565 -> 666 repeats the top bit into the low bit of R and B.
"""
import re
import sys
import time
import zlib

from lcd_png import write_png

_E6 = bytes(((v << 2) | (v >> 4)) for v in range(64))
_T666 = bytes(_E6[b >> 2] for b in range(256))  # byte -> 8-bit value


class ShotError(Exception):
    pass


def decode(w, h, fmt, raw, big_endian=False):
    f = fmt.upper().replace("RGB", "")
    if f == "565":
        if len(raw) != w * h * 2:
            raise ShotError("size %d != %dx%dx2" % (len(raw), w, h))
        out = bytearray(w * h * 3)
        for i in range(w * h):
            v = (raw[2 * i] << 8 | raw[2 * i + 1]) if big_endian else (raw[2 * i + 1] << 8 | raw[2 * i])
            r5, g6, b5 = v >> 11, (v >> 5) & 63, v & 31
            out[3 * i] = _E6[(r5 << 1) | (r5 >> 4)]
            out[3 * i + 1] = _E6[g6]
            out[3 * i + 2] = _E6[(b5 << 1) | (b5 >> 4)]
        return bytes(out)
    if f == "666":
        if len(raw) != w * h * 3:
            raise ShotError("size %d != %dx%dx3" % (len(raw), w, h))
        return bytes(raw).translate(_T666)
    raise ShotError("unknown format " + fmt)


def parse_stream(buf):
    """Find one frame in buf. Returns (w, h, fmt, raw). Raises ShotError."""
    m = re.search(rb"SHOT (\d+) (\d+) (\w+) (\d+) ([0-9a-fA-F]{1,8})\r\n", buf)
    if not m:
        raise ShotError("no SHOT header")
    w, h, fmt, n, crc = int(m.group(1)), int(m.group(2)), m.group(3).decode(), int(m.group(4)), int(m.group(5), 16)
    s = m.end()
    raw = buf[s:s + n]
    if len(raw) != n:
        raise ShotError("short frame: %d of %d bytes" % (len(raw), n))
    if buf[s + n:s + n + 12] != b"\r\nSHOT END\r\n":
        raise ShotError("no SHOT END")
    got = zlib.crc32(raw) & 0xFFFFFFFF
    if got != crc:
        raise ShotError("bad CRC: got %08x, header %08x" % (got, crc))
    return w, h, fmt, raw


def receive(port, baud, timeout=15.0):
    import serial  # pyserial
    with serial.Serial(port, baud, timeout=0.2) as s:
        s.reset_input_buffer()
        s.write(b"shot\r")
        buf = bytearray()
        end = time.time() + timeout
        need = None
        while time.time() < end:
            buf += s.read(65536)
            if need is None:
                m = re.search(rb"SHOT (\d+) (\d+) (\w+) (\d+) [0-9a-fA-F]{1,8}\r\n", buf)
                if m:
                    need = m.end() + int(m.group(4)) + 12
            if need is not None and len(buf) >= need:
                return bytes(buf)
        raise ShotError("timeout: %d bytes received" % len(buf))


def screen_h(w):
    return {480: 320, 320: 480}.get(w)


def receive_all(port, baud):
    """'shot' until the bands fill the screen. Returns (w, h, fmt, raw)."""
    rows, fmt, w, raw = 0, None, None, bytearray()
    while True:
        bw, bh, bfmt, braw = parse_stream(receive(port, baud))
        if w is None:
            w, fmt = bw, bfmt
        if bw != w or bfmt != fmt:
            raise ShotError("band %dx%d %s after %dx? %s" % (bw, bh, bfmt, w, fmt))
        raw += braw
        rows += bh
        full = screen_h(w) or bh
        print("shot_rx: band %d rows, %d of %d" % (bh, rows, full))
        if rows >= full:
            return w, rows, fmt, bytes(raw)


def main(argv):
    be = "--be" in argv
    argv = [a for a in argv if a != "--be"]
    try:
        if len(argv) >= 2 and argv[0] == "--file":
            w, h, fmt, raw = parse_stream(open(argv[1], "rb").read())
            out = argv[2]
        elif len(argv) >= 2:
            port = argv[0]
            baud = int(argv[1]) if len(argv) >= 3 else 921600
            out = argv[-1]
            w, h, fmt, raw = receive_all(port, baud)
        else:
            print(__doc__)
            return 2
        write_png(out, w, h, decode(w, h, fmt, raw, be))
    except ShotError as e:
        print("shot_rx: " + str(e))
        return 1
    print("shot_rx: %s %dx%d -> %s" % (fmt, w, h, out))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
