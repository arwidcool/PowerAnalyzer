"""The unit: settings, readings and recordings."""
import contextlib
import csv
import json
import math
import time

from . import recording, stream
from .errors import LinkError, PowerAnalyzerError, RecordingError, UnitError
from .scpi import Scpi

_RANGE_SET = {"low": "0", "mid": "0.06", "high": "MAX"}


def _number(x, what):
    x = float(x)
    if not math.isfinite(x):
        raise ValueError("%s: not a number." % what)
    return ("%.6f" % x).rstrip("0").rstrip(".") or "0"


def _value(text):
    v = float(text)
    return math.nan if v >= 9.905e37 else math.inf if v >= 9.89e37 else v


class Unit:
    """A connection by address. No limit or protection is ever changed unless you call for it."""

    def __init__(self, host, port=5025, stream_port=5026, timeout=10.0):
        self.host, self.stream_port = host, stream_port
        self.scpi = Scpi(host, port, timeout)

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.close()

    def close(self):
        self.scpi.close()

    def send(self, line):
        """Any SCPI line."""
        return self.scpi.send(line)

    def identify(self):
        return self.send("*IDN?")

    # settings

    @property
    def voltage(self):
        """Set voltage, V."""
        return float(self.send("VOLT?"))

    @voltage.setter
    def voltage(self, volts):
        self.send("VOLT " + _number(volts, "Voltage"))

    @property
    def max_voltage(self):
        """The unit's own voltage limit, V."""
        return float(self.send("VOLT:MAX?"))

    @property
    def current_limit(self):
        """A."""
        return float(self.send("CURR:LIM?"))

    @current_limit.setter
    def current_limit(self, amps):
        self.send("CURR:LIM " + _number(amps, "Current limit"))

    @property
    def range(self):
        """"auto", "low", "mid" or "high"."""
        if self.send("CURR:RANG:AUTO?").strip() == "1":
            return "auto"
        a = float(self.send("CURR:RANG?"))
        return "low" if a <= 0.001 else "mid" if a <= 0.1 else "high"

    @range.setter
    def range(self, name):
        name = str(name).lower()
        if name == "auto":
            self.send("CURR:RANG:AUTO ON")
        elif name in _RANGE_SET:
            self.send("CURR:RANG " + _RANGE_SET[name])
        else:
            raise ValueError("Range: auto, low, mid or high.")

    @property
    def output(self):
        return self.send("OUTP?").strip() in ("1", "ON")

    def on(self):
        """Returns when the output has started."""
        self.send("OUTP ON")

    def off(self):
        """Output off, checked. Tries again on a new link."""
        last = None
        for _ in range(2):
            try:
                self.send("OUTP OFF")
                if not self.output:
                    return
                last = PowerAnalyzerError("The output is still on.")
            except LinkError as e:
                last = e
            except BaseException:
                # also Ctrl-C half way through an answer
                self.scpi.close()
                self.send("OUTP OFF")
                raise
            self.scpi.close()
        raise PowerAnalyzerError("Output not switched off. Switch it off on the unit. %s" % last)

    @contextlib.contextmanager
    def powered(self, volts=None, current_limit=None):
        """Output on inside the block, off after it, also on an error."""
        if current_limit is not None:
            self.current_limit = current_limit
        if volts is not None:
            self.voltage = volts
        try:
            self.on()
            yield self
        finally:
            self.off()

    # readings

    def measure(self):
        """(volts, amps, watts). NaN: no value. inf: over range."""
        return tuple(_value(x) for x in self.send("MEAS?").split(","))

    def measure_voltage(self):
        return _value(self.send("MEAS:VOLT?"))

    def measure_current(self):
        return _value(self.send("MEAS:CURR?"))

    def measure_power(self):
        return _value(self.send("MEAS:POW?"))

    def faults(self):
        """A list of (code, name). Empty: none."""
        cells = next(csv.reader([self.send("SYST:FAUL?")]))
        pairs = zip(cells[0::2], cells[1::2])
        return [(int(c), n) for c, n in pairs if int(c) != 0]

    def clear_faults(self):
        self.send("SYST:FAUL:CLE")

    def _no_fault(self, say):
        f = self.faults()
        if f:
            raise PowerAnalyzerError("%s %s" % (say, ", ".join("%d %s" % x for x in f)))

    # samples

    def record(self, seconds, path=None):
        """`seconds` of every sample, into memory or a new .pacap file. The output must be on."""
        seconds = float(seconds)
        if not 0 < seconds < 86400:
            raise ValueError("Seconds: more than 0, less than 86400.")
        self._no_fault("Recording refused, fault:")
        if not self.output:
            raise RecordingError("The output is off.")
        idn = [x.strip() for x in self.identify().split(",")]
        header = {"app": "PowerAnalyzer", "version": "python", "unit": " ".join(idn[:3]), "firmware": idn[3] if len(idn) > 3 else None,
                  "started": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()), "setV": self.voltage, "limitA": self.current_limit,
                  "seconds": seconds}
        if path is None:
            data = bytearray()
            resync = stream.receive(self.host, self.stream_port, seconds, data.extend)
            rec = recording.Recording(header, data=data, seconds=seconds, resync=resync)
        else:
            path = str(path)
            with open(path, "xb") as f:
                f.write(recording.MAGIC + (json.dumps(header) + "\n").encode())
                resync = stream.receive(self.host, self.stream_port, seconds, f.write)
            rec = recording.Recording(header, path=path, seconds=seconds, resync=resync)
        self._no_fault("Fault during the recording:")
        return rec


def connect(host, port=5025, stream_port=5026, timeout=10.0):
    return Unit(host, port, stream_port, timeout)


__all__ = ["Unit", "connect", "UnitError"]
