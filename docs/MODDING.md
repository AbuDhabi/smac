# Modding: graphics replacement

**Status: implemented (v1).** A mod is a folder dropped into `./mods` whose files replace the original
game's art, and which may select a *top-down* map style rendered from a mod-provided square-tile
sheet. This document is both the format reference for mod authors and the map of the implementation.
With no mods present, behaviour is unchanged.

## 1. Goals and limits

Goals:

- A player puts a properly formatted folder in `mods/` next to the executable and, on the next
  start, sees different graphics. No ini edit, installer or rebuild is required.
- Replacement art uses the original file names and formats. Every art loader in the game goes
  through one path resolver, so one hook covers PCX art, FLC animations, CVR models, WAV sounds and
  movies.
- A mod can change the *map style* from isometric to top-down. Top-down is a renderer in the game,
  fed by a documented square-tile sheet in the mod — not a trick with isometric art.
- A mod can ask for the finished screen to be pixelated by a whole-number scale. This changes the
  size of every drawn pixel (map, interface, text) without changing layout or hit testing.
- With no mods present, behaviour is byte-for-byte what it is today. Engine state, rules, saves and
  network protocol are untouched.

Non-goals for v1:

- Rules, text, map generation or AI mods. Only art extensions can be replaced.
- Native plugins, scripts or arbitrary rendering callbacks.
- New image formats (PNG, WebP). The engine is an 8-bit, 256-colour pipeline.
- Runtime style switching. Style is chosen at startup from the active mods.
- Replacing UI chrome (`fonts`, `*.PCX` used by dialogs can be replaced, but the layout code stays).

## 2. What a mod looks like

```
opensmac/                      # directory containing the executable
  mods/
    classic-map/
      mod.ini
      tiles.pcx                # square-tile sheet, only needed for map_style=topdown
      TEXTURE.PCX              # optional: replaces the original art file by name
      RAINFALL.PCX
      TER1.PCX
      ocean.flc                # optional: same rule for animations, models, sounds
```

`mod.ini` (same INI dialect the game already parses, `win32::GetPrivateProfileStringA`,
`src/platform/win32.cpp:168-201`; keys and section names case-insensitive):

```ini
[mod]
name=Classic top-down map
version=1.0
description=Civ1-style square tiles
enabled=1
map_style=topdown          ; iso (default) or topdown
pixelate=2                 ; optional screen pixel scale, 1 (off, default) .. 8

[tiles]
file=tiles.pcx             ; relative to this folder; default topdown.pcx
width=32                   ; cell width, default 32
height=32                  ; cell height, default 32
columns=8                  ; optional; derived from the PCX width when omitted
palette=game               ; game (default) or sheet, see 5.1

[art]
palette=game               ; game (default) or sheet: replacement art brings its own palette, see 4.4
pixelate=newicons.pcx      ; optional game art files drawn as 2x2 pixel blocks, see 4.4

[font]
faces=font.pcx:8, small.pcx:6  ; optional bitmap fonts replacing the game's fonts, see 4.5
scale=2                        ; screen pixels per font pixel (1-8)
offset=3,3                     ; screen pixels the ink sits right of and below the text position (0-4)
```

Validation:

- `mod.ini` must exist in a mod folder; a folder without it is ignored (not an error).
- `name` is required; a missing or empty name skips the mod with a diagnostic on stderr.
- `enabled` defaults to `1`. Unknown keys and unknown sections are ignored, so later versions can
  add fields without breaking old mods.
- `pixelate` defaults to `1` (off); values outside 1..8 are ignored.
- An unknown `map_style` skips only that setting (falls back to `iso`) and warns.
- A malformed or missing tilesheet disables top-down for that mod and warns; the mod's other art
  overrides still apply.
- Diagnostics list the mod folder and the reason. Nothing is fatal: a broken mod must never stop
  the game from starting.

## 3. Discovery and activation

- Root: `mods/` next to the executable. `main` changes the process directory into the game folder
  at `src/app/opensmac.cpp:860`, so the root must be captured **before** that call (from the
  executable path / initial working directory). Keep it as `g_opt.mods_dir`.
- Overrides: `--mods DIR` replaces the root, `--no-mods` disables discovery. These are useful for
  tests and for players whose launcher keeps mods elsewhere, and they mirror the existing
  `--gamedir` / `--ini` style (`src/app/opensmac.cpp:742-797`).
- Global off switch: `[Alpha Centauri] Mods=0` in the game ini, read the same way as
  `Original Bugs` at `src/app/opensmac.cpp:864-869`.
- Scan only immediate subdirectories of the root, sorted case-insensitively by folder name. That
  order is the override priority: a later mod wins when two replace the same file.
- At most one active mod can select a non-default `map_style`; the first one in load order wins and
  a warning names the conflicting folders.
- Initialisation order in `main`: `engine_static_init` reads the ini, then mods are discovered,
  roots are registered with the path resolver and the map style is published — all before
  `load_palette` / `load_terrain` (`src/app/opensmac.cpp`). Art loading is the first consumer of the
  override, so it must happen after registration. A mod that asks for top-down but has no valid
  tilesheet only warns and leaves the isometric renderer active.

## 4. Art replacement

### 4.1 The hook

All art reads funnel through `platform::resolve_path` (`src/platform/win32.h:40-56`,
implementation `src/platform/win32.cpp:113-163`):

- PCX: `Buffer_load_pcx` (`src/ui/gfx.cpp:207-221`), used by palette, terrain, faction and UI art.
- Animations: `crt_fopen` (`src/engine/crt.cpp:34-37`), used by FLCs (`src/ui/flic.cpp:16`).
- Voxel models: `src/ui/voxel.cpp:345-364`.
- Sound: `src/ui/sound.cpp:201`.

The API added next to `set_saves_dir` / `set_builtin_file` (`src/platform/win32.h`):

```cpp
namespace platform {
// Highest priority first. Paths are absolute host paths to mod folders.
void set_mod_roots(const std::vector<std::string>& roots);
}
```

Inside `resolve_path`, after separator normalisation and the `saves` redirect but before the
case-insensitive lookup in the game directory:

1. Reject requests that are absolute, empty, or contain a `..` component.
2. Reject extensions outside the art allow-list: `.pcx`, `.flc`, `.cvr`, `.wve`, `.wav`.
   Text, ini, saves and data-image files are deliberately not overridable.
3. For each mod root in order, resolve the requested relative path case-insensitively against that
   root (same component walk already used for the game directory, `win32.cpp:129-153`). If a
   regular file exists, return that host path immediately.
4. Otherwise continue with today's game-directory resolution and builtin-file fallback unchanged.

No cache in v1: `resolve_path` is called once per file open, and the number of mods is small.
Case-insensitive matching matters because original art names are mixed-case (`TEXTURE.PCX`,
`glow.pcx`) and callers use both.

### 4.2 What mod authors must preserve

The game does not treat art as opaque files; it slices them at hard-coded coordinates and expects a
specific palette. Document these constraints prominently:

- Files must be 8-bit, 256-colour PCX with the original header/RLE layout accepted by
  `Buffer_load_pcx_2` (`src/ui/gfx.cpp:223-277`).
- `PALETTE.PCX` defines game colours 10..235 after gamma correction
  (`src/ui/gfx.cpp:28-54`). Replacing it changes every indexed image; indices 8, 9, 246 and 247
  are system-colour references and index 255 in raw art becomes transparent key 9
  (`src/ui/sprites.h:14-15`). Replacement art must keep those conventions.
- Terrain textures are cut from `TEXTURE.PCX` at fixed cells (56x56-ish, `src/ui/sprites.cpp:43-111`),
  terrain sprites from `TER1.PCX` / `TER1WRECK.PCX` at fixed 100x62-ish cells
  (`src/ui/sprites.cpp:117-177`), faction art from `<faction>.pcx` at fixed cells
  (`src/ui/sprites.cpp:203-236`), and unit art from `UNITS.PCX` / `FLAGS.PCX` (`src/ui/vehdraw.cpp`).
  A replacement must keep the same sheet dimensions and cell positions or the game will draw the
  wrong pixels. A simple same-size recolour is safe; rearranging a sheet is not (except the
  top-down tilesheet, which has its own loader).
- Sounds/movies/models keep their original container formats; only the bytes change.

A mod that only recolours same-sized sheets needs no code changes at all once §4.1 lands.

### 4.3 Screen pixelation

A mod may ask for the finished screen to be pixelated by setting `pixelate=N` in `[mod]`
(`N` = 1..8; default 1, off). The filter runs on the composed canvas immediately before it is
presented or saved as a screenshot: each `N`×`N` block is averaged and replaced by the nearest
game-palette colour, then the canvas is shown at its normal size. One source pixel therefore
becomes an `N`×`N` block and a one-pixel line becomes an `N`-pixel line. Layout, window sizes,
text metrics and hit testing are unchanged, so the interface still fits together. The
highest-priority active mod that specifies `pixelate` wins; a mod that omits the key leaves an
earlier mod's choice alone.

### 4.4 Replacement art with its own palette

By default a replacement PCX must use the game's raw art indices, as in 4.2. With
`[art] palette=sheet` a mod's replacement files may use any palette instead:

- Each pixel becomes the game colour (palette entries 10..245) nearest its colour in the file's own
  palette when the file is loaded.
- Raw 255 stays transparent.
- Raw 254 keeps the pixel of the file being replaced (always the game directory's file, not a
  lower-priority mod's). A mod can restyle part of a sheet, such as the box
  art of `interface.pcx`, and keep the rest. The two files must have the same size, or the kept
  pixels are drawn transparent with a warning.

This applies only to game files the mod replaces, requested by their relative names. The mod's own
files, such as its top-down tilesheet, are loaded as they are. `PALETTE.PCX` itself is never
matched.

`[art] pixelate=` lists game art files (comma-separated; `*` matches any run of characters, case
and slash direction are ignored) that are drawn at half resolution when loaded: each 2×2 block
becomes its most common colour. Use it for pictures a mod does not redraw but wants to match a
2× pixel style, such as the citizen faces in `newicons.pcx`. Lists from all active mods are
combined.

### 4.5 Bitmap fonts

`[font] faces=FILE:ASCENT, ...` replaces every font the game opens (Arial, Arial Narrow and the
others) with pixel fonts. Each FILE is a PCX in the mod folder holding 16 x 16 equal cells, one per
cp1252 character in code order. Palette index 255 is background; any other index is ink. A glyph
is as wide as its rightmost ink, plus one column of spacing; a character with no ink is drawn as
`?`, and a space advances half a cell less one. ASCENT is the number of rows above the baseline.

Every face is drawn at `[font] scale` screen pixels per font pixel, so text has the same pixel
size as the art around it. Text shadows are offset by whole font pixels too. The game asks for fonts by em height in pixels; it gets the tallest face
whose cell, times the scale, is at most that height, or the smallest face when none fits. The game
lays text out in rows as tall as the font size, so keep the cells free of headroom rows: a
12-pixel font at scale 2 has 6 rows for ascent and descent together. Bold and italic are not synthesised; underline is a row under the baseline. Lines are one
art row apart.

The game's own fonts carry a side bearing and internal leading that its layout allows for: text is
placed at a box's edge plus a pixel or two, and the TrueType ink starts a pixel or more inside. A
pixel font whose ink starts at its cell's corner touches box borders and button bevels. `[font]
offset=X,Y` (default `0,0`, each 0..4) draws the ink X screen pixels right of and Y below the text
position. Text widths and line heights are unchanged; popups grow by Y so their last line fits.
Text the game centres in buttons and title bars is centred on its ink, so the offset moves only
text placed from a box's corner. Keep the offset a multiple of the scale where the art is on a
pixel grid (Classic Tiles uses `3,3` at scale 2: the game places text a screen pixel inside a box
line, so the ink clears the line by one art pixel). A face can override Y as `FILE:ASCENT:DY`, and
`FILE:ASCENT:DY:MIN` (DY may be empty) makes a face be picked only for requests of MIN pixels or
more (Classic Tiles: `font.pcx:7::18`, so 16-pixel button labels get the smaller face and keep a
gap to the bevels). The highest-priority mod with `[font]` wins. The code is in
`src/platform/bitmap_font.cpp`, called from the platform's `font_*` functions.

## 5. Top-down map style

### 5.1 tilesheet format

A mod with `map_style=topdown` ships an 8-bit PCX organised as a grid of equal cells, read in
row-major order. Defaults: 32×32 cells, 8 columns; `columns=0` derives the column count from the
sheet width. The renderer uses cells 0..198. A sheet with fewer cells loads with a warning, and the
missing cells are simply not drawn. `mods/classic-tiles` is the reference sheet (16×16 cells, 16
columns); `tests/data/mods/topdown-demo` is a small, older test fixture.

Cells are drawn scaled to the current zoom with nearest-neighbour sampling, so pixel art stays
sharp. The 16 zoom levels draw the cell at 1/8, 2/8, ... 6/8 of its size for an overview, then at
1x to 10x; the default zoom is 2x (32-pixel squares for 16-pixel cells), the interface's pixel size.

**Palette.** `[tiles] palette=` chooses how the sheet's pixels are read:

- `game` (default): the engine adds the art offset 10 to every PCX pixel, as for the original
  game's art, and the sheet's embedded palette is ignored. Store *raw art indices*: raw 255 is
  transparent, other values show game palette entry `raw + 10`.
- `sheet`: the sheet's own embedded palette is used. Each colour is matched to the nearest colour
  in the game's current palette when loaded and again whenever the game palette changes. Raw 255 is
  transparent. Raw 254, 253 and 252 are faction markers: they are drawn in the owning faction's
  fill, frame and shadow colour. This is the easiest mode for new art.

An unknown value warns and falls back to `game`.

**Cell index table.** "Screen" directions are as seen on the top-down map (see 5.2).

| Index | Cell | Notes |
| --- | --- | --- |
| 0–2 | deep ocean, ocean, shelf | first variant |
| 3–5 | the same, second variant | variant picked per tile to break up repetition |
| 6–8 | arid, moist, rainy land | first variant |
| 9–11 | the same, second variant | |
| 12 | xenofungus on land | replaces the ground cell |
| 13 | sea fungus | replaces the ground cell |
| 14 | unexplored | drawn alone, nothing on top |
| 15 | unused | |
| 16, 17, 18 | hills, rocks, mountains | rolling terrain; rocky terrain (cell 18 is reserved: not drawn for now) |
| 19, 20 | forest, two variants | |
| 21–30 | farm, soil enricher, mine, solar collector, condenser, echelon mirror, borehole, sensor, bunker, airbase | |
| 31–33 | kelp, tidal harness, mining platform | sea improvements |
| 34–36 | nutrient, mineral, energy bonus | |
| 37, 38, 39 | supply pod, monolith, special resource marker | |
| 40, 41, 42 | river, road, mag tube centre | drawn when the tile links to no neighbour |
| 43–47 | armour: light, medium, heavy, psi, pulse / resonance | a 5×6 badge at the top left; the large picture at columns 5–14, rows 2–13 |
| 48–51 | shore toward screen up, right, down, left | on an ocean tile with land across that edge |
| 52–55 | shore corner up-right, down-right, down-left, up-left | land only across that corner |
| 56–59 | unused | (corners are rounded in code, see below) |
| 60–63 | fog edge, up/right/down/left | dark fringe toward an unexplored tile |
| 64–71 | river toward screen N, NE, E, SE, S, SW, W, NW | from the centre to that neighbour |
| 72–79 | road, same order | |
| 80–87 | mag tube, same order | |
| 88–95 | weapons: gun, cannon, laser, heavy beam, missiles, psi, resonance, warhead | an 8×4 strip pointing left at columns 0–7 and right at 8–15 of rows 0–3; the large picture in rows 6–13 |
| 96–104 | units by chassis (infantry, speeder, hovertank, foil, cruiser, needlejet, copter, gravship, missile) | |
| 105–118 | former, colony pod, probe team, supply crawler, transport, sea former, artifact, mind worms, isle of the deep, locusts, sealurk, spore launcher, fungal tower, battle ogre | by unit or role, before the chassis |
| 119–122 | reactors: fission, fusion, quantum, singularity | the design workshop only |
| 123–127 | abilities 0–4 (`ABL_ID_*` order) | a 5×5 badge at the top left |
| 128–130 | land base, population < 4, < 8, larger | |
| 131–133 | sea base, same sizes | |
| 134–157 | abilities 5–28 | as 123–127 |
| 158 | sea colony pod | |
| 159 | unused | |
| 160–198 | font: `0`–`9`, `A`–`Z`, `-`, `*`, `/` | 3×5 art pixels at each cell's top-left |

Where two kinds of land ground meet, each tile dithers its neighbour's ground into its first two
art rows along that edge (half, then a quarter of the pixels). Where land and water turn a corner
together, the corner is cut on a circle of 4 art pixels and filled with the other side's ground,
with a surf line along the arc; the shore cell of the water tile stops short of a cut land corner.

Draw order for one tile: ground, land edge dither, coast edges and corners, relief, river, forest, improvements,
sensor, roads and tubes, resources (pod, monolith, bonus), territory border, fog edges, and a dark
dither when the viewer does not see the tile this turn. Bases and units are drawn after all tiles,
then the cursor. Land shows its altitude (the 1000 m levels) as relief lit from the top left. A
raised tile is bevelled: a cliff face along a lower neighbour below (two art rows per level, at most
four, under a lightened rim), a sunlit edge toward a lower neighbour above or to the left, and a
shaded edge toward a lower neighbour to the right. A tile below its upper or left neighbour lies in
that one's dithered shadow. The shading translates the drawn pixels through the game's shadow
table and a lightened copy of the palette, so it needs no art.
then the cursor. A unit is drawn from its design: the role sprite for the special units (former,
colony pod, native life...), else its chassis with the weapon strip at the chassis' mount point,
the armour badge at the bottom right and up to two ability badges at the bottom left (squares of
24 pixels and more). It gets a faction-coloured flag with its order letter (own units only),
and a vertical health bar left of the flag; a base gets its population in a box, in black or white
as contrasts with the faction's colour. Text and flags are left out below 24-pixel squares.
The unit waiting for orders blinks: it is left out in every other phase of the game's 150 ms blink
timer, so its tile shows through. In view mode the cursor tile gets a blinking white frame.

Fog uses the isometric renderer's rules: a tile the viewer never explored is cell 14 (unless the
"no unity survey" rule shows all terrain), and a tile explored but not currently seen is dimmed.
Improvements are drawn as the viewer last saw them.

### 5.2 Geometry

SMAC stores the map as a checkerboard: tile `(x, y)` exists when `x + y` is even, and the isometric
renderer draws each tile as a diamond. The top-down renderer turns that diamond grid 45° so that
every tile becomes a square in a regular grid:

```
a = (x - y) / 2      screen column
b = (x + y) / 2      screen row
```

So screen right is the map's north-east `(x + 1, y - 1)`, screen down is south-east `(x + 1, y + 1)`,
and all eight map neighbours are the eight squares around a tile. Shapes look the same as in the
isometric view, turned by 45°, and no unit ever skips a row. On round maps a tile is drawn at the
copy nearest the view centre. All engine code, saves and input keep the original `(x, y)`
coordinates; only the drawing and hit testing change. Numpad keys move in screen directions: up is
the map's north-west.

The arithmetic is in `src/engine/mapgeom.h/.cpp` and unit-tested in
`tests/unit/test_maptopdown.cpp`. `src/ui/maptopdown.cpp` keeps a view centre and square size per
map window. `TileCorners` is filled with the square's corners, so the radius overlays and legend
work without changes.

### 5.3 Which windows are top-down

The main map views (`MapWins[0..7]`) use the top-down style through the MapWin dispatch below.
The interface's other pictures of the map call `MapTopdown_ui()` and draw squares at the
interface's pixel size (the art at 2x, `MapTopdown_ui_size()`):

- the world map pane: the planet turned by 45° like the views, one k x k block per tile (k the
  largest that fits the whole planet's height), centred on the main view, whose outline is a
  plain rectangle; a round map repeats to the sides. Clicks map back through the same geometry;
- the status panes: the tile under the cursor as its square, and units and bases (the unit pane
  and the stack row) as the map draws them, flag included;
- the base window's resource map: the base's 21 tiles as a 5 x 5 block without its corners, worked
  tiles with their nutrients / minerals / energy as coloured digits; clicks pick tiles by square;
- the base window's support map: the world map's overview, centred on the base;
- support cost icons drawn on the 2-pixel grid at their own resolution;
- units in the base window (production, supported units, garrison) and the change-production list
  as the map's unit sprites; facility and project pictures there are drawn at half resolution and
  doubled.

The design workshop draws the design, its prototypes and each component box (the module's large
picture) the same way.

With the top-down style the MENU and COMMLINK buttons are drawn 4 pixels taller than their
14-pixel bar (its top and bottom halves, the face continued between), and the social engineering
window writes effects as a sign and a number ("-2EFF +2SUP") rather than a repeated sign, with a
taller faction power box: room for the pixel fonts' labels. The diplomacy window's leader box is
wider, its portrait at the bottom, its reputation and mood lines broken after their labels. The
info pane's faction dominance graph and score bars are drawn in 2 x 2 art pixels, the bars with
frames an art pixel wide.

Combat effects on a top-down map (`src/ui/boom.cpp`: shots, psi attacks, explosions, the planet
buster) are sized to the tiles, a shot one tile wide and an explosion one and a half, and every
frame is snapped to the map's art pixels (tile size over cell width, from the tile's corner): a
block more than half covered by the frame takes the frame's most common colour there, any other
block keeps the map under it.

Integration points, all dispatching on `MapTopdown_active(win)`:

| Concern | Where | Top-down behaviour |
| --- | --- | --- |
| Zoom and view size | `pfncZoomProcessing` (`src/ui/mapwin.cpp`) | Square size from the table in 5.1; fonts resized as for iso. |
| Pixel and tile | `pfncPtToTile`, `pfncTileToPoint` | Top-down variants; callers unchanged. |
| One tile | `MapWin_gen_terrain_poly` (`src/ui/mapterrain.cpp`) | `MapTopdown_gen_tile`. |
| Whole view | `pfncDrawMap`, `pfncRedrawMap` | Tile walk over the visible squares; full redraw instead of shifting the canvas. |
| Units, bases, cursor | `src/ui/vehdraw.cpp`, `src/ui/mapdraw.cpp`, `src/ui/win.cpp` | Sprites from the sheet. Base names use the normal label fonts. |
| Unit slides | `src/ui/scoot.cpp` | Same sprites while moving. |
| In-view checks, recentring | `src/ui/console.cpp`, `src/ui/win_mapview.cpp`, `src/ui/basewin.cpp` | `MapTopdown_tile_in_view` with a margin. |
| Radius overlays | `src/ui/mapwin_radius.cpp` | Square clip around the centre tile. |

Reference map dumps (`--dump --like`) are isometric only.

### 5.4 Limitations

- No elevation shading.
- Stacks show the top unit only.
- The style is fixed for the session.
- Fixed index table; a mod cannot add cells, only redraw them.

## 6. Compatibility and verification

- No mods, or `--no-mods`: all new globals stay at defaults, all dispatch calls take the current
  branches, and every existing code path is unchanged. Golden records (`ctest` `golden_tiny20`,
  `golden_late140`), mapdumps and the differential harness must be unaffected. The harness should
  pass `--no-mods` explicitly so a stray `mods/` folder in a working directory cannot change a run.
- Headless builds have no art loader. Mod discovery belongs in `src/platform` / `src/app`, not in
  `src/engine`, so `opensmac_headless` stays unaware of it; the style switch lives in `src/ui`.
- Saves and network state contain no mod identity in v1. Rendering does not affect engine state, so
  a mismatched mod cannot desync a network game, but players who want the same map view must use
  the same mod. Saving mod identity for a startup warning is a possible follow-up.

Tests included:

1. `tests/unit/test_mods.cpp`: manifest parsing/defaults/validation, folder ordering, extension
   allow-list, path-traversal rejection, override precedence using temporary directories, plus
   loading the checked-in sample mod. Follows the pure-logic-plus-thin-filesystem split used by
   `display` and `userdir` so the rules are testable without a game install.
2. `tests/unit/test_maptopdown.cpp`: tile→point→tile round trips on flat and round maps, the seam,
   neighbours as adjacent squares, and off-map points, against `engine/mapgeom.h`.
3. `mods_smoke` ctest: runs the sample-mod cases of `opensmac_unit` (no game data needed). A full
   `opensmac --mods ... --shot ...` launch is not part of CI because it needs the original game's
   data files.
4. Manual acceptance checklist: drop a recolour-only `TEXTURE.PCX` mod in `mods/`, verify art changes
   and all windows still render; drop the sample top-down mod, verify clicking tiles selects the
   tile under the cursor, scrolling, zooming, the world map, fog and unit/base markers; remove both
   mods and verify the original view returns.

## 7. Open questions and follow-ups

Implemented in the order (1) discovery + manifest, (2) art-path override, (3) style switch +
geometry, (4) tilesheet loader and tile renderer, (5) sample mod and smoke test. Possible follow-ups:

- Whether to show a count badge on unit stacks.
- Whether a runtime toggle (ini key or hotkey) is wanted once both renderers exist.
- Whether to add PNG decoding later; it would need a palette quantiser to fit the 8-bit pipeline.
- Whether the mod root should also be searched in the per-user directory (for read-only installs).
- Whether to save mod identity for a startup warning in saves / network state.

## 8. Bundled example: Classic Tiles

`mods/classic-tiles/` is a complete, playable mod in a low-colour, early-1990s style. All art is
original and drawn by code; no game files are read. It ships:

- `mod.ini`: `map_style=topdown` and a 16×16 sheet with `palette=sheet`.
- `tiles.pcx`: the 256×208 sheet, every cell of the table in 5.1.
- `generate.py`: rebuilds the sheet (`python3 generate.py [--preview FILE.png]`). It needs
  Python 3 and Pillow. The sheet is checked in, so Python is not needed to play.
- `ui.py` (called by `generate.py`): the game's own interface look (gunmetal console, navy panes,
  red / orange / blue bars) redrawn as chunky 2×2-pixel art: dithered metal, and the game's
  scanlined surfaces as solid colours, with
  `[art] palette=sheet`: the main screen's frame (`console2_A.pcx`, `console_A.pcx`), the menu,
  commlink and menu-column buttons (`console_x2_a.pcx`, `console_x_a.pcx`, `menu.pcx`,
  `menu2.pcx`), the info pane's slid states (`iface_*`), and in `interface.pcx` the 51 box styles,
  the large popup frame, the button bars, and the base window's buttons and bar textures
  (drop-downs, bar-chart button, arrows, nerve staple button, nutrient and resource cells). The rest of `interface.pcx` and `console_x*` is kept
  from the game with raw 254. Panes, popups, menus and the base window take the new boxes.
- `font.py` (called by `generate.py`): `font_body.pcx` (6 x 6 cells, 3 x 5 capitals and lower
  case), which most text uses, and `font.pcx` (8 x 8 cells, 5 x 7 letters) for fonts of 16 pixels
  and more, both at 2x (`[font] scale=2`): the pixel size of the interface and of the map at its
  default zoom.
- `README.md`: a short description.

`[art] pixelate` turns the citizen faces, psych and support icons (`newicons.pcx`, `aliencit.pcx`)
and the alien nerve staple button (`ter1wreck.pcx`) into 2×2 blocks.

The mod does not use `[mod] pixelate`: the art is already low-resolution and scales in whole steps with
the zoom. `[mod] pixelate` stays available for mods that want the whole screen in large pixels.
`tests/unit/test_mods.cpp` checks that the manifest, sheet size and palette setting stay valid.
