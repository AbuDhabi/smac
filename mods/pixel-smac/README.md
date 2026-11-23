# Pixelated Alpha Centauri

A graphics-only mod that keeps Alpha Centauri's original art and palette, but renders it with
double-size pixels and puts the map on classic square tiles. Nothing about the game's rules,
saves or network state changes.

## What is here

- `mod.ini` — selects `map_style=topdown` and `pixelate=2`.
- `tiles.pcx` — an 8×4 sheet of 32×32 cells. The base terrain cells are the game's own
  `TEXTURE.PCX` textures, downscaled with nearest-neighbour sampling so the map is still
  recognisably Alpha Centauri. Overlay cells reuse the original river, road, mag-tube, fungus and
  sea-fungus textures, including their transparent index.
- `generate.py` — rebuilds `tiles.pcx` from a local SMAC/SMACX install.

The engine applies `pixelate=2` to the finished frame: every 2×2 block of screen pixels becomes
one colour, then the frame is displayed at the normal size. That makes every pixel twice as wide
and twice as tall (four times the area), turns a one-pixel line into a two-pixel line, and keeps
all windows and buttons in their original positions. Because it is a screen filter, the map,
interface, text and cursor all use the same chunk size.

## Regenerating

```sh
python3 generate.py /path/to/smac
```

Requires Python 3 and Pillow. The script reads `TEXTURE.PCX`, `PALETTE.PCX` and the seven shipped
faction `.pcx` files. The generated sheet is checked in, so the original game is not needed to
play the mod.

## Playing

Copy this folder into `mods/` next to `opensmac` (or pass `--mods /path/to/mods`). Mods are
discovered at startup; with `--no-mods` or an empty `mods/` folder the original isometric renderer
and normal-size pixels are unchanged.

See `docs/MODDING.md` for the full mod format and tile-index table.
