"""The sample stream, the same over USB and Ethernet: src/board/Usb.h (Hdr). Used by usb_test.py and eth_test.py."""
import struct

MAGIC = 0x31534150
HDR = struct.Struct("<IHHIIIIHHIIIIIBBBBIII")   # Usb::Hdr, 64 B
assert HDR.size == 64
K_ON, K_PREV_BAD = 0x10, 0x20
RANGE = ("low", "mid", "high", "?")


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
