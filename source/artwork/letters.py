#!/usr/bin/env python3
"""Draws the digits and letters in art.bin again, from DINishCondensed-Bold.ttf next to this file. The symbols stay as they are.

Only needed after a change here or to the symbols: art.bin is in the repository. Needs Pillow. MakeAssets.cs describes the layout.
"""
import pathlib
import struct

from PIL import Image, ImageDraw, ImageFont

HERE = pathlib.Path(__file__).parent
FONT, ART = HERE / "DINishCondensed-Bold.ttf", HERE / "art.bin"
DIGIT, GEAR, UNIT = 27.5, 11.875, 7.3  # how high a zero is, in the dial's units: speed, gear, KPH
FINE = 8                               # drawn this much larger, then made smaller

SYMBOLS = {6: ("R", GEAR), **{6 + n: (str(n), GEAR) for n in range(1, 11)}, 23: ("MPH", UNIT), 24: ("KPH", UNIT), 30: ("KTS", UNIT)}
DIGITS = {n: (str(n), DIGIT) for n in range(10)}


def unpack(data, count):
    pixels, at = bytearray(count * 2), 0  # opacity and brightness
    for i in range(0, len(data), 2):
        if data[i]:
            pixels[at:at + 2] = data[i:i + 2]
            at += 2
        else:
            at += data[i + 1] * 2
    return pixels


def pack(pixels):
    out, clear = bytearray(), 0
    for i in range(0, len(pixels), 2):
        if not pixels[i] and clear < 255:
            clear += 1
            continue
        if clear:
            out += bytes((0, clear))
            clear = 0
        if pixels[i]:
            out += pixels[i:i + 2]
        else:
            clear = 1
    return bytes(out + bytes((0, clear)) if clear else out)


big = ImageFont.truetype(str(FONT), 1000)
top, bottom = big.getbbox("0", anchor="ls")[1::2]
zero = (bottom - top) / 1000  # of the font's size


def draw(pixels, width, columns, cell_w, cell_h, index, text, height):
    font = ImageFont.truetype(str(FONT), height * FINE / zero)
    left, _, right, _ = font.getbbox(text, anchor="ls")
    _, up, _, down = font.getbbox("0", anchor="ls")  # so that everything stands on the same line
    if right - left > cell_w * FINE:
        raise SystemExit(f"{text} is too wide")
    cell = Image.new("L", (cell_w * FINE, cell_h * FINE))
    ImageDraw.Draw(cell).text(((cell_w * FINE - left - right) / 2, (cell_h * FINE - up - down) / 2), text, font=font, fill=255, anchor="ls")
    cell = cell.resize((cell_w, cell_h), Image.BOX).tobytes()
    for y in range(cell_h):
        at = ((index // columns * cell_h + y) * width + index % columns * cell_w) * 2
        for opacity in cell[y * cell_w:(y + 1) * cell_w]:
            pixels[at:at + 2] = bytes((opacity, 255 if opacity else 0))
            at += 2


old, at, out = ART.read_bytes(), 120, bytearray()
unit = DIGIT / zero / 1000
for digit in "0123456789":
    left, _, right, _ = big.getbbox(digit, anchor="ls")
    out += struct.pack("<3f", left * unit, right * unit, (big.getlength(digit * 2) - big.getlength(digit)) * unit)
while at < len(old):
    tenths, = struct.unpack_from("<i", old, at)
    at += 4
    out += struct.pack("<i", tenths)
    for cells in (SYMBOLS, DIGITS):
        width, height, columns, rows, size = struct.unpack_from("<5i", old, at)
        pixels = unpack(old[at + 20:at + 20 + size], width * height)
        at += 20 + size
        for index, (text, high) in cells.items():
            draw(pixels, width, columns, width // columns, height // rows, index, text, high * tenths / 10)
        data = pack(pixels)
        out += struct.pack("<5i", width, height, columns, rows, len(data)) + data
ART.write_bytes(out)
print(f"{ART.name}: {len(out)} bytes")
