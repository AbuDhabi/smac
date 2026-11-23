// Pure geometry of the top-down map view (see mapgeom.h).
#include "engine/mapgeom.h"

#include <algorithm>

namespace mapgeom {
namespace {
int32_t half(const TopdownView& v) { return std::max(1, v.map_width / 2); }

int32_t wrap_col(int32_t col, const TopdownView& v) {
    if (!v.flat) {
        col %= half(v);
        if (col < 0) col += half(v);
    }
    return col;
}
}  // namespace

void tile_to_point(const TopdownView& v, int32_t x, int32_t y, int32_t* px, int32_t* py) {
    int32_t col = (x >> 1) - (v.origin_x >> 1);
    if (!v.flat) col = wrap_col(col, v);  // the visible copy of a wrapped column is to the right
    int32_t w = std::max(1, v.tile_w);
    // A true square grid: every row starts at the same column, with no isometric half-tile stagger.
    *px = v.pixel_x + col * w;
    *py = v.pixel_y + (y - v.origin_y) * w;
}

bool point_to_tile(const TopdownView& v, int32_t px, int32_t py, int32_t* x, int32_t* y) {
    int32_t w = std::max(1, v.tile_w);
    px -= v.pixel_x;
    py -= v.pixel_y;
    if (px < 0 || py < 0) return false;
    int32_t row = py / w;
    int32_t ty = v.origin_y + row;
    if (ty < 0 || ty >= v.map_height) return false;
    int32_t col = wrap_col((v.origin_x >> 1) + (px >= 0 ? px / w : -1), v);
    if (col < 0 || col >= half(v)) return false;
    int32_t tx = col * 2 + (ty & 1);
    if (v.flat && (tx < 0 || tx >= v.map_width)) return false;
    *x = tx;
    *y = ty;
    return true;
}

}  // namespace mapgeom
