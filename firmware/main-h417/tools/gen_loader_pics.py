"""gen_loader_pics.py - the pictures of the loader's update screen: src/loader/pics.bin. Run after a text changes, the
result is kept with the source. tools/fw_file.py puts it into the update file, the firmware beside the update state.
  python tools/gen_loader_pics.py [preview.png]
Layout, little-endian: "PIC1", CRC32 of the rest (the chip's CRC unit), 17 x (first byte, width), then the pictures, all
kRows high: tokens (grey 0..3) << 6 | (run - 1), row by row. Order: src/loader/Lcd.h."""
import os
import struct
import sys
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TTF = os.path.join(os.environ.get("PA_FONTS", os.path.join(ROOT, "fonts")), "barlow-latin-600-normal.ttf")   # as gen_lcd_font.py leaves it
TEXTS = ["Main board", "Restoring", "No", "Do not switch off", "Connect USB", "firmware"]
EM, ROWS, BASE, MAX = 22, 22, 17, 19 * 256


def crc(data):
    c = 0xFFFFFFFF
    for k in range(0, len(data), 4):
        c ^= struct.unpack_from("<I", data, k)[0]
        for _ in range(32):
            c = ((c << 1) ^ 0x04C11DB7 if c >> 31 else c << 1) & 0xFFFFFFFF
    return c


def main():
    font = ImageFont.truetype(TTF, EM)
    index, body, shots = b"", b"", []
    digit = round(font.getlength("0"))
    for t in TEXTS + list("0123456789%"):
        w = digit if t.isdigit() else round(font.getlength(t)) + 1
        im = Image.new("L", (w, ROWS), 0)
        ImageDraw.Draw(im).text(((w - font.getlength(t)) / 2 if t.isdigit() else 0, BASE), t, 255, font=font, anchor="ls")
        px = [(v + 42) // 85 for v in im.tobytes()]
        index += struct.pack("<HH", 76 + len(body), w)
        k = 0
        while k < len(px):
            n = 1
            while n < 64 and k + n < len(px) and px[k + n] == px[k]:
                n += 1
            body += bytes([px[k] << 6 | (n - 1)])
            k += n
        shots.append(im)
    data = index + body
    data += b"\0" * (-len(data) % 4)
    data += b"\0" * (MAX - 8 - len(data))
    out = b"PIC1" + struct.pack("<I", crc(data)) + data
    if len(out) > MAX:
        sys.exit("gen_loader_pics: %d B, over %d" % (len(out), MAX))
    open(os.path.join(ROOT, "src", "loader", "pics.bin"), "wb").write(out)
    if len(sys.argv) > 1:
        sheet = Image.new("L", (300, len(shots) * 30))
        for i, im in enumerate(shots):
            sheet.paste(im, (0, i * 30))
        sheet.save(sys.argv[1])
    print("pics.bin", len(out), "B of", MAX)


main()
