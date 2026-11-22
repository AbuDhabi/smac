// Pure geometry of the top-down renderer (engine/mapgeom.h).
#include "engine/mapgeom.h"
#include "unit.h"

namespace {

mapgeom::TopdownView view(int w, int h, bool flat, int ox = 0, int oy = 0, int tw = 16) {
    mapgeom::TopdownView v;
    v.map_width = w;
    v.map_height = h;
    v.flat = flat;
    v.origin_x = ox;
    v.origin_y = oy;
    v.tile_w = tw;
    return v;
}

}  // namespace

TEST_CASE("mapgeom: tile to point and back (flat map)") {
    auto v = view(20, 12, true);
    for (int y = 0; y < 12; y++) {
        for (int c = 0; c < 10; c++) {
            int x = c * 2 + (y & 1);
            int px, py;
            mapgeom::tile_to_point(v, x, y, &px, &py);
            int bx, by;
            REQUIRE(mapgeom::point_to_tile(v, px + 8, py + 8, &bx, &by));
            CHECK(bx == x);
            CHECK(by == y);
        }
    }
}

TEST_CASE("mapgeom: round map wraps columns") {
    auto v = view(20, 12, false, 18, 2, 20);
    for (int y = 2; y < 8; y++) {
        for (int c = 0; c < 10; c++) {
            int x = c * 2 + (y & 1);
            int px, py;
            mapgeom::tile_to_point(v, x, y, &px, &py);
            int bx, by;
            REQUIRE(mapgeom::point_to_tile(v, px + 10, py + 10, &bx, &by));
            CHECK(bx == x);
            CHECK(by == y);
        }
    }
    // A tile below the origin's column wraps to the right, like the isometric view.
    int px, py;
    mapgeom::tile_to_point(v, 0, 3, &px, &py);
    CHECK(px >= 0);
}

TEST_CASE("mapgeom: pixel offset and outside points") {
    auto v = view(20, 12, true);
    v.pixel_x = 7;
    v.pixel_y = 3;
    int px, py;
    mapgeom::tile_to_point(v, 4, 2, &px, &py);
    int bx, by;
    REQUIRE(mapgeom::point_to_tile(v, px + 8, py + 8, &bx, &by));
    CHECK(bx == 4);
    CHECK(by == 2);
    CHECK_FALSE(mapgeom::point_to_tile(v, 0, 0, &bx, &by));  // left of pixel_x
    CHECK_FALSE(mapgeom::point_to_tile(v, 1000, 1000, &bx, &by));
}
