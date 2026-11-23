#!/usr/bin/env python3
"""Build the pixelated Alpha Centauri mod from a local SMAC/SMACX install.

Usage: python3 generate.py /path/to/smac

The output (mod.ini, tiles.pcx) is checked in, so the game does not need the original art to play.
This script exists so the sheet can be regenerated or adapted. It reads TEXTURE.PCX (the same
56x56 terrain textures the isometric renderer maps onto diamonds), downscales each one to a 32x32
square cell with nearest-neighbour sampling, and keeps the game's own palette and transparent
index. The map therefore still looks like Alpha Centauri, only blockier and square.

The screen pixel scale in mod.ini (2) is applied by the engine to the finished frame, so the
tilesheet itself stays at 32x32 and every other piece of UI gets the same 2x pixels.
"""
import struct
import sys
from pathlib import Path

from PIL import Image

CELL = 32
COLS = 8
ROWS = 4
TRANSPARENT = 255  # raw art index; the engine turns 255 + 10 into transparent key 9

# TEXTURE.PCX cells used by src/ui/sprites.cpp load_terrain(). All are 56x56.
TEX = {
    'water_deep': (0x118, 0x88),       # kTexWater variant 1 (deep)
    'water_shallow': (0x118, 0x4F),    # kTexWater variant 0 (shallow)
    'arid': (1, 0x3A),                 # kTexArid
    'moist': (1, 0x73),                # kTexMoist variant 0
    'rainy': (1, 0x157),               # kTexRainy variant 0
    'forest': (0x20E, 6),              # kTexForest variant 0 (transparent)
    'fungus': (0x118, 0x204),          # kTexFungus variant 0 (transparent)
    'sea_fungus': (0x1FC, 0x204),      # kTexSeaFungus variant 0 (transparent)
    'river': (0x118, 0x103),           # kTexRiver variant 0 (transparent)
    'road': (0x307, 0x18B),            # kTexRoad variant 0 (transparent)
    'tube': (0x307, 0x236),            # kTexMagTube variant 0 (transparent)
}
TEX_SIZE = 0x38


def find(root, name):
    p = next((x for x in root.iterdir() if x.name.lower() == name.lower()), None)
    if not p:
        raise SystemExit(f'missing {name} in {root}')
    return p


def load_palette(root, texture_path):
    p = next((x for x in root.iterdir() if x.name.lower() == 'palette.pcx'), None)
    if p:
        return Path(p).read_bytes()[-0x300:]
    return Path(texture_path).read_bytes()[-0x300:]


def crop(im, x, y):
    return im.crop((x, y, x + TEX_SIZE, y + TEX_SIZE))


def sample_base(cell):
    """56x56 -> 32x32 nearest-neighbour: the original texture at half-ish resolution."""
    small = cell.resize((CELL, CELL), Image.NEAREST)
    return list(small.getdata())


def sample_overlay(cell):
    """Downscale a transparent texture without losing thin lines.

    Each output pixel covers a 2x2-ish source block. If the block contains any non-transparent
    pixel, take the first one; otherwise stay transparent. This keeps one-pixel river/road lines
    visible when the block is also pixelated by the engine.
    """
    out = []
    src = cell.load()
    for y in range(CELL):
        y0 = y * TEX_SIZE // CELL
        y1 = max(y0 + 1, (y + 1) * TEX_SIZE // CELL)
        for x in range(CELL):
            x0 = x * TEX_SIZE // CELL
            x1 = max(x0 + 1, (x + 1) * TEX_SIZE // CELL)
            pick = TRANSPARENT
            for sy in range(y0, y1):
                for sx in range(x0, x1):
                    p = src[sx, sy]
                    if p != TRANSPARENT:
                        pick = p
                        break
                if pick != TRANSPARENT:
                    break
            out.append(pick)
    return out


def composite(base, overlay):
    return [o if o != TRANSPARENT else b for b, o in zip(base, overlay)]


def palette_rgb(palette, index):
    return palette[index * 3:index * 3 + 3]


def nearest(palette, rgb, lo=10, hi=245):
    """Nearest game-palette index in [lo, hi] for an RGB triple."""
    best, best_d = lo, 1 << 30
    for i in range(lo, hi + 1):
        r, g, b = palette_rgb(palette, i)
        d = (rgb[0] - r) ** 2 + (rgb[1] - g) ** 2 + (rgb[2] - b) ** 2
        if d < best_d:
            best, best_d = i, d
    return best


def raw_index(palette, rgb):
    """A game-palette index in 10..245 -> the raw byte stored in the sheet."""
    return nearest(palette, rgb) - 10


def shade(palette, index, factor):
    r, g, b = palette_rgb(palette, index)
    return raw_index(palette, (min(255, int(r * factor)), min(255, int(g * factor)), min(255, int(b * factor))))


def blank(fill=TRANSPARENT):
    return [fill] * (CELL * CELL)


def rect(canvas, x0, y0, x1, y1, color):
    for y in range(max(0, y0), min(CELL, y1)):
        for x in range(max(0, x0), min(CELL, x1)):
            canvas[y * CELL + x] = color


def disc(canvas, cx, cy, r, color):
    for y in range(max(0, cy - r), min(CELL, cy + r + 1)):
        for x in range(max(0, cx - r), min(CELL, cx + r + 1)):
            if (x - cx) ** 2 + (y - cy) ** 2 <= r * r:
                canvas[y * CELL + x] = color


def line(canvas, x0, y0, x1, y1, color):
    steps = max(abs(x1 - x0), abs(y1 - y0))
    for i in range(steps + 1):
        x = round(x0 + (x1 - x0) * i / steps)
        y = round(y0 + (y1 - y0) * i / steps)
        canvas[y * CELL + x] = color


def fog_cell(palette):
    dark = raw_index(palette, palette_rgb(palette, 83))
    light = raw_index(palette, palette_rgb(palette, 84))
    out = []
    for y in range(CELL):
        for x in range(CELL):
            out.append(light if ((x // 4) + (y // 4)) & 1 else dark)
    return out


def bonus_cell(palette):
    gold = raw_index(palette, (224, 156, 28))
    light = raw_index(palette, (245, 232, 62))
    white = raw_index(palette, (255, 255, 255))
    dark = raw_index(palette, (161, 86, 15))
    out = blank()
    for y in range(9, 24):
        half = max(1, 8 - abs(y - 16))
        rect(out, 16 - half, y, 16 + half, y + 1, gold)
    line(out, 16, 8, 24, 16, dark)
    line(out, 16, 8, 8, 16, white)
    line(out, 8, 16, 16, 24, dark)
    line(out, 24, 16, 16, 24, dark)
    rect(out, 13, 13, 17, 15, light)
    return out


def token_cell(palette, base_game):
    dark = shade(palette, base_game, 0.45)
    light = shade(palette, base_game, 1.35)
    fill = base_game - 10
    out = blank()
    disc(out, 16, 17, 10, dark)
    disc(out, 16, 17, 8, fill)
    # A tiny pixelated emblem: a bright bar and a highlight.
    rect(out, 14, 12, 19, 15, light)
    rect(out, 14, 19, 19, 22, light)
    rect(out, 15, 16, 18, 18, dark)
    return out


def cursor_cell(palette):
    white = raw_index(palette, (255, 255, 255))
    dark = raw_index(palette, (16, 16, 16))
    out = blank()
    # 2-pixel dashed square, already in the sheet's own pixel grid.
    for x in range(2, 30, 6):
        rect(out, x, 1, x + 3, 3, white)
        rect(out, x, 29, x + 3, 31, white)
    for y in range(2, 30, 6):
        rect(out, 1, y, 3, y + 3, white)
        rect(out, 29, y, 31, y + 3, white)
    # A dark shadow under the top/left dashes keeps the frame readable on bright terrain.
    for x in range(2, 30, 6):
        rect(out, x, 3, x + 3, 4, dark)
    for y in range(2, 30, 6):
        rect(out, 3, y, 4, y + 3, dark)
    return out


def write_pcx(path, pixels, palette, width, height):
    header = bytearray(128)
    header[0:4] = (10, 5, 1, 8)
    struct.pack_into('<HHHH', header, 4, 0, 0, width - 1, height - 1)
    header[0x41] = 1
    struct.pack_into('<H', header, 0x42, width)
    body = bytearray()
    for y in range(height):
        row = pixels[y * width:(y + 1) * width]
        i = 0
        while i < len(row):
            v = row[i]
            run = 1
            while i + run < len(row) and row[i + run] == v and run < 63:
                run += 1
            if run > 1:
                body += bytes((0xC0 | run, v))
                i += run
            else:
                body += bytes((0xC1, v)) if v >= 0xC0 else bytes((v,))
                i += 1
    Path(path).write_bytes(bytes(header + body + palette))


def tilesheet(path, cells, palette):
    width, height = COLS * CELL, ROWS * CELL
    pixels = []
    for cy in range(ROWS):
        for py in range(CELL):
            for cx in range(COLS):
                pixels += cells[cy * COLS + cx][py * CELL:(py + 1) * CELL]
    write_pcx(path, pixels, palette, width, height)


def main():
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    root = Path(sys.argv[1])
    texture_path = find(root, 'texture.pcx')
    texture = Image.open(texture_path).convert('P')
    palette = load_palette(root, texture_path)

    def tex(name, overlay=False):
        cell = crop(texture, *TEX[name])
        return sample_overlay(cell) if overlay else sample_base(cell)

    deep = tex('water_deep')
    shallow = tex('water_shallow')
    coast = list(shallow)
    # A little surf: a few lighter pixels from the same water ramp.
    surf = raw_index(palette, palette_rgb(palette, 166))
    for y in range(4, CELL, 8):
        rect(coast, 4, y, 12, y + 2, surf)

    moist = tex('moist')
    rainy = tex('rainy')
    forest = composite(moist, tex('forest', overlay=True))
    fungus = tex('fungus', overlay=True)
    sea_fungus = tex('sea_fungus', overlay=True)
    river = tex('river', overlay=True)
    road = tex('road', overlay=True)
    tube = tex('tube', overlay=True)

    cells = [blank() for _ in range(COLS * ROWS)]
    cells[0] = deep
    cells[1] = shallow
    cells[2] = coast
    cells[3] = deep
    cells[4] = tex('arid')
    cells[5] = moist
    cells[6] = rainy
    cells[7] = forest
    cells[8] = fungus
    cells[9] = sea_fungus
    cells[10] = fog_cell(palette)
    cells[12] = river
    cells[13] = road
    cells[14] = tube
    cells[15] = bonus_cell(palette)

    # The seven shipped SMAC factions, in alpha.txt #FACTIONS order, plus a neutral eighth token.
    faction_files = ['gaians.pcx', 'hive.pcx', 'univ.pcx', 'morgan.pcx', 'spartans.pcx',
                     'believe.pcx', 'peace.pcx']
    for f, name in enumerate(faction_files):
        p = next((x for x in root.iterdir() if x.name.lower() == name), None)
        if not p:
            continue
        im = Image.open(p).convert('P')
        # colortables.cpp reads the faction's base colour at (0xA1, 0x2EB) after the +10 load.
        raw = im.getpixel((0xA1, 0x2EB))
        base = nearest(palette, palette_rgb(palette, (raw + 10) & 0xFF))
        cells[16 + f] = token_cell(palette, base)
    cells[23] = token_cell(palette, nearest(palette, (190, 190, 190)))
    cells[24] = cursor_cell(palette)

    out = Path(__file__).resolve().parent
    tilesheet(out / 'tiles.pcx', cells, palette)
    (out / 'mod.ini').write_text(
        '[mod]\n'
        'name=Pixelated Alpha Centauri\n'
        'version=1.0\n'
        'description=Original Alpha Centauri art pixelated 2x, with square map tiles\n'
        'map_style=topdown\n'
        'pixelate=2\n'
        '\n[tiles]\n'
        'file=tiles.pcx\n'
        'width=32\n'
        'height=32\n'
        'columns=8\n')
    print('wrote', out / 'tiles.pcx')


if __name__ == '__main__':
    main()
