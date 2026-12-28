"""A recording: the unit's frames in memory or in a .pacap file, which the desktop app opens too."""
import io
import json
import math
from array import array

from .decode import Decoder
from .errors import RecordingError
from .stream import Framer

MAGIC = b"PACAP1\n"


class Recording:
    def __init__(self, header, data=None, path=None, seconds=None, resync=0):
        self.header, self.path = header, path
        self._data, self._seconds, self._resync = data, seconds, resync
        self._figures, self._broken = None, 0

    @classmethod
    def load(cls, path, seconds=None):
        with open(path, "rb") as f:
            header = cls._head(f, path)
        if "part" in header:
            raise RecordingError("%s: recordings in parts are not read here." % path)
        return cls(header, path=path, seconds=seconds if seconds is not None else header.get("seconds"))

    @staticmethod
    def _head(f, name):
        if f.readline(16) != MAGIC:
            raise RecordingError("%s: not a PowerAnalyzer recording of samples." % name)
        try:
            return json.loads(f.readline(1 << 16))
        except ValueError:
            raise RecordingError("%s: the header is damaged." % name) from None

    def save(self, path):
        """A new file. An existing one is never replaced."""
        with open(path, "xb") as out:
            if self.path:
                with open(self.path, "rb") as f:
                    for piece in iter(lambda: f.read(1 << 20), b""):
                        out.write(piece)
            else:
                out.write(MAGIC + (json.dumps(self.header) + "\n").encode() + self._data)

    def blocks(self):
        """Every block of up to 256 samples, in order."""
        framer, dec = Framer(), Decoder()
        f = open(self.path, "rb") if self.path else io.BytesIO(self._data)
        with f:
            if self.path:
                self._head(f, self.path)
            end = self._seconds
            for piece in iter(lambda: f.read(1 << 20), b""):
                framer.feed(piece)
                for frame in framer.frames():
                    for b in dec.push(frame):
                        if end is not None and b.t >= end - 1e-9:
                            self._broken = dec.broken + framer.resync + self._resync
                            return
                        yield b
            for b in dec.flush():
                if end is None or b.t < end - 1e-9:
                    yield b
        self._broken = dec.broken + framer.resync + self._resync

    def samples(self):
        """Current samples as three array('d'): seconds, amps, volts. numpy.asarray reads them without a copy.
        The times of the samples in one block of 256 are spread evenly. Gaps have no entry."""
        t, a, v = array("d"), array("d"), array("d")
        for b in self.blocks():
            x = array("d")
            for _, amps in b.amps:
                x.extend(amps)
            if x:
                step = b.seconds / len(x)
                t.extend(b.t + i * step for i in range(len(x)))
                a.extend(x)
                v.extend([b.volts] * len(x))
        return t, a, v

    def figures(self):
        """Every figure over what the recording holds, with what is missing."""
        if self._figures is not None:
            return self._figures
        n = vn = 0
        si = sv = q = e = timed = lost = gap = total = 0.0
        over = below = 0
        lo, hi = math.inf, -math.inf
        vlo, vhi = math.inf, -math.inf
        uncorrected, ranges = False, [0, 0, 0]
        for b in self.blocks():
            total += b.seconds + b.lost_seconds
            lost += b.lost_seconds
            over, below = over + b.over, below + b.below
            uncorrected |= b.uncorrected and b.seconds > 0 and not b.away
            if b.volt_sum:
                total_v, count_v, low_v, high_v = b.volt_sum
                sv, vn = sv + total_v, vn + count_v
                vlo, vhi = min(vlo, low_v), max(vhi, high_v)
            count = sum(len(a) for _, a in b.amps)
            for r in range(3):
                ranges[r] += b.range_counts[r]
            gap += b.gap_seconds
            if count:
                total_a = sum(sum(a) for _, a in b.amps)
                si, n = si + total_a, n + count
                lo, hi = min(lo, min(b.points)), max(hi, max(b.points))
                # A short pause counts with the mean around it, a gap does not count.
                have = b.seconds - b.gap_seconds
                q += total_a / count * have
                e += total_a / count * have * (b.volts or 0.0)
                timed += have
            elif b.seconds and not b.gap_seconds:
                gap += b.seconds
        self._figures = {
            "seconds": total, "samples": n,
            "mean_current": si / n if n else None,
            "min_current": lo if n else None, "max_current": hi if n else None,
            "mean_voltage": sv / vn if vn else None,
            "min_voltage": vlo if vn else None, "max_voltage": vhi if vn else None,
            "mean_power": e / timed if timed else None,
            "charge": q if n else None, "energy": e if n else None,
            "lost_seconds": lost, "gap_seconds": gap, "over_range": over, "below_range": below,
            "broken_frames": self._broken, "uncorrected": uncorrected, "ranges": dict(zip(("low", "mid", "high"), ranges)),
        }
        return self._figures

    @property
    def problems(self):
        """Why the figures are not the whole truth. Empty: they are."""
        f, p = self.figures(), []
        if not f["samples"]:
            p.append("No current samples.")
        if self._seconds and f["seconds"] < self._seconds - 0.003:
            p.append("Recording too short.")
        if f["lost_seconds"]:
            p.append("%.3g s lost." % f["lost_seconds"])
        if f["gap_seconds"] > 0:
            p.append("%.3g s not measured." % f["gap_seconds"])
        if f["over_range"]:
            p.append("%d samples over range." % f["over_range"])
        if f["below_range"]:
            p.append("%d samples below range." % f["below_range"])
        if f["broken_frames"]:
            p.append("%d broken frames." % f["broken_frames"])
        if f["uncorrected"]:
            p.append("No calibration in the samples.")
        return p

    def _checked(self, name):
        if self.problems:
            raise RecordingError("%s Raw figures: figures()." % " ".join(self.problems))
        return self.figures()[name]


def _figure(name, doc):
    return property(lambda self: self._checked(name), doc=doc)


Recording.mean_current = _figure("mean_current", "A")
Recording.min_current = _figure("min_current", "A")
Recording.max_current = _figure("max_current", "A")
Recording.mean_voltage = _figure("mean_voltage", "V")
Recording.min_voltage = _figure("min_voltage", "V")
Recording.max_voltage = _figure("max_voltage", "V")
Recording.mean_power = _figure("mean_power", "W")
Recording.charge = _figure("charge", "C")
Recording.energy = _figure("energy", "J")
