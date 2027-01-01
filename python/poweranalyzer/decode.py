"""Frames to amps and volts, with the correction the unit sends in the frame headers.

The same conversion as the desktop app (pa-dsp convert.rs). The app's corrections of single steps are not made here:
`pa test` on a saved recording has them. Samples are handled a block at a time, never one by one."""
import copy
import struct
import sys
from array import array
from itertools import compress
from operator import add

F_AWAY, F_SLOPE, F_PREV_BAD, F_CORR = 0x04, 0x08, 0x20, 0x40
NO_CURRENT = -(1 << 31)
_REF_MARK = 0x7FFFFF
_BARE_MAX = 200
_WAIT_MAX = 40
_RANGE_END = 107          # LOW and MID codes under this: below the range
_RLY_KNOWN, _RLY_OUT, _RLY_CHANGE = 0x2000, 0x4000, 0x0800
_BLOCK = 256              # samples
_SPS_NEW = 1000000        # header rate of the order with pause bits
_GAP_RUN = 81             # more current samples than this in a row without a value: 100 us, a gap
_IDLE_US = 100000         # between two frames without samples
_CAP_TIME, _CAP_FALL = 1.056, 0.011

# flag byte to class: 0 LOW, 1 MID, 2 HIGH, 3 volts, 4 current without a value, 5 volts without a value
_CLASS = bytes((f & 7 if f & 7 < 4 else 4) if (f >> 4) & 3 == 0 else (5 if f & 7 == 3 else 4) for f in range(256))
_PAUSE_US = bytes(((f >> 5) & 6) | ((f >> 3) & 1) for f in range(256))
_DROP = bytes(1 if (f >> 4) & 3 == 1 else 0 for f in range(256))
_PICK = [bytes(1 if c == k else 0 for c in range(256)) for k in range(4)]


class Header:
    __slots__ = ("hdr_bytes", "seq", "run", "first", "count", "flags", "lost_gap", "sps", "t_us", "lag", "g24",
                 "codes_off", "flags_off", "corr_na", "ends", "relays")

    def __init__(self, f):
        (self.hdr_bytes,) = struct.unpack_from("<H", f, 6)
        self.seq, self.run, self.first, self.count, self.flags, self.lost_gap = struct.unpack_from("<IIIHHI", f, 12)
        self.sps, self.t_us = struct.unpack_from("<II", f, 40)
        self.lag = f[48]
        g = int.from_bytes(f[49:52], "little")
        self.g24 = g - (1 << 24) if g & 0x800000 else g
        self.codes_off, self.flags_off, self.corr_na = struct.unpack_from("<IIi", f, 52)
        self.ends = struct.unpack_from("<6i", f, 64) if self.hdr_bytes >= 88 and len(f) >= 88 and self.flags & F_CORR else None
        self.relays = struct.unpack_from("<H", f, 90)[0] if self.hdr_bytes >= 92 and len(f) >= 92 else 0


class Cal:
    """The unit's correction, gathered from the headers."""

    def __init__(self):
        self.base_a = 0.0
        self.over_low_a = [0.0, 0.0, 0.0]
        self.ends = None
        self.cap_f = 0.0
        self.slope = False
        self.knee_a = self.knee_at_a = self.turn4 = 0.0
        self.marked = self.no_current = False
        self.gain_fix = [1.0, 1.0, 1.0]
        self.offset_v = 0.0
        self.seen = self.bare = self.run = 0
        self.corrected = False

    def absorb(self, h):
        if not h.count:
            return
        if not h.flags & F_CORR:
            if self.seen:
                self.bare += 1
                if h.run == self.run and self.bare <= _BARE_MAX:
                    self.no_current = True
                else:
                    self.__init__()
            return
        self.bare, self.run = 0, h.run
        self.no_current = h.corr_na == NO_CURRENT
        self.ends = h.ends
        self.slope = bool(h.flags & F_SLOPE)
        if not self.no_current:
            self.base_a = h.corr_na * 1e-9
        g = h.g24
        if h.seq & 1:
            self.offset_v, bit = g * 1e-6, 8
        else:
            bit = (h.seq >> 1) & 7
            if bit <= 2:
                self.gain_fix[bit] = 1.0 + g / (1 << 24)
            elif bit == 3:
                self.marked, self.over_low_a[1] = g == _REF_MARK, g * 1e-9
            elif bit == 4:
                self.turn4 = self.over_low_a[2] = g * 1e-6
            elif bit == 5:
                self.knee_a = g * 1e-6
            elif bit == 6:
                self.knee_at_a = g * 1e-6
            else:
                self.cap_f = g * 1e-9
        self.seen |= 1 << bit
        need = 0x1FF if self.slope else 0x17F
        self.corrected = self.seen & need == need

    def line(self, r, volts):
        """amps = code * k + b in range r at OUT+ `volts`, without HIGH's knee."""
        k = 2.5 / 65536 / (4000.0, 40.0, 0.4)[r] * self.gain_fix[r]
        b = -50080e-6 / (4000.0, 40.0, 0.4)[r] * self.gain_fix[r] + self.base_a
        if self.ends is not None and r:
            lo, hi = self.ends[0], self.ends[1]
            y0, y1 = self.ends[2:4] if r == 1 else self.ends[4:6]
            at = min(max((volts * 1e6 - lo) / (hi - lo), -0.5), 1.5) if hi > lo else 0.0
            b += (y0 + (y1 - y0) * at) * 1e-9
        elif not self.marked:
            b += self.over_low_a[r]
        return k, b

    def knee(self, amps):
        truth = amps + (self.turn4 if self.marked else 0.0)
        return self.knee_a * min(max(truth / self.knee_at_a, 0.0), 1.0)

    def volts(self, code):
        return code * 2.5 / 65536 / 0.153976 + self.offset_v


def _pause_us(h, flags, a, b):
    """Microseconds the ADC paused before samples a to b of a frame."""
    if h.sps == _SPS_NEW:
        return float(sum(flags[a:b].translate(_PAUSE_US)))
    drops = flags.translate(_DROP)
    n = 0.0
    for k in range(a, b):
        if drops[k] and ((k == 0 and (len(drops) < 3 or all(drops[:3]))) or (k and not drops[k - 1])):
            n += (6 if ((h.first + k) & 0xFFFFFFFF) // 76 % 41 * 8 % 41 > 32 else 4) * 1.25
    return n


class Block:
    """Up to 256 samples."""
    __slots__ = ("t", "seconds", "lost_seconds", "amps", "points", "volts", "volt_sum", "range_counts",
                 "over", "below", "gap_seconds", "away", "uncorrected", "bad")


class Decoder:
    """Frames in, blocks out. Holds the first frames until the unit's correction is whole."""

    def __init__(self):
        self.cal = Cal()
        self._scan = Cal()
        self._wait = []
        self.t = 0.0
        self.broken = 0
        self._seq = self._run = None
        self._last = (0, 0, 0)
        self._volts = None
        self._cap_from = None
        self._relay_out = None

    def push(self, frame):
        h = Header(frame)
        if h.flags & F_CORR and not self._scan.corrected and len(self._wait) < _WAIT_MAX:
            self._scan.absorb(h)
            self._wait.append((h, frame))
            if not self._scan.corrected:
                return []
            return self.flush()
        out = self.flush()
        out.extend(self._frame(h, frame))
        return out

    def flush(self):
        if not self._wait:
            return []
        self.cal = copy.deepcopy(self._scan)
        held, self._wait = self._wait, []
        return [b for h, f in held for b in self._frame(h, f)]

    def _frame(self, h, frame):
        lost = h.lost_gap
        if self._run == h.run and self._seq is not None and h.seq != (self._seq + 1) & 0xFFFFFFFF:
            self.broken += 1
            gone = (h.seq - self._seq - 1) & 0xFFFFFFFF
            if not lost and gone < (1 << 20):
                lost = gone * h.count if h.count else self._gone_before_idle(gone, h)
        if h.flags & F_PREV_BAD:
            self.broken += 1
        if self._run != h.run:
            self._volts = self._cap_from = None
        self._seq, self._run, self._last = h.seq, h.run, (h.count, h.t_us, h.sps)
        slot = 1.0 / h.sps if h.sps else 1.25e-6
        lost_s = lost * slot
        out = []
        n = h.count
        if not n:
            self.t += lost_s
            if lost_s:
                out.append(self._empty(0.0, lost_s))
            return out
        self.cal.absorb(h)
        cal = self.cal
        flags = frame[h.flags_off:h.flags_off + n]
        codes = array("H")
        codes.frombytes(frame[h.codes_off:h.codes_off + 2 * n])
        if sys.byteorder == "big":
            codes.byteswap()
        cls = flags.translate(_CLASS)
        away = None
        if h.flags & F_AWAY:
            away = (0, n)
        elif h.relays & _RLY_KNOWN:
            was = self._relay_out
            now = bool(h.relays & _RLY_OUT)
            was = now if was is None else was
            at = min(h.relays & 0x7FF, n) if h.relays & _RLY_CHANGE else 0
            a, b = (0 if not was else at), (n if not now else at)
            if not was or not now:
                away = (a, b)
            self._relay_out = now
        for a in range(0, n, _BLOCK):
            e = min(a + _BLOCK, n)
            block = self._block(h, cal, codes[a:e], cls[a:e], (e - a) * slot + _pause_us(h, flags, a, e) * 1e-6,
                                away is not None and away[0] < e and a < away[1])
            if a == 0 and lost_s:
                block.lost_seconds = lost_s
                self.t += lost_s
            block.t = self.t
            self.t += block.seconds
            out.append(block)
        return out

    def _gone_before_idle(self, gone, h):
        """Samples in the frames gone before one without samples: gone_before_idle() in pa-proto lib.rs."""
        n, t_us, sps = self._last
        if not n:
            return 0
        each = n * 1e6 / (sps or 800000)
        idle = int((((h.t_us - t_us) & 0xFFFFFFFF) - gone * each) / (_IDLE_US - each) + 0.5)
        return (gone - min(gone, max(0, idle))) * n

    def _empty(self, seconds, lost_s):
        b = Block()
        b.t, b.seconds, b.lost_seconds = self.t, seconds, lost_s
        b.amps, b.points, b.volts, b.volt_sum = [], [], None, None
        b.range_counts, b.over, b.below, b.gap_seconds = [0, 0, 0], 0, 0, 0.0
        b.away, b.uncorrected, b.bad = False, False, False
        return b

    def _block(self, h, cal, codes, cls, seconds, away):
        b = self._empty(seconds, 0.0)
        b.uncorrected = not cal.corrected
        vc = array("H", compress(codes, cls.translate(_PICK[3])))
        if away:
            # Behind the open output relay nothing is at the posts.
            b.away = True
            n = len(cls) - len(vc) - cls.count(5)
            b.amps = [(0, array("d", [0.0]) * n)] if n else []
            b.points = [0.0] * (n // 2 or min(n, 1))
            b.volts = 0.0
            b.volt_sum = (0.0, len(vc), 0.0, 0.0) if vc else None
            self._cap_from = None
            return b
        if vc:
            self._volts = cal.volts(sum(vc) / len(vc))
            b.volt_sum = (cal.volts(sum(vc) / len(vc)) * len(vc), len(vc), cal.volts(min(vc)), cal.volts(max(vc)))
        b.volts = self._volts
        # The capacitor on OUT+: its current is in the samples while the output moves.
        cap = 0.0
        if vc:
            tail = vc[-4:]
            now = cal.volts(sum(tail) / len(tail)) - cal.offset_v
            if cal.slope and cal.cap_f > 0 and self._cap_from is not None and seconds > 0:
                g = (now - self._cap_from) / seconds
                share = _CAP_TIME * (1.0 - _CAP_FALL * max(self._volts, 0.0) * min(max(-g, 0.0), 1.0))
                cap = cal.cap_f * share * g
            self._cap_from = now
        gap = cls.translate(None, b"\x03\x05")
        if cal.no_current or self._volts is None:
            b.gap_seconds = seconds
            return b
        if b"\x04" * _GAP_RUN in gap:
            b.gap_seconds = seconds * gap.count(4) / len(gap)
        for r in range(3):
            if not cls.count(r):
                continue
            sel = array("H", compress(codes, cls.translate(_PICK[r])))
            b.range_counts[r] = len(sel)
            top = max(sel)
            if top == 65535:
                b.over += sel.count(65535)
            if r < 2 and cal.corrected and min(sel) < _RANGE_END:
                kept = array("H", (c for c in sel if c >= _RANGE_END))
                b.below += len(sel) - len(kept)
                sel = kept
                if not sel:
                    continue
            k, off = cal.line(r, self._volts)
            off -= cap
            if r == 2 and cal.knee_at_a > 0:
                off += cal.knee(sum(sel) / len(sel) * k + off)
            b.amps.append((r, (sel, k, off)))
        self._points(b, h.sps == _SPS_NEW)
        return b

    @staticmethod
    def _points(b, two):
        """Samples as amps, and the points the app's min and max are of: two samples each, one in the order of older firmware."""
        amps, points = [], []
        for r, (sel, k, off) in b.amps:
            a = array("d", [c * k + off for c in sel])
            amps.append((r, a))
            if not two:
                points.extend(a)
                continue
            even = len(a) & ~1
            points.extend(x * 0.5 for x in map(add, a[0:even:2], a[1:even:2]))
            if len(a) & 1 and even == 0:
                points.append(a[0])
        b.amps, b.points = amps, points
