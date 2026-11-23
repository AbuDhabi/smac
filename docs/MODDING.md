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

## 5. Top-down map style

### 5.1 tilesheet format

A mod with `map_style=topdown` must ship an 8-bit PCX organised as a grid of equal cells. Default
cell size 32x32, default 8 columns, so the reference sheet is 256x128 with 32 cells in row-major
order. Indices are fixed; unused cells may be blank but must exist. `columns` defaults to 8; a value
of `0` derives it from the sheet width. `tests/data/mods/topdown-demo` is a checked-in example.

**Palette convention:** the engine adds the art offset 10 to every PCX pixel while decoding, so
store *raw art indices* in the sheet as you would in the original game's art. Raw 255 becomes the
transparent key 9; raw 0 becomes 10. The game palette (`PALETTE.PCX`, possibly replaced by a mod) is
the only palette used for display — the tilesheet's embedded palette is read but not installed, so
use indices 10..245 of the game palette for visible colours.

| Index | Cell | Selected when |
| --- | --- | --- |
| 0 | deep ocean | ocean, elevation 0 |
| 1 | shallow ocean | ocean, elevation 1 |
| 2 | coastal water | ocean, elevation 2 |
| 3 | deep-water variant | reserved |
| 4–7 | land by rainfall | land; index `4 + ((climate & 0x18) >> 3)` |
| 8 | xenofungus | land, `items & 0x20` |
| 9 | sea fungus | ocean, `items & 0x20` |
| 10 | unexplored / fog | tile not visible to the viewer (drawn instead of the whole tile) |
| 11 | reserved | — |
| 12 | river | `items & 0x80` |
| 13 | road | `items & 0x4` |
| 14 | mag tube | `items & 0x8` |
| 15 | bonus resource | bonus present |
| 16–23 | faction tokens | 8 factions; unit and base marker |
| 24 | cursor / selection outline | selected tile |
| 25–31 | reserved | — |

Elevation uses the existing convention: ocean is `(climate & 0xE0) < 0x60`, land is at or above it
(`src/engine/map.h:55-56`, `src/ui/mapterrain.cpp:112`). Draw order:

`base terrain → river → road/mag tube → fungus → bonus → faction token → cursor`; an unseen tile is
replaced entirely by cell 10, so fog is not an overlay in v1.

Fog uses the same visibility rule as the isometric renderer (`src/ui/mapterrain.cpp:147-159`):
omniscient view, spectator (`f < 0`), disabled fog preference and very low zoom all show the tile;
otherwise an unseen tile is drawn as cell 10 and no overlays or units are drawn.

### 5.2 Geometry

SMAC tiles are stored two per row with x having the parity of y:
`tile(x, y) = MapTiles[MapHalfX * y + (x >> 1)]` (`src/ui/mapwin.cpp:47`). The top-down renderer
keeps this coordinate system — all engine code, input handling and saved games keep using the same
`(x, y)` — but places tiles on a true (non-staggered) square grid. The pure arithmetic lives in
`src/engine/mapgeom.h/.cpp` (unit-tested without the UI); `src/ui/maptopdown.cpp` fills the view from
the `MapWin` and delegates:

```
tile_w = tile_h = max(4, q * 4)              // q from mapwin.cpp:242; iso uses 8q x 4q
col    = (x >> 1) - (origin_x >> 1)          // wrapped into [0, MapHalfX) for round maps
topx   = pixel_x + col * tile_w
topy   = pixel_y + (y - origin_y) * tile_h
```

`pfncTileToPoint` returns the cell's top-left, matching the existing convention. The inverse
`pfncPtToTile` finds `row = (py - pixel_y) / tile_h`, then `col = (px - pixel_x) / tile_w` (plus
the origin column), then converts back with parity `x = 2 * (origin_col + col) + (y & 1)`, wrapping
columns on round maps (`MapToggleFlat`, `src/ui/mapwin.cpp:37-43`). Rows are aligned — this is a
true square grid, not a staggered/brick grid. No elevation offsets are applied in top-down mode.

`TileCorners` (`src/ui/mapwin.h:33`) must be filled by the top-down tile renderer as the square's
TL, TR, BR, BL corners in the W, N, E, S order the rest of the code expects. This keeps the radius
overlays and legend (`src/ui/mapwin_radius.cpp`) working without rewriting them.

### 5.3 Integration points

Add a small style switch, e.g. `src/ui/mapstyle.h` / `.cpp`:
`enum class MapStyle { kIsometric, kTopdown }; void ui_set_map_style(...); MapStyle ui_map_style();`
Defaults to isometric, set once at startup from the mods. Then dispatch at these points:

| Concern | Current code | Top-down behaviour |
| --- | --- | --- |
| Zoom / visible range | `pfncZoomProcessing`, `src/ui/mapwin.cpp:239-335` | Same function computes square tile size, rows/cols and `VisibleTiles`; keep origin/cursor logic. |
| Pixel ↔ tile | `pfncPtToTile` / `pfncTileToPoint`, `src/ui/mapwin.cpp:337-422` | Call top-down variants when style is active. All callers (mouse handling `src/ui/console_mouse.cpp:276,320,453`, radius code, destination lines, tutorial, etc.) are unchanged. |
| One tile | `MapWin_gen_terrain_poly`, `src/ui/mapterrain.cpp:97` | Dispatch to `MapTopdown_gen_tile` with the same signature; preserve the `WorldMapWin` early return at line 105. |
| Whole view | `pfncDrawMap`, `src/ui/mapwin.cpp:670-710` | Keep the tile walk; in top-down mode skip `MapWin_draw_vehicles` and let the top-down tile renderer draw faction tokens. Keep base names, overlays, legend and wars. |
| Scrolled redraw | `pfncRedrawMap`, `src/ui/mapwin.cpp:712-835` | Force a full redraw in top-down mode (`scrolling = 0`). The canvas-shift math is specific to diamonds; full redraw is simpler and fast enough for v1. |
| Terrain cache | `pfncMapGetCornerYOffset`, `src/ui/mapwin.cpp:426-498` | Not used by top-down drawing; leave it intact for isometric mode and mapdumps. |
| Units / bases | `src/ui/vehdraw.cpp`, `MapWin_draw_base_names` | Drawn as faction-token cells (16–23) from the tilesheet, centred in the tile. Isometric sprite stacks are not drawn. Base *names* still use the existing label fonts. |
| World map / minimap | `src/ui/mapdraw.cpp`, `MapWin_gen_terrain_poly` | Uses the same style, so it also shows square tiles. Reuse the same sheet at a smaller cell size; no separate art. |
| Dumps / harness | `ui_mapdump_like`, `src/ui/mapwin.cpp:118-215` | Reference dumps are isometric. In top-down mode refuse `--like` with a clear message; plain `--dump` still writes the canvas and palette. |

New files: `src/ui/maptopdown.h`, `src/ui/maptopdown.cpp`, `src/ui/mapstyle.h`, `src/ui/mapstyle.cpp`,
`src/platform/modding.h`, `src/platform/modding.cpp`, `src/engine/mapgeom.h`, `src/engine/mapgeom.cpp`,
`tests/data/mods/topdown-demo/*`. Sources are auto-globbed by CMake (`CMakeLists.txt:56-61, 112-116,
134`); the test target gets `OPENSMAC_SOURCE_DIR` so it can read the fixture.

### 5.4 Deliberate limitations of the first renderer

- Overlays are the fixed set in the index table; per-tile road *direction*, coast shape, river
  direction and terrain transitions are not drawn. A mod can use several visually distinct cells
  only through the listed index mapping.
- Faction tokens are one cell per faction, not individual vehicle sprites. Stacks show one token.
- No elevation shading or lighting; the top-down sheet is drawn as-is.
- The style is global to all map windows and fixed for the session.

These are scope choices, not format limits: the index table can grow without changing the manifest
or the mod loader.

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
2. `tests/unit/test_maptopdown.cpp`: tile→point→tile round trips for both parities, round-map wrap
   and pixel offsets, against `engine/mapgeom.h`.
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

- The exact appearance of the 32 cells is up to mod authors; the shipped sample is only a demo.
- Whether to show one token per stack or a count badge. One token per faction is the v1 choice.
- Whether a runtime toggle (ini key or hotkey) is wanted once both renderers exist.
- Whether to add PNG decoding later; it would need a palette quantiser to fit the 8-bit pipeline.
- Whether the mod root should also be searched in the per-user directory (for read-only installs).
- Whether to save mod identity for a startup warning in saves / network state.

## 8. Bundled example: Pixelated Alpha Centauri

`mods/pixel-smac/` is a complete, playable first mod. It selects the top-down style, asks for
`pixelate=2`, and ships:

- `tiles.pcx` — 8×4 cells of 32×32 pixels. Base cells 0–7 are the game's own `TEXTURE.PCX`
  terrain textures (deep/shallow/coastal water, arid, moist, rainy, forest) downscaled with
  nearest-neighbour sampling. Cells 8–10 are the original xenofungus, sea fungus and a dark fog
  pattern; cells 12–14 reuse the original river, road and mag-tube textures; 15–24 are the bonus
  gem, eight faction tokens and the selection cursor.
- `generate.py` — rebuilds `tiles.pcx` and `mod.ini` from a local SMAC/SMACX install
  (`python3 generate.py /path/to/smac`). It reads `TEXTURE.PCX`, `PALETTE.PCX` and the faction
  `.pcx` files, and writes the sheet in the game's own raw-index convention. Requires Python 3
  and Pillow; the generated sheet is checked in, so the original game is not needed to play.
- `README.md` — short description and regeneration instructions.

The result is deliberately still Alpha Centauri: the original textures, palette, transparent
index, faction colours and terrain meanings are preserved. Only the sampling (square cells instead
of diamonds) and the screen's pixel size change. `tests/unit/test_mods.cpp` checks that the shipped
manifest, `pixelate` key, sheet dimensions and 8-bit palette trailer stay valid.
