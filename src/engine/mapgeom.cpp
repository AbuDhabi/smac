// Pure geometry of the top-down map view (see mapgeom.h).
#include "engine/mapgeom.h"

#include <algorithm>

namespace mapgeom {
namespace {
int32_t floor_div(int32_t a, int32_t b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
int32_t size(const TopdownView& v) { return std::max(1, v.tile); }
int32_t origin_x(const TopdownView& v) { return (v.width - size(v)) / 2; }
int32_t origin_y(const TopdownView& v) { return (v.height - size(v)) / 2; }
}  // namespace

void tile_to_cell(const TopdownView& v, int32_t x, int32_t y, int32_t* a, int32_t* b) {
    int32_t dx = x - v.center_x, dy = y - v.center_y;
    if (!v.flat && v.map_width > 1) {
        // The copy of the column nearest the centre.
        int32_t w = v.map_width, h = w / 2;
        dx = ((dx + h) % w + w) % w - h;
    }
    // dx + dy is even when both tiles are real (x + y even), so the halves are exact.
    *a = (dx - dy) / 2;
    *b = (dx + dy) / 2;
}

bool cell_to_tile(const TopdownView& v, int32_t a, int32_t b, int32_t* x, int32_t* y) {
    int32_t tx = v.center_x + a + b, ty = v.center_y + b - a;
    if (ty < 0 || ty >= v.map_height) return false;
    if (v.flat) {
        if (tx < 0 || tx >= v.map_width) return false;
    } else if (v.map_width > 0) {
        tx = (tx % v.map_width + v.map_width) % v.map_width;
    }
    *x = tx;
    *y = ty;
    return true;
}

void cell_to_point(const TopdownView& v, int32_t a, int32_t b, int32_t* px, int32_t* py) {
    *px = origin_x(v) + a * size(v);
    *py = origin_y(v) + b * size(v);
}

void visible_cells(const TopdownView& v, int32_t* a0, int32_t* a1, int32_t* b0, int32_t* b1) {
    int32_t s = size(v);
    *a0 = floor_div(-origin_x(v), s);
    *a1 = floor_div(v.width - 1 - origin_x(v), s);
    *b0 = floor_div(-origin_y(v), s);
    *b1 = floor_div(v.height - 1 - origin_y(v), s);
}

void tile_to_point(const TopdownView& v, int32_t x, int32_t y, int32_t* px, int32_t* py) {
    int32_t a, b;
    tile_to_cell(v, x, y, &a, &b);
    cell_to_point(v, a, b, px, py);
}

bool point_to_tile(const TopdownView& v, int32_t px, int32_t py, int32_t* x, int32_t* y) {
    int32_t s = size(v);
    return cell_to_tile(v, floor_div(px - origin_x(v), s), floor_div(py - origin_y(v), s), x, y);
}

bool tile_in_view(const TopdownView& v, int32_t x, int32_t y, int32_t margin) {
    int32_t px, py, s = size(v);
    tile_to_point(v, x, y, &px, &py);
    return px >= margin * s && py >= margin * s && px + s <= v.width - margin * s &&
           py + s <= v.height - margin * s;
}

}  // namespace mapgeom
