// Top-down map renderer (see maptopdown.h). See docs/MODDING.md for the tilesheet's cell indices.
#include "ui/maptopdown.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "engine/base.h"
#include "engine/globals.h"
#include "engine/map.h"
#include "engine/mapgeom.h"
#include "engine/types/enums.h"
#include "engine/ui_bridge.h"
#include "ui/gfx.h"
#include "ui/mapwin.h"

namespace {

Buffer g_sheet;
TopdownArt g_art;
bool g_ready = false;
constexpr int32_t kKey = 9;  // raw art index 255 + the art pixel offset 10

int32_t trunc_div4(int32_t v) { return (v + ((v >> 31) & 3)) >> 2; }
int32_t trunc_div16(int32_t v) { return (v + ((v >> 31) & 0xF)) >> 4; }

// Same q as the isometric renderer (mapwin.cpp:252): (zoom + 16) * 50 / 16, rounded to a multiple of 4.
int32_t tile_size_for_zoom(int32_t zoom) {
    int32_t scale = ZoomNum < 1 ? trunc_div16((zoom + 0x10) * 0x32) : ZoomNum * 0x32 / ZoomDenom;
    int32_t q = std::max(1, trunc_div4(scale + 1));
    return std::max(4, q * 4);
}

int32_t tile_size(uint8_t* win) { return tile_size_for_zoom(map_win(win).zoom); }

int32_t wrap_x(int32_t x) {
    if ((MapToggleFlat & 1) != 0 || MapAreaX <= 0) return x;
    if (x < 0) x += MapAreaX;
    else if (x >= MapAreaX) x -= MapAreaX;
    return x;
}

MAP* tile(int32_t x, int32_t y) { return &MapTiles[MapHalfX * y + (x >> 1)]; }

// Nearest-neighbour scaled copy of one tilesheet cell. Overlay cells use the art's transparent
// index; base cells are copied whole.
void cell(Buffer* dest, int32_t index, int32_t dx, int32_t dy, int32_t dw, int32_t dh, bool transparent) {
    if (!g_ready || index < 0 || index >= g_art.columns * (g_sheet.height / g_art.cell_height)) return;
    int32_t sx0 = (index % g_art.columns) * g_art.cell_width;
    int32_t sy0 = (index / g_art.columns) * g_art.cell_height;
    int32_t l = std::max(dx, dest->clip.left), r = std::min(dx + dw, dest->clip.right);
    int32_t t = std::max(dy, dest->clip.top), b = std::min(dy + dh, dest->clip.bottom);
    for (int32_t y = t; y < b; y++) {
        int32_t sy = sy0 + (y - dy) * g_art.cell_height / dh;
        if (sy < 0 || sy >= g_sheet.height) continue;
        const uint8_t* src = g_sheet.data + (size_t)sy * g_sheet.stride;
        uint8_t* dst = dest->data + (size_t)y * dest->stride;
        for (int32_t x = l; x < r; x++) {
            int32_t sx = sx0 + (x - dx) * g_art.cell_width / dw;
            if (sx < 0 || sx >= g_sheet.width) continue;
            uint8_t p = src[sx];
            if (transparent && p == kKey) continue;
            dst[x] = p;
        }
    }
}

bool visible(MAP* sq, int32_t f, int32_t zoom) {
    if ((GameState & STATE_OMNISCIENT_VIEW) || f < 0 || !(GameMorePreferences & MPREF_MAP_SHOW_FOG_WAR) || zoom <= -8)
        return true;
    return (sq->visibility & (uint8_t)(1u << (f & 31))) != 0;
}

}  // namespace

bool MapTopdown_init(const TopdownArt& art) {
    g_art = art;
    Buffer_ctor(&g_sheet);
    if (art.sheet.empty() || art.cell_width < 1 || art.cell_height < 1 || art.columns < 1 ||
        Buffer_load_pcx(&g_sheet, art.sheet.c_str(), nullptr, 10, 0xEC) != 0) {
        std::fprintf(stderr, "mods: cannot load top-down tilesheet %s\n", art.sheet.c_str());
        g_ready = false;
        return false;
    }
    if (g_sheet.width < art.columns * art.cell_width || g_sheet.height < art.cell_height) {
        std::fprintf(stderr, "mods: tilesheet %s is smaller than its cell grid\n", art.sheet.c_str());
        g_ready = false;
        return false;
    }
    g_ready = true;
    return true;
}

void MapTopdown_zoom_processing(uint8_t* win) {
    int32_t size = tile_size(win);
    map_win(win).pixel_x = map_win(win).pixel_y = 0;
    map_win(win).q = size / 4;
    map_win(win).half_w = map_win(win).half_h = size / 2;
    map_win(win).quarter_w = size / 4;
    map_win(win).tile_w = map_win(win).tile_h = size;

    int32_t width = ui_mapwin_native(win)->graphic().width;
    int32_t height = -ui_mapwin_native(win)->graphic().height;
    int32_t cols = std::max(1, (width + size - 1) / size) + 1;
    int32_t rows = std::max(1, (height + size - 1) / size);
    if (MapHalfX > 0) cols = std::min(cols, MapHalfX);
    if (MapAreaY > 0) rows = std::min(rows, MapAreaY);
    map_win(win).cols_odd = cols;
    map_win(win).cols_even = cols;
    map_win(win).rows_above = rows / 2;
    map_win(win).rows_below = rows - map_win(win).rows_above;

    if (win == &MainConsole) {
        VisibleTiles.left = map_win(win).center_x - cols * 2;
        VisibleTiles.right = map_win(win).center_x + cols * 2;
        VisibleTiles.top = map_win(win).center_y - rows / 2;
        VisibleTiles.bottom = map_win(win).center_y + rows;
    }
    int32_t oy = map_win(win).center_y - map_win(win).rows_above;
    map_win(win).origin_y = std::max(-1, std::min(MapAreaY - 1, oy));
    int32_t ox = wrap_x(map_win(win).center_x - cols * 2);
    map_win(win).origin_x = ((ox ^ map_win(win).origin_y) & 1) ^ ox;  // x + y is even
    map_win(win).elev_scale = 0;
    map_win(win).unit_lift = map_win(win).unit_lift2 = 0;
    int32_t zoom = map_win(win).zoom;
    if (zoom != map_win(win).last_zoom) {
        map_win(win).last_zoom = zoom;
        if (map_win(win).last_elev != 0) map_win(win).last_elev = 0;
    }
}

namespace {
mapgeom::TopdownView view(uint8_t* win) {
    mapgeom::TopdownView v;
    v.origin_x = map_win(win).origin_x;
    v.origin_y = map_win(win).origin_y;
    v.pixel_x = map_win(win).pixel_x;
    v.pixel_y = map_win(win).pixel_y;
    v.tile_w = map_win(win).tile_w;
    v.map_width = MapAreaX;
    v.map_height = MapAreaY;
    v.flat = (MapToggleFlat & 1) != 0;
    return v;
}
}  // namespace

void MapTopdown_tile_to_point(uint8_t* win, int32_t x, int32_t y, int32_t* px, int32_t* py) {
    mapgeom::tile_to_point(view(win), x, y, px, py);
}

int32_t MapTopdown_point_to_tile(uint8_t* win, int32_t px, int32_t py, int32_t* out_x, int32_t* out_y) {
    return mapgeom::point_to_tile(view(win), px, py, out_x, out_y) ? 0 : 1;
}

int32_t MapTopdown_gen_tile(Buffer* dest, uint8_t* win, int32_t f, int32_t options, int32_t zoom, int32_t x, int32_t y,
                            int32_t px, int32_t py) {
    if (y < 0 || y >= MapAreaY || x < 0 || x >= MapAreaX || !g_ready) return 0;
    MAP* sq = tile(x, y);
    const uint32_t items = sq->items;
    const bool ocean = (sq->climate & 0xE0) < 0x60;
    // Status/base panels call the terrain generator without a MapWin, passing their own zoom.
    const bool seen = visible(sq, f, win ? map_win(win).zoom : zoom);
    const int32_t size = win ? map_win(win).tile_w : tile_size_for_zoom(zoom);

    // The rest of the UI uses TileCorners in W, N, E, S order: TL, TR, BR, BL of the square.
    TileCorners[0][0] = px;
    TileCorners[0][1] = py;
    TileCorners[1][0] = px + size;
    TileCorners[1][1] = py;
    TileCorners[2][0] = px + size;
    TileCorners[2][1] = py + size;
    TileCorners[3][0] = px;
    TileCorners[3][1] = py + size;
    int cx = win == &MainConsole ? MapWinCursorX[MapWinCursorIndex] : -1;
    int cy = win == &MainConsole ? MapWinCursorY[MapWinCursorIndex] : -1;
    if (cx == x && cy == y)
        std::memcpy(CursorTileCorners, TileCorners, sizeof(CursorTileCorners));

    if (!seen) {
        cell(dest, 10, px, py, size, size, false);
        return 1;
    }
    int32_t base = ocean ? std::min(2, sq->climate >> 5) : 4 + ((sq->climate & 0x18) >> 3);
    cell(dest, base, px, py, size, size, false);
    if ((items & 0x80) && !ocean) cell(dest, 12, px, py, size, size, true);
    if (items & 0x4) cell(dest, 13, px, py, size, size, true);
    if (items & 0x8) cell(dest, 14, px, py, size, size, true);
    if (items & 0x20) cell(dest, ocean ? 9 : 8, px, py, size, size, true);
    if (bonus_at(x, y)) cell(dest, 15, px, py, size, size, true);

    int owner = -1;
    if (items & 3) owner = sq->val2 & 7;
    int b = base_at(x, y);
    if (b >= 0) owner = Bases[b].faction_id;
    if (owner >= 0 && owner < 8) cell(dest, 16 + owner, px, py, size, size, true);
    if (cx == x && cy == y) cell(dest, 24, px, py, size, size, true);
    (void)options;
    return 1;
}
