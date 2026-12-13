# Classic Tiles

A graphics-only mod that draws the main map as a flat grid of square 16×16 tiles in a low-colour,
early-1990s strategy style. Nothing about the game's rules, saves or network state changes.

All art is original, drawn by `generate.py` from code. No files from the original game are
read or copied.

## What is here

- `mod.ini`: selects `map_style=topdown` and a 16×16 tilesheet with its own palette.
- `tiles.pcx`: the generated sheet, 16 columns × 13 rows of 16×16 cells (256×208).
- `generate.py`: rebuilds `tiles.pcx` and, through `ui.py`, the interface art.
- Interface art: `console2_A.pcx`, `console_A.pcx`, `console_x2_a.pcx`, `console_x_a.pcx`,
  `interface.pcx`, `iface_up*_A.pcx`, `iface_down*_A.pcx`, `menu.pcx`, `menu2.pcx`. They replace
  the game files of the same names and sizes.
- `Cursor.pcx`: the mouse cursors (go-to arrow, rally point, targets...) as chunky pixel art, drawn
  by `ui.py` on the game's hot spots. Cell 0, empty in the game's file, holds the plain pointer:
  with art there the game hands its own cursors to the system's mouse pointer instead of the
  system arrow.
- `multi.pcx`: the commlink panel's strips, Council button and chat flags.
- `Icons.pcx`: the scroll bar buttons and thumbs; the rest of the sheet is kept.
- `newicons.pcx`, `aliencit.pcx`: simple pixel portraits of the citizens and specialists (human and
  alien), drawn by `ui.py` on the sheets' even pixel grid; the rest of the sheets is kept.
- `font_body.pcx`, `font.pcx`: pixel fonts that replace the game's fonts (drawn by `font.py`).

## How the map looks

The isometric map is turned 45° so that each diamond becomes a square. Screen right is map
north-east and screen down is map south-east. All eight neighbours of a tile are the eight squares
around it, so a unit never jumps a row. Numpad keys move in screen directions: 8 is up and 6 is
right.

Each tile is built from layers: ground (by moisture, or ocean depth), coast and beach edges,
hills, rocks or mountains, rivers, forest, improvements, roads and mag tubes, resources, territory
borders and fog. Units are drawn by chassis, or by role for formers, colony pods, probes, transports
and native life, with a faction flag, order letter and health bar. Bases show a pop count, and
their size grows with population.

The main map views, the world map pane, the status panes and the base window's maps are top-down.
Units in the base window and the change-production list use the map's sprites; facility pictures,
citizen faces and the base window's icons are drawn in the same 2x pixels.

## Interface

The main screen's console, the panes, popups, menus and buttons keep the game's own look (mottled
gunmetal, dark navy panes, red, orange and blue bars) but are redrawn as low-colour
pixel art: each art pixel is a 2×2 block, the game's scanlined surfaces
are solid colours (the scanlines darken them), edges are simple bevels. The
game's icons, portraits and pictures are kept: the interface files set `[art] palette=sheet`, and
palette index 254 in them keeps the original game pixel, so only the frames and backgrounds change.
Screens with their own full-screen art (the main menu, reports, diplomacy) are not restyled.

## Font

The map (at its default zoom), the interface and the text share one pixel size: every art pixel is
2 x 2 screen pixels. Most text uses a 3 x 5 face with lower case; larger fonts get a 5 x 7 face.
The map zooms in whole multiples of its 16-pixel art from there.

## Palette

The sheet sets `palette=sheet` in `[tiles]`. The engine matches each sheet colour to the nearest
colour in the game's current palette, so the sheet can use its own colours. Three reserved indices
are filled per faction when drawn: 254 is the faction fill, 253 the frame and 252 the shadow.
Index 255 is transparent.

## Regenerating

```sh
python3 generate.py                     # writes tiles.pcx, the interface art and the fonts
python3 generate.py --preview sheet.png # also writes a 4× PNG preview
```

Requires Python 3 and Pillow. The generated sheet is checked in, so Python is not needed to play.

## Playing

Copy this folder into `mods/` next to `opensmac`, or pass `--mods /path/to/mods`. With `--no-mods`
the original isometric map is used.

See `docs/MODDING.md` for the mod format and the tile index table.
