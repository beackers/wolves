#!/usr/bin/env python3
"""Generate the original wild and tamed 64x32 wolf texture atlases."""

from pathlib import Path
import struct
import zlib

WIDTH = 64
HEIGHT = 32
FUR = (126, 130, 124, 255)
FUR_LIGHT = (151, 153, 144, 255)
FUR_DARK = (89, 93, 91, 255)
BELLY = (211, 204, 187, 255)
MUZZLE = (198, 181, 154, 255)
JAW = (148, 132, 109, 255)
NOSE = (37, 39, 38, 255)
EYE = (39, 38, 35, 255)
EYE_GLOW = (222, 185, 106, 255)
COLLAR = (181, 42, 47, 255)
COLLAR_LIGHT = (219, 71, 71, 255)
COLLAR_DARK = (113, 29, 34, 255)


def rect(pixels, x, y, width, height, color):
    for py in range(y, y + height):
        for px in range(x, x + width):
            pixels[py][px] = color


def box_uv(pixels, x, y, width, height, depth, colors):
    """Paint the unfolded six-face net used by ModelPart.addBox."""
    top, bottom, left, front, right, back = colors
    rect(pixels, x + depth, y, width, depth, top)
    rect(pixels, x + depth + width, y, width, depth, bottom)
    rect(pixels, x, y + depth, depth, height, left)
    rect(pixels, x + depth, y + depth, width, height, front)
    rect(pixels, x + depth + width, y + depth, depth, height, right)
    rect(pixels, x + 2 * depth + width, y + depth, width, height, back)


def make_texture_base():
    pixels = [[FUR for _ in range(WIDTH)] for _ in range(HEIGHT)]

    # Long gray body, pale underside, and a lighter shoulder patch.
    box_uv(pixels, 0, 0, 6, 5, 10, (FUR_DARK, BELLY, FUR, FUR_LIGHT, FUR, FUR_DARK))
    rect(pixels, 0, 13, 10, 2, BELLY)
    rect(pixels, 22, 13, 10, 2, BELLY)
    rect(pixels, 12, 13, 3, 2, BELLY)
    rect(pixels, 22 + 12, 13, 3, 2, BELLY)
    for x in (1, 2, 29, 30):
        for y in (3, 5, 8, 11):
            pixels[y][x] = FUR_LIGHT if (x + y) % 2 else FUR_DARK

    # Blocky head and eyes placed on both side faces.
    box_uv(pixels, 32, 0, 6, 6, 6, (FUR_DARK, FUR, FUR, FUR_LIGHT, FUR, FUR_DARK))
    for x in (33, 51):
        rect(pixels, x, 8, 2, 2, EYE)
        pixels[8][x] = EYE_GLOW

    # Cream muzzle, tapered tip, jaw line, and visible nose.
    box_uv(pixels, 0, 16, 4, 3, 2, (MUZZLE, MUZZLE, MUZZLE, MUZZLE, MUZZLE, BELLY))
    box_uv(pixels, 0, 22, 3, 2, 2, (MUZZLE, MUZZLE, MUZZLE, MUZZLE, MUZZLE, BELLY))
    box_uv(pixels, 12, 22, 3, 1, 2, (JAW, JAW, JAW, JAW, JAW, JAW))
    box_uv(pixels, 12, 16, 2, 2, 1, (NOSE, NOSE, NOSE, NOSE, NOSE, NOSE))

    # Ears taper to darker tips; legs have darker paws; tail has a dark tip.
    box_uv(pixels, 34, 16, 2, 3, 2, (FUR_DARK, FUR_DARK, FUR, FUR, FUR, FUR_DARK))
    rect(pixels, 36, 16, 2, 2, FUR_DARK)
    rect(pixels, 40, 16, 2, 2, FUR_DARK)
    box_uv(pixels, 18, 16, 2, 5, 2, (FUR, FUR_DARK, FUR, FUR_LIGHT, FUR, FUR_DARK))
    rect(pixels, 18, 21, 8, 2, FUR_DARK)
    box_uv(pixels, 26, 16, 2, 5, 2, (FUR_DARK, FUR_DARK, FUR, FUR_LIGHT, FUR, FUR_DARK))
    rect(pixels, 26, 21, 8, 2, FUR_DARK)

    # Layered pale chest ruff.
    box_uv(pixels, 42, 16, 6, 2, 2, (BELLY, BELLY, FUR_LIGHT, BELLY, FUR_LIGHT, FUR_DARK))

    return pixels


def draw_collar(pixels, colors):
    box_uv(pixels, 44, 22, 6, 1, 1, colors)
    box_uv(pixels, 58, 22, 1, 3, 1, colors)

def draw_heart_color_swatch(pixels):
    rect(pixels, 48, 26, 8, 6, COLLAR)


def png_chunk(kind, data):
    return (
        struct.pack(">I", len(data))
        + kind
        + data
        + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)
    )


def write_png(pixels, path):
    raw = b"".join(b"\0" + b"".join(bytes(pixel) for pixel in row) for row in pixels)
    png = (
        b"\x89PNG\r\n\x1a\n"
        + png_chunk(b"IHDR", struct.pack(">2I5B", WIDTH, HEIGHT, 8, 6, 0, 0, 0))
        + png_chunk(b"IDAT", zlib.compress(raw, 9))
        + png_chunk(b"IEND", b"")
    )
    path.write_bytes(png)


def main():
    output = Path(__file__).resolve().parents[1] / "assets" / "mob"
    output.mkdir(parents=True, exist_ok=True)
    wild = make_texture_base()
    tamed = [row.copy() for row in wild]
    draw_heart_color_swatch(wild)
    draw_heart_color_swatch(tamed)
    draw_collar(wild, (FUR, FUR, FUR, FUR, FUR, FUR))
    draw_collar(tamed, (COLLAR, COLLAR_DARK, COLLAR, COLLAR_LIGHT, COLLAR, COLLAR_DARK))
    write_png(wild, output / "wolf.png")
    write_png(tamed, output / "wolf_tamed.png")
    print(f"Wrote wolf textures to {output}")


if __name__ == "__main__":
    main()
