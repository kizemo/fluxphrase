"""Generate a multi-size Windows .ico from logo.png (Pillow resize + hand-rolled ICO writer).

Usage:
    python tools/make-app-ico.py <src.png> <dst.ico>

Why a hand-written ICO writer: this machine's Pillow install has a broken
`olefile` (null bytes in olefile.py), so `Image.save(..., format="ICO")` dies
inside `Image.init()` -> FpxImagePlugin -> olefile. Resizing works fine, so we
only replace the container writer. Every frame is a classic 32bpp BMP DIB frame
(no PNG-compressed frames), which every Windows icon loader accepts.
"""
import os
import struct
import sys

from PIL import Image

SIZES = (16, 20, 24, 32, 48, 64, 128, 256)


def bmp_frame(img):
    """Encode one RGBA image as an ICO-style DIB frame (BITMAPINFOHEADER + XOR + AND)."""
    size = img.width
    px = img.load()
    xor = bytearray()
    mask_row = ((size + 31) // 32) * 4
    mask = bytearray()
    for y in range(size - 1, -1, -1):  # bottom-up
        for x in range(size):
            r, g, b, a = px[x, y]
            xor += bytes((b, g, r, a))
    for y in range(size - 1, -1, -1):
        row = bytearray(mask_row)
        for x in range(size):
            if px[x, y][3] == 0:
                row[x >> 3] |= 0x80 >> (x & 7)
        mask += row
    header = struct.pack("<IiiHHIIiiII", 40, size, size * 2, 1, 32, 0,
                         len(xor) + len(mask), 0, 0, 0, 0)
    return header + bytes(xor) + bytes(mask)


def main():
    if len(sys.argv) != 3:
        print("usage: make-app-ico.py <src.png> <dst.ico>")
        return 2
    src, dst = sys.argv[1], sys.argv[2]
    if not os.path.isfile(src):
        print("missing source: %s" % src)
        return 3

    base = Image.open(src).convert("RGBA")
    w, h = base.size
    if w != h:  # square-ify with a transparent border
        side = max(w, h)
        canvas = Image.new("RGBA", (side, side), (0, 0, 0, 0))
        canvas.paste(base, ((side - w) // 2, (side - h) // 2))
        base = canvas

    frames = [bmp_frame(base.resize((s, s), Image.LANCZOS)) for s in SIZES]

    out = bytearray(struct.pack("<HHH", 0, 1, len(SIZES)))
    offset = 6 + 16 * len(SIZES)
    for size, data in zip(SIZES, frames):
        out += struct.pack("<BBBBHHII", size % 256, size % 256, 0, 0, 1, 32,
                           len(data), offset)
        offset += len(data)
    for data in frames:
        out += data

    os.makedirs(os.path.dirname(os.path.abspath(dst)), exist_ok=True)
    with open(dst, "wb") as f:
        f.write(bytes(out))
    print("wrote %s (%d bytes) sizes=%s"
          % (dst, os.path.getsize(dst), ",".join(str(s) for s in SIZES)))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())