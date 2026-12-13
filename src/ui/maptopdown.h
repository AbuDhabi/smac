// Top-down map renderer for graphics mods (docs/MODDING.md): square tiles, mod tilesheet art.
// It keeps the engine's map coordinates, wrapping and input dispatch; the diamond grid is turned by
// 45 degrees so every tile is a square (engine/mapgeom.h). Only the map views use it: the world
// map pane, the base window, the go-to preview and the status panes keep the isometric renderer.
#pragma once
#include <cstdint>

#include "ui/mapstyle.h"

struct Buffer;

// Loads the tilesheet. On success the caller may select MapStyle::kTopdown; on failure nothing is
// changed and a diagnostic is printed.
bool MapTopdown_init(const TopdownArt& art);
// Whether this map window is drawn top-down: the style is on and it is one of the map views
// (MapWins); the world map, the base window's overview and the go-to preview stay isometric.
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
