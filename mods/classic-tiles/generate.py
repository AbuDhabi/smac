#!/usr/bin/env python3
"""Draws the Classic Tiles mod's tilesheet: original 16x16 pixel art for OpenSMAC's top-down map.

Usage: python3 generate.py [--preview FILE.png]

Writes tiles.pcx, the interface art (ui.py) and the fonts (font.py) next to this script. Every cell is drawn here from code: no art from any game is
read or copied, so the sheet can be regenerated anywhere with Python 3 and Pillow. The style is that
of early-1990s square-tile strategy maps: small chunky sprites, bright colours, dithered ground.

The sheet uses its own palette (mod.ini: [tiles] palette=sheet); the game matches every colour to
the nearest colour of its palette when it draws. Palette index 255 is transparent, and 254/253/252
are replaced by the owning faction's fill, frame and shadow colours (units and bases).

The cell indices are listed in docs/MODDING.md (section 5.1) and in src/ui/maptopdown.cpp.
"""
import math
import random
import sys
from pathlib import Path

from PIL import Image

CELL = 16
COLUMNS = 16
ROWS = 13

T, FILL, FRAME, SHADOW = 255, 254, 253, 252

# ---- palette ------------------------------------------------------------------------------------

COLOURS = {
    'black': (8, 8, 12), 'white': (248, 248, 240), 'grey_d': (64, 64, 72), 'grey': (128, 128, 136),
    'grey_l': (184, 184, 188), 'red': (204, 36, 28), 'red_d': (128, 20, 16), 'yellow': (248, 220, 56),
    'orange': (232, 128, 28), 'cyan': (96, 216, 236), 'cyan_d': (24, 128, 160), 'skin': (228, 172, 124),
    'purple': (112, 52, 148),
    # water
    'deep': (12, 28, 88), 'deep_l': (24, 48, 120), 'sea': (20, 56, 140), 'sea_l': (40, 84, 172),
    'shelf': (36, 100, 176), 'shelf_l': (72, 136, 204), 'wave': (132, 184, 232), 'foam': (216, 236, 248),
    'sand': (220, 196, 124), 'sand_d': (180, 152, 88),
    # land by rainfall: Chiron's arid ground is rust red
    'arid': (172, 108, 60), 'arid_d': (136, 80, 44), 'arid_l': (204, 144, 88), 'arid_x': (104, 60, 32),
    'moist': (128, 136, 52), 'moist_d': (96, 104, 36), 'moist_l': (168, 168, 76),
    'rainy': (60, 132, 44), 'rainy_d': (36, 96, 28), 'rainy_l': (100, 168, 60),
    # xenofungus
    'fung': (172, 60, 124), 'fung_d': (112, 28, 84), 'fung_l': (224, 112, 176), 'fung_x': (248, 176, 216),
    # vegetation, rock, works
    'leaf_d': (20, 64, 24), 'leaf': (36, 100, 32), 'leaf_l': (84, 148, 48), 'trunk': (92, 56, 24),
    'rock_d': (80, 76, 72), 'rock': (128, 122, 112), 'rock_l': (176, 170, 160), 'snow': (240, 244, 248),
    'hill_d': (112, 76, 40), 'hill': (152, 108, 60), 'hill_l': (192, 148, 92),
    'road': (124, 88, 48), 'road_l': (168, 128, 76), 'river': (40, 100, 204), 'river_l': (108, 164, 236),
    'tube_d': (60, 68, 88), 'tube': (152, 164, 180), 'crop': (212, 188, 72), 'crop_g': (124, 168, 52),
    'soil': (112, 76, 40), 'metal_d': (72, 76, 92), 'metal': (148, 152, 164), 'metal_l': (208, 212, 220),
    'glass': (64, 160, 220), 'glow': (252, 168, 40),
}
NAMES = list(COLOURS)
assert len(NAMES) <= 252
IDX = {n: i for i, n in enumerate(NAMES)}


def pal():
    flat = []
    for n in NAMES:
        flat += list(COLOURS[n])
    flat += [0, 0, 0] * (252 - len(NAMES))
    # The markers' own colours only matter in previews.
    flat += [40, 40, 40, 200, 60, 200, 255, 0, 255, 0, 255, 255][:12]
    return flat[:768]


# ---- a cell -------------------------------------------------------------------------------------

class Cell:
    def __init__(self, fill=T, seed=0):
        self.p = [[fill] * CELL for _ in range(CELL)]
        self.rng = random.Random(seed)

    def set(self, x, y, c):
        if 0 <= x < CELL and 0 <= y < CELL:
            self.p[y][x] = c if isinstance(c, int) else IDX[c]

    def get(self, x, y):
        return self.p[y][x]

    def rect(self, x0, y0, x1, y1, c):  # inclusive
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                self.set(x, y, c)

    def hline(self, x0, x1, y, c):
        self.rect(x0, y, x1, y, c)

    def vline(self, x, y0, y1, c):
        self.rect(x, y0, x, y1, c)

    def disc(self, cx, cy, r, c):
        for y in range(CELL):
            for x in range(CELL):
                if (x - cx) ** 2 + (y - cy) ** 2 <= r * r + r * 0.6:
                    self.set(x, y, c)

    def line(self, x0, y0, x1, y1, c, w=1):
        n = max(abs(x1 - x0), abs(y1 - y0), 1)
        for i in range(n + 1):
            x = round(x0 + (x1 - x0) * i / n)
            y = round(y0 + (y1 - y0) * i / n)
            for dx in range(w):
                for dy in range(w):
                    self.set(x + dx, y + dy, c)

    def speckle(self, colours, chance):
        for y in range(CELL):
            for x in range(CELL):
                if self.rng.random() < chance:
                    self.set(x, y, self.rng.choice(colours))

    def outline(self, c, inside_only=False):
        """Outlines every opaque shape with colour c (a one-pixel dark edge, as sprites of the era)."""
        src = [row[:] for row in self.p]
        for y in range(CELL):
            for x in range(CELL):
                if src[y][x] != T:
                    continue
                for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    nx, ny = x + dx, y + dy
                    if 0 <= nx < CELL and 0 <= ny < CELL and src[ny][nx] not in (T, IDX[c]):
                        self.set(x, y, c)
                        break

    def shadow(self, dx=1, dy=1):
        """A drop shadow (the faction shadow colour is too strong; dark grey) under opaque pixels."""
        src = [row[:] for row in self.p]
        for y in range(CELL):
            for x in range(CELL):
                if src[y][x] != T and 0 <= x + dx < CELL and 0 <= y + dy < CELL and src[y + dy][x + dx] == T:
                    self.p[y + dy][x + dx] = IDX['black']

    def paint(self, rows, key):
        """Draws a sprite from strings; key maps characters to colours (space and '.' transparent)."""
        for y, row in enumerate(rows):
            for x, ch in enumerate(row):
                if ch in ' .':
                    continue
                c = key[ch]
                self.set(x, y, c)
        return self


SHEET = {}


def put(index, cell):
    SHEET[index] = cell


# ---- ground -------------------------------------------------------------------------------------

def water(base, light, dark, seed, waves=4):
    c = Cell(IDX[base], seed)
    c.speckle([dark], 0.10)
    c.speckle([light], 0.08)
    for _ in range(waves):  # short wave crests
        x, y = c.rng.randrange(0, 13), c.rng.randrange(1, 15)
        c.hline(x, x + 2, y, 'wave' if base != 'deep' else light)
        c.set(x + 1, y - 1, 'wave' if base != 'deep' else light)
    return c


def ground(base, light, dark, seed, extra=None):
    c = Cell(IDX[base], seed)
    c.speckle([dark], 0.11)
    c.speckle([light], 0.07)
    if extra:
        c.speckle([extra], 0.03)
    return c


def tufts(c, colour, n):
    for _ in range(n):
        x, y = c.rng.randrange(1, 15), c.rng.randrange(2, 15)
        c.set(x, y, colour)
        c.set(x - 1, y - 1, colour)
        c.set(x + 1, y - 1, colour)


for v in range(2):
    put(0 + v * 3, water('deep', 'deep_l', 'black', 10 + v, 3))
    put(1 + v * 3, water('sea', 'sea_l', 'deep_l', 20 + v))
    put(2 + v * 3, water('shelf', 'shelf_l', 'sea_l', 30 + v, 5))
    a = ground('arid', 'arid_l', 'arid_d', 40 + v, 'arid_x')
    for _ in range(3):  # pebbles
        x, y = a.rng.randrange(1, 14), a.rng.randrange(1, 14)
        a.set(x, y, 'arid_x')
        a.set(x + 1, y, 'arid_l')
    put(6 + v * 3, a)
    m = ground('moist', 'moist_l', 'moist_d', 50 + v)
    tufts(m, 'moist_d', 3)
    put(7 + v * 3, m)
    r = ground('rainy', 'rainy_l', 'rainy_d', 60 + v)
    tufts(r, 'rainy_d', 4)
    tufts(r, 'rainy_l', 2)
    put(8 + v * 3, r)


def fungus(base_cell):
    c = base_cell
    for _ in range(7):  # fleshy lobes
        x, y = c.rng.randrange(0, 16), c.rng.randrange(0, 16)
        r = c.rng.choice((1, 2, 2, 3))
        c.disc(x, y, r, 'fung_d')
        c.disc(x - 1, y - 1, max(0, r - 1), 'fung')
        c.set(x - 1, y - 1, 'fung_l')
    c.speckle(['fung_x'], 0.04)
    return c


put(12, fungus(ground('fung', 'fung_l', 'fung_d', 70)))
sea_f = water('shelf', 'shelf_l', 'sea_l', 71, 2)
for _ in range(6):
    x, y = sea_f.rng.randrange(1, 15), sea_f.rng.randrange(1, 15)
    sea_f.disc(x, y, 1, 'fung_d')
    sea_f.set(x, y, 'fung')
    sea_f.set(x - 1, y - 1, 'fung_l')
put(13, sea_f)

u = Cell(IDX['black'], 80)
u.speckle(['grey_d'], 0.015)
put(14, u)
put(15, Cell(T))

# ---- relief and vegetation (overlays) -----------------------------------------------------------

def mounds(seed, heaps):
    """Earth heaps (cx, cy, r), back to front, lit from the left."""
    c = Cell(T, seed)
    for cx, cy, r in heaps:
        for y in range(CELL):
            for x in range(CELL):
                dx, dy = x - cx, (y - cy) * 1.4
                if dy <= 0 and dx * dx + dy * dy <= r * r:
                    c.set(x, y, 'hill_l' if dx < -r // 3 else 'hill' if dx <= r // 3 else 'hill_d')
        c.set(cx - 1, cy - int(r / 1.4), 'moist_l')
    c.outline('hill_d')
    return c


put(16, mounds(90, ((10, 8, 3), (5, 13, 3))))  # rolling: two low heaps
put(17, mounds(91, ((11, 7, 4), (5, 12, 5), (13, 14, 3))))  # rocky: a cluster of them

mountains = Cell(T, 92)
for peak_x, peak_y, half, base_y in ((6, 2, 6, 14), (12, 6, 4, 14)):
    for y in range(peak_y, base_y + 1):
        w = (y - peak_y) * half // (base_y - peak_y)
        for x in range(peak_x - w, peak_x + w + 1):
            mountains.set(x, y, 'rock_l' if x < peak_x else 'rock' if x == peak_x else 'rock_d')
    for y in range(peak_y, peak_y + 3):  # snow cap
        w = (y - peak_y) * half // (base_y - peak_y)
        for x in range(peak_x - w, peak_x + w + 1):
            mountains.set(x, y, 'snow' if x <= peak_x else 'rock_l')
mountains.outline('rock_d')
put(18, mountains)


def tree(c, x, y, big=False):
    c.vline(x, y + 1, y + 3, 'trunk')
    r = 3 if big else 2
    c.disc(x, y - 1, r, 'leaf_d')
    c.disc(x - 1, y - 2, r - 1, 'leaf')
    c.set(x - 1, y - 2 - (1 if big else 0), 'leaf_l')
    c.set(x - 2, y - 1, 'leaf_l')


for v, spots in enumerate(([(4, 5, True), (11, 4, False), (8, 11, True), (14, 10, False), (2, 12, False)],
                            [(5, 4, False), (12, 6, True), (4, 11, True), (10, 12, False)])):
    f = Cell(T, 93 + v)
    for x, y, big in sorted(spots, key=lambda s: s[1]):
        tree(f, x, y, big)
    put(19 + v, f)

# ---- terraforming -------------------------------------------------------------------------------

farm = Cell(T, 100)
farm.rect(2, 3, 13, 13, 'soil')
for y in range(4, 13, 2):
    farm.hline(3, 12, y, 'crop')
    farm.hline(3, 12, y + 1, 'crop_g' if y % 4 == 0 else 'soil')
farm.outline('hill_d')
put(21, farm)
enr = Cell(T, 101)
enr.p = [row[:] for row in farm.p]
for x, y in ((4, 5), (9, 7), (6, 10), (11, 11)):
    enr.set(x, y, 'cyan')
put(22, enr)

mine = Cell(T, 102)
mine.rect(4, 6, 11, 13, 'rock')
mine.rect(6, 9, 9, 13, 'black')
mine.hline(5, 10, 8, 'trunk')
mine.vline(5, 8, 13, 'trunk')
mine.vline(10, 8, 13, 'trunk')
mine.set(12, 12, 'rock_l')
mine.set(13, 13, 'rock')
mine.outline('rock_d')
put(23, mine)

solar = Cell(T, 103)
for x0 in (2, 9):
    solar.rect(x0, 5, x0 + 4, 11, 'glass')
    for y in range(5, 12, 2):
        solar.hline(x0, x0 + 4, y, 'cyan_d')
    solar.vline(x0 + 2, 5, 11, 'cyan_d')
    solar.set(x0, 5, 'cyan')
solar.outline('metal_d')
put(24, solar)

cond = Cell(T, 104)
cond.disc(8, 9, 5, 'metal')
cond.disc(7, 8, 3, 'metal_l')
cond.disc(8, 9, 2, 'cyan')
cond.outline('metal_d')
put(25, cond)

mirror = Cell(T, 105)
mirror.vline(8, 9, 13, 'metal_d')
mirror.hline(6, 10, 13, 'metal_d')
for y in range(3, 9):
    w = 4 - abs(y - 5)
    mirror.hline(8 - w - 1, 8 + w + 1, y, 'metal_l')
mirror.set(8, 5, 'white')
mirror.outline('metal_d')
put(26, mirror)

bore = Cell(T, 106)
bore.disc(8, 9, 5, 'rock_d')
bore.disc(8, 9, 3, 'black')
bore.disc(8, 9, 1, 'glow')
bore.set(9, 8, 'yellow')
bore.outline('black')
put(27, bore)

sensor = Cell(T, 107)
sensor.vline(11, 4, 13, 'metal')
sensor.hline(9, 13, 13, 'metal_d')
sensor.line(9, 3, 13, 7, 'metal_l')
sensor.set(11, 3, 'red')
sensor.outline('metal_d')
put(28, sensor)

bunker = Cell(T, 108)
bunker.rect(3, 7, 12, 12, 'rock')
bunker.hline(4, 11, 7, 'rock_l')
bunker.hline(5, 10, 9, 'black')
bunker.outline('rock_d')
put(29, bunker)

air = Cell(T, 109)
air.rect(1, 6, 14, 10, 'grey')
for x in range(2, 14, 3):
    air.hline(x, x + 1, 8, 'white')
air.rect(11, 2, 13, 5, 'metal_l')
air.set(12, 2, 'red')
air.outline('grey_d')
put(30, air)

kelp = Cell(T, 110)
for x in (3, 7, 11, 13):
    y0 = kelp.rng.randrange(3, 7)
    for y in range(y0, 14):
        kelp.set(x + ((y // 2) % 2), y, 'leaf' if y % 3 else 'leaf_l')
put(31, kelp)

tidal = Cell(T, 111)
tidal.rect(2, 7, 13, 9, 'metal')
for x in (4, 8, 12):
    tidal.disc(x, 11, 1, 'metal_d')
    tidal.set(x, 11, 'cyan')
tidal.outline('metal_d')
put(32, tidal)

plat = Cell(T, 112)  # an offshore rig: a derrick on a deck on legs
for y in range(2, 9):
    w = (y - 2) // 2
    plat.set(8 - w, y, 'metal_d')
    plat.set(8 + w, y, 'metal_d')
    if y % 2 == 0:
        plat.hline(8 - w, 8 + w, y, 'metal')
plat.set(8, 1, 'red')
plat.rect(2, 9, 13, 10, 'metal')
plat.hline(2, 13, 9, 'metal_l')
for x in (3, 7, 12):
    plat.vline(x, 11, 14, 'metal_d')
plat.outline('black')
put(33, plat)

# ---- resources and specials ---------------------------------------------------------------------

def sprite(seed, rows, key, edge):
    """A cell painted from rows (padded to the cell width) and outlined in colour `edge`."""
    c = Cell(T, seed)
    c.paint([r.ljust(CELL)[:CELL] for r in rows], key)
    c.outline(edge)
    return c


# Resource specials are small (about 10 pixels) so the ground still shows around them.
# Nutrients: a spiky green shrub.
put(34, sprite(120, [
    "",
    "",
    "",
    "      e   e",
    "   e  e   e  e",
    "   e  e   e  e",
    "    e eE eE e",
    "  e eEeEEeEe e",
    "   eeEeEEEeEee",
    "     EEEEEEE",
    "      EEEEE",
], {'l': 'rainy_l', 'e': 'leaf_l', 'E': 'leaf'}, 'leaf_d'))

# Minerals: a cluster of blue crystals.
put(35, sprite(121, [
    "",
    "",
    "",
    "        w",
    "       wBd",
    "    w  wBd",
    "   wBd wBbd",
    "   wBdwBbbdw",
    "    BdwBbbwBd",
    "    bdwBbbBd",
    "     dBbbbd",
    "      dbbd",
], {'w': 'white', 'B': 'river_l', 'b': 'river', 'd': 'deep_l'}, 'black'))

# Energy: a yellow sunburst.
energy = Cell(T, 122)
for k in range(8):  # rays: long on the axes, short on the diagonals
    a = k * math.pi / 4
    r = 5 if k % 2 == 0 else 4
    energy.line(8, 8, round(8 + r * math.cos(a)), round(8 + r * math.sin(a)), 'yellow' if k % 2 == 0 else 'orange')
energy.disc(8, 8, 2, 'yellow')
energy.set(7, 7, 'white')
energy.outline('arid_x')
put(36, energy)

# Unity pod: a metal capsule seen from above, red lamps around its rim.
pod = Cell(T, 123)
pod.disc(8, 8, 5, 'metal')
pod.disc(7, 7, 4, 'metal_l')
pod.disc(8, 8, 2, 'metal')
pod.set(7, 7, 'white')
for k in range(8):
    a = k * math.pi / 4
    pod.set(round(8 + 4.6 * math.cos(a)), round(8 + 4.6 * math.sin(a)), 'red')
pod.outline('metal_d')
put(37, pod)

mono = Cell(T, 124)
mono.rect(6, 1, 9, 14, 'black')
mono.vline(6, 1, 14, 'cyan_d')
mono.set(7, 2, 'cyan')
mono.hline(4, 11, 15, 'grey_d')
put(38, mono)

special = Cell(T, 125)
special.paint([
    "                ",
    "       y        ",
    "       y        ",
    "      yyy       ",
    "  yyyyyyyyyyy   ",
    "    yyyyyyy     ",
    "     yyyyy      ",
    "    yy   yy     ",
    "   y       y    ",
], {'y': 'yellow'})
special.outline('orange')
put(39, special)

# ---- rivers, roads, mag tubes -------------------------------------------------------------------

# Screen directions N, NE, E, SE, S, SW, W, NW and where each segment ends.
ENDS = [(7, 0), (15, 0), (15, 7), (15, 15), (7, 15), (0, 15), (0, 7), (0, 0)]


def segments(first, centre_index, colour, light, width, centre_r):
    for d, (ex, ey) in enumerate(ENDS):
        c = Cell(T, 130 + first + d)
        c.line(7, 7, ex, ey, colour, width)
        if light:
            c.line(7, 7, ex, ey, light, 1)
        put(first + d, c)
    c = Cell(T, 140 + first)
    c.disc(7.5, 7.5, centre_r, colour)
    if light:
        c.set(7, 7, light)
    put(centre_index, c)


for d, (ex, ey) in enumerate(ENDS):  # rivers meander a little on their way to the edge
    c = Cell(T, 130 + d)
    n = 12
    px, py = -(ey - 7), (ex - 7)  # perpendicular
    ln = max(1, (px * px + py * py) ** 0.5)
    pts = []
    for i in range(n + 1):
        t = i / n
        wob = 1.2 * __import__('math').sin(t * 3.14159 * 2)
        pts.append((round(7 + (ex - 7) * t + px / ln * wob), round(7 + (ey - 7) * t + py / ln * wob)))
    for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
        c.line(x0, y0, x1, y1, 'river', 2)
    for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
        c.line(x0, y0, x1, y1, 'river_l', 1)
    put(64 + d, c)
rc = Cell(T, 139)
rc.disc(7.5, 7.5, 2, 'river')
rc.set(7, 7, 'river_l')
rc.set(8, 7, 'river_l')
put(40, rc)
for d, (ex, ey) in enumerate(ENDS):  # dirt roads: a track with a lighter rut
    c = Cell(T, 140 + d)
    c.line(7, 7, ex, ey, 'road', 2)
    c.line(7, 7, ex, ey, 'road_l', 1)
    put(72 + d, c)
rd = Cell(T, 149)
rd.disc(7.5, 7.5, 1, 'road')
put(41, rd)
for d, (ex, ey) in enumerate(ENDS):  # mag tubes: a dark rail with a glowing core
    c = Cell(T, 150 + d)
    c.line(7, 7, ex, ey, 'tube_d', 3)
    c.line(7, 7, ex, ey, 'tube', 2)
    c.line(8, 8, ex, ey, 'cyan', 1)
    put(80 + d, c)
tc = Cell(T, 159)
tc.disc(7.5, 7.5, 2, 'tube_d')
tc.disc(7.5, 7.5, 1, 'cyan')
put(42, tc)

# ---- coasts and fog -----------------------------------------------------------------------------


def edge_cell(seed, side):
    """Surf along one edge of an ocean tile (0 up, 1 right, 2 down, 3 left): broken light water at
    the shore, a few foam flecks a pixel out. No outline: the land's edge is the coast."""
    c = Cell(T, seed)
    for i in range(CELL):
        at = lambda k: [(i, k), (15 - k, i), (i, 15 - k), (k, i)][side]
        if c.rng.random() < 0.75:
            c.set(*at(0), 'wave')
        if c.rng.random() < 0.2:
            c.set(*at(1), 'foam' if c.rng.random() < 0.5 else 'wave')
    return c


for e in range(4):
    put(48 + e, edge_cell(160 + e, e))

for k in range(4):
    # Ocean tile with land only across a corner: surf curling round that corner.
    c = Cell(T, 170 + k)
    cx, cy = [(15, 0), (15, 15), (0, 15), (0, 0)][k]
    for y in range(CELL):
        for x in range(CELL):
            d = ((x - cx) ** 2 + (y - cy) ** 2) ** 0.5
            if d <= 1.5 or (d <= 2.5 and c.rng.random() < 0.6):
                c.set(x, y, 'wave')
            elif d <= 3.5 and c.rng.random() < 0.15:
                c.set(x, y, 'foam')
    put(52 + k, c)

for e in range(4):  # fog fringe toward unexplored tiles
    c = Cell(T, 190 + e)
    for i in range(CELL):
        for k in range(4):
            x, y = [(i, k), (15 - k, i), (i, 15 - k), (k, i)][e]
            if k == 0 or (k == 1 and (i % 2 == 0)) or (k == 2 and i % 4 == 1) or (k == 3 and i % 8 == 5):
                c.set(x, y, 'black')
    put(60 + e, c)

# ---- units --------------------------------------------------------------------------------------
# The flag (6x8 pixels at the top-left) is drawn by the game; sprites leave that corner clear.
# Key: F faction fill, R faction frame, S faction shadow, plus the palette letters below.
UKEY = {'F': FILL, 'R': FRAME, 'S': SHADOW, 'k': 'black', 'w': 'white', 'g': 'grey', 'G': 'grey_d',
        'l': 'grey_l', 's': 'skin', 'c': 'cyan', 'C': 'cyan_d', 'y': 'yellow', 'o': 'orange', 'r': 'red',
        'b': 'trunk', 'm': 'metal', 'M': 'metal_d', 'L': 'metal_l', 'p': 'fung', 'P': 'fung_d',
        'q': 'fung_l', 'u': 'purple', 'e': 'leaf', 'E': 'leaf_d', 'h': 'hill', 'H': 'hill_d',
        'a': 'sea_l', 'A': 'shelf_l', 'O': 'glow', 'd': 'red_d'}


def unit(index, rows):
    c = Cell(T, 200 + index)
    c.paint(rows, UKEY)
    put(index, c)


unit(96, [  # infantry: a trooper (the weapon is a module overlay)
    "                ",
    "                ",
    "          RRR   ",
    "         RFFFR  ",
    "         RssskR ",
    "         Rsss   ",
    "        RRFFFR  ",
    "       RFFFFFFR ",
    "       RsFFFFsR ",
    "        RFFFFR  ",
    "        RGGGGR  ",
    "        RGRRGR  ",
    "        RGR RGR ",
    "        Rkk Rkk ",
    "       kkkk kkkk",
    "                ",
])
unit(97, [  # speeder: an armoured rover
    "                ",
    "                ",
    "                ",
    "                ",
    "                ",
    "         RRRR   ",
    "        RcccFR  ",
    "     RRRRFFFFFRRk",
    "    RFFFFFFFFFFFk",
    "    RFFFFFFFFFFFk",
    "    RSSSSSSSSSSSk",
    "     kkk    kkk ",
    "    kGlGk  kGlGk",
    "     kkk    kkk ",
    "                ",
    "                ",
])
unit(98, [  # hovertank
    "                ",
    "                ",
    "                ",
    "                ",
    "          RRR   ",
    "         RFFFR  ",
    "         RFFFFR ",
    "     RRRRRRRRRRR",
    "    RFFFFFFFFFFFR",
    "    RFFFFFFFFFFFR",
    "    RSSSSSSSSSSSR",
    "     RkkkkkkkkkR ",
    "      cccccccc  ",
    "     c  c  c  c ",
    "                ",
    "                ",
])
unit(99, [  # foil: a fast hydrofoil boat
    "                ",
    "                ",
    "                ",
    "                ",
    "                ",
    "          RR    ",
    "         RFFR   ",
    "         RccR   ",
    "  RRRRRRRRRRRRRR",
    "  RFFFFFFFFFFFFR",
    "   RwwwwwwwwwwR ",
    "    RRRRRRRRRR  ",
    "    k   k   k   ",
    "  aaAaaAaaAaaAaa",
    "                ",
    "                ",
])
unit(100, [  # cruiser: a gunship with a bridge
    "                ",
    "                ",
    "                ",
    "           k    ",
    "          RRR   ",
    "         RFFFR  ",
    "       RRRFcFR  ",
    "       RFFFFFFR ",
    " RRRRRRRRRRRRRRR",
    " RFFFFFFFFFFFFFR",
    " RwwwwwwwwwwwwwR",
    "  RLLLLLLLLLLLR ",
    "   RRRRRRRRRRR  ",
    " aaAaaAaaAaaAaaA",
    "                ",
    "                ",
])
unit(101, [  # needlejet
    "                ",
    "                ",
    "                ",
    "          R     ",
    "         RFR    ",
    "         RcR    ",
    "        RFFFR   ",
    "  RRRRRRRFFFRRRRR",
    " RFFFFFFFFFFFFFFR",
    "  RRRRRRRFFFRRRR ",
    "        RFFFR   ",
    "       RRFFFRR  ",
    "      RFFRRRFFR ",
    "       RR   RR  ",
    "          o     ",
    "                ",
])
unit(102, [  # copter
    "                ",
    "                ",
    "      kkkkkkkkkk",
    "          k     ",
    "         RRRR   ",
    "        RcccFR  ",
    "  RRRRRRFFFFFFR ",
    " RFSSSSFFFFFFFR ",
    "  RR   RFFFFFR  ",
    "        RRRRR   ",
    "        k   k   ",
    "       kkkkkkk  ",
    "                ",
    "                ",
    "                ",
    "                ",
])
unit(103, [  # gravship: a saucer
    "                ",
    "                ",
    "                ",
    "                ",
    "                ",
    "         RRRR   ",
    "        RccccR  ",
    "     RRRRRRRRRRRR",
    "    RFFFFFFFFFFFFR",
    "   RFFyFFyFFyFFFFR",
    "    RSSSSSSSSSSSR",
    "     RRRRRRRRRRR ",
    "       c  c  c  ",
    "      c  c  c   ",
    "                ",
    "                ",
])
unit(104, [  # missile
    "                ",
    "                ",
    "                ",
    "                ",
    "                ",
    "                ",
    "   R        RR  ",
    "  RFRRRRRRRRRwwR ",
    " oRFFFFFFFFFFFFwR",
    " oRFFFFFFFFFFFFwR",
    "  RFRRRRRRRRRwwR ",
    "   R        RR  ",
    "                ",
    "                ",
    "                ",
    "                ",
])
unit(105, [  # former: a bulldozer
    "                ",
    "                ",
    "                ",
    "                ",
    "          RRRR  ",
    "          RccR  ",
    "      RRRRRFFFR ",
    "  M  RFFFFFFFFR ",
    " MM  RFFFFFFFFR ",
    " MMRRRFFFFFFFFR ",
    " MM  RSSSSSSSSR ",
    " MM  kkkkkkkkkk ",
    "  M kGGGGGGGGGGk",
    "     kkkkkkkkkk ",
    "                ",
    "                ",
])
unit(106, [  # colony pod: a domed habitat on runners
    "                ",
    "                ",
    "                ",
    "        RRRRR   ",
    "       RcccccR  ",
    "      RcwcccccR ",
    "      RcccccccR ",
    "    RRRRRRRRRRRR",
    "    RFFFFFFFFFFR",
    "    RFFFrFFrFFFR",
    "    RFFFFFFFFFFR",
    "    RSSSSSSSSSSR",
    "     kk      kk ",
    "    kkkkkkkkkkkk",
    "                ",
    "                ",
])
unit(107, [  # probe team: an agent with a scanner
    "                ",
    "                ",
    "          kkk   ",
    "         kkkkk  ",
    "          sss   ",
    "          sss   ",
    "         kkkkk  ",
    "        kkFFFkk ",
    "       c kFFFk k",
    "      cck kkk  s",
    "       c  kkk   ",
    "          k k   ",
    "          k k   ",
    "          k k   ",
    "         kk kk  ",
    "                ",
])
unit(108, [  # supply crawler
    "                ",
    "                ",
    "                ",
    "                ",
    "       ooooo    ",
    "       oyyyo    ",
    "       ooooo RR ",
    "    RRRRRRRRRcR ",
    "    RFFFFFFFFFFR",
    "    RFFFFFFFFFFR",
    "    RSSSSSSSSSSR",
    "    kkkkkkkkkkkk",
    "   kGkGkGkGkGkGk",
    "    kkkkkkkkkkkk",
    "                ",
    "                ",
])
unit(109, [  # transport: a ship with cargo
    "                ",
    "                ",
    "                ",
    "                ",
    "      ooo ooo   ",
    "      oyo oyo RR",
    "      ooo oooRcR",
    "  RRRRRRRRRRRRRR",
    "  RFFFFFFFFFFFFR",
    "  RwwwwwwwwwwwwR",
    "   RLLLLLLLLLLR ",
    "    RRRRRRRRRR  ",
    "                ",
    "  aaAaaAaaAaaAaa",
    "                ",
    "                ",
])
unit(158, [  # sea colony pod: a hull carrying the colony dome
    "                ",
    "                ",
    "                ",
    "        RRRRR   ",
    "       RcccccR  ",
    "      RcwcccccR ",
    "      RcccccccR ",
    "  RRRRRRRRRRRRRR",
    "  RFFFFFFFFFFFFR",
    "  RwwwwwwwwwwwwR",
    "   RLLLLLLLLLLR ",
    "    RRRRRRRRRR  ",
    "                ",
    "  aaAaaAaaAaaAaa",
    "                ",
    "                ",
])
unit(110, [  # sea former: a boat with a crane
    "                ",
    "                ",
    "        MMMMMMM ",
    "        M     M ",
    "        M     k ",
    "        M    kkk",
    "        M  RR   ",
    "  RRRRRRMRRRcRRR",
    "  RFFFFFFFFFFFFR",
    "  RwwwwwwwwwwwwR",
    "   RLLLLLLLLLLR ",
    "    RRRRRRRRRR  ",
    "                ",
    "  aaAaaAaaAaaAaa",
    "                ",
    "                ",
])
# (the alien artifact, 111, is drawn after the fungal tower: the old tower recoloured)
unit(112, [  # mind worms
    "                ",
    "                ",
    "                ",
    "        PPP     ",
    "       PqqpP    ",
    "      Pqp PpP   ",
    "      Pp   PpP  ",
    "       Pp PqpP  ",
    "  PPP   PPqpP   ",
    " PqqpP  PqpP    ",
    " Pp kpPPqpP  PP ",
    "  Pp PqqpP  PqpP",
    "   PPpppPPPPqpP ",
    "    PPPPPpppPP  ",
    "        PPPPP   ",
    "                ",
])
unit(113, [  # isle of the deep
    "                ",
    "                ",
    "                ",
    "                ",
    "        e  e    ",
    "       eEeeEe   ",
    "     PPPPPPPPP  ",
    "    PpppqpppppP ",
    "   PpqppppkpqppP",
    "   PppppppppppP ",
    "    PPPPPPPPPP  ",
    "  aaAaaAaaAaaAaa",
    "                ",
    "                ",
    "                ",
    "                ",
])
unit(114, [  # locusts of Chiron
    "                ",
    "                ",
    "        q   q   ",
    "       qPq qPq  ",
    "        P   P   ",
    "  q        q    ",
    " qPq  q   qPq   ",
    "  P  qPq   P  q ",
    "      P      qPq",
    "    q    q    P ",
    "   qPq  qPq     ",
    "    P    P   q  ",
    "      q     qPq ",
    "     qPq     P  ",
    "      P         ",
    "                ",
])
unit(115, [  # sealurk
    "                ",
    "                ",
    "                ",
    "           PPP  ",
    "          PqqkP ",
    "          PpppPP",
    "         PpP  P ",
    "   PPP   PpP    ",
    "  PqqpP PpP     ",
    "  P  PpPpP      ",
    "      PpP       ",
    "  aaAaaAaaAaaAaa",
    "                ",
    "                ",
    "                ",
    "                ",
])
unit(116, [  # spore launcher
    "                ",
    "                ",
    "                ",
    "                ",
    "            qq  ",
    "           qPPq ",
    "          PppP  ",
    "     PPP PppP   ",
    "    PqqpPppP    ",
    "   PqpppppP     ",
    "   PpppppppP    ",
    "    PpPPPpP     ",
    "    PP   PP     ",
    "                ",
    "                ",
    "                ",
])
OLD_TOWER = [  # a fungus spire; recoloured cyan it is the alien artifact
    "                ",
    "         PP     ",
    "        PqpP    ",
    "        PppP    ",
    "       PqpppP   ",
    "        PppP    ",
    "        PqpP    ",
    "       PqpppP   ",
    "       PpppkP   ",
    "      PqpppppP  ",
    "      PpppppkP  ",
    "     PqpppppppP ",
    "     PpppppppkP ",
    "    PPPPPPPPPPPP",
    "                ",
    "                ",
]
unit(111, [r.translate(str.maketrans('Ppq', 'Ccw')) for r in OLD_TOWER])
unit(117, [  # fungal tower: a fungus keep with an orange crenellated top
    "                ",
    "      dd dd dd  ",
    "      Oo Oo Oo  ",
    "      OooOooOo  ",
    "      oooooooo  ",
    "      dddddddd  ",
    "      PqpppppP  ",
    "      PqppkppP  ",
    "      PqppkppP  ",
    "      PqpppppP  ",
    "     PqpppppppP ",
    "     PqppppppkP ",
    "    PqpppppppkP ",
    "    PPPPPPPPPPPP",
    "                ",
    "                ",
])
unit(118, [  # battle ogre
    "                ",
    "                ",
    "          RRRR  ",
    "          RccR  ",
    "        RRRRRRRR",
    "       RFFFFFFFFR",
    "       RFRFFFFRFR",
    "       RFRFFFFRFR",
    "       kkRFFFFRkk",
    "         RSSSSR ",
    "         RF  FR ",
    "         RF  FR ",
    "        RFF  FFR",
    "        kkk  kkk",
    "                ",
    "                ",
])
for i in list(range(119, 128)):
    put(i, Cell(T))


# ---- unit modules -------------------------------------------------------------------------------
# Drawn over a unit's chassis by maptopdown.cpp from its design (MODDING.md 5.1): the weapon at the
# chassis' mount point, an armour badge at the bottom right, up to two ability badges at the bottom
# left. Each cell also holds the large picture the design workshop shows.

def badge(c, x0, y0, rows, key):
    for v, row in enumerate(rows):
        for u, ch in enumerate(row):
            if ch not in ' .':
                c.set(x0 + u, y0 + v, key[ch])


def magnify(c, x0, y0, rows, key, k=2):
    for v, row in enumerate(rows):
        for u, ch in enumerate(row):
            if ch not in ' .':
                for dy in range(k):
                    for dx in range(k):
                        c.set(x0 + u * k + dx, y0 + v * k + dy, key[ch])


# Weapons, pointing right (muzzle at the right): rows 0-3, cols 8-15; mirrored at cols 0-7 for
# chassis that face left; the large picture (twice the size) in rows 6-13.
WEAPONS = {
    88: ["        ", "bbGGGGGk", "bk k    ", "        "],  # gun: a rifle, wooden stock and grip
    89: ["        ", "kGGggggg", "kGGGGGGk", "        "],  # cannon (heavy projectile)
    90: ["   kk   ", "kMMrrwr.", "   kk   ", "        "],  # laser: a red emitter and its beam
    91: ["    kk  ", "kMMMccwc", "kMMMccwc", "    kk  "],  # heavy beam
    92: ["kMmmmrw ", "kMMMMMk ", "kMmmmrw ", "        "],  # missile launcher
    93: ["  kuuk  ", "  uqqu  ", "  uqqu  ", "  kuuk  "],  # psi
    94: ["        ", "kMMuquqk", "  u u u ", "        "],  # resonance
    95: ["        ", "  kykykr", "  kykykr", "        "],  # warhead (missile payloads)
}
for index, rows in WEAPONS.items():
    c = Cell(T, 300 + index)
    badge(c, 8, 0, rows, UKEY)
    badge(c, 0, 0, [r[::-1] for r in rows], UKEY)
    magnify(c, 0, 6, rows, UKEY)
    put(index, c)

# Armour: a 5 x 6 shield, rows 0-5 cols 0-4; large (twice the size) at cols 5-14, rows 2-13.
SHIELD = ["kkkkk", "kxXxk", "kxXxk", "kxXxk", " kxk ", "  k  "]
for index, (light, dark) in {43: ('grey_l', 'grey'), 44: ('cyan', 'cyan_d'), 45: ('yellow', 'orange'),
                             46: ('fung_l', 'purple'), 47: ('cyan', 'purple')}.items():
    c = Cell(T, 300 + index)
    key = {'k': 'black', 'x': light, 'X': dark}
    badge(c, 0, 0, SHIELD, key)
    magnify(c, 5, 2, SHIELD, key)
    put(index, c)

# Reactors (the workshop only): a core and an orbit.
for i, (core, ring) in enumerate((('leaf_l', 'grey_l'), ('glow', 'yellow'), ('cyan', 'white'),
                                  ('purple', 'fung_l'))):
    c = Cell(T, 310 + i)
    for y in range(CELL):
        for x in range(CELL):
            dx, dy = x - 7.5, y - 7.5
            e = (dx / 7) ** 2 + (dy / 3.2) ** 2
            if 0.75 <= e <= 1.15:
                c.set(x, y, ring)
            if dx * dx + dy * dy <= 7:
                c.set(x, y, core if dx * dx + dy * dy > 2 else 'white')
    c.outline('black')
    put(119 + i, c)

# Abilities (ABL_ID order): a 3 x 3 glyph on a black 5 x 5 badge, at the cell's top left.
ABILITIES = [
    ('y', "yyy .y. .y."), ('c', "c.. cc. ccc"), ('g', ".g. ggg g.g"), ('a', "... a.a .a."),
    ('w', "www w.w .w."), ('r', ".r. rrr r.r"), ('a', "aaa a.a aaa"), ('m', "... mmm m.m"),
    ('r', "r.r r.r rrr"), ('y', "y.. .y. ..y"), ('c', ".c. c.c ..."), ('q', "q.q qqq .q."),
    ('y', ".y. yyy yyy"), ('e', "e.e .e. e.e"), ('y', "y.y .y. ..."), ('o', ".o. o.o o.."),
    ('e', ".e. eee .e."), ('c', "c.c c.c c.c"), ('u', "uuu u.u uu."), ('m', "mmm mmm m.m"),
    ('e', ".e. e.e eee"), ('w', ".w. www .w."), ('y', "y.y yyy y.y"), ('g', "ggg .g. ggg"),
    ('c', "cc. .c. .cc"), ('u', "uuu ... uuu"), ('a', ".a. aaa .a."), ('o', ".o. ooo ooo"),
    ('w', "w.w ... w.w"),
]
for i, (col, glyph) in enumerate(ABILITIES):
    c = Cell(T, 320 + i)
    c.rect(0, 0, 4, 4, 'black')
    badge(c, 1, 1, glyph.split(), UKEY)
    put(123 + i if i < 5 else 134 + i - 5, c)

# ---- bases --------------------------------------------------------------------------------------
# The population box (top-left) is drawn by the game.


def dome(c, cx, cy, r):
    """A habitat dome in the faction's colour, lit from the top-left, with a window band."""
    for y in range(CELL):
        for x in range(CELL):
            dx, dy = x - cx, y - cy
            if dy <= 0 and dx * dx + dy * dy <= r * r + r * 0.6:
                c.set(x, y, SHADOW if dx > r // 2 else FILL)
    c.set(cx - r // 2, cy - r + 1, 'white')
    if r >= 3:
        c.hline(cx - r + 1, cx + r - 1, cy - 1, 'cyan')
        for x in range(cx - r + 2, cx + r - 1, 2):
            c.set(x, cy - 1, 'cyan_d')


def tower(c, x0, x1, top, bottom):
    c.rect(x0, top, x1, bottom, FILL)
    c.vline(x1, top, bottom, SHADOW)
    for y in range(top + 1, bottom, 2):
        c.set(x0 + (x1 - x0) // 2, y, 'yellow')
    c.set(x0 + (x1 - x0) // 2, top - 1, 'black')


def settlement(index, plate, domes, towers, sea=False):
    c = Cell(T, 300 + index)
    x0, y0, x1, y1 = plate
    if sea:
        for x in range(x0 + 1, x1, 4):  # stilts into the water
            c.vline(x, y1 + 1, 14, 'metal_d')
        c.hline(0, 15, 14, 'sea_l')
        c.hline(0, 15, 15, 'shelf_l')
        for x in range(0, 16, 4):
            c.set(x + 1, 14, 'wave')
    c.rect(x0, y0, x1, y1, 'metal_l' if sea else 'grey_l')
    c.hline(x0, x1, y1, 'metal')
    for x in range(x0 + 2, x1 - 1, 3):
        c.set(x, y0 + 1, 'grey')
    for t in towers:
        tower(c, *t)
    for d in domes:
        dome(c, *d)
    c.outline('black')
    put(index, c)


settlement(128, (2, 10, 14, 13), [(8, 10, 4), (13, 11, 2)], [])
settlement(129, (1, 9, 15, 13), [(5, 10, 4), (12, 10, 3)], [(8, 9, 3, 9)])
settlement(130, (0, 9, 15, 14), [(4, 11, 4), (12, 11, 3)], [(7, 8, 1, 10), (10, 11, 3, 9), (1, 2, 5, 9)])
settlement(131, (1, 9, 14, 10), [(7, 9, 4)], [], True)
settlement(132, (0, 9, 15, 10), [(5, 9, 4), (12, 9, 3)], [(8, 9, 3, 8)], True)
settlement(133, (0, 9, 15, 10), [(4, 9, 4), (12, 9, 3)], [(7, 8, 1, 8), (10, 11, 3, 8)], True)

# ---- pixel font (3x5, at the top-left of its cell) ---------------------------------------------

FONT = {
    '0': "xxx x.x x.x x.x xxx", '1': ".x. xx. .x. .x. xxx", '2': "xxx ..x xxx x.. xxx",
    '3': "xxx ..x .xx ..x xxx", '4': "x.x x.x xxx ..x ..x", '5': "xxx x.. xxx ..x xxx",
    '6': "xxx x.. xxx x.x xxx", '7': "xxx ..x .x. .x. .x.", '8': "xxx x.x xxx x.x xxx",
    '9': "xxx x.x xxx ..x xxx", 'A': ".x. x.x xxx x.x x.x", 'B': "xx. x.x xx. x.x xx.",
    'C': ".xx x.. x.. x.. .xx", 'D': "xx. x.x x.x x.x xx.", 'E': "xxx x.. xx. x.. xxx",
    'F': "xxx x.. xx. x.. x..", 'G': ".xx x.. x.x x.x .xx", 'H': "x.x x.x xxx x.x x.x",
    'I': "xxx .x. .x. .x. xxx", 'J': "..x ..x ..x x.x .x.", 'K': "x.x x.x xx. x.x x.x",
    'L': "x.. x.. x.. x.. xxx", 'M': "x.x xxx xxx x.x x.x", 'N': "xx. x.x x.x x.x x.x",
    'O': ".x. x.x x.x x.x .x.", 'P': "xx. x.x xx. x.. x..", 'Q': ".x. x.x x.x xx. .xx",
    'R': "xx. x.x xx. x.x x.x", 'S': ".xx x.. .x. ..x xx.", 'T': "xxx .x. .x. .x. .x.",
    'U': "x.x x.x x.x x.x xxx", 'V': "x.x x.x x.x x.x .x.", 'W': "x.x x.x xxx xxx x.x",
    'X': "x.x x.x .x. x.x x.x", 'Y': "x.x x.x .x. .x. .x.", 'Z': "xxx ..x .x. x.. xxx",
    '-': "... ... xxx ... ...", '*': "x.x .x. xxx .x. x.x", '/': "..x ..x .x. x.. x..",
}
for k, ch in enumerate("0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ-*/"):
    c = Cell(T)
    for y, row in enumerate(FONT[ch].split()):
        for x, bit in enumerate(row):
            if bit == 'x':
                c.set(x, y, 'black')
    put(160 + k, c)
for i in range(160 + 39, COLUMNS * ROWS):
    put(i, Cell(T))

# ---- the sheet ----------------------------------------------------------------------------------


def build():
    img = Image.new('P', (COLUMNS * CELL, ROWS * CELL), T)
    img.putpalette(pal())
    for i in range(COLUMNS * ROWS):
        c = SHEET.get(i, Cell(T))
        x0, y0 = (i % COLUMNS) * CELL, (i // COLUMNS) * CELL
        for y in range(CELL):
            for x in range(CELL):
                img.putpixel((x0 + x, y0 + y), c.p[y][x])
    return img


def main():
    img = build()
    out = Path(__file__).with_name('tiles.pcx')
    img.save(out)
    print(f'wrote {out} ({img.width}x{img.height}, {len(SHEET)} cells)')
    import font
    import ui
    print('wrote ' + ', '.join(ui.build_all(out.parent) + font.build_all(out.parent)))
    if '--preview' in sys.argv:
        dest = sys.argv[sys.argv.index('--preview') + 1]
        rgb = img.convert('RGB')
        mask = img.point(lambda v: 0 if v == T else 255).convert('L')
        bg = Image.new('RGB', img.size, (96, 96, 96))
        bg.paste(rgb, (0, 0), mask)
        bg.resize((img.width * 4, img.height * 4), Image.NEAREST).save(dest)


if __name__ == '__main__':
    main()
