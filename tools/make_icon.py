r"""Builds assets/sidequest.ico from assets/sidequest-logo.png.

    python -m pip install pillow
    python tools\make_icon.py

The source picture is a rounded square on a black background with no transparency, so the
corners outside the rounded square are cut away (made transparent); otherwise the icon would be a
black square in the tray and taskbar. Each size is drawn from the big picture separately (better
than letting Windows shrink one image) and stored as PNG inside the .ico, which Windows Vista and
later read.
"""
import io
import struct
from pathlib import Path

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "assets" / "sidequest-logo.png"
TARGET = ROOT / "assets" / "sidequest.ico"

# Measured on the 1254 x 1254 source (first pixel brighter than 3,3,3): the rounded square spans
# x 81..1173, y 76..1174, and its corner curve fits a radius of about 275 px.
SQUARE = (78, 76, 1176, 1174)   # crop box: a square around it
RADIUS = 0.25                   # corner radius, as a fraction of the square's size
SIZES = [256, 128, 64, 48, 40, 32, 24, 20, 16]


def rounded(image):
    """Makes everything outside the rounded square transparent."""
    size = image.size[0]
    # Drawn 4x larger and shrunk, so the curve's edge is smooth (anti-aliased).
    mask = Image.new("L", (size * 4, size * 4), 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, size * 4 - 1, size * 4 - 1), radius=int(size * 4 * RADIUS), fill=255)
    out = image.convert("RGBA")
    out.putalpha(mask.resize(image.size, Image.LANCZOS))
    return out


def png_bytes(image):
    buffer = io.BytesIO()
    image.save(buffer, format="PNG")
    return buffer.getvalue()


def main():
    square = rounded(Image.open(SOURCE).convert("RGB").crop(SQUARE))
    entries = [(size, png_bytes(square.resize((size, size), Image.LANCZOS))) for size in SIZES]

    # ICO file: a 6-byte header, one 16-byte directory entry per image, then the images.
    header = struct.pack("<HHH", 0, 1, len(entries))  # reserved, type 1 = icon, count
    offset = len(header) + 16 * len(entries)
    directory = b""
    data = b""
    for size, png in entries:
        side = 0 if size == 256 else size  # width and height are one byte each; 0 means 256
        directory += struct.pack("<BBBBHHII", side, side, 0, 0, 1, 32, len(png), offset)
        data += png
        offset += len(png)
    TARGET.write_bytes(header + directory + data)
    print(f"wrote {TARGET} ({TARGET.stat().st_size} bytes, sizes {SIZES})")

    # A preview on grey and on white, for checking by eye (not committed).
    preview = Image.new("RGBA", (470, 280), (128, 128, 128, 255))
    preview.paste((255, 255, 255, 255), (0, 140, 470, 280))
    x = 10
    for size in (16, 24, 32, 48, 128):
        for top in (5, 145):
            preview.alpha_composite(square.resize((size, size), Image.LANCZOS), (x, top))
        x += size + 15
    return preview


if __name__ == "__main__":
    import sys
    picture = main()
    if len(sys.argv) > 1:
        picture.save(sys.argv[1])
