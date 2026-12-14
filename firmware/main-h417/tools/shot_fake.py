#!/usr/bin/env python
"""Make a fake board stream from a PNG: python tools/shot_fake.py in.png RGB565|RGB666 out.bin [--badcrc]
For testing shot_rx.py without a board. RGB565 quantises the image first (as a 565 framebuffer would)."""
import sys
import zlib

from lcd_png import read_png


def encode(w, h, rgb, fmt):
    f = fmt.upper()
    raw = bytearray()
    if f == "RGB666":
        for i in range(w * h):
            raw += bytes((rgb[3 * i] & 0xFC, rgb[3 * i + 1] & 0xFC, rgb[3 * i + 2] & 0xFC))
    elif f == "RGB565":
        for i in range(w * h):
            v = ((rgb[3 * i] >> 3) << 11) | ((rgb[3 * i + 1] >> 2) << 5) | (rgb[3 * i + 2] >> 3)
            raw += bytes((v & 255, v >> 8))
    else:
        raise ValueError("fmt")
    return bytes(raw)


def make_stream(w, h, rgb, fmt, badcrc=False):
    raw = encode(w, h, rgb, fmt)
    crc = zlib.crc32(raw) & 0xFFFFFFFF
    if badcrc:
        crc ^= 1
    return (b"shot\r\nSHOT %d %d %s %d %08x\r\n" % (w, h, fmt.upper().encode(), len(raw), crc)
            + raw + b"\r\nSHOT END\r\n")


if __name__ == "__main__":
    a = sys.argv[1:]
    w, h, rgb = read_png(a[0])
    open(a[2], "wb").write(make_stream(w, h, rgb, a[1], "--badcrc" in a))
