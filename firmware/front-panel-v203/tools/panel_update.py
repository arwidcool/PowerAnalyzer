"""panel_update.py - update the front panel firmware through its update loader over a serial port.

  python -u tools/panel_update.py PORT [BIN] [--baud 115200] [--stop-after BYTES]

PORT is the panel console (UART4 on H3, 115200) or a 1 Mbaud adapter on the link (CN1, --baud 1000000).
BIN defaults to the current build's panel_app.bin (tools/loader_pack.py). Steps, one line each as they happen:
  firmware running: `update` typed on the console, the loader answers READY;
  START (length, CRC32), DATA 128 B at a time (each answered after its page is written and read back), END (the loader
  checks the CRC32 of the whole firmware, then writes the record), BOOT (reset into the new firmware), first console lines.
The H417 sends the same frames on the link (include/boot_map.h): it starts with the link frame UPDATE instead of `update`.
--stop-after BYTES stops sending there (test: a cut update must leave the loader in charge).
"""
import os
import struct
import sys
import time

import serial

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import loader_pack  # noqa: E402

M = loader_pack.M
BIN = "D:/pio-build/PowerAnalyzer-front-panel-v203/panel_v203/panel_app.bin"
ST = {0: "OK", 1: "SEQ", 2: "LEN", 3: "FLASH", 4: "CRC", 5: "BUSY", 6: "STATE"}


def crc16(b):
    c = 0xFFFF
    for x in b:
        c ^= x << 8
        for _ in range(8):
            c = ((c << 1) ^ 0x1021) & 0xFFFF if c & 0x8000 else (c << 1) & 0xFFFF
    return c


def frame(t, payload=b""):
    body = bytes([len(payload) + 1, t]) + payload
    return b"\xA5" + body + struct.pack("<H", crc16(body))


class Port:
    def __init__(self, name, baud):
        self.s = serial.Serial(name, baud, timeout=0.02)
        self.buf = bytearray()
        self.text = bytearray()

    def send(self, t, payload=b""):
        self.s.write(frame(t, payload))

    def _frames(self):
        """Complete frames from buf; other bytes go to text (console lines)."""
        out = []
        while True:
            i = self.buf.find(b"\xA5")
            if i < 0:
                self.text += self.buf
                self.buf.clear()
                return out
            self.text += self.buf[:i]
            del self.buf[:i]
            if len(self.buf) < 2:
                return out
            n = self.buf[1]
            if len(self.buf) < n + 4:
                return out
            body, c = bytes(self.buf[1:n + 2]), self.buf[n + 2] | (self.buf[n + 3] << 8)
            if n and crc16(body) == c:
                out.append((body[1], body[2:]))
                del self.buf[:n + 4]
            else:
                self.text += self.buf[:1]
                del self.buf[:1]

    def lines(self):
        while b"\n" in self.text:
            ln, _, rest = bytes(self.text).partition(b"\n")
            self.text = bytearray(rest)
            s = ln.decode("ascii", "backslashreplace").strip()
            if s:
                print("  console: " + s, flush=True)

    def wait(self, t, sec):
        end = time.time() + sec
        while time.time() < end:
            self.buf += self.s.read(512)
            for ft, p in self._frames():
                if ft == t:
                    self.lines()
                    return p
            self.lines()
        return None


def ask(port, t, payload, sec, tries=3):
    for _ in range(tries):
        port.send(t, payload)
        p = port.wait(t | 0x80, sec)
        if p is not None:
            return p
    return None


def diag(port):
    """The loader's job state (INFO answers while busy): op, flash step, word, FLASH STATR and CTLR."""
    i = ask(port, M["BOOT_T_INFO"], b"", 0.5, tries=2)
    if i is None or len(i) < 28:
        print("  INFO: no answer: loader stopped", flush=True)
        return
    print("  INFO: op %d, flash step %d, word %d, STATR %08X, CTLR %08X" %
          (i[16], i[17], i[18], struct.unpack_from("<I", i, 20)[0], struct.unpack_from("<I", i, 24)[0]), flush=True)


def main():
    args = sys.argv[1:]
    if not args or args[0].startswith("-"):
        sys.exit(__doc__)
    baud, stop = 115200, None
    if "--baud" in args:
        i = args.index("--baud")
        baud = int(args[i + 1])
        del args[i:i + 2]
    if "--stop-after" in args:
        i = args.index("--stop-after")
        stop = int(args[i + 1])
        del args[i:i + 2]
    name = args[0]
    path = args[1] if len(args) > 1 else BIN
    img = open(path, "rb").read()
    img += b"\xFF" * (-len(img) % 4)
    crc = loader_pack.crc32_unit(img)
    print("image %s: %d B, CRC32 %08X" % (path, len(img), crc), flush=True)

    port = Port(name, baud)
    t0 = time.time()
    # Text first: the firmware takes `update`, the loader ignores text. A binary probe would land in the firmware's console.
    port.s.write(b"\r\nupdate\r\n")
    print("READY %s" % ("seen: firmware went to the loader" if port.wait(M["BOOT_T_READY"] | 0x80, 3.0) is not None
                        else "not seen: asking the loader directly"), flush=True)
    info = ask(port, M["BOOT_T_INFO"], b"", 0.5)
    if info is None:
        sys.exit("FAIL: no loader answer")
    flags = info[2]
    print("loader %d: firmware %s, HSE %s, request %s" % (info[1], "valid" if flags & 1 else "none",
          "yes" if flags & 4 else "no", "yes" if flags & 8 else "no"), flush=True)

    p = ask(port, M["BOOT_T_START"], struct.pack("<II", len(img), crc), 1.0)
    if p is None or p[0] != 0:
        sys.exit("FAIL: START answer %s" % (ST.get(p[0]) if p else "none"))
    off, step, t1, bad = 0, M["BOOT_DATA_BYTES"], time.time(), 0
    while off < len(img):
        if stop is not None and off >= stop:
            print("stopped at %d B on purpose (--stop-after)" % off, flush=True)
            return 0
        p = ask(port, M["BOOT_T_DATA"], struct.pack("<I", off) + img[off:off + step], 1.0)
        if p is None or p[0] == 5:
            diag(port)
            sys.exit("FAIL: DATA at %d: %s" % (off, "BUSY" if p else "no answer"))
        nxt = struct.unpack_from("<I", p, 1)[0]
        if p[0] == 1:
            print("  loader expects %d, resending from there" % nxt, flush=True)
            off = nxt
            continue
        if p[0] == 3 and bad < 3:
            bad += 1
            print("  FLASH error %d of 3 at %d, repeating from %d" % (bad, off, nxt), flush=True)
            off = nxt
            continue
        if p[0] != 0:
            sys.exit("FAIL: DATA at %d: %s" % (off, ST.get(p[0], p[0])))
        off = nxt
        if off % 4096 == 0 or off == len(img):
            print("  %6d / %d B  %.1f s" % (off, len(img), time.time() - t1), flush=True)
    p = ask(port, M["BOOT_T_END"], b"", 5.0, tries=1)
    if p is None or p[0] != 0:
        extra = " loader CRC %08X" % struct.unpack_from("<I", p, 5)[0] if p and len(p) >= 9 else ""
        sys.exit("FAIL: END %s%s" % (ST.get(p[0]) if p else "no answer", extra))
    print("END OK: loader CRC32 %08X matches, record written, %.1f s for %d B" %
          (struct.unpack_from("<I", p, 5)[0], time.time() - t1, len(img)), flush=True)
    p = ask(port, M["BOOT_T_BOOT"], b"", 1.0)
    if p is None or p[0] != 0:
        sys.exit("FAIL: BOOT %s" % (ST.get(p[0]) if p else "no answer"))
    print("BOOT: firmware starting", flush=True)
    end, seen = time.time() + 4.0, False
    while time.time() < end:
        port.buf += port.s.read(512)
        port._frames()
        if b"BOOT" in port.text and b"PASS" in port.text:
            seen = True
        port.lines()
    print("%s, total %.1f s" % ("BOOT PASS seen" if seen else "FAIL: no BOOT PASS line", time.time() - t0), flush=True)
    return 0 if seen else 1


if __name__ == "__main__":
    sys.exit(main())
