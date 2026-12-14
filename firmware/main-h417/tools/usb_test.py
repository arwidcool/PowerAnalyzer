"""usb_test.py - S16 bench tool for the PowerAnalyzer USB 3.0 device. Windows, WinUSB, no install.

Windows binds WinUSB from the board's MS OS 2.0 descriptors; this talks to it through winusb.dll and setupapi.dll
(ctypes only, nothing to pip install). Every result line is printed the moment it exists (owner rule).

  python -u tools/usb_test.py list                    devices with the PowerAnalyzer interface GUID
  python -u tools/usb_test.py info                    descriptors, pipes, speed
  python -u tools/usb_test.py cmd "usb"               send a console line, print the replies
  python -u tools/usb_test.py stream 10 --acq         'acq start', read the stream 10 s, one line a second, 'acq stop'
  python -u tools/usb_test.py stream 10 --log s16.txt same, every line also into a file

Stream format: firmware/main-h417/src/board/Usb.h (Hdr). A frame is a 1024 B header, 2048 codes (u16), 2048 flags
(u8: channel bits 2:0, state bits 5:4 = 0 valid, 1 drop, 2 blank); 64 B header alone while acq is off.
"""
import argparse
import ctypes
import ctypes.wintypes as wt
import struct
import sys
import time

GUID_STR = "{AB3690B1-0C69-47DB-BB59-E79C17B6E569}"
EP_STREAM, EP_CMD_OUT, EP_CMD_IN = 0x81, 0x02, 0x82
FRAME_READ = 1024 + 2048 * 2 + 2048      # one data frame per read
READS_IN_FLIGHT = 8                       # 57 KB queued in the host: 20 ms of stream
MAGIC = 0x31534150
HDR = struct.Struct("<IHHIIIIHHIIIIIBBBBIII")   # Usb::Hdr, 64 B
assert HDR.size == 64
K_ON, K_PREV_BAD = 0x10, 0x20
RANGE = ("low", "mid", "high", "?")

ERROR_IO_PENDING, ERROR_SEM_TIMEOUT = 997, 121
PIPE_TRANSFER_TIMEOUT = 0x03
DIGCF_PRESENT, DIGCF_DEVICEINTERFACE = 0x02, 0x10
GENERIC_RW = 0x80000000 | 0x40000000
FILE_SHARE_RW = 0x01 | 0x02
OPEN_EXISTING, FILE_FLAG_OVERLAPPED = 3, 0x40000000
INVALID_HANDLE = ctypes.c_void_p(-1).value

_log = None


def out(line):
    print(line, flush=True)
    if _log:
        _log.write(line + "\n")
        _log.flush()


class GUID(ctypes.Structure):
    _fields_ = [("Data1", wt.DWORD), ("Data2", wt.WORD), ("Data3", wt.WORD), ("Data4", ctypes.c_ubyte * 8)]

    @classmethod
    def parse(cls, s):
        h = s.strip("{}").replace("-", "")
        g = cls(int(h[0:8], 16), int(h[8:12], 16), int(h[12:16], 16))
        for i in range(8):
            g.Data4[i] = int(h[16 + 2 * i:18 + 2 * i], 16)
        return g


class SP_DEVICE_INTERFACE_DATA(ctypes.Structure):
    _fields_ = [("cbSize", wt.DWORD), ("InterfaceClassGuid", GUID), ("Flags", wt.DWORD),
                ("Reserved", ctypes.c_void_p)]


class OVERLAPPED(ctypes.Structure):
    _fields_ = [("Internal", ctypes.c_void_p), ("InternalHigh", ctypes.c_void_p), ("Offset", wt.DWORD),
                ("OffsetHigh", wt.DWORD), ("hEvent", wt.HANDLE)]


class PIPE_INFORMATION(ctypes.Structure):
    _fields_ = [("PipeType", ctypes.c_int), ("PipeId", ctypes.c_ubyte), ("MaximumPacketSize", wt.USHORT),
                ("Interval", ctypes.c_ubyte)]


class USB_INTERFACE_DESCRIPTOR(ctypes.Structure):
    _pack_ = 1
    _fields_ = [("bLength", ctypes.c_ubyte), ("bDescriptorType", ctypes.c_ubyte),
                ("bInterfaceNumber", ctypes.c_ubyte), ("bAlternateSetting", ctypes.c_ubyte),
                ("bNumEndpoints", ctypes.c_ubyte), ("bInterfaceClass", ctypes.c_ubyte),
                ("bInterfaceSubClass", ctypes.c_ubyte), ("bInterfaceProtocol", ctypes.c_ubyte),
                ("iInterface", ctypes.c_ubyte)]


def _dlls():
    if sys.platform != "win32":
        sys.exit("Windows only: WinUSB")
    k32 = ctypes.WinDLL("kernel32", use_last_error=True)
    sa = ctypes.WinDLL("setupapi", use_last_error=True)
    wu = ctypes.WinDLL("winusb", use_last_error=True)
    sa.SetupDiGetClassDevsW.restype = wt.HANDLE
    sa.SetupDiGetClassDevsW.argtypes = [ctypes.POINTER(GUID), wt.LPCWSTR, wt.HWND, wt.DWORD]
    sa.SetupDiEnumDeviceInterfaces.argtypes = [wt.HANDLE, ctypes.c_void_p, ctypes.POINTER(GUID), wt.DWORD,
                                               ctypes.POINTER(SP_DEVICE_INTERFACE_DATA)]
    sa.SetupDiGetDeviceInterfaceDetailW.argtypes = [wt.HANDLE, ctypes.POINTER(SP_DEVICE_INTERFACE_DATA),
                                                    ctypes.c_void_p, wt.DWORD, ctypes.POINTER(wt.DWORD),
                                                    ctypes.c_void_p]
    sa.SetupDiDestroyDeviceInfoList.argtypes = [wt.HANDLE]
    k32.CreateFileW.restype = wt.HANDLE
    k32.CreateFileW.argtypes = [wt.LPCWSTR, wt.DWORD, wt.DWORD, ctypes.c_void_p, wt.DWORD, wt.DWORD, wt.HANDLE]
    k32.CreateEventW.restype = wt.HANDLE
    k32.CreateEventW.argtypes = [ctypes.c_void_p, wt.BOOL, wt.BOOL, wt.LPCWSTR]
    k32.CloseHandle.argtypes = [wt.HANDLE]
    wu.WinUsb_Initialize.argtypes = [wt.HANDLE, ctypes.POINTER(ctypes.c_void_p)]
    wu.WinUsb_Free.argtypes = [ctypes.c_void_p]
    for f in (wu.WinUsb_ReadPipe, wu.WinUsb_WritePipe):
        f.argtypes = [ctypes.c_void_p, ctypes.c_ubyte, ctypes.c_void_p, wt.ULONG, ctypes.POINTER(wt.ULONG),
                      ctypes.c_void_p]
    wu.WinUsb_GetOverlappedResult.argtypes = [ctypes.c_void_p, ctypes.POINTER(OVERLAPPED),
                                              ctypes.POINTER(wt.DWORD), wt.BOOL]
    wu.WinUsb_SetPipePolicy.argtypes = [ctypes.c_void_p, ctypes.c_ubyte, wt.ULONG, wt.ULONG, ctypes.c_void_p]
    wu.WinUsb_AbortPipe.argtypes = [ctypes.c_void_p, ctypes.c_ubyte]
    wu.WinUsb_GetDescriptor.argtypes = [ctypes.c_void_p, ctypes.c_ubyte, ctypes.c_ubyte, wt.USHORT,
                                        ctypes.c_void_p, wt.ULONG, ctypes.POINTER(wt.ULONG)]
    wu.WinUsb_QueryInterfaceSettings.argtypes = [ctypes.c_void_p, ctypes.c_ubyte,
                                                 ctypes.POINTER(USB_INTERFACE_DESCRIPTOR)]
    wu.WinUsb_QueryPipe.argtypes = [ctypes.c_void_p, ctypes.c_ubyte, ctypes.c_ubyte,
                                    ctypes.POINTER(PIPE_INFORMATION)]
    return k32, sa, wu


K32, SA, WU = _dlls()


def device_paths():
    g = GUID.parse(GUID_STR)
    h = SA.SetupDiGetClassDevsW(ctypes.byref(g), None, None, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE)
    if h == INVALID_HANDLE:
        return []
    paths, i = [], 0
    try:
        while True:
            d = SP_DEVICE_INTERFACE_DATA()
            d.cbSize = ctypes.sizeof(d)
            if not SA.SetupDiEnumDeviceInterfaces(h, None, ctypes.byref(g), i, ctypes.byref(d)):
                break
            need = wt.DWORD(0)
            SA.SetupDiGetDeviceInterfaceDetailW(h, ctypes.byref(d), None, 0, ctypes.byref(need), None)
            buf = ctypes.create_string_buffer(need.value)
            struct.pack_into("<I", buf, 0, 8 if ctypes.sizeof(ctypes.c_void_p) == 8 else 6)   # cbSize of the detail
            if SA.SetupDiGetDeviceInterfaceDetailW(h, ctypes.byref(d), buf, need, None, None):
                paths.append(ctypes.wstring_at(ctypes.addressof(buf) + 4))
            i += 1
    finally:
        SA.SetupDiDestroyDeviceInfoList(h)
    return paths


class Dev:
    def __init__(self, path):
        self.f = K32.CreateFileW(path, GENERIC_RW, FILE_SHARE_RW, None, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, None)
        if self.f == INVALID_HANDLE:
            sys.exit(f"open failed: error {ctypes.get_last_error()}")
        self.h = ctypes.c_void_p()
        if not WU.WinUsb_Initialize(self.f, ctypes.byref(self.h)):
            K32.CloseHandle(self.f)
            sys.exit(f"WinUsb_Initialize failed: error {ctypes.get_last_error()}")

    def close(self):
        WU.WinUsb_Free(self.h)
        K32.CloseHandle(self.f)

    def timeout(self, ep, ms):
        v = wt.ULONG(ms)
        WU.WinUsb_SetPipePolicy(self.h, ep, PIPE_TRANSFER_TIMEOUT, ctypes.sizeof(v), ctypes.byref(v))

    def write(self, ep, data):
        n = wt.ULONG(0)
        buf = ctypes.create_string_buffer(data, len(data))
        if not WU.WinUsb_WritePipe(self.h, ep, buf, len(data), ctypes.byref(n), None):
            raise OSError(ctypes.get_last_error(), "WritePipe")
        return n.value

    def read(self, ep, size):
        """One synchronous read; b'' on timeout."""
        n = wt.ULONG(0)
        buf = ctypes.create_string_buffer(size)
        if not WU.WinUsb_ReadPipe(self.h, ep, buf, size, ctypes.byref(n), None):
            if ctypes.get_last_error() == ERROR_SEM_TIMEOUT:
                return b""
            raise OSError(ctypes.get_last_error(), "ReadPipe")
        return buf.raw[:n.value]

    def descriptor(self, typ, idx=0, lang=0, size=255):
        n = wt.ULONG(0)
        buf = ctypes.create_string_buffer(size)
        if not WU.WinUsb_GetDescriptor(self.h, typ, idx, lang, buf, size, ctypes.byref(n)):
            return b""
        return buf.raw[:n.value]


def open_one():
    p = device_paths()
    if not p:
        sys.exit("no PowerAnalyzer USB device: check Device Manager (Universal Serial Bus devices)")
    return Dev(p[0])


def drain(d, quiet_ms=300, show=True):
    d.timeout(EP_CMD_IN, quiet_ms)
    while True:
        r = d.read(EP_CMD_IN, 1024)
        if not r:
            return
        if show:
            for ln in r.decode("ascii", "replace").replace("\r", "").split("\n"):
                if ln.strip():
                    out("< " + ln)


def cmd(d, line, quiet_ms=300):
    drain(d, 100, show=False)   # text printed before the command
    d.write(EP_CMD_OUT, (line + "\n").encode("ascii"))
    out("> " + line)
    drain(d, quiet_ms)


def do_list(_a):
    p = device_paths()
    out(f"{len(p)} device(s) with interface {GUID_STR}")
    for x in p:
        out("  " + x)


def do_info(_a):
    d = open_one()
    dev = d.descriptor(1, size=18)
    if len(dev) >= 18:
        bcd, vid, pid = struct.unpack_from("<H", dev, 2)[0], *struct.unpack_from("<HH", dev, 8)
        out(f"device: USB {bcd >> 8}.{(bcd >> 4) & 0xF}{bcd & 0xF}  VID {vid:04X}  PID {pid:04X}  EP0 {1 << dev[7]} B")
    for i, what in ((1, "maker"), (2, "product"), (3, "serial")):
        s = d.descriptor(3, i, 0x0409)
        out(f"{what}: {s[2:].decode('utf-16-le', 'replace') if s else '-'}")
    intf = USB_INTERFACE_DESCRIPTOR()
    if WU.WinUsb_QueryInterfaceSettings(d.h, 0, ctypes.byref(intf)):
        for k in range(intf.bNumEndpoints):
            pi = PIPE_INFORMATION()
            WU.WinUsb_QueryPipe(d.h, 0, k, ctypes.byref(pi))
            out(f"pipe 0x{pi.PipeId:02X}: type {pi.PipeType}, {pi.MaximumPacketSize} B")
    out("speed: SuperSpeed" if dev and dev[7] == 9 else "speed: not SuperSpeed (EP0 not 512 B)")
    d.close()


def do_cmd(a):
    d = open_one()
    for line in a.line:
        cmd(d, line, a.wait)
    d.close()


class Stream:
    def __init__(self):
        self.buf = bytearray()
        self.frames = self.idle = self.good = self.bad = self.lost = self.resync = self.seqgap = 0
        self.valid = self.drop = self.blank = 0
        self.pending = 0
        self.last_seq = None
        self.last = None
        self.state = bytes((b >> 4) & 3 for b in range(256))

    def feed(self, data):
        self.buf += data
        b = self.buf
        while len(b) >= 64:
            if struct.unpack_from("<I", b, 0)[0] != MAGIC:
                k = b.find(b"PAS1", 1)
                self.resync += 1
                del b[:k if k > 0 else len(b) - 3]
                continue
            h = HDR.unpack_from(b, 0)
            (_m, _p, hdr_b, frame_b, seq, _run, _first, count, flags, lost_gap, _lt, _ad, _sps, _t, _lag,
             _r0, _r1, _r2, _co, flags_off, _r3) = h
            if frame_b < 64 or frame_b > 1 << 16:
                del b[:4]
                self.resync += 1
                continue
            if len(b) < frame_b:
                return
            if self.last_seq is not None and seq != (self.last_seq + 1) & 0xFFFFFFFF:
                self.seqgap += 1
            self.last_seq = seq
            if flags & K_PREV_BAD:
                self.bad += 1
            else:
                self.good += self.pending
            self.pending = 0
            self.lost += lost_gap
            self.frames += 1
            self.last = h
            if count:
                st = bytes(b[flags_off:flags_off + count]).translate(self.state)
                self.valid += st.count(0)
                self.drop += st.count(1)
                self.blank += st.count(2)
                self.pending = count
            else:
                self.idle += 1
            del b[:frame_b]


def do_stream(a):
    d = open_one()
    if a.acq:
        cmd(d, "acq start", 500)
    d.timeout(EP_STREAM, 2000)
    evs, ovs, bufs = [], [], []
    for _ in range(READS_IN_FLIGHT):
        ev = K32.CreateEventW(None, True, False, None)
        ov = OVERLAPPED()
        ov.hEvent = ev
        evs.append(ev)
        ovs.append(ov)
        bufs.append(ctypes.create_string_buffer(FRAME_READ))

    def submit(i):
        n = wt.ULONG(0)
        ok = WU.WinUsb_ReadPipe(d.h, EP_STREAM, bufs[i], FRAME_READ, ctypes.byref(n), ctypes.byref(ovs[i]))
        if not ok and ctypes.get_last_error() != ERROR_IO_PENDING:
            raise OSError(ctypes.get_last_error(), "ReadPipe")

    s = Stream()
    for i in range(READS_IN_FLIGHT):
        submit(i)
    t0 = tl = time.perf_counter()
    nbytes = lbytes = 0
    lgood = llost = 0
    timeouts = 0
    i = 0
    out("  t s     MB/s   samples/s   frames  idle   lost  late  seqgap  resync  valid%  range")
    try:
        while time.perf_counter() - t0 < a.seconds:
            got = wt.DWORD(0)
            if WU.WinUsb_GetOverlappedResult(d.h, ctypes.byref(ovs[i]), ctypes.byref(got), True):
                nbytes += got.value
                s.feed(bufs[i].raw[:got.value])
            elif ctypes.get_last_error() == ERROR_SEM_TIMEOUT:
                timeouts += 1
                out("  stream read timed out (2 s): no data")
            else:
                raise OSError(ctypes.get_last_error(), "GetOverlappedResult")
            submit(i)
            i = (i + 1) % READS_IN_FLIGHT
            now = time.perf_counter()
            if now - tl >= 1.0:
                dt = now - tl
                tot = s.valid + s.drop + s.blank
                rng = RANGE[s.last[8] & 3] if s.last and s.last[8] & K_ON else "off"
                out(f"{now - t0:5.1f}  {(nbytes - lbytes) / dt / 1e6:7.2f}  {(s.good - lgood) / dt:10.0f}  "
                    f"{s.frames:7d}  {s.idle:4d}  {s.lost - llost:5d}  {s.bad:4d}  {s.seqgap:6d}  {s.resync:6d}  "
                    f"{100.0 * s.valid / tot if tot else 0:6.2f}  {rng}")
                tl, lbytes, lgood, llost = now, nbytes, s.good, s.lost
    finally:
        WU.WinUsb_AbortPipe(d.h, EP_STREAM)
        for k in range(READS_IN_FLIGHT):
            got = wt.DWORD(0)
            WU.WinUsb_GetOverlappedResult(d.h, ctypes.byref(ovs[k]), ctypes.byref(got), True)
            K32.CloseHandle(evs[k])
        el = time.perf_counter() - t0
        out(f"total {el:.1f} s: {nbytes / el / 1e6:.2f} MB/s, {s.good / el:.0f} samples/s good, "
            f"{s.good} good, {s.lost} lost, {s.bad} late frames, {s.seqgap} seq gaps, {s.resync} resyncs, "
            f"{s.idle} idle headers, {timeouts} timeouts")
        if s.last:
            out(f"board: run {s.last[5]}, lostTotal {s.last[10]}, acq drops {s.last[11]}, {s.last[12]} SPS, "
                f"lag {s.last[14]}")
        if a.acq:
            cmd(d, "acq stop", 500)
        d.close()


def main():
    global _log
    ap = argparse.ArgumentParser(description="PowerAnalyzer USB 3.0 bench tool (S16)")
    ap.add_argument("--log", help="also write every line to this file")
    sub = ap.add_subparsers(dest="what", required=True)
    sub.add_parser("list")
    sub.add_parser("info")
    c = sub.add_parser("cmd")
    c.add_argument("line", nargs="+", help="console lines, one per argument")
    c.add_argument("--wait", type=int, default=300, help="ms of quiet that ends a reply (300)")
    st = sub.add_parser("stream")
    st.add_argument("seconds", type=float)
    st.add_argument("--acq", action="store_true", help="'acq start' before, 'acq stop' after")
    a = ap.parse_args()
    if a.log:
        _log = open(a.log, "a", encoding="utf-8")
    {"list": do_list, "info": do_info, "cmd": do_cmd, "stream": do_stream}[a.what](a)


if __name__ == "__main__":
    main()
