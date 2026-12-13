"""Draws the Classic Tiles mod's interface art: the main screen's console, its buttons, and the box
and button art of popups, menus and panes.

The look follows the game's own interface (a mottled gunmetal console, dark navy panes, red / orange / blue bars), redrawn as low-colour 16-bit-era pixel art to match the map:
every art pixel is a 2x2 block of screen pixels, surfaces are ordered-dithered, edges are 1-pixel
bevels. Every pixel is drawn here from code.

Called by generate.py. The files replace game art of the same name and size (mod.ini:
[art] palette=sheet): palette index 255 is transparent and 254 keeps the pixel of the original
file, so a sheet that is only partly restyled (interface.pcx, console_x2_a.pcx, menu.pcx) keeps the
game's icons and pictures. The cut positions are those of the game's code (src/ui/popup.cpp,
console_frame.cpp, slide.cpp, menu.cpp).
"""
import math
from pathlib import Path

from PIL import Image

KEEP, CLEAR = 'keep', 'clear'
K = 2  # screen pixels per art pixel

C = {
    # gunmetal, from the outline to the highlight, and its rusty mottling
    'm0': (12, 18, 16), 'm1': (36, 48, 42), 'm2': (60, 76, 66), 'm3': (88, 106, 90), 'm4': (134, 152, 128),
    'mr': (82, 74, 50), 'mr2': (112, 96, 60),
    # navy panes and their blue lines
    'n0': (4, 8, 18), 'n1': (12, 20, 38), 'n2': (22, 36, 62),
    'b1': (36, 64, 104), 'b2': (70, 120, 170), 'b3': (150, 196, 230),
    # teal caption backs, cyan lamps
    't0': (10, 34, 40), 't1': (18, 54, 62), 'c1': (40, 150, 160), 'c2': (150, 240, 236),
    # menu rows
    'p0': (18, 30, 56), 'p1': (34, 54, 92), 'p2': (64, 98, 150), 'pm': (88, 124, 180), 'p3': (120, 160, 210),
    # bars and tabs
    'red_d': (80, 14, 10), 'red': (150, 32, 20), 'red_l': (220, 80, 48),
    'org_d': (100, 44, 8), 'org': (196, 100, 20), 'org_l': (248, 168, 64),
    'grn_d': (22, 50, 22), 'grn': (56, 104, 40), 'grn_l': (120, 170, 70),
    'gry_d': (54, 58, 58), 'gry': (150, 156, 152), 'gry_l': (216, 222, 214),
    'black': (0, 0, 0),
    # mouse cursors
    'skn': (220, 160, 120), 'skn_d': (160, 100, 70), 'olv': (196, 190, 90),
    'skn_l': (240, 196, 156), 'hair_k': (34, 26, 20), 'pur': (120, 70, 150), 'alien': (150, 210, 200),
    'alien_d': (80, 150, 150),
    'yel': (248, 220, 56), 'yel_d': (204, 140, 24), 'brn': (92, 56, 24), 'wht': (240, 240, 232),
    # citizens
    'vis': (110, 230, 90), 'pale': (186, 214, 226), 'pale_d': (120, 160, 180), 'cream': (244, 232, 200),
}

BAYER = [[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]


class Art:
    """An image of colour names, CLEAR or KEEP."""

    def __init__(self, w, h, fill=CLEAR):
        self.w, self.h = w, h
        self.p = [[fill] * w for _ in range(h)]

    def set(self, x, y, c):
        if 0 <= x < self.w and 0 <= y < self.h:
            self.p[y][x] = c

    def get(self, x, y):
        return self.p[y][x] if 0 <= x < self.w and 0 <= y < self.h else CLEAR

    def rect(self, x0, y0, x1, y1, c):
        """Fills x0..x1-1, y0..y1-1 (screen pixels)."""
        for y in range(max(0, y0), min(self.h, y1)):
            row = self.p[y]
            for x in range(max(0, x0), min(self.w, x1)):
                row[x] = c

    def dot(self, ax, ay, c):
        """One art pixel on the global 2x2 grid."""
        self.rect(ax * K, ay * K, ax * K + K, ay * K + K, c)

    def save(self, path):
        names = sorted({c for row in self.p for c in row if c not in (KEEP, CLEAR)})
        assert len(names) <= 254
        index = {n: i for i, n in enumerate(names)}
        index[KEEP], index[CLEAR] = 254, 255
        img = Image.new('P', (self.w, self.h), 255)
        pal = []
        for n in names:
            pal += C[n]
        pal += [0, 0, 0] * (256 - len(names))
        pal[254 * 3:256 * 3] = [255, 0, 255, 255, 0, 255]
        img.putpalette(pal)
        img.putdata([index[c] for row in self.p for c in row])
        img.save(path)
        return img


def dither(ax, ay, amount):
    """True for a fraction `amount` (0..1) of art pixels, in a 4x4 ordered pattern."""
    return BAYER[ay % 4][ax % 4] < amount * 16


def metal_at(ax, ay, seed=0):
    """The console's mottled gunmetal at art pixel (ax, ay)."""
    v = (math.sin(ax * 0.21 + ay * 0.13 + seed) + math.sin(ax * 0.057 - ay * 0.19 + 1.3 + seed * 2)
         + 0.6 * math.sin(ax * 0.71 + ay * 0.47 + seed * 3)) / 2.6
    if v > 0.25 and dither(ax, ay, min(1.0, (v - 0.25) * 2.5)):
        return 'm3'
    if v < -0.35 and dither(ax, ay, min(1.0, (-v - 0.35) * 2.0)):
        return 'mr' if v > -0.6 or not dither(ax + 1, ay + 2, 0.4) else 'mr2'
    return 'm2'


# ---- shapes on the art grid -----------------------------------------------------------------------


class Shape:
    """A set of art pixels, drawn as one bevelled gunmetal piece: a dark outline, a light edge
    facing up and left, a dark one facing down and right, and the mottled metal inside."""

    def __init__(self):
        self.cells = set()

    def rect(self, ax0, ay0, ax1, ay1):
        for ay in range(ay0, ay1):
            for ax in range(ax0, ax1):
                self.cells.add((ax, ay))
        return self

    def cut(self, ax0, ay0, ax1, ay1):
        for ay in range(ay0, ay1):
            for ax in range(ax0, ax1):
                self.cells.discard((ax, ay))
        return self

    def draw(self, a, seed=0, outline='m0', light='m4', dark='m1', fill=None):
        cells = self.cells
        for (ax, ay) in cells:
            out = lambda dx, dy: (ax + dx, ay + dy) not in cells
            if out(1, 0) or out(-1, 0) or out(0, 1) or out(0, -1):
                c = outline
            elif out(0, -2) or out(-2, 0):
                c = light
            elif out(0, 2) or out(2, 0):
                c = dark
            else:
                c = fill or metal_at(ax, ay, seed)
            a.dot(ax, ay, c)


def rivet(a, ax, ay):
    a.dot(ax, ay, 'm4')
    a.dot(ax + 1, ay, 'm3')
    a.dot(ax, ay + 1, 'm3')
    a.dot(ax + 1, ay + 1, 'm0')


def recess(a, ax0, ay0, ax1, ay1, inside='n0'):
    """A dark slot sunk into the metal: shadow above and left, light below and right."""
    for ax in range(ax0, ax1):
        a.dot(ax, ay0, 'm0')
        a.dot(ax, ay1 - 1, 'm4')
    for ay in range(ay0, ay1):
        a.dot(ax0, ay, 'm0')
        a.dot(ax1 - 1, ay, 'm4')
    for ay in range(ay0 + 1, ay1 - 1):
        for ax in range(ax0 + 1, ax1 - 1):
            a.dot(ax, ay, inside)


def lamp(a, ax, ay, n):
    for i in range(n):
        a.dot(ax + i, ay, 'c2' if i in (0, n - 1) else 'c1')


def mix(base, line):
    """The game's scanlined surfaces as one solid colour: the base darkened halfway to its line."""
    name = base + '/' + line
    C.setdefault(name, tuple((p + q) // 2 for p, q in zip(C[base], C[line])))
    return name


def scanlines(a, x0, y0, x1, y1, base, line, oy=0):
    """What the game draws as a fill with a darker line every other row, as one solid colour."""
    a.rect(x0, y0, x1, y1, mix(base, line))


# ---- the main interface console (console2_A.pcx, console_A.pcx) ------------------------------------


def console(w):
    """Opaque where the game's console is: housings at both top corners holding the MENU and
    COMMLINK buttons, clamps and a rail along the top, the beam, the surround of the info pane and
    the screen's sides and bottom. The panes stay transparent (the game fills them with box 9)."""
    a = Art(w, 257)
    aw = w // K
    wide = w == 1024
    # Art-pixel geometry (screen / 2).
    info = (122, 28, 390, 95) if wide else (122, 28, 279, 94)
    opening = (130, 33, 382, 86) if wide else (131, 33, 270, 86)
    strip = (384, 94, 390, 126) if wide else (272, 94, 279, 126)

    # Top housings: a stepped slope on the inner side.
    for side in (0, 1):
        s = Shape()
        for ay in range(1, 23):
            reach = 70 + max(0, ay - 5) // 2 * 1 + (4 if ay > 14 else 0)
            x0, x1 = (0, reach) if side == 0 else (aw - reach, aw)
            s.rect(x0, ay, x1, ay + 1)
        s.draw(a, seed=side * 5)
        # The button slot, rivets and lamps.
        if side == 0:
            recess(a, 4, 8, 61, 19)
            for rx in (2, 64):
                rivet(a, rx, 4)
            lamp(a, 20, 4, 12)
        else:
            recess(a, aw - 61, 9, aw - 4, 20)
            for rx in (aw - 4, aw - 66):
                rivet(a, rx, 4)
            lamp(a, aw - 32, 4, 12)
    # Clamps on the beam.
    for cx in ((89, 108) if wide else (88, 105)), ((aw - 108, aw - 89) if wide else (aw - 105, aw - 88)):
        s = Shape().rect(cx[0] + 2, 10, cx[1] - 2, 23).rect(cx[0], 14, cx[1], 23)
        s.draw(a, seed=7)
        recess(a, cx[0] + 4, 15, cx[1] - 4, 19, 'n0')
        a.dot(cx[0] + 5, 16, 'c1')
    # The rail with its posts and the centre handle.
    r0, r1 = (141, 371) if wide else (139, 261)
    Shape().rect(r0, 17, r1, 23).draw(a, seed=3, fill='m2')
    mid = (r0 + r1) // 2
    posts = (r0 + 2, r0 + 24, r1 - 34, r1 - 12)
    for px in posts:
        Shape().rect(px, 14, px + 10, 23).draw(a, seed=4)
        rivet(a, px + 4, 17)
    h = Shape().rect(mid - 18, 18, mid + 18, 23).rect(mid - 14, 15, mid + 14, 18).cut(mid - 10, 18, mid + 10, 20)
    h.draw(a, seed=9)
    # Beam, sides, bottom.
    Shape().rect(0, 22, aw, 29).draw(a, seed=1)
    for rx in range(6, aw - 6, 40):
        rivet(a, rx, 24)
    Shape().rect(0, 28, 3, 129).draw(a, seed=2)
    Shape().rect(aw - 3, 28, aw, 129).draw(a, seed=2)
    Shape().rect(0, 125, aw, 129).draw(a, seed=6)
    # The info pane's surround, with its opening and the strip right of the stack row.
    s = Shape().rect(*info).rect(*strip).cut(*opening)
    s.draw(a, seed=8)
    for ax in range(opening[0] - 1, opening[2] + 1):
        a.dot(ax, opening[1] - 1, 'm0')
        a.dot(ax, opening[3], 'm4')
    for ay in range(opening[1] - 1, opening[3] + 1):
        a.dot(opening[0] - 1, ay, 'm0')
        a.dot(opening[2], ay, 'm4')
    a.rect(opening[0] * K, opening[1] * K, opening[2] * K, opening[3] * K, CLEAR)
    # A coiled cable down the surround's left side.
    for k in range(8):
        y = 24 + k * 3
        for ax, c in ((120, 'm0'), (121, 'b1'), (122, 'b2'), (123, 'b1'), (124, 'm0')):
            a.dot(ax, y, c)
        a.dot(121, y + 1, 'm0')
        a.dot(123, y + 1, 'n0')
    # Keep the pane edges exact: the game's panes start right at these columns and rows.
    return a


# ---- interface.pcx: boxes, the large popup frame, button bars --------------------------------------


def box_cell(a, x0, y0, kind, fill, line, round_corners=True):
    """One 38x38 box cell (popup.cpp's cuts: 6-pixel corners and edges around a 24x24 centre).
    Edges tile along their length, so nothing changes along them."""
    s = 38
    if kind == 'outline':
        a.rect(x0, y0, x0 + s, y0 + s, CLEAR)
    else:
        a.rect(x0, y0, x0 + s, y0 + s, fill)
        if kind == 'panel':
            scanlines(a, x0 + 2, y0 + 2, x0 + s - 2, y0 + s - 2, fill, 'n0', oy=y0)
        elif kind == 'flat':
            a.rect(x0 + 2, y0 + 2, x0 + s - 2, y0 + 4, line[2])  # a lighter top
            a.rect(x0 + 2, y0 + s - 4, x0 + s - 2, y0 + s - 2, line[3])
    outer, bright = line[0], line[1]
    a.rect(x0, y0, x0 + s, y0 + 2, outer)
    a.rect(x0, y0 + s - 2, x0 + s, y0 + s, outer)
    a.rect(x0, y0, x0 + 2, y0 + s, outer)
    a.rect(x0 + s - 2, y0, x0 + s, y0 + s, outer)
    a.rect(x0 + 2, y0 + 2, x0 + s - 2, y0 + 4, bright) if kind != 'flat' else None
    if kind != 'flat':
        a.rect(x0 + 2, y0 + 2, x0 + 4, y0 + s - 2, bright)
        a.rect(x0 + 2, y0 + s - 4, x0 + s - 2, y0 + s - 2, line[2])
        a.rect(x0 + s - 4, y0 + 2, x0 + s - 2, y0 + s - 2, line[2])
    if round_corners:
        for cx, cy in ((x0, y0), (x0 + s - 2, y0), (x0, y0 + s - 2), (x0 + s - 2, y0 + s - 2)):
            a.rect(cx, cy, cx + 2, cy + 2, CLEAR)


NAVY = ('panel', 'n1', ('n0', 'b2', 'b1'))
OUTLINE = ('outline', None, ('n0', 'b2', 'b1'))
METAL_OUTLINE = ('outline', None, ('m0', 'm4', 'm1'))


def flat(face, light, dark):
    return ('flat', face, ('n0', light, light, dark))


# Per box row (popup.cpp: 17 rows of three, cells 0x27 apart from (1, 0xE5)).
BOX_ROWS = [
    [NAVY] * 3,  # 0: boxes with misc
    [OUTLINE] * 3,  # 1: outlines of several boxes
    [('panel', 'n1', ('n0', 'c1', 't0'))] * 3,  # 2: caption boxes
    [NAVY] * 3,  # 3: boxes with square corners (box 9: the main panes' background)
    [METAL_OUTLINE] * 3,  # 4: around the governor buttons
    [OUTLINE] * 3,  # 5: square enclosure (base window terrain)
    [NAVY] * 3,  # 6: main interface misc box
    [METAL_OUTLINE] * 3,  # 7: main interface enclosure
    [NAVY] * 3,  # 8: main interface back boxes
    [flat('p2', 'p3', 'p1'), flat('pm', 'p3', 'p2'), flat('p3', 'b3', 'p2')],  # 9: popup item backs
    [flat('red', 'red_l', 'red_d'), flat('grn', 'grn_l', 'grn_d'), flat('org', 'org_l', 'org_d')],  # 10: council
    [NAVY] * 3,  # 11: 3D interface outline
    [flat('grn', 'grn_l', 'grn_d')] * 2 + [flat('grn_d', 'grn', 'n0')],  # 12: explore
    [flat('gry', 'gry_l', 'gry_d')] * 2 + [flat('gry_d', 'gry', 'n0')],  # 13: discover
    [flat('org', 'org_l', 'org_d')] * 2 + [flat('org_d', 'org', 'n0')],  # 14: build
    [flat('red', 'red_l', 'red_d')] * 2 + [flat('red_d', 'red', 'n0')],  # 15: conquer
    [flat('grn_d', 'grn', 'n0'), flat('grn', 'grn_l', 'grn_d'), flat('grn_l', 'gry_l', 'grn')],  # 16
]


def large_frame(a, x0, y0):
    """The tutorial / interface popups' frame: 3 x 3 cells of 61 x 44, 62 / 45 apart. The edges
    are tiled, so the metal frame has no texture along them, and the inside is solid navy."""
    W, H = 61 * 3, 44 * 3
    big = Art(W, H)
    scanlines(big, 0, 0, W, H, 'n1', 'n0')
    bands = ['m0', 'm4', 'm3', 'm2', 'm1', 'm0']  # 2 pixels each: a 12-pixel metal frame
    for i, c in enumerate(bands):
        lo = {'m4': 'm1', 'm3': 'm2'}.get(c, c)
        t = i * 2
        big.rect(t, t, W - t, t + 2, c)
        big.rect(t, t, t + 2, H - t, c)
        big.rect(t, H - t - 2, W - t, H - t, lo)
        big.rect(W - t - 2, t, W - t, H - t, lo)
    # The inner blue line, and bolts at the corners.
    t = 12
    big.rect(t, t, W - t, t + 2, 'b2')
    big.rect(t, t, t + 2, H - t, 'b2')
    big.rect(t, H - t - 2, W - t, H - t, 'b1')
    big.rect(W - t - 2, t, W - t, H - t, 'b1')
    for cx, cy in ((2, 2), (W - 10, 2), (2, H - 10), (W - 10, H - 10)):
        big.rect(cx, cy, cx + 8, cy + 8, 'm3')
        big.rect(cx, cy, cx + 8, cy + 2, 'm4')
        big.rect(cx, cy, cx + 2, cy + 8, 'm4')
        big.rect(cx, cy + 6, cx + 8, cy + 8, 'm1')
        big.rect(cx + 6, cy, cx + 8, cy + 8, 'm1')
        big.rect(cx + 3, cy + 3, cx + 5, cy + 5, 'c1')
    for j in range(3):
        for i in range(3):
            for y in range(44):
                for x in range(61):
                    a.set(x0 + i * 62 + x, y0 + j * 45 + y, big.p[j * 44 + y][i * 61 + x])


def bar(a, x0, x1, y, h, face, light, dark, line, pressed=False):
    """A bar, the game's stripes as one solid darker colour, with a 2-pixel bevel."""
    hi, lo = (dark, light) if pressed else (light, dark)
    for yy in range(y, y + h):
        a.rect(x0, yy, x1, yy + 1, mix(face, line))
    a.rect(x0, y, x1, y + 1, 'n0')
    a.rect(x0, y + h - 1, x1, y + h, 'n0')
    a.rect(x0, y + 1, x1, y + 3, hi)
    a.rect(x0, y + h - 3, x1, y + h - 1, lo)


# The bars' rows keep the game's lightness: in each group of three the first is the darkest, and
# the light blue last row carries black text (the base window's selected tabs).
BARS = [('red_d', 'red', 'n0'), ('red', 'red_l', 'red_d'), ('red_l', 'org_l', 'red'),
        ('org_d', 'org', 'n0'), ('org', 'org_l', 'org_d'), ('org_l', 'gry_l', 'org'),
        ('p2', 'p3', 'p1'), ('pm', 'b3', 'p2'), ('p3', 'b3', 'p2')]


def icons(a):
    """The base window's small buttons and bar textures (basewin.cpp's extracts), as 2x2 art."""

    def blk(x0, y0, w, h, fn):
        # fn(u, v) -> colour or None for each art pixel of a w x h (screen pixels) element; an odd
        # last column or row repeats the one before it.
        for y in range(h):
            for x in range(w):
                c = fn(min(x // 2, (w - 1) // 2 - (1 if w % 2 and x == w - 1 else 0)) if False else x // 2,
                       y // 2)
                if c:
                    a.set(x0 + x, y0 + y, c)

    for i, (face, tri) in enumerate((('red_d', 'n0'), ('red', 'red_d'), ('red_l', 'red_d'))):
        # production drop-down: a down-pointing triangle
        def dd(u, v, face=face, tri=tri):
            if u in (0, 9) or v in (0, 9):
                return 'n0'
            if 3 <= v <= 6 and abs(u - 4.5) <= 6.5 - v - 0.5:
                return tri
            return face
        blk(0xF7, 1 + 0x15 * i, 20, 20, dd)
    for i, face in enumerate(('p1', 'p2', 'p3')):
        # the psych / support bar-chart button
        def chart(u, v, face=face):
            if u in (0, 10) or v in (0, 9):
                return 'n0'
            for bu, top in ((3, 5), (5, 2), (7, 4)):
                if u == bu and top <= v <= 7:
                    return 'n1'
            return face
        blk(0x10C, 1 + 0x15 * i, 21, 20, chart)
    for i, face in enumerate(('p1', 'p2', 'p3')):
        for x0, left in ((0x122, True), (0x137, False)):
            for y0, h in ((1 + 0x15 * i, 20), (0x40 + 0x24 * i, 35)):
                rows = h // 2 + (h % 2)
                mid = (rows - 1) / 2

                def arrow(u, v, face=face, left=left, mid=mid):
                    span = (mid - abs(v - mid)) * 9 / max(1, mid)
                    d = (9 - u) if left else u
                    if d <= span - 0.5:
                        return face if d < span - 1.5 else 'b3'
                    return 'n0'
                blk(x0, y0, 20, h, arrow)
    for i, (back, band) in enumerate((('red_d', 'wht'), ('red', 'wht'), ('org', 'yel'))):
        # nerve staple: a drone's helmeted head, blindfolded
        def staple(u, v, back=back, band=band):
            if u in (0, 23) or v in (0, 23):
                return 'n0'
            dx, dy = (u - 11.5) / 7, (v - 13) / 9
            if dx * dx + dy * dy <= 1:
                if v < 11:
                    if abs(u - 11.5) < 1 and 5 <= v <= 8 or abs(abs(u - 11.5) - (v - 5)) < 0.6 and 5 <= v <= 8:
                        return 'n0'
                    return 'red_l' if u < 10 else 'red'
                if v in (11, 12):
                    return band
                if v == 18 and 9 <= u <= 14:
                    return 'skn_d'  # the mouth
                return 'skn_d' if dx > 0.6 else 'skn'
            if dx * dx + dy * dy <= 1.3:
                return 'n0'
            return back
        blk(0x14C, 1 + 0x31 * i, 48, 48, staple)
    for k, back in enumerate(('p0', 'p1', 'p2')):
        # The world map / detail map buttons (console_frame.cpp): 54 x 32, a planet and a map grid;
        # the first state shows only the wireframe.
        lit = k > 0

        def globe(u, v, back=back, lit=lit):
            if u in (0, 26) or v in (0, 15):
                return 'n0'
            dx, dy = u - 13, v - 7.5
            r2 = dx * dx + dy * dy
            if r2 > 42:
                return back
            if r2 > 33:
                return 'n0'
            if not lit:
                # meridians bow outward with the sphere; parallels every third row
                bow = abs(dy) / 7
                mer = any(abs(dx - m * (1 - 0.35 * bow * bow)) < 0.5 for m in (-4, 0, 4))
                return 'b2' if mer or v in (2, 5, 10, 13) else 'n0'
            land = math.sin(u * 0.9 + v * 0.4) + math.cos(v * 1.1 - u * 0.3) > 0.1
            c = ('olv' if (u + v) % 5 else 'org') if land else 'b1'
            if dx < -2 and dy < -2 and r2 < 18:
                c = 'org_l' if land else 'b2'  # lit from the upper left
            if dx > 3 and dy > 0:
                c = 'grn_d' if land else 'n2'
            return c
        blk(0x214, 0x8F + 0x21 * k, 54, 32, globe)

        def grid(u, v, back=back, lit=lit):
            if u in (0, 26) or v in (0, 15):
                return 'n0'
            if not (3 <= u <= 23 and 2 <= v <= 13):
                return back
            if (u - 3) % 4 == 0 or (v - 2) % 4 == 3:
                return 'b2' if lit else 'p2'
            if lit and 11 <= u <= 15 and 5 <= v <= 9:
                return 'org_l' if (u + v) % 3 else 'olv'
            return 'n0'
        blk(0x24B, 0x8F + 0x21 * k, 54, 32, grid)
    for x0, y0, c in ((0x18D, 1, 'org'), (0x1A2, 1, 'org_l'), (0x18D, 0x16, 'grn'), (0x1A2, 0x16, 'olv'),
                      (0x18D, 0x2B, 'p2'), (0x1A2, 0x2B, 'b3'), (0x18D, 0x40, 'gry_d'), (0x1A2, 0x40, 'red'),
                      (0x1B7, 0x40, 'n0')):
        a.rect(x0, y0, x0 + 20, y0 + 20, c)  # bar textures: solid colours


def interface():
    a = Art(750, 900, KEEP)
    for r, row in enumerate(BOX_ROWS):
        for c, (kind, fill, line) in enumerate(row):
            box_cell(a, 1 + 0x27 * c, 0xE5 + 0x27 * r, kind, fill, line, round_corners=r != 3)
    large_frame(a, 0x128, 0x2C7)
    # Button bars (popup.cpp): 3-pixel caps at 0x40 / 0x88 and a tiled 0x43-wide middle at 0x44.
    for row, (face, light, dark) in enumerate(BARS):
        y = 1 + 0x15 * row
        line = {'red': 'red_d', 'red_l': 'red', 'red_d': 'n0', 'org_d': 'n0', 'org': 'org_d', 'org_l': 'org',
                'p2': 'p1', 'pm': 'p2', 'p3': 'p2'}[face]
        for x0, x1 in ((0x40, 0x43), (0x44, 0x87), (0x88, 0x8B)):
            bar(a, x0, x1, y, 0x14, face, light, dark, line)
        a.rect(0x40, y, 0x41, y + 0x14, 'n0')
        a.rect(0x41, y + 1, 0x43, y + 0x13, light)
        a.rect(0x8A, y, 0x8B, y + 0x14, 'n0')
        a.rect(0x88, y + 1, 0x8A, y + 0x13, dark)
    icons(a)
    return a


# ---- console_x2_a.pcx / console_x_a.pcx: MENU / COMMLINK bars, the slide arms, the scroll rail ----


def console_x(small):
    a = Art(800, 600, KEEP)
    # The buttons' three states (console_frame.cpp: 0x6A x 14 at (1, 0xD9 + 15 i)).
    for i, (face, light, dark, line) in enumerate((('org_d', 'org', 'n0', 'red_d'), ('org', 'org_l', 'org_d', 'org_d'),
                                                   ('red_d', 'org_d', 'n0', 'n0'))):
        y = 0xD9 + 15 * i
        bar(a, 1, 1 + 0x6A, y, 14, face, light, dark, line, pressed=i == 2)
        a.rect(1, y, 2, y + 14, 'n0')
        a.rect(0x6A, y, 0x6B, y + 14, 'n0')
    # The arms beside full-screen windows (slide.cpp): four posts, 0x211 high from y 1.
    xs = (0x2AB, 699, 0x2C4, 0x2CD) if small else (0x2C9, 0x2D9, 0x2E2, 0x2EB)
    for k, (x, w) in enumerate(zip(xs, (15, 8, 8, 15))):
        for y in range(1, 1 + 0x211):
            for xx in range(x, x + w):
                a.set(xx, y, metal_at(xx // K, y // K, k))
        a.rect(x, 1, x + 1, 1 + 0x211, 'm0')
        a.rect(x + w - 1, 1, x + w, 1 + 0x211, 'm0')
        a.rect(x + 1, 1, x + 3, 1 + 0x211, 'm4')
        a.rect(x + w - 3, 1, x + w - 1, 1 + 0x211, 'm1')
        if w > 8:
            for y in range(24, 0x211, 48):
                a.rect(x + 5, y, x + 9, y + 4, 'm4')
                a.rect(x + 7, y + 2, x + 9, y + 4, 'm0')
    # The scroll rail (slide.cpp kRailY / kRailH, 0x20 wide at x 1): top cap, middle, bottom cap,
    # below. A cyan-lit track in a metal channel; the middle and below parts tile vertically.
    for y0, h, part in ((0x117, 0x1A, 'top'), (0x132, 0x22, 'mid'), (0x155, 0x19, 'bottom'), (0x16F, 0x22, 'below')):
        a.rect(1, y0, 0x21, y0 + h, 'm2')
        a.rect(1, y0, 2, y0 + h, 'm0')
        a.rect(0x20, y0, 0x21, y0 + h, 'm0')
        a.rect(2, y0, 4, y0 + h, 'm4')
        a.rect(0x1E, y0, 0x20, y0 + h, 'm1')
        if part != 'below':
            a.rect(12, y0, 22, y0 + h, 'n0')
            a.rect(16, y0, 18, y0 + h, 'c1')
        if part == 'top':
            a.rect(1, y0, 0x21, y0 + 1, 'm0')
            a.rect(2, y0 + 1, 0x20, y0 + 3, 'm4')
            a.rect(12, y0 + 3, 22, y0 + 7, 'm3')
        if part == 'bottom':
            a.rect(1, y0 + h - 1, 0x21, y0 + h, 'm0')
            a.rect(12, y0 + h - 7, 22, y0 + h - 1, 'm1')
    return a


# ---- iface_up / iface_down: the info pane's slid-down states ----------------------------------------


def iface(w, up):
    a = Art(w, 96, 'n0')
    bar0 = 6 if up else 38  # art rows of the metal bar (12..28 or 76..92 on screen)
    aw = w // K + 1
    Shape().rect(0, bar0, aw, bar0 + 8).rect(aw - 7, 0, aw, 48).draw(a, seed=up)
    Shape().rect(0, 46, aw, 48).draw(a, seed=2)
    a.rect(0, 0, 2, 96, 'm0')
    return a


# ---- menu.pcx / menu2.pcx: the menu column's buttons (menu.cpp) ------------------------------------


def menu(small):
    a = Art(800, 259, KEEP)
    w = 0x8A if small else 0x8B
    a.rect(1, 1, 1 + w, 7, 'm2')
    a.rect(1, 1, 1 + w, 2, 'm0')
    a.rect(1, 2, 1 + w, 4, 'm4')
    a.rect(1, 6, 1 + w, 7, 'm0')
    for k, (face, light, dark, line) in enumerate((('n1', 'b1', 'n0', 'n0'), ('p1', 'p3', 'p0', 'p0'),
                                                   ('org', 'org_l', 'org_d', 'org_d'))):
        bar(a, 1, 1 + w, 8 + 0x13 * k, 0x12, face, light, dark, line)
    return a


# ---- mouse cursors (Cursor.pcx: 12 cursors of 32 x 32 at x = 1 + 33 i, y = 1) --------------------
# The game finds each cursor's hot spot from marks in the row above and the column left of its cell;
# those rows are kept from the game's file, and each chunky cursor is drawn with its point on the
# game's hot spot.

HOT = {1: (7, 6), 2: (7, 6), 3: (7, 6), 4: (16, 21), 5: (16, 15), 8: (18, 17), 9: (23, 9), 10: (16, 16),
       11: (16, 16)}
ARROW = [  # pointing up-left, its point at (0, 0)
    "kkkkk",
    "kyyyk",
    "kyyk",
    "kyyyk",
    "kykyyk",
    "kk kyyk",
    "    kyyk",
    "     kyYk",
    "      kk",
]


def cursors():
    a = Art(1024, 768, KEEP)

    def cell(i):
        x0 = 1 + 33 * i
        a.rect(x0, 1, x0 + 32, 33, CLEAR)
        return x0

    def paint(i, rows, key, ox, oy):
        x0 = cell(i)
        for v, row in enumerate(rows):
            for u, ch in enumerate(row):
                if ch != ' ':
                    x, y = ox + 2 * u, oy + 2 * v
                    for dy in range(2):
                        for dx in range(2):
                            if 0 <= x + dx < 32 and 0 <= y + dy < 32:
                                a.set(x0 + x + dx, 1 + y + dy, key[ch])

    def field(i, fn):
        """Art pixels coloured by fn(du, dv) (art units from the hot spot; None: clear)."""
        hx, hy = HOT[i]
        rows = []
        for v in range(16):
            rows.append(''.join(fn(u + 0.5 - hx / 2, v + 0.5 - hy / 2) or ' ' for u in range(16)))
        keys = {ch: ch for row in rows for ch in row}
        key = {'k': 'black', 'r': 'red_l', 'R': 'red', 'g': 'gry', 'G': 'gry_d', 'w': 'wht', 'y': 'yel',
               'Y': 'yel_d'}
        paint(i, rows, {c: key[c] for c in keys if c != ' '}, 0, 0)

    def go(i, rows, key):
        hx, hy = HOT[i]
        paint(i, rows, key, hx - 1, hy - 1)

    # The plain pointer (cell 0, empty in the game's file, so the system arrow is used there; with
    # art here the game uses it instead). No hot-spot marks: the hot spot is the cell's corner.
    paint(0, ["k", "kk", "kwk", "kwwk", "kwwwk", "kwwwwk", "kwwwwwk", "kwwwkkkk", "kwkwk", "kk kwk", "k  kwk",
              "    kk"], {'k': 'black', 'w': 'wht'}, 0, 0)
    yellow = {'k': 'black', 'y': 'yel', 'Y': 'yel_d', 'b': 'brn', 'o': 'org'}
    go(1, ARROW, yellow)  # go to
    go(2, [r.replace('yyk', 'byk') if n >= 4 else r for n, r in enumerate(ARROW)], yellow)
    go(3, ARROW, {'k': 'black', 'y': 'c1', 'Y': 't1'})
    a_rows = ARROW[:]
    a_rows[1] = "kyoyk"
    go(3, a_rows, {'k': 'black', 'y': 'c1', 'Y': 't1', 'o': 'org'})
    # base rally point: the arrow pointing up-right, smaller
    small = [r.ljust(8)[::-1] for r in ARROW[:7]]
    hx, hy = HOT[9]
    paint(9, small, yellow, hx - 1 - 2 * 7, hy - 1)

    def ring(d, lo, hi):
        return lo <= d <= hi

    def no(du, dv):
        d = (du * du + dv * dv) ** 0.5
        if ring(d, 4.6, 6.2) or (d < 4.6 and abs(du + dv) < 0.9):
            return 'r'
        if ring(d, 6.2, 7.0) or (ring(d, 3.8, 4.6) and abs(du + dv) >= 0.9):
            return 'k'
        return None
    field(5, no)

    def target(du, dv):
        d = (du * du + dv * dv) ** 0.5
        if d < 6.8 and (abs(du) < 0.6 or abs(dv) < 0.6):
            return 'r'
        if ring(d, 5.0, 6.2) or ring(d, 2.4, 3.3):
            return 'g'
        if ring(d, 6.2, 7.0):
            return 'k'
        return None
    field(10, target)

    import math as _m

    def patrol(du, dv):
        d = (du * du + dv * dv) ** 0.5
        ang = (_m.atan2(dv, du) + _m.pi) / (2 * _m.pi) * 8
        if d < 1.2:
            return 'y'
        if ring(d, 4.4, 6.0) and ang % 2 < 1.4:
            return 'y' if d < 5.4 else 'Y'
        if ring(d, 3.6, 6.8) and ang % 2 < 1.6:
            return 'k'
        return None
    field(8, patrol)

    def chute(du, dv):
        if dv < -1.5:  # canopy
            d = (du * du + (dv + 1.5) ** 2) ** 0.5
            if d <= 6:
                return 'w' if int(du + 8) % 3 else 'g'
            if d <= 6.8:
                return 'k'
            return None
        if -1.5 <= dv < 0 and abs(abs(du) - 4 * (-dv + 0.2) / 1.5) < 0.6:
            return 'G'  # cords
        if 0 <= dv < 2 and abs(du) < 1.2:
            return 'R'
        if 0 <= dv < 2.8 and abs(du) < 2:
            return 'k'
        return None
    field(4, chute)

    def missiles(du, dv):
        for cy in (-2.5, 2.5):
            if abs(dv - cy) < 1.1 and -6 < du < 6:
                return 'r' if du > 4 else 'g'
            if abs(dv - cy) < 1.9 and -6.8 < du < 6.8:
                return 'G' if du < -5 else 'k'
        return None
    field(11, missiles)
    return a


def icons_pcx():
    """ICONS.PCX's scroll bar buttons and thumbs (src/ui/scroll.cpp), as 2x2 art; the rest kept."""
    a = Art(800, 600, KEEP)

    def blk(x0, y0, n, fn):
        for v in range(n):
            for u in range(n):
                c = fn(u, v)
                if c:
                    a.rect(x0 + u * 2, y0 + v * 2, x0 + u * 2 + 2, y0 + v * 2 + 2, c)

    def up(u, v, n):  # a triangle pointing up, centred in an n x n square
        if n < 8:  # small: rows of 1, 3, 5
            return 1 <= v <= 3 and abs(u - 2) <= v - 1
        k = v - 2  # big: rows of 2, 2, 4, 4, 6, 6
        return 0 <= k < 6 and abs(u - (n - 1) / 2) <= k // 2 + 0.5

    turns = (lambda u, v, n: up(u, v, n), lambda u, v, n: up(u, n - 1 - v, n),
             lambda u, v, n: up(v, u, n), lambda u, v, n: up(v, n - 1 - u, n))
    for row, tri in enumerate(turns):
        for k, (face, ink) in enumerate((('n1', 'p2'), ('n1', 'pm'), ('n2', 'p3'))):
            def big(u, v, tri=tri, face=face, ink=ink):
                if (u in (0, 11) and v in (0, 11)):
                    return None  # rounded corners
                if u in (0, 11) or v in (0, 11):
                    return 'n0'
                return ink if tri(u - 1, v - 1, 10) else face
            blk(0x68 + k * 0x19, 1 + row * 0x19, 12, big)

            def small(u, v, tri=tri, face=face, ink=ink):
                return ink if tri(u, v, 5) else face
            blk(0xC0 + k * 0xB, 1 + row * 0xB, 5, small)

    def thumb(n):
        def fn(u, v):
            if u in (0, n - 1) or v in (0, n - 1):
                return 'n0'
            if u == 1 or v == 1:
                return 'p3'
            if u == n - 2 or v == n - 2:
                return 'p1'
            return 'p2'
        return fn
    blk(0x68, 0x65, 9, thumb(9))
    blk(0xE1, 1, 5, thumb(5))
    return a


# Citizens, as the game files order them: moods talent, worker, drone, superdrone (two looks each),
# then the specialists in alphax.txt #CITIZENS order. Each keeps the original's colour theme:
# (field, field shade, skin, skin shade, hair, body, mouth -1 frown .. 1 smile, gear).
CITIZENS = {
    'talent0': ('b2', 'b1', 'skn', 'skn_d', 'brn', 'b3', 1, 'visor'),
    'talent1': ('b2', 'b1', 'skn_d', 'brn', 'hair_k', 'b3', 1, 'visor'),
    'worker0': ('yel_d', 'brn', 'skn', 'skn_d', 'brn', 'gry_d', 0, 'hardhat'),
    'worker1': ('yel_d', 'brn', 'skn_d', 'brn', 'hair_k', 'gry_d', 0, 'hardhat'),
    'drone0': ('red_d', 'n0', 'red_l', 'red', None, 'red', -1, 'brows'),
    'drone1': ('red_d', 'n0', 'red_l', 'red', None, 'red', -1, 'brows'),
    'super0': ('red_l', 'red', 'red', 'red_d', None, 'black', -1, 'teeth'),
    'super1': ('red_l', 'red', 'red', 'red_d', None, 'black', -1, 'teeth'),
    # technician (energy): sealed helmet, green visor, filter mask
    'spec0': ('gry_d', 'n1', 'skn', 'skn_d', None, 'gry', 0, 'tech'),
    # doctor (psych): white cap with a red cross, surgical mask
    'spec1': ('gry_l', 'gry', 'skn', 'skn_d', None, 'wht', 0, 'doctor'),
    # librarian (research): leather cap, round spectacles, grey beard
    'spec2': ('m3', 'm1', 'skn', 'skn_d', None, 'brn', 0, 'librarian'),
    # engineer (energy, research): striped hard helmet, respirator with yellow filters
    'spec3': ('org', 'org_d', 'skn', 'skn_d', None, 'org_d', 0, 'engineer'),
    # empath (economy, psych): pale serene face, closed eyes, glowing hair
    'spec4': ('b3', 'b2', 'pale', 'pale_d', 'wht', 'b2', 1, 'empath'),
    # thinker (research, psych): pale face under a branching crest
    'spec5': ('m4', 'm2', 'pale', 'pale_d', None, 'gry_l', 0, 'thinker'),
    # transcend (everything): a radiant figure, arms spread
    'spec6': ('cream', 'yel', None, None, None, None, 0, 'transcend'),
}


def citizen(a, x0, y0, w, h, kind, alien=False):
    """One citizen portrait in the w x h screen rectangle at (x0, y0), drawn in 2x2 blocks on the
    file's even grid (the odd edge column or row is border)."""
    field, field_d, skin, shade, hair, body, mouth, gear = CITIZENS[kind]
    red = kind.startswith(('drone', 'super'))
    if alien and skin and not red and gear not in ('empath', 'thinker'):
        skin, shade = 'alien', 'alien_d'
    if alien:
        hair = None if gear != 'empath' else hair
    a.rect(x0, y0, x0 + w, y0 + h, 'n0')
    bx, by = x0 + (x0 & 1), y0 + (y0 & 1)
    W, H = (x0 + w - bx) // 2, (y0 + h - by) // 2
    g = [[field] * W for _ in range(H)]
    inner = lambda u, v: 0 < u < W - 1 and 0 < v < H - 1

    def dot(u, v, c):
        if inner(u, v):
            g[v][u] = c

    # The field: the theme colour with a darker lower band.
    for v in range(H):
        for u in range(W):
            if v > H * 0.62:
                g[v][u] = field_d if (u + v) % 2 or v > H * 0.75 else field
    cx = (W - 1) / 2
    if gear == 'transcend':
        hy = H * 0.24
        fig = set()
        for v in range(H):
            for u in range(W):
                dx = u - cx
                head = dx * dx + (v - hy) ** 2 <= (W * 0.11) ** 2 + 0.6
                torso = abs(dx) <= W * 0.09 + 0.3 and hy < v <= H * 0.62
                arm = abs((v - H * 0.40) + abs(dx) * 0.35) <= 0.7 and abs(dx) <= W * 0.40
                leg = H * 0.58 <= v <= H * 0.86 and abs(abs(dx) - (v - H * 0.58) * 0.55) <= 0.75
                if head or torso or arm or leg:
                    fig.add((u, v))
        for v in range(H):
            for u in range(W):
                r = ((u - cx) ** 2 + (v - H * 0.45) ** 2) ** 0.5
                if r < W * 0.45:
                    g[v][u] = 'yel' if r < W * 0.3 else 'wht'
        for u, v in fig:
            for du in (-1, 0, 1):
                for dv in (-1, 0, 1):
                    if (u + du, v + dv) not in fig:
                        dot(u + du, v + dv, 'org_l')
        for u, v in fig:
            dot(u, v, 'org')
    else:
        cy = H * 0.45
        rx, ry = W * 0.30, H * (0.34 if alien else 0.30)
        eye_y, mouth_y = round(cy), round(cy + ry * 0.55)
        ex = max(1, round(rx * 0.45))
        l, r = round(cx - ex), round(cx + ex)
        for v in range(H):
            for u in range(W):
                dx, dy = (u - cx) / rx, (v - cy) / ry
                d = dx * dx + dy * dy
                sx, sy = (u - cx) / (W * 0.46), (v - H) / (H * 0.30)
                if sx * sx + sy * sy <= 1:
                    g[v][u] = body
                if abs(u - cx) <= rx * 0.35 and cy + ry * 0.8 <= v <= cy + ry * 1.35:
                    g[v][u] = shade  # neck
                if gear == 'empath' and 1 < d <= 1.7 and dy < 0.3:
                    g[v][u] = 'wht' if d <= 1.35 else 'b3'
                if d <= 1:
                    g[v][u] = shade if dx > 0.55 else skin
                    if hair and dy < -0.45:
                        g[v][u] = hair
                elif hair and gear != 'empath' and d <= 1.35 and dy < 0.1:
                    g[v][u] = hair
                # headgear over the top of the head
                big = (dx / 1.12) ** 2 + (dy / 1.1) ** 2 <= 1
                if gear == 'hardhat' and big and dy < -0.3:
                    g[v][u] = 'yel'
                if gear == 'hardhat' and abs(dy + 0.3) < 0.18 and abs(dx) <= 1.3:
                    g[v][u] = 'yel_d'
                if gear == 'tech' and big and dy < -0.15:
                    g[v][u] = 'gry_l'
                if gear == 'engineer' and big and dy < -0.25:
                    g[v][u] = 'org_l' if abs(u - cx) <= 0.6 else 'wht'
                if gear == 'doctor' and big and dy < -0.4:
                    g[v][u] = 'wht'
                if gear == 'librarian' and big and dy < -0.35:
                    g[v][u] = 'brn'
                # masks and beards over the lower face
                if d <= 1 and dy > 0.25:
                    if gear == 'doctor':
                        g[v][u] = 'c1' if dx < 0.55 else 't1'
                    if gear in ('tech', 'engineer'):
                        g[v][u] = 'gry' if dx < 0.55 else 'gry_d'
                if gear == 'librarian' and dy > 0.3 and (d <= 1.15 or (abs(dx) < 0.7 and dy < 1.25)):
                    g[v][u] = 'gry_l'
        if gear == 'thinker':  # a branching crest: a stem and three pairs of tines
            top = round(cy - ry)
            for k in range(1, 4):
                for side in (-1, 1):
                    u0 = round(cx + side * (k * 0.6 + 0.6))
                    dot(u0, top - k, 'brn')
                    dot(u0 + side, top - k - 1 if k < 3 else top - k, 'brn')
                    dot(round(cx + side * 0.5), top - k + 1, 'brn')
        # eyes
        if gear in ('visor', 'tech'):
            for u in range(l - 1, r + 2):
                dot(u, eye_y, 'c2' if gear == 'visor' else 'vis')
            if gear == 'visor':  # headset: an earpiece and a microphone arm
                dot(round(cx - rx) - 1, eye_y, 'gry_l')
                dot(round(cx - rx), eye_y + 1, 'gry')
                dot(round(cx - rx) + 1, mouth_y, 'gry')
        elif gear == 'empath':
            for e in (l, r):
                dot(e, eye_y, 'pale_d')
                dot(e + (1 if e == r else -1), eye_y, 'pale_d')
        elif alien and not red:
            for e in (l, r):
                dot(e, eye_y, 'black')
                dot(e, eye_y - 1, 'black')
        else:
            dot(l, eye_y, 'black')
            dot(r, eye_y, 'black')
        if gear == 'hardhat':  # goggles pushed up on the brim
            hy = round(cy - ry * 0.3) - 1
            for e in (l, r):
                dot(e, hy, 'c2')
        if gear == 'librarian':
            for e in (l, r):
                for du, dv in ((-1, 0), (1, 0), (0, -1)):
                    dot(e + du, eye_y + dv, 'gry_l')
                dot(e, eye_y, 'c1')
        if gear == 'engineer':
            fy = round(cy + ry * 0.6)
            dot(round(cx - rx * 0.75), fy, 'yel')
            dot(round(cx + rx * 0.75), fy, 'yel')
        if gear == 'doctor':
            hy = round(cy - ry * 0.8)
            for du, dv in ((0, 0), (0, -1), (-1, 0), (1, 0), (0, 1)):
                dot(round(cx) + du, hy + dv, 'red')
        if gear in ('brows', 'teeth'):
            for e, s in ((l, -1), (r, 1)):
                dot(e + s, eye_y - 2, 'black')
                dot(e, eye_y - 1, 'black')
        if gear not in ('tech', 'engineer', 'doctor', 'librarian'):
            ml, mr = round(cx - ex * 0.7), round(cx + ex * 0.7)
            ink = 'black' if red else 'red_d'
            for u in range(ml, mr + 1):
                dot(u, mouth_y, 'wht' if gear == 'teeth' and ml < u < mr else ink)
            if mouth:
                dot(ml - 1, mouth_y - mouth, ink)
                dot(mr + 1, mouth_y - mouth, ink)
    for v in range(H):
        for u in range(W):
            a.rect(bx + u * 2, by + v * 2, bx + u * 2 + 2, by + v * 2 + 2, g[v][u] if inner(u, v) else 'n0')


def citizen_sheets():
    """newicons.pcx and aliencit.pcx citizens (src/ui/basewin_draw.cpp load_resource_icons); the
    rest of both sheets kept."""
    kinds = ['talent0', 'talent1', 'worker0', 'worker1', 'drone0', 'drone1', 'super0', 'super1']
    kinds += ['spec%d' % i for i in range(7)]
    n = Art(800, 600, KEEP)
    for i, k in enumerate(kinds):
        citizen(n, 1 + i * 0x27, 0x1F5, 0x26, 0x30, k)
        citizen(n, 0x2C + i * 0x1F, 0x1CA, 0x1E, 0x26, k)
    al = Art(441, 107, KEEP)
    akinds = ['talent0', 'worker0', 'drone0', 'super0'] + ['spec%d' % i for i in range(7)]
    for i, k in enumerate(akinds):
        citizen(al, 1 + i * 0x1F, 1, 0x1E, 0x26, k, alien=True)
        citizen(al, 1 + i * 0x27, 0x29, 0x26, 0x30, k, alien=True)
    return n, al


def multi():
    """multi.pcx: the commlink panel's strips, its Council button (three states) and the chat flags
    (src/ui/multiwin.cpp), as 2x2 art; the rest kept."""
    a = Art(800, 259, KEEP)

    def blk(x0, y0, w, h, fn):
        for v in range((h + 1) // 2):
            for u in range((w + 1) // 2):
                c = fn(u, v, (w + 1) // 2, (h + 1) // 2)
                if c:
                    a.rect(x0 + u * 2, y0 + v * 2, min(x0 + w, x0 + u * 2 + 2), min(y0 + h, y0 + v * 2 + 2), c)

    def strip(face, edge='b1'):
        def fn(u, v, W, H):
            if u == 0 or u == W - 1:
                return 'n0'
            if u == 1 or u == W - 2:
                return edge
            return face
        return fn

    def metal(u, v, W, H):
        if v == 0:
            return 'm3'
        if v == H - 1:
            return 'm0'
        return 'm2' if (u * 7 + v * 3) % 11 else 'mr'

    def time(u, v, W, H):
        if u in (0, W - 1):
            return 'n0'
        if 2 <= u <= W - 3 and 2 <= v <= H - 3:
            corner = (u in (2, W - 3)) and (v in (2, H - 3))
            if corner:
                return 'n1'
            if u in (2, W - 3) or v in (2, H - 3):
                return 'b2'
            return 'n0'
        return 'n1'

    blk(1, 1, 0x8A, 6, metal)
    blk(1, 8, 0x8A, 0x1C, time)
    blk(1, 0x25, 0x8A, 0x12, strip('n1'))
    blk(1, 0x51, 0x8A, 0x12, strip('n2', 'b2'))
    # The bottom art: the panel continues behind the votes line (drawn over the art's top two
    # thirds, under the Council button), then the metal foot.
    blk(1, 0x38, 0x8A, 0x10, strip('n1'))
    blk(1, 0x48, 0x8A, 0x08, metal)
    for i, (face, light, dark) in enumerate((('org_d', 'org', 'black'), ('org', 'org_l', 'org_d'),
                                             ('org_l', 'yel', 'org'))):
        def button(u, v, W, H, face=face, light=light, dark=dark):
            if u in (0, W - 1) or v in (0, H - 1):
                return 'n0'
            if v == 1 or u == 1:
                return light
            if v == H - 2 or u == W - 2:
                return dark
            return face
        blk(0x8C, 1 + i * 0x13, 0x79, 0x12, button)
    for j, face in enumerate(('p1', 'pm', 'b3', None)):
        def flag(u, v, W, H, face=face):
            if u in (0, W - 1) or v in (0, H - 1):
                return 'brn'
            if face:
                return face
            d = ((u - 3) ** 2 + (v - 3) ** 2) ** 0.5
            if d > 3.2:
                return 'p1'
            if d > 2.2 or abs(u - (6 - v)) < 0.8:
                return 'wht'
            return 'p1'
        blk(0x106, 1 + j * 0xF, 0xE, 0xE, flag)
    return a


def build_all(folder):
    folder = Path(folder)
    files = {
        'console2_A.pcx': console(1024),
        'console_A.pcx': console(800),
        'interface.pcx': interface(),
        'console_x2_a.pcx': console_x(False),
        'console_x_a.pcx': console_x(True),
        'iface_up2_A.pcx': iface(535, True),
        'iface_down2_A.pcx': iface(535, False),
        'iface_up_A.pcx': iface(311, True),
        'iface_down_A.pcx': iface(311, False),
        'menu.pcx': menu(True),
        'menu2.pcx': menu(False),
        'Cursor.pcx': cursors(),
        'Icons.pcx': icons_pcx(),
        'multi.pcx': multi(),
        'newicons.pcx': citizen_sheets()[0],
        'aliencit.pcx': citizen_sheets()[1],
    }
    for name, art in files.items():
        art.save(folder / name)
    return list(files)
