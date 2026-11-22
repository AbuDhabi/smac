#!/usr/bin/env python3
"""Build the Colonization-styled Alpha Centauri mod from a local Colonization install.

Usage: python3 generate.py /path/to/SMColoni/COLONIZE

The output (mod.ini, PALETTE.PCX, tiles.pcx) is checked in, so the game does not need the original
Colonization files. This script exists so the art can be regenerated or adapted. It reads the
MADSPACK/FAB containers and .SS sprite sheets (formats documented by the OpenCol project), reuses
the 16x16 terrain dither patterns, and maps them onto the Alpha Centauri tile-index table in
docs/MODDING.md.

No Colonization art is copied verbatim into the repository: the generated PCX files are new 32x32
cells composed from those patterns, with new overlays for Alpha Centauri features (fungus, mag
tubes, faction tokens, cursor). The palette is the Colonization 256-colour VGA palette, installed
as the game palette by the shipped PALETTE.PCX.
"""
import struct
import sys
from pathlib import Path

from PIL import Image

# ---------------------------------------------------------------------------
# Minimal MADSPACK / FAB / .SS reader (just enough for the shipped .SS sheets).
# ---------------------------------------------------------------------------

def fab_decode(blob, size):
    assert blob[:3] == b'FAB'
    shift = blob[3]
    data = blob
    out = bytearray()
    pos = 6
    flags = struct.unpack_from('<H', data, 4)[0]
    bits_left = 16

    def bit():
        nonlocal flags, pos, bits_left
        bits_left -= 1
        if bits_left == 0:
            flags = (struct.unpack_from('<H', data, pos)[0] << 1) | (flags & 1)
            pos += 2
            bits_left = 16
        b = flags & 1
        flags >>= 1
        return b

    while len(out) < size:
        if bit():
            out.append(data[pos]); pos += 1
            continue
        if bit() == 0:  # short copy: 00 a b, then distance byte
            length = 2 + ((bit() << 1) | bit())
            dist = 256 - data[pos]; pos += 1
        else:           # long copy: 01, then L,H
            L, H = data[pos], data[pos + 1]; pos += 2
            length = H & ((1 << (16 - shift)) - 1)
            dist = (0x10000 - ((((H >> (16 - shift)) | (0xFF << (shift - 8))) << 8) | L)) & 0xFFFF
            if dist == 0:
                dist = 0x10000
            if length == 0:
                n = data[pos]; pos += 1
                if n == 0:
                    break
                if n == 1:
                    continue
                length = n + 1
            else:
                length += 2
        for _ in range(length):
            out.append(out[-dist])
    assert len(out) == size, (len(out), size)
    return bytes(out)


def madspack(path):
    data = Path(path).read_bytes()
    assert data[:13] == b'MADSPACK 2.0\x1a'
    count = struct.unpack_from('<H', data, 0x0E)[0]
    entries, pos = [], 0xB0
    for i in range(count):
        typ, _, size, packed = struct.unpack_from('<BBII', data, 0x10 + i * 10)
        blob = data[pos:pos + packed]; pos += packed
        entries.append(fab_decode(blob, size) if typ else blob)
    return entries


def ss_sprite(entries, index):
    _, table, _, pixels = entries
    off, size, x, y, w, h = struct.unpack_from('<IIhhhh', table, index * 16)
    assert w > 0 and h > 0
    data = pixels[off:off + size]
    out = [253] * (w * h)
    p = 0
    for row in range(h):
        lead = data[p]; p += 1
        if lead == 0xFF:
            continue
        if lead == 0xFD:  # runs-only row
            x = 0
            while data[p] != 0xFF:
                n, c = data[p], data[p + 1]; p += 2
                for _ in range(n):
                    if x < w: out[row * w + x] = c
                    x += 1
            p += 1
            continue
        x = 0
        if lead != 0xFE:
            out[row * w] = lead
            x = 1
        while data[p] != 0xFF:
            cur = data[p]; p += 1
            if cur == 0xFE:
                n, c = data[p], data[p + 1]; p += 2
                for _ in range(n):
                    if x < w: out[row * w + x] = c
                    x += 1
            else:
                if x < w: out[row * w + x] = cur
                x += 1
        p += 1
    return out, w, h


# ---------------------------------------------------------------------------
# Tile construction. Indices are Colonization palette indices; a pixel of 253 is transparent.
# ---------------------------------------------------------------------------

CELL = 32
COLS = 8
ROWS = 4
RAW_TRANSPARENT = 255  # engine adds 10 on load: 255 + 10 = key 9
def RAW(index):
    """Colonization palette index -> stored PCX byte (the engine adds 10 on load, mod 256)."""
    assert index != 9  # 9 collides with the art transparent key after the offset
    return (index - 10) & 0xFF


def blank(fill=253):
    return [fill] * (CELL * CELL)


def scale2(src, w, h, fallback):
    """2x nearest-neighbour upscale of a 16x16 Colonization terrain sprite."""
    out = blank(fallback)
    for y in range(CELL):
        for x in range(CELL):
            p = src[(y // 2) * w + (x // 2)]
            out[y * CELL + x] = fallback if p == 253 else p
    return out


def remap(src, table):
    return [253 if p == 253 else table.get(p, p) for p in src]


def rect(canvas, x0, y0, x1, y1, color):
    for y in range(max(0, y0), min(CELL, y1)):
        for x in range(max(0, x0), min(CELL, x1)):
            canvas[y * CELL + x] = color


def line(canvas, x0, y0, x1, y1, color, thickness=1):
    steps = max(abs(x1 - x0), abs(y1 - y0))
    for i in range(steps + 1):
        x = round(x0 + (x1 - x0) * i / steps)
        y = round(y0 + (y1 - y0) * i / steps)
        rect(canvas, x, y, x + thickness, y + thickness, color)


def disc(canvas, cx, cy, r, color, outline=None, highlight=None):
    for y in range(cy - r, cy + r + 1):
        for x in range(cx - r, cx + r + 1):
            if (x - cx) ** 2 + (y - cy) ** 2 <= r * r:
                canvas[y * CELL + x] = color
    if outline:
        for y in range(cy - r, cy + r + 1):
            for x in range(cx - r, cx + r + 1):
                d = (x - cx) ** 2 + (y - cy) ** 2
                if r * r - 3 * r <= d <= r * r:
                    canvas[y * CELL + x] = outline
    if highlight:
        rect(canvas, cx - 2, cy - 3, cx, cy - 1, highlight)


def write_pcx(path, pixels, palette, width, height):
    """Write an 8-bit RLE PCX; pixels hold Colonization palette indices (253 = transparent)."""
    header = bytearray(128)
    header[0:4] = (10, 5, 1, 8)
    struct.pack_into('<HHHH', header, 4, 0, 0, width - 1, height - 1)
    header[0x41] = 1
    struct.pack_into('<H', header, 0x42, width)
    body = bytearray()
    for y in range(height):
        row = [RAW_TRANSPARENT if p == 253 else RAW(p) for p in pixels[y * width:(y + 1) * width]]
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


def tilesheet_pcx(path, cells, palette, cols=COLS, rows=ROWS, cell=CELL):
    """Lay cells out as a cols x rows grid of cell x cell tiles (row-major)."""
    width, height = cols * cell, rows * cell
    pixels = []
    for cy in range(rows):
        for py in range(cell):
            for cx in range(cols):
                pixels += cells[cy * cols + cx][py * cell:(py + 1) * cell]
    write_pcx(path, pixels, palette, width, height)


def main():
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    src = Path(sys.argv[1])
    terrain = madspack(src / 'TERRAIN.SS')

    def sprite(i):
        px, w, h = ss_sprite(terrain, i)
        assert (w, h) == (16, 16)
        return px, w, h

    # Colonization stores the VGA palette as 6-bit channels; a PCX palette holds 8-bit channels.
    palette = bytes(v * 255 // 63 for v in terrain[2][:0x300])

    # Ocean and land textures: the dither patterns are Colonization's own 16x16 terrain tiles.
    ocean_deep = scale2(*sprite(10), fallback=59)
    ocean_shallow = scale2(*sprite(11), fallback=58)
    # The bright terrain sprite is mostly grey foam; shift its greys to light blue so coastal water
    # still reads as water rather than snow.
    coast_px, coast_w, coast_h = sprite(9)
    ocean_coast = scale2(remap(coast_px, {18: 49, 19: 50, 20: 49, 21: 50}), coast_w, coast_h, fallback=49)
    desert = scale2(*sprite(1), fallback=111)
    plains = scale2(*sprite(2), fallback=75)
    grassland = scale2(*sprite(3), fallback=74)
    forest = scale2(*sprite(4), fallback=70)

    # Xenofungus: Colonization's forest dither, recoloured to an alien purple ramp. Sea fungus
    # uses a cold blue-green ramp. Both keep the period dithering while staying visiblySMAC.
    fungus = remap(forest, {68: 5, 69: 13, 70: 5, 71: 58, 67: 13, 66: 13})
    sea_fungus = remap(forest, {68: 11, 69: 123, 70: 11, 71: 58, 67: 123, 66: 11})
    fog = remap(scale2(*sprite(0), fallback=21), {7: 38, 21: 39, 72: 40, 73: 38, 74: 39, 75: 40})

    cells = [blank() for _ in range(COLS * ROWS)]
    for i, art in enumerate([ocean_deep, ocean_shallow, ocean_coast, ocean_deep,
                             desert, plains, grassland, forest, fungus, sea_fungus, fog]):
        cells[i] = art

    # River: light-blue diagonal with a darker edge.
    river = blank()
    line(river, 3, 32, 29, 0, 50, 3)
    line(river, 3, 32, 29, 0, 49, 1)
    cells[12] = river

    # Road and mag tube: the Colonization game used small dashed lines for roads/railroads.
    road = blank()
    line(road, 0, 17, 31, 16, 92, 2)
    for x in range(2, 32, 6):
        rect(road, x, 15, x + 2, 19, 111)
    cells[13] = road

    tube = blank()
    line(tube, 0, 18, 31, 14, 58, 3)
    for x in range(1, 32, 5):
        rect(tube, x, 16, x + 2, 18, 13)
    cells[14] = tube

    # Bonus resource: a small faceted gem in the bright Colonization yellows.
    bonus = blank()
    disc(bonus, 16, 16, 7, 14, outline=85, highlight=15)
    rect(bonus, 13, 10, 19, 12, 15)
    cells[15] = bonus

    # Eight faction tokens: dithered shields in the colours of Colonization's nations, but the
    # eight Alpha Centauri factions get their own distinct hues. Dark outline, light highlight.
    faction_colors = [4, 14, 10, 11, 124, 5, 6, 15]  # red, yellow, green, cyan, blue, violet, orange, white
    for f, color in enumerate(faction_colors):
        token = blank()
        disc(token, 16, 17, 9, color, outline=47, highlight=15)
        rect(token, 14, 20, 18, 22, 92)
        cells[16 + f] = token

    # Cursor: a bright 2px dashed outline (Colonization's selection box was a simple white frame).
    cursor = blank()
    for x in range(2, 30, 6):
        rect(cursor, x, 1, x + 3, 3, 15)
        rect(cursor, x, 28, x + 3, 30, 15)
    for y in range(2, 30, 6):
        rect(cursor, 1, y, 3, y + 3, 15)
        rect(cursor, 28, y, 30, y + 3, 15)
    cells[24] = cursor

    out = Path(__file__).resolve().parent
    tilesheet_pcx(out / 'tiles.pcx', cells, palette)
    # PALETTE.PCX: only the 768-byte trailer matters to the game (entries 10..245 are installed).
    write_pcx(out / 'PALETTE.PCX', [0], palette, 1, 1)
    (out / 'mod.ini').write_text(
        '[mod]\n'
        'name=Colonization-style Alpha Centauri\n'
        'version=1.0\n'
        'description=Square-tile map and VGA palette in the style of Sid Meier\'s Colonization\n'
        'map_style=topdown\n'
        '\n[tiles]\n'
        'file=tiles.pcx\n'
        'width=32\n'
        'height=32\n'
        'columns=8\n')
    print('wrote', out / 'tiles.pcx', 'and', out / 'PALETTE.PCX')


if __name__ == '__main__':
    main()
