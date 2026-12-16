#!/usr/bin/env python3
"""Pictures and video for the unit's screen: makes NAME.PAV for the SD card root. Play it with 'lcd play NAME'.

  python tools/lcd_clip.py make DEMO.PAV video.mp4 [--fps 30] [--start 5] [--seconds 20]
  python tools/lcd_clip.py make LOGO.PAV picture.png
  python tools/lcd_clip.py make SHOW.PAV folder_of_pictures [--fps 10]
  python tools/lcd_clip.py look DEMO.PAV [--frame 0] [--out frame.png]

Video needs ffmpeg on the PATH, pictures need Pillow. File layout: src/v3f/Play.h. 30 fps = 9.2 MB a second.
"""
import argparse
import os
import struct
import subprocess
import sys

import numpy as np

W, H = 480, 320            # as seen, landscape
ROT = 1                    # CFG_LCD_ROTATION: panel row = x, panel column = y
FRAME = W * H * 2
HEAD = struct.Struct("<4sHHIHBB")
MAX_FRAMES = (0xFFFFFFFF // 512 - 1) // (FRAME // 512)   # FAT32 file size
PIC = (".png", ".jpg", ".jpeg", ".bmp", ".webp", ".gif")
NOWIN = getattr(subprocess, "CREATE_NO_WINDOW", 0)


def panel(img565):
    """H x W big-endian RGB565 to the bytes the panel takes, in its own row order."""
    return img565.reshape(H, W).T.tobytes()


def picture(path):
    from PIL import Image
    im = Image.open(path).convert("RGB")
    im.thumbnail((W, H)) if im.width > W or im.height > H else None
    bg = Image.new("RGB", (W, H))
    bg.paste(im, ((W - im.width) // 2, (H - im.height) // 2))
    a = np.asarray(bg).astype(np.uint16)
    return (((a[..., 0] >> 3) << 11) | ((a[..., 1] >> 2) << 5) | (a[..., 2] >> 3)).astype(">u2")


def video(path, fps, start, seconds):
    cmd = ["ffmpeg", "-v", "error", "-nostdin"]
    cmd += ["-ss", str(start)] if start else []
    cmd += ["-i", path] + (["-t", str(seconds)] if seconds else [])
    cmd += ["-an", "-vf", f"fps={fps},scale={W}:{H}:force_original_aspect_ratio=decrease,pad={W}:{H}:-1:-1",
            "-pix_fmt", "rgb565be", "-f", "rawvideo", "-"]
    p = subprocess.Popen(cmd, stdout=subprocess.PIPE, creationflags=NOWIN)
    while True:
        d = p.stdout.read(FRAME)
        if len(d) < FRAME:
            break
        yield np.frombuffer(d, ">u2")
    if p.wait():
        sys.exit("ffmpeg failed")


def make(a):
    name = os.path.basename(a.out).upper()
    stem, ext = os.path.splitext(name)
    if ext != ".PAV" or not 1 <= len(stem) <= 8 or not all(c.isalnum() or c in "_-" for c in stem):
        sys.exit("name: 1 to 8 letters or digits, then .PAV")
    if not 1 <= a.fps <= 30:
        sys.exit("fps: 1 to 30")
    out = os.path.join(os.path.dirname(a.out), name)
    if os.path.isdir(a.src):
        files = sorted(f for f in os.listdir(a.src) if f.lower().endswith(PIC))
        frames = (picture(os.path.join(a.src, f)) for f in files)
    elif a.src.lower().endswith(PIC):
        frames = iter([picture(a.src)])
    else:
        frames = video(a.src, a.fps, a.start, a.seconds)
    n = 0
    with open(out, "wb") as f:
        f.write(bytes(512))
        for fr in frames:
            if n == MAX_FRAMES:
                print("stopped at the FAT32 file size limit", flush=True)
                break
            f.write(panel(fr))
            n += 1
            if n % 150 == 0:
                print(f"{n} frames", flush=True)
        f.seek(0)
        f.write(HEAD.pack(b"PAV1", H, W, n, round(a.fps * 100), ROT, 0))   # panel columns, rows
    if n == 0:
        os.remove(out)
        sys.exit("no frames")
    print(f"{out}: {n} frames, {n / a.fps:.1f} s at {a.fps:g} fps, {os.path.getsize(out) / 1e6:.1f} MB", flush=True)


def look(a):
    from PIL import Image
    with open(a.file, "rb") as f:
        m, w, h, n, fps, rot, _ = HEAD.unpack(f.read(HEAD.size))
        size = os.path.getsize(a.file)
        if m != b"PAV1" or (w, h, rot) != (H, W, ROT) or size != 512 + n * FRAME:
            sys.exit("not a clip for this panel")
        print(f"{n} frames, {fps / 100:g} fps, {size / 1e6:.1f} MB", flush=True)
        if a.out:
            f.seek(512 + a.frame * FRAME)
            v = np.frombuffer(f.read(FRAME), ">u2").reshape(W, H).T.astype(np.uint32)
            rgb = np.stack([(v >> 11) * 255 // 31, (v >> 5 & 63) * 255 // 63, (v & 31) * 255 // 31], -1).astype(np.uint8)
            Image.fromarray(rgb).save(a.out)


def main():
    ap = argparse.ArgumentParser(description="Clips for the unit's screen")
    sp = ap.add_subparsers(dest="cmd", required=True)
    c = sp.add_parser("make")
    c.add_argument("out")
    c.add_argument("src")
    c.add_argument("--fps", type=float, default=30)
    c.add_argument("--start", type=float, default=0)
    c.add_argument("--seconds", type=float, default=0)
    c.set_defaults(run=make)
    c = sp.add_parser("look")
    c.add_argument("file")
    c.add_argument("--frame", type=int, default=0)
    c.add_argument("--out")
    c.set_defaults(run=look)
    a = ap.parse_args()
    a.run(a)


if __name__ == "__main__":
    main()
