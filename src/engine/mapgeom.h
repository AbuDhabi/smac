// Pure geometry of the top-down map view (docs/MODDING.md). Kept free of globals and UI types so it
// can be unit-tested; src/ui/maptopdown.cpp fills TopdownView from the MapWin and delegates here.
//
// SMAC stores the map as a checkerboard: tile (x, y) exists when x + y is even, and its eight
// neighbours are (x +- 1, y +- 1), (x +- 2, y) and (x, y +- 2). The isometric view draws each tile as
// a diamond. The top-down view turns that diamond grid by 45 degrees so every tile is a square and
// every neighbour shares an edge or a corner with it:
//
//   screen column a = (x - y) / 2      screen row b = (x + y) / 2
//
// so screen right is the map's north-east (x + 1, y - 1), screen down its south-east (x + 1, y + 1),
// screen up its north-west and screen left its south-west. Map distances, unit moves and production
// radii are unchanged: a move of one tile is always a move to an adjacent square.
#pragma once
#include <cstdint>

namespace mapgeom {

struct TopdownView {
    int32_t center_x = 0, center_y = 0;  // tile drawn in the middle of the view (x + y is even)
    int32_t tile = 16;                    // square cell size in pixels
    int32_t width = 0, height = 0;        // view size in pixels
    int32_t map_width = 0, map_height = 0;
    bool flat = false;  // non-wrapping map
};

// Screen cell (a, b) relative to the centre tile's cell; (0, 0) is the centre tile.
void tile_to_cell(const TopdownView& v, int32_t x, int32_t y, int32_t* a, int32_t* b);
// False when the cell is off the map (beyond a pole, or past the edge of a flat map).
bool cell_to_tile(const TopdownView& v, int32_t a, int32_t b, int32_t* x, int32_t* y);
// Top-left pixel of a cell.
void cell_to_point(const TopdownView& v, int32_t a, int32_t b, int32_t* px, int32_t* py);
// Range of cells that touch the view, inclusive.
void visible_cells(const TopdownView& v, int32_t* a0, int32_t* a1, int32_t* b0, int32_t* b1);

// Top-left pixel of the tile's square. A round map draws the copy of the tile nearest the centre.
void tile_to_point(const TopdownView& v, int32_t x, int32_t y, int32_t* px, int32_t* py);
// False when the point is off the map.
bool point_to_tile(const TopdownView& v, int32_t px, int32_t py, int32_t* x, int32_t* y);
// Whether the tile's square lies inside the view with `margin` whole cells to spare on every side.
bool tile_in_view(const TopdownView& v, int32_t x, int32_t y, int32_t margin);

}  // namespace mapgeom
