// Pure geometry of the top-down renderer (engine/mapgeom.h).
#include "engine/mapgeom.h"
#include "unit.h"

namespace {

mapgeom::TopdownView view(int w, int h, bool flat, int cx = 10, int cy = 6, int tile = 16) {
    mapgeom::TopdownView v;
    v.map_width = w;
    v.map_height = h;
    v.flat = flat;
    v.center_x = cx;
    v.center_y = cy;
    v.tile = tile;
    v.width = 640;
    v.height = 480;
    return v;
}

void check_round_trip(const mapgeom::TopdownView& v, int x, int y) {
    int px, py, bx = -1, by = -1;
    mapgeom::tile_to_point(v, x, y, &px, &py);
    REQUIRE(mapgeom::point_to_tile(v, px + v.tile / 2, py + v.tile / 2, &bx, &by));
    CHECK(bx == x);
    CHECK(by == y);
    // Every corner pixel of the square belongs to the same tile.
    REQUIRE(mapgeom::point_to_tile(v, px, py, &bx, &by));
    CHECK(bx == x);
    REQUIRE(mapgeom::point_to_tile(v, px + v.tile - 1, py + v.tile - 1, &bx, &by));
    CHECK(by == y);
}

}  // namespace

TEST_CASE("mapgeom: tile to point and back (flat map)") {
    auto v = view(20, 12, true);
    for (int y = 0; y < 12; y++)
        for (int x = y & 1; x < 20; x += 2) check_round_trip(v, x, y);
}

TEST_CASE("mapgeom: round map wraps columns") {
    auto v = view(20, 12, false, 18, 4, 20);
    for (int y = 0; y < 12; y++)
        for (int x = y & 1; x < 20; x += 2) check_round_trip(v, x, y);
    // Across the seam: x = 0 is drawn next to x = 18, not a map width away.
    int ax, ay, bx, by;
    mapgeom::tile_to_point(v, 19, 5, &ax, &ay);
    mapgeom::tile_to_point(v, 0, 6, &bx, &by);  // south-east neighbour of (19, 5) across the seam
    CHECK(bx == ax);
    CHECK(by == ay + 20);
}

TEST_CASE("mapgeom: the eight neighbours are the eight adjacent squares") {
    auto v = view(40, 30, true, 20, 14);
    int px, py;
    mapgeom::tile_to_point(v, 20, 14, &px, &py);
    CHECK(px == (640 - 16) / 2);
    CHECK(py == (480 - 16) / 2);
    const int dx[8] = {1, 2, 1, 0, -1, -2, -1, 0};
    const int dy[8] = {-1, 0, 1, 2, 1, 0, -1, -2};
    for (int i = 0; i < 8; i++) {
        int nx, ny;
        mapgeom::tile_to_point(v, 20 + dx[i], 14 + dy[i], &nx, &ny);
        int ca = (nx - px) / 16, cb = (ny - py) / 16;
        CHECK((nx - px) % 16 == 0);
        CHECK((ny - py) % 16 == 0);
        CHECK(ca >= -1);
        CHECK(ca <= 1);
        CHECK(cb >= -1);
        CHECK(cb <= 1);
        CHECK((ca != 0 || cb != 0));
    }
    // North-east is screen right, south-east is screen down.
    int nx, ny;
    mapgeom::tile_to_point(v, 21, 13, &nx, &ny);
    CHECK(nx == px + 16);
    CHECK(ny == py);
    mapgeom::tile_to_point(v, 21, 15, &nx, &ny);
    CHECK(nx == px);
    CHECK(ny == py + 16);
}

TEST_CASE("mapgeom: off-map points and view margins") {
    auto v = view(20, 12, true, 10, 0);
    int bx, by;
    // Above the centre tile at the pole: off the map.
    CHECK_FALSE(mapgeom::point_to_tile(v, 320, 10, &bx, &by));
    CHECK(mapgeom::tile_in_view(v, 10, 0, 2));
    auto w = view(200, 120, false, 100, 60);
    CHECK(mapgeom::tile_in_view(w, 104, 60, 3));
    CHECK_FALSE(mapgeom::tile_in_view(w, 160, 60, 0));
}
