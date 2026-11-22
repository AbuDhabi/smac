// Top-down map renderer for graphics mods (docs/MODDING.md): square tiles, mod tilesheet art.
// It keeps the engine's map coordinates, parity, wrapping and input dispatch; only geometry and tile
// drawing differ from the isometric MapWin.
#pragma once
#include <cstdint>

#include "ui/mapstyle.h"

struct Buffer;

// Loads the tilesheet. On success the caller may select MapStyle::kTopdown; on failure nothing is
// changed and a diagnostic is printed.
bool MapTopdown_init(const TopdownArt& art);
// The four geometry/drawing entry points dispatched to from mapwin.cpp / mapterrain.cpp.
void MapTopdown_zoom_processing(uint8_t* win);
void MapTopdown_tile_to_point(uint8_t* win, int32_t x, int32_t y, int32_t* px, int32_t* py);
int32_t MapTopdown_point_to_tile(uint8_t* win, int32_t px, int32_t py, int32_t* out_x, int32_t* out_y);
int32_t MapTopdown_gen_tile(Buffer* dest, uint8_t* win, int32_t faction_id, int32_t options, int32_t zoom, int32_t x,
                            int32_t y, int32_t px, int32_t py);
