#!/usr/bin/env python3
"""Generate the original 64x32 wolf texture atlas used by src/wolf_model.cpp."""

from pathlib import Path
import struct
import zlib

WIDTH = 64
HEIGHT = 32
FUR = (126, 130, 124, 255)
FUR_LIGHT = (151, 153, 144, 255)
FUR_DARK = (89, 93, 91, 255)
UNDERCOAT = (179, 166, 143, 255)
MUZZLE = (198, 181, 154, 255)
NOSE = (37, 39, 38, 255)
EYE = (39, 38, 35, 255)

pixels = [[FUR for _ in range(WIDTH)] for _ in range(HEIGHT)]


def rect(x, y, width, height, color):
    for py in range(y, y + height):
        for px in range(x, x + width):
            pixels[py][px] = color


def box_uv(x, y, width, height, depth, colors):
    """Paint the unfolded six-face net used by ModelPart.addBox."""
    top, bottom, left, front, right, back = colors
    rect(x + depth, y, width, depth, top)
    rect(x + depth + width, y, width, depth, bottom)
    rect(x, y + depth, depth, height, left)
    rect(x + depth, y + depth, width, height, front)
    rect(x + depth + width, y + depth, depth, height, right)
    rect(x + 2 * depth + width, y + depth, width, height, back)


# Long gray body, with a lighter underside and a pale shoulder patch.
box_uv(0, 0, 6, 5, 10, (FUR_DARK, UNDERCOAT, FUR, FUR_LIGHT, FUR, FUR_DARK))
rect(2 + 10, 10 + 3, 3, 2, UNDERCOAT)
rect(2 + 10 + 6 + 10, 10 + 3, 3, 2, UNDERCOAT)
for x in (1, 2, 29, 30):
    for y in (3, 5, 8, 11, 13):
        if x < 32:
            pixels[y][x] = FUR_LIGHT if (x + y) % 2 else FUR_DARK

# Blocky head, with dark eyes on both side faces.
box_uv(32, 0, 6, 6, 6, (FUR_DARK, FUR, FUR, FUR_LIGHT, FUR, FUR_DARK))
rect(33, 8, 1, 1, EYE)
rect(52, 8, 1, 1, EYE)
rect(33, 10, 1, 1, FUR_DARK)
rect(52, 10, 1, 1, FUR_DARK)

# Cream muzzle, charcoal nose, dark-tipped ears, and gray legs/tail.
box_uv(0, 16, 4, 3, 3, (MUZZLE, MUZZLE, MUZZLE, MUZZLE, MUZZLE, UNDERCOAT))
box_uv(38, 16, 2, 2, 1, (NOSE, NOSE, NOSE, NOSE, NOSE, NOSE))
box_uv(30, 16, 2, 3, 2, (FUR_DARK, FUR_DARK, FUR, FUR, FUR, FUR_DARK))
rect(31, 16, 2, 1, FUR_DARK)
rect(35, 16, 2, 1, FUR_DARK)
box_uv(14, 16, 2, 5, 2, (FUR, UNDERCOAT, FUR, FUR_LIGHT, FUR, FUR_DARK))
rect(14, 20, 8, 2, FUR_DARK)
box_uv(22, 16, 2, 5, 2, (FUR_DARK, FUR_DARK, FUR, FUR_LIGHT, FUR, FUR_DARK))
rect(22, 20, 8, 2, FUR_DARK)


def png_chunk(kind, data):
    return (
        struct.pack(">I", len(data))
        + kind
        + data
        + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)
    )


raw = b"".join(b"\0" + b"".join(bytes(pixel) for pixel in row) for row in pixels)
png = (
    b"\x89PNG\r\n\x1a\n"
    + png_chunk(b"IHDR", struct.pack(">2I5B", WIDTH, HEIGHT, 8, 6, 0, 0, 0))
    + png_chunk(b"IDAT", zlib.compress(raw, 9))
    + png_chunk(b"IEND", b"")
)
output = Path(__file__).resolve().parents[1] / "assets" / "mob" / "wolf.png"
output.parent.mkdir(parents=True, exist_ok=True)
output.write_bytes(png)
print(f"Wrote {output}")
