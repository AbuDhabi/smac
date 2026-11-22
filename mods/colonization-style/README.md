# Colonization-style Alpha Centauri

A graphics-only mod that renders Alpha Centauri's map as classic square tiles, using the 256-colour
VGA palette and dithered 16×16 terrain vocabulary of *Sid Meier's Colonization* (1994). The content
is still Alpha Centauri: ocean, land by rainfall, xenofungus, rivers, roads, mag tubes, faction
markers and the selection cursor all keep their SMAC meanings — only the art language changes.

## What is here

- `mod.ini` — selects `map_style=topdown` and the 8×4 sheet of 32×32 cells.
- `tiles.pcx` — the top-down tilesheet. Cells 0–7 reuse Colonization's own terrain dither patterns
  (deep/shallow/coastal water, desert, plains, grassland, forest); cells 8–10 are purple/blue-green
  fungus and fog redrawn in the same dither style; cells 12–24 are new overlays (river, road, mag
  tube, bonus resource, eight faction tokens, cursor).
- `PALETTE.PCX` — replaces the game palette with the Colonization VGA palette for indices 10–245,
  so all on-screen art shares the same period colour range. The static system colours (0–9,
  246–255) are preserved by the engine.
- `generate.py` — rebuilds `tiles.pcx` and `PALETTE.PCX` from a local Colonization install.

## Regenerating

```sh
python3 generate.py /path/to/SMColoni/COLONIZE
```

Requires Python 3 and Pillow. It reads `TERRAIN.SS` (MADSPACK/FAB/SS container) and writes the
two PCX files plus `mod.ini` in this folder. The generated files are checked in, so the original
game is not needed to play the mod.

## Playing

Copy this folder into `mods/` next to `opensmac` (or pass `--mods /path/to/mods`). Mods are
discovered at startup; with `--no-mods` or an empty `mods/` folder the original isometric renderer
and palette are unchanged. Saves, rules and the network protocol are unaffected.

See `docs/MODDING.md` for the full mod format and tile-index table.
