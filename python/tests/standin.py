"""A stand-in for the unit on 127.0.0.1: SCPI answers as the firmware gives them, and a PAS1 stream."""
import socket
import struct
import threading
from array import array

F_ON, F_PREV_BAD, F_CORR = 0x10, 0x20, 0x40
SAMPLES = 2048
# The unit's order at 1,000,000 a second: 50 slots, ten of them OUT+.
VOLT_SLOTS = {2 * k + 1 for k in (0, 2, 4, 6, 8, 10, 13, 16, 19, 22)}


def encode_frame(seq=0, codes=(), flags=b"", run=1, first=0, hflags=0, lost=0, sps=800000, ends=None, corr_na=0, g24=0, hdr=None):
    """pa-proto's encode_frame."""
    n = len(codes)
    hdr = hdr or (88 if ends is not None else 64)
    size = hdr + 3 * n
    head = bytearray(hdr)
    struct.pack_into("<4sHHIIIIHHIIIII", head, 0, b"PAS1", 0, hdr, size, seq, run, first, n, hflags, lost, 0, 0, sps, 0)
    head[49:52] = (g24 & 0xFFFFFF).to_bytes(3, "little")
    struct.pack_into("<IIi", head, 52, hdr, hdr + 2 * n, corr_na)
    if ends is not None:
        struct.pack_into("<6i", head, 64, *ends)
    return bytes(head) + array("H", codes).tobytes() + bytes(flags)


def current_code(amps, r):
    return max(0, min(65535, round((amps * (4000.0, 40.0, 0.4)[r] * 1e6 + 50080) * 65536 / 2.5e6)))


def volt_code(volts):
    return round(volts * 0.153976 / 2.5 * 65536)


def frame(seq, volts, amps, r=0, on=True, lost=0, bad=False):
    codes, flags = [], bytearray()
    i, v = current_code(amps, r), volt_code(volts)
    for k in range(seq * SAMPLES, (seq + 1) * SAMPLES):
        is_volt = k % 50 in VOLT_SLOTS
        codes.append(v if is_volt else i)
        flags.append(3 if is_volt else r)
    hflags = F_CORR | (F_ON if on else 0) | (F_PREV_BAD if bad else 0) | r
    return encode_frame(seq, codes, flags, first=seq * SAMPLES, hflags=hflags, lost=lost, sps=1000000, ends=(0,) * 6)


class StandIn:
    def __init__(self):
        self.volts, self.limit, self.max_volts, self.range, self.output = 1.0, 0.5, 15.2, 0, False
        self.load, self.faults = 1e-3, []
        self.lines = []          # every SCPI unit received
        self.lose_at = None      # a frame that loses samples
        self.cut_after = None    # the stream closes after this many frames
        self._open, self._closed = [], False
        self.port = self._listen(self._scpi)
        self.stream_port = self._listen(self._stream)

    @property
    def address(self):
        return "127.0.0.1:%d:%d" % (self.port, self.stream_port)

    def _listen(self, serve):
        s = socket.socket()
        s.bind(("127.0.0.1", 0))
        s.listen(8)
        self._open.append(s)

        def accept():
            while True:
                try:
                    c, _ = s.accept()
                except OSError:
                    return
                self._open.append(c)
                threading.Thread(target=serve, args=(c,), daemon=True).start()

        threading.Thread(target=accept, daemon=True).start()
        return s.getsockname()[1]

    def close(self):
        self._closed = True
        for s in self._open:
            try:
                s.close()
            except OSError:
                pass

    def _stream(self, c):
        cache = {}
        try:
            seq = 0
            while not self._closed and seq < 4000:
                if self.cut_after is not None and seq >= self.cut_after:
                    break
                r = self.range - 1 if self.range else (0 if self.load < 4e-4 else 1 if self.load < 0.04 else 2)
                v, a = (self.volts, self.load) if self.output else (0.0, 0.0)
                lost = 5000 if seq == self.lose_at else 0
                key = (seq % 25, v, a, r, self.output)
                if key not in cache:
                    cache[key] = frame(seq % 25, v, a, r, self.output)
                f = bytearray(cache[key])
                struct.pack_into("<I", f, 12, seq)
                struct.pack_into("<I", f, 28, lost)
                c.sendall(f)
                seq += 1
        except OSError:
            pass
        finally:
            c.close()

    def _scpi(self, c):
        errors = []
        try:
            for raw in c.makefile("rb"):
                out = []
                for unit in raw.decode().strip().split(";"):
                    a = self._unit(unit.strip(), errors)
                    if a is not None:
                        out.append(a)
                if out:
                    c.sendall((";".join(out) + "\n").encode())
        except OSError:
            pass
        finally:
            c.close()

    def _unit(self, unit, errors):
        head, _, arg = unit.partition(" ")
        head, arg = head.upper(), arg.strip()
        if head == "SYST:ERR?":
            return errors.pop(0) if errors else '0,"No error"'
        if head == "*STB?":
            return "4" if errors else "0"
        self.lines.append(unit)

        def number(hi):
            v = hi if arg.upper() == "MAX" else float(arg)
            if not 0 <= v <= hi:
                errors.append('-222,"Data out of range"')
                return None
            return v

        if head == "*IDN?":
            return "PowerAnalyzer,SMU V1.0,0000000000000000,stand-in"
        if head == "VOLT?":
            return "%.6f" % self.volts
        if head == "VOLT:MAX?":
            return "%.6f" % self.max_volts
        if head == "VOLT":
            v = number(self.max_volts)
            self.volts = self.volts if v is None else v
        elif head == "CURR:LIM?":
            return "%.6f" % self.limit
        elif head == "CURR:LIM":
            v = number(3.3)
            self.limit = self.limit if v is None else v
        elif head == "CURR:RANG?":
            return "%.6f" % (3.3, 0.0006, 0.06, 3.3)[self.range]
        elif head == "CURR:RANG":
            v = number(3.3)
            if v is not None:
                self.range = 1 if v <= 0.0006 else 2 if v <= 0.06 else 3
        elif head == "CURR:RANG:AUTO?":
            return "1" if self.range == 0 else "0"
        elif head == "CURR:RANG:AUTO":
            self.range = 0 if arg.upper() in ("ON", "1") else 1
        elif head == "OUTP?":
            return "1" if self.output else "0"
        elif head == "OUTP":
            if arg.upper() in ("ON", "1") and self.faults:
                errors.append('-221,"Settings conflict; fault"')
            else:
                self.output = arg.upper() in ("ON", "1")
        elif head in ("MEAS?", "MEAS:VOLT?", "MEAS:CURR?", "MEAS:POW?"):
            v, a = (self.volts, self.load) if self.output else (0.0, 0.0)
            x = ["%.6f" % v, "%.9f" % a, "%.9f" % (v * a)]
            return ",".join(x) if head == "MEAS?" else x[("MEAS:VOLT?", "MEAS:CURR?", "MEAS:POW?").index(head)]
        elif head == "SYST:FAUL?":
            return ",".join('%d,"%s"' % f for f in self.faults) or '0,"No fault"'
        elif head == "SYST:FAUL:CLE":
            self.faults = []
        else:
            errors.append('-113,"Undefined header"')
        return None
