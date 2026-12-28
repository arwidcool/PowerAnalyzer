"""The raw sample stream, TCP port 5026: PAS1 frames, each with its length in its header."""
import socket
import struct
import time

from .errors import LinkError

MAGIC = b"PAS1"
HEADER = 64
MAX_FRAME = 1 << 16
_RECEIVE_BUFFER = 8 << 20


class Framer:
    """Bytes in any pieces in, whole frames out."""

    def __init__(self):
        self._buf = bytearray()
        self.resync = 0
        self.frames_seen = 0

    def feed(self, data):
        self._buf += data

    def frames(self):
        buf, at = self._buf, 0
        try:
            while len(buf) - at >= HEADER:
                if buf[at:at + 4] != MAGIC:
                    k = buf.find(MAGIC, at + 1)
                    if self.frames_seen:
                        self.resync += 1
                    at = k if k >= 0 else len(buf) - 3
                    continue
                size = struct.unpack_from("<I", buf, at + 8)[0]
                count, codes, flags = struct.unpack_from("<H", buf, at + 24)[0], *struct.unpack_from("<II", buf, at + 52)
                if not HEADER <= size <= MAX_FRAME or (count and (codes + 2 * count > size or flags + count > size)):
                    self.resync += 1
                    at += 4
                    continue
                if len(buf) - at < size:
                    break
                frame = bytes(buf[at:at + size])
                at += size
                self.frames_seen += 1
                yield frame
        finally:
            del buf[:at]


def receive(host, port, seconds, write, timeout=5.0):
    """Frames from the unit until they cover `seconds`. Each whole frame goes to `write` as it comes."""
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        # Room on the PC: the unit holds only 20 ms. Set before connect.
        s.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, _RECEIVE_BUFFER)
        s.settimeout(timeout)
        s.connect((host, port))
    except OSError as e:
        raise LinkError("No sample stream from the unit: %s" % e) from None
    framer, slots, end = Framer(), 0, time.monotonic() + seconds * 3 + 15
    try:
        while True:
            try:
                data = s.recv(1 << 16)
            except socket.timeout:
                raise LinkError("No samples for %g s." % timeout) from None
            except OSError as e:
                raise LinkError("Link error: %s" % e) from None
            if not data:
                raise LinkError("The unit closed the stream.")
            framer.feed(data)
            for f in framer.frames():
                write(f)
                count, lost, sps = struct.unpack_from("<H", f, 24)[0], struct.unpack_from("<I", f, 28)[0], struct.unpack_from("<I", f, 40)[0]
                slots += count + lost
                if sps and slots >= seconds * sps:
                    return framer.resync
            if time.monotonic() > end:
                raise LinkError("The samples come too slowly.")
    finally:
        s.close()
