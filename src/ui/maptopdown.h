// Top-down map renderer for graphics mods (docs/MODDING.md): square tiles, mod tilesheet art.
// It keeps the engine's map coordinates, wrapping and input dispatch; the diamond grid is turned by
// 45 degrees so every tile is a square (engine/mapgeom.h). The map views use it through the MapWin
// dispatch; the interface's pictures of the map (the world map pane, the status panes, the base
// window's resource map and support map) call the MapTopdown_ui functions below.
#pragma once
#include <cstdint>

#include "ui/mapstyle.h"

struct Buffer;

// Loads the tilesheet. On success the caller may select MapStyle::kTopdown; on failure nothing is
// changed and a diagnostic is printed.
bool MapTopdown_init(const TopdownArt& art);
// Whether this map window is drawn top-down: the style is on and it is one of the map views
// (MapWins).
bool MapTopdown_active(uint8_t* win);

// Geometry and drawing entry points dispatched to from the MapWin code.
void MapTopdown_zoom_processing(uint8_t* win);
void MapTopdown_tile_to_point(uint8_t* win, int32_t x, int32_t y, int32_t* px, int32_t* py);
int32_t MapTopdown_point_to_tile(uint8_t* win, int32_t px, int32_t py, int32_t* out_x, int32_t* out_y);
bool MapTopdown_tile_in_view(uint8_t* win, int32_t x, int32_t y, int32_t margin);
// Every visible cell's tile, in drawing order (a tile can show twice when the view is wider than a
// round map).
void MapTopdown_for_each_tile(uint8_t* win, void (*fn)(void* ctx, int32_t x, int32_t y), void* ctx);
template <typename F>
void MapTopdown_for_each(uint8_t* win, F& f) {
    MapTopdown_for_each_tile(
        win, [](void* c, int32_t x, int32_t y) { (*static_cast<F*>(c))(x, y); }, &f);
}
// Moves the view by whole cells on the screen (shift + direction keys).
void MapTopdown_scroll(uint8_t* win, int32_t cells_right, int32_t cells_down);
// Screen direction keys: the map direction (NearOffset index) moving one cell that way.
int32_t MapTopdown_key_dir(int32_t iso_dir);
// The view outline as four map points, unwrapped (corners clockwise from top-left), for the world map.
void MapTopdown_view_corners(uint8_t* win, int32_t xs[4], int32_t ys[4]);

int32_t MapTopdown_gen_tile(Buffer* dest, uint8_t* win, int32_t faction_id, int32_t options, int32_t zoom, int32_t x,
                            int32_t y, int32_t px, int32_t py);
// A vehicle drawn on the tile whose square starts at (px, py) (also mid-slide).
void MapTopdown_draw_veh(Buffer* dest, uint8_t* win, int32_t veh_id, int32_t px, int32_t py);
// A base drawn on its tile.
void MapTopdown_draw_base(Buffer* dest, uint8_t* win, int32_t base_id, int32_t px, int32_t py);
// The blinking map cursor over its tile.
void MapTopdown_draw_cursor(Buffer* dest, uint8_t* win, int32_t x, int32_t y);

// ---- the interface's pictures of the map ----
// Whether the interface draws its map pictures top-down (the style is on and the sheet loaded).
bool MapTopdown_ui();
// The square size of interface pictures: the art at twice its size, the interface's pixel size.
int32_t MapTopdown_ui_size();
// One tile, unit or base on a square of size s at (px, py), as faction f knows the map.
void MapTopdown_draw_tile(Buffer* dest, int32_t f, int32_t x, int32_t y, int32_t px, int32_t py, int32_t s);
// flag = false leaves out the faction flag, order letter and health bar (a design, not a unit).
void MapTopdown_draw_unit(Buffer* dest, int32_t veh_id, int32_t px, int32_t py, int32_t s, bool flag = true);
void MapTopdown_draw_base_marker(Buffer* dest, int32_t base_id, int32_t px, int32_t py, int32_t s);
// A unit design (Units[unit_id]) as the map draws its units, without flag: the chassis or role
// sprite with its weapon, armour and ability overlays.
void MapTopdown_draw_design(Buffer* dest, int32_t unit_id, int32_t faction, int32_t px, int32_t py, int32_t s);
// A module's picture centred on a square of size s: kind 0 chassis, 1 weapon, 2 armour, 3 reactor,
// 4 ability (id: the component's index).
void MapTopdown_draw_part(Buffer* dest, int32_t kind, int32_t id, int32_t faction, int32_t px, int32_t py, int32_t s);
// A worked tile's nutrients, minerals and energy along the bottom of its square.
void MapTopdown_draw_yields(Buffer* dest, int32_t px, int32_t py, int32_t s, const int32_t yields[3]);

// An overview of the planet: one block of k x k pixels per tile, turned as the map views are, in
// the rectangle (left, top, width, height) around tile (center_x, center_y).
struct TopdownOverview {
    int32_t left = 0, top = 0, width = 0, height = 0;
    int32_t center_x = 0, center_y = 0, k = 1;
};
// The largest block size at which the whole planet fits the rectangle's height.
TopdownOverview MapTopdown_overview_fit(int32_t left, int32_t top, int32_t width, int32_t height, int32_t cx,
                                        int32_t cy);
void MapTopdown_draw_overview(Buffer* dest, const TopdownOverview& o, int32_t f);
// The block of a tile (its nearest copy), and the tile under a point (false: off the planet).
void MapTopdown_overview_to_point(const TopdownOverview& o, int32_t x, int32_t y, int32_t* px, int32_t* py);
bool MapTopdown_overview_to_tile(const TopdownOverview& o, int32_t px, int32_t py, int32_t* x, int32_t* y);
// The outline of what map view `win` shows.
void MapTopdown_overview_draw_view(Buffer* dest, const TopdownOverview& o, uint8_t* win);
