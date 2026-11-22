// Pure geometry of the top-down map view (docs/MODDING.md). Kept free of globals and UI types so it
// can be unit-tested; src/ui/maptopdown.cpp fills TopdownView from the MapWin and delegates here.
#pragma once
#include <cstdint>

namespace mapgeom {

struct TopdownView {
    int32_t origin_x = 0, origin_y = 0;  // tile at the top-left of the view (x + y is even)
    int32_t pixel_x = 0, pixel_y = 0;    // sub-tile scroll offset
    int32_t tile_w = 16;                  // square cell size in map pixels
    int32_t map_width = 0, map_height = 0;
    bool flat = false;  // non-wrapping map
};

void tile_to_point(const TopdownView& v, int32_t x, int32_t y, int32_t* px, int32_t* py);

// Returns false if the point is above/left of the view or outside a flat map's rows.
bool point_to_tile(const TopdownView& v, int32_t px, int32_t py, int32_t* x, int32_t* y);

}  // namespace mapgeom
