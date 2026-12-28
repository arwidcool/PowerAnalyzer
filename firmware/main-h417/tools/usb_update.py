"""usb_update.py - update the PowerAnalyzer firmware over USB, no programmer. Windows, WinUSB, nothing to install.

  python -u tools/usb_update.py                      write the current build (firmware.pau of main_v3f)
  python -u tools/usb_update.py write <file.pau>     write this update file
  python -u tools/usb_update.py info                 what is in the board

The board: type `update` on its console, or power it up with the USB-B cable in while this tool waits.
It talks to src/loader through endpoint 0 only (include/boot_map.h). The image record is erased first and written
last, so a broken update never starts: run the tool again.
"""
import argparse
import ctypes
import ctypes.wintypes as wt
import os
import struct
import subprocess
import sys
import threading
import time

import image_pack
import usb_test as usb

M = image_pack.M
GUID_STR = "{B0260B3B-04A1-48AE-B911-2C41ABCFE3C2}"
BUILD = "D:/pio-build/PowerAnalyzer-main-h417/main_v3f/firmware.pau"
INFO = struct.Struct("<8I24s2I")   # protocol 1: the version text goes on over the last two words
PAGE = M["BOOT_PAGE_BYTES"]


def out(line):
    print(line, flush=True)


class SetupPacket(ctypes.Structure):
    _pack_ = 1
    _fields_ = [("type", ctypes.c_ubyte), ("request", ctypes.c_ubyte), ("value", wt.USHORT), ("index", wt.USHORT),
                ("length", wt.USHORT)]


class Board:
    """The loader on a real USB port."""

    def __init__(self, path):
        self.dev = usb.Dev(path)
        self.ct = usb.WU.WinUsb_ControlTransfer
        self.ct.argtypes = [ctypes.c_void_p, SetupPacket, ctypes.c_void_p, wt.ULONG, ctypes.POINTER(wt.ULONG),
                            ctypes.c_void_p]
        self.dev.timeout(0, 3000)
        v, n = ctypes.c_ubyte(0), wt.ULONG(1)
        q = usb.WU.WinUsb_QueryDeviceInformation
        q.argtypes = [ctypes.c_void_p, wt.ULONG, ctypes.POINTER(wt.ULONG), ctypes.c_void_p]
        if q(self.dev.h, 1, ctypes.byref(n), ctypes.byref(v)):   # DEVICE_SPEED: 3 = high speed
            out("USB at %s Mbit/s" % ("480" if v.value == 3 else "12"))

    def control(self, typ, req, value, data=b"", length=0):
        n = wt.ULONG(0)
        size = length or len(data)
        buf = ctypes.create_string_buffer(data, size) if data else ctypes.create_string_buffer(max(size, 1))
        if not self.ct(self.dev.h, SetupPacket(typ, req, value, 0, size), buf, size, ctypes.byref(n), None):
            raise OSError(ctypes.get_last_error(), "request 0x%02X value 0x%X" % (req, value))
        return buf.raw[:n.value]

    def close(self):
        self.dev.close()


class Model:
    """The loader on the chip model (tools/loader_sim): the same requests over a pipe."""

    def __init__(self, exe, loader, image):
        self.p = subprocess.Popen([exe, "serve", loader, image], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                  text=True, **image_pack.HIDE)

    def control(self, typ, req, value, data=b"", length=0):
        self.p.stdin.write("%02x %02x %04x %d %s\n" % (typ, req, value, length or len(data), data.hex() or "-"))
        self.p.stdin.flush()
        r = self.p.stdout.readline().split()
        if not r or r[0] != "OK":
            raise OSError(0, "request 0x%02X value 0x%X: %s" % (req, value, " ".join(r) or "model ended"))
        return bytes.fromhex(r[1]) if len(r) > 1 else b""

    def close(self):
        self.p.stdin.close()
        if self.p.wait(60) != 0:
            sys.exit("model: FAIL")


def paths(guid):
    usb.GUID_STR = guid
    return usb.device_paths()


APP_GUID = usb.GUID_STR


PICS = os.path.join(image_pack.ROOT, "src", "loader", "pics.bin")
DRAW_S = 0.005    # the loader draws a new percent: a request that comes meanwhile is lost (src/loader, sent()), unit 12-28
STALL_S = 6.0


def ask(d, line, seconds=1.5):
    """One console command on the running firmware, its answer up to the prompt."""
    d.timeout(usb.EP_CMD_IN, 20)
    while d.read(usb.EP_CMD_IN, 1024):   # text from before
        pass
    d.write(usb.EP_CMD_OUT, (line + "\n").encode("ascii"))
    text, end = b"", time.monotonic() + seconds
    while time.monotonic() < end and not text.rstrip(b" ").endswith(b"\n>"):
        text += d.read(usb.EP_CMD_IN, 1024)
    return text.decode("ascii", "replace")


def pictures(d):
    """The words of the loader's screen: the programmer erases them. Sent when they are not the ones of this tool."""
    data = open(PICS, "rb").read()
    want = "pictures %08X" % struct.unpack_from("<I", data, 4)[0]
    a = ask(d, "fw pics")
    if want in a:
        return
    if "pictures" not in a:
        out("this firmware cannot store the words of the update screen, the next one can")
        return
    end = time.monotonic() + 20
    while "refused" in (a := ask(d, "fw pics clear")) and ("Again" in a or "Calibration" in a) and time.monotonic() < end:
        time.sleep(0.1)
    if "refused" not in a:
        for o in range(0, len(data), 128):
            a = ask(d, "fw pic %d %d %s" % (o // PAGE, o % PAGE // 128, data[o:o + 128].hex()))
            if "refused" in a or "pictures" not in a:
                break
    good = want in a
    out("update screen: words stored" if good else "update screen: words not stored, %s" % a.split("refused:")[-1].strip()[:40])
    ask(d, "fw pics")   # the sampling goes on


def wait_loader(seconds):
    """The loader shows up by itself after `update`, or within 2 s of a power-up with the cable in."""
    asked, end = False, time.monotonic() + seconds
    while time.monotonic() < end:
        p = paths(GUID_STR)
        if p:
            return Board(p[0])
        if not asked:
            asked = True
            a = paths(APP_GUID)
            if a:
                out("firmware found, asking it for the loader")
                d = usb.Dev(a[0])
                try:
                    if "K1 closed" in ask(d, "k1"):
                        sys.exit("The output is on. Switch it off first.")
                    pictures(d)
                    d.write(usb.EP_CMD_OUT, b"update\n")
                finally:
                    d.close()
            else:
                out("waiting for the loader: type `update` on the console, or power the board up with the cable in")
        time.sleep(0.05)
    sys.exit("no loader found")


def info(b):
    f = INFO.unpack(b.control(0xC0, M["BOOT_USB_INFO"], 0, length=INFO.size))
    if f[0] != M["BOOT_REC_MAGIC"] or f[1] not in (1, M["BOOT_USB_PROTO"]):
        sys.exit("this loader speaks protocol %d, the tool %d" % (f[1], M["BOOT_USB_PROTO"]))
    text = f[8] if f[1] > 1 else f[8] + struct.pack("<2I", *f[9:])
    return {"proto": f[1], "loader": f[9] if f[1] > 1 else 1, "second": f[1] > 1 and f[10] == 1, "ok": bool(f[2]), "erase": f[3], "first": f[4], "end": f[5], "flags": f[7],
            "version": text.split(b"\0")[0].decode("ascii", "replace")}


def load(path):
    """Checks the whole update file. Returns its version and {flash address: page}."""
    d = open(path, "rb").read()
    if len(d) < PAGE:
        sys.exit("%s is not a good update file" % path)
    w = struct.unpack_from("<5I40sI", d)
    n3, n5 = w[1], w[3]
    if (w[0] != M["BOOT_REC_MAGIC"] or w[6] != image_pack.crc(d[:60]) or len(d) != PAGE + n3 + n5 or n3 % PAGE or
            n5 % PAGE or image_pack.crc(d[PAGE:PAGE + n3]) != w[2] or image_pack.crc(d[PAGE + n3:]) != w[4] or
            M["BOOT_V3F_ADDR"] + n3 > M["BOOT_V5F_ADDR"] or M["BOOT_V5F_ADDR"] + n5 > M["BOOT_APP_END"]):
        sys.exit("%s is not a good update file" % path)
    pages = {M["BOOT_REC_ADDR"] + o: d[o:o + PAGE] for o in range(0, PAGE + n3, PAGE)}
    pages.update({M["BOOT_V5F_ADDR"] + o: d[PAGE + n3 + o:PAGE + n3 + o + PAGE] for o in range(0, n5, PAGE)})
    return w[5].split(b"\0")[0].decode("ascii", "replace"), pages


_beat = [None]


def alive():
    """The board did something. Nothing for STALL_S: the tool ends and says so, instead of waiting."""
    if _beat[0] is None:
        def watch():
            while time.monotonic() - _beat[0] < STALL_S:
                time.sleep(0.2)
            out("STALLED: nothing from the board for %.0f s. Run the tool again" % STALL_S)
            os._exit(2)
        _beat[0] = time.monotonic()
        threading.Thread(target=watch, daemon=True).start()
    _beat[0] = time.monotonic()


class Shown:
    """The percent on the board's display. A refusal is told and the next percent is sent all the same."""

    def __init__(self, b):
        self.b, self.last, self.sent, self.bad = b, -1, 0, []

    def __call__(self, pct):
        if pct == self.last or (self.sent == 0 and len(self.bad) > 2):   # a loader without a display
            return
        self.last = pct
        try:
            self.b.control(0x40, M["BOOT_USB_SHOW"], pct)
            self.sent += 1
        except OSError as e:
            self.bad.append(pct)
            out("display: %d %% refused, error %s" % (pct, e.errno))
        time.sleep(DRAW_S)


def write(b, path):
    version, pages = load(path)
    i = info(b)
    out("board: %s" % (i["version"] if i["ok"] else "no good firmware"))
    out("file:  %s, %d B" % (version, len(pages) * PAGE))
    top = max(pages) + PAGE
    if min(pages) < i["first"] or top > i["end"]:   # an older loader: refuse before the first erase
        if i["ok"]:
            b.control(0x40, M["BOOT_USB_START"], 0)
        sys.exit("REFUSED: the loader in this board writes up to 0x%X, the file needs 0x%X. Nothing was changed. "
                 "Flash it once with the programmer" % (i["end"], top))
    t = time.monotonic()
    alive()
    time.sleep(0.3)   # the loader builds its screen first
    show = Shown(b)
    show(0)
    sectors = sorted({a - a % i["erase"] for a in pages})   # the record's page is the lowest: erased first
    for n, s in enumerate(sectors):
        b.control(0x40, M["BOOT_USB_ERASE"], s // PAGE)
        alive()
    out("erased %d x %d KB in %.2f s" % (len(sectors), i["erase"] // 1024, time.monotonic() - t))
    order = sorted(a for a in pages if a != M["BOOT_REC_ADDR"]) + [M["BOOT_REC_ADDR"]]
    for n, a in enumerate(order):
        if n * 10 // len(order) != (n - 1) * 10 // len(order):
            out("%3d %%  %d of %d B  %.2f s" % (n * 100 // len(order), n * PAGE, len(order) * PAGE, time.monotonic() - t))
        b.control(0x40, M["BOOT_USB_WRITE"], a // PAGE, pages[a])
        alive()
        show((n + 1) * 100 // len(order))   # pages written and read back by the loader, of all
    out("display: %d percents taken, %d refused %s" % (show.sent, len(show.bad), show.bad or ""))
    i = info(b)
    if not i["ok"] or i["version"] != version[:23 if i["proto"] > 1 else 31]:
        sys.exit("FAILED: the board does not accept the new firmware. Run the tool again")
    b.control(0x40, M["BOOT_USB_START"], 0)
    out("100 %%, checked, %s started, %.1f s" % (version, time.monotonic() - t))


def main():
    a = argparse.ArgumentParser(description="PowerAnalyzer firmware update over USB")
    a.add_argument("what", nargs="?", choices=("write", "info"), default="write")
    a.add_argument("file", nargs="?", default=BUILD)
    a.add_argument("--wait", type=float, default=60.0, help="seconds to wait for the board")
    a.add_argument("--model", nargs=3, metavar=("EXE", "LOADER", "IMAGE"), help=argparse.SUPPRESS)
    a = a.parse_args()
    if a.what == "write" and not os.path.exists(a.file):
        sys.exit("no such file: %s" % a.file)
    b = Model(*a.model) if a.model else wait_loader(a.wait)
    try:
        if a.what == "info":
            i = info(b)
            out("firmware %s, erase page %d KB, reset flags %08X" % (
                i["version"] if i["ok"] else "missing or damaged", i["erase"] // 1024, i["flags"]))
        else:
            write(b, a.file)
    except OSError as e:
        sys.exit("FAILED: %s. Run the tool again" % e.strerror)
    finally:
        b.close()


if __name__ == "__main__":
    main()
