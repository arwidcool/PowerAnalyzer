"""SCPI over TCP port 5025. Every line gets one answer, so an answer is never taken for another line's."""
import socket

from .errors import LinkError, UnitError


def _asks(line):
    quote = None
    for c in line:
        if quote:
            if c == quote:
                quote = None
        elif c in "\"'":
            quote = c
        elif c == "?":
            return True
    return False


class Scpi:
    def __init__(self, host, port=5025, timeout=10.0):
        self.host, self.port, self.timeout = host, port, timeout
        self._s = self._f = None
        self._open()

    def _open(self):
        self.close()
        try:
            self._s = socket.create_connection((self.host, self.port), self.timeout)
        except OSError as e:
            raise LinkError("No link to the unit: %s" % e) from None
        self._s.settimeout(self.timeout)
        self._f = self._s.makefile("rb")

    def close(self):
        for x in (self._f, self._s):
            if x is not None:
                try:
                    x.close()
                except OSError:
                    pass
        self._s = self._f = None

    def _put(self, text):
        self._s.sendall(text.encode("ascii"))

    def _get(self):
        line = self._f.readline()
        if not line.endswith(b"\n"):
            raise LinkError("The unit closed the link.")
        return line.decode("utf-8", "replace").strip()

    def _refusal(self, line):
        code, _, text = self._get().partition(",")
        if code.strip() != "0":
            raise UnitError(line, "%s (%s)" % (text.strip().strip('"'), code.strip()))

    def send(self, line):
        """A query returns its answer, a command returns "". A refusal raises UnitError."""
        line = line.strip()
        if "\n" in line or "\r" in line:
            raise ValueError("One line at a time.")
        if self._s is None:
            self._open()
        done = False
        try:
            if not _asks(line):
                self._put(line + "\nSYST:ERR?\n")
                self._refusal(line)
                answer = ""
            else:
                # A refused query has no answer. *STB? always has one.
                self._put(line + ";*STB?\n")
                got, sep, _ = self._get().rpartition(";")
                if not sep:
                    self._put("SYST:ERR?\n")
                    self._refusal(line)
                    raise UnitError(line, "No answer")
                answer = got
            done = True
            return answer
        except UnitError:
            done = True
            raise
        except socket.timeout:
            raise LinkError("The unit did not answer: %s" % line) from None
        except OSError as e:
            raise LinkError("Link error: %s" % e) from None
        finally:
            if not done:
                # An answer may still come: start again on a new link.
                self.close()
