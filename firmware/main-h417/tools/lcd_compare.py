#!/usr/bin/env python
"""Compare a PC render and a board shot: python tools/lcd_compare.py pc.png board.png [diff.png]
Prints the differing pixel count and writes a diff image (red = differs, dim = same).
Exit 0 only when the images are identical."""
import sys

from lcd_png import read_png, write_png


def compare(a, b):
    """a, b = (w, h, rgb). Returns (count, diff rgb) ; sizes must match."""
    w, h, pa = a
    if (w, h) != (b[0], b[1]):
        raise ValueError("size differs: %dx%d vs %dx%d" % (w, h, b[0], b[1]))
    pb = b[2]
    diff = bytearray(w * h * 3)
    n = 0
    for i in range(w * h):
        j = 3 * i
        if pa[j:j + 3] != pb[j:j + 3]:
            n += 1
            diff[j] = 255
        else:
            diff[j:j + 3] = bytes(v >> 2 for v in pa[j:j + 3])
    return n, bytes(diff)


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    try:
        n, diff = compare(read_png(argv[0]), read_png(argv[1]))
    except ValueError as e:
        print("lcd_compare: " + str(e))
        return 2
    print("lcd_compare: %d differing pixels" % n)
    if len(argv) > 2:
        w, h, _ = read_png(argv[0])
        write_png(argv[2], w, h, diff)
    return 0 if n == 0 else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
