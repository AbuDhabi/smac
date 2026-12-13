// Top-down map renderer (see maptopdown.h). The tilesheet's cell indices are listed in
// docs/MODDING.md section 5.1; the constants below must stay in step with that table and with
// mods/classic-tiles/generate.py.
#include "ui/maptopdown.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "engine/base.h"
#include "engine/globals.h"
#include "engine/map.h"
#include "engine/mapgeom.h"
#include "engine/types/enums.h"
#include "engine/ui_bridge.h"
#include "engine/veh.h"
#include "ui/colortables.h"
#include "ui/gfx.h"
#include "ui/mapwin.h"
#include "ui/sprites.h"

namespace {

// ---- tilesheet cells --------------------------------------------------------------------------

enum Cell : int32_t {
    kOcean = 0,        // 0..2 deep, ocean, shelf; 3..5 their second variants
    kLand = 6,         // 6..8 arid, moist, rainy; 9..11 their second variants
    kFungusLand = 12,
    kFungusSea = 13,
    kUnexplored = 14,
    kHills = 16,
    kRocks = 17,
    kMountains = 18,
    kForest = 19,  // 19, 20
    kFarm = 21,
    kEnricher = 22,
    kMine = 23,
    kSolar = 24,
    kCondenser = 25,
    kMirror = 26,
    kBorehole = 27,
    kSensor = 28,
    kBunker = 29,
    kAirbase = 30,
    kKelp = 31,
    kTidal = 32,
    kPlatform = 33,
    kBonus = 34,  // 34..36 nutrient, mineral, energy
    kPod = 37,
    kMonolith = 38,
    kSpecial = 39,
    kRiverCentre = 40,
    kRoadCentre = 41,
    kTubeCentre = 42,
    kShore = 48,        // 48..51: ocean tile, land across the up/right/down/left edge
    kShoreCorner = 52,  // 52..55: ocean tile, land only across the up-right/down-right/down-left/up-left corner
    kFogEdge = 60,      // 60..63: dark fringe toward an unexplored tile across that edge
    kRiver = 64,        // 64..71: river from the centre toward screen N, NE, E, SE, S, SW, W, NW
    kRoad = 72,         // 72..79
    kTube = 80,         // 80..87
    kUnit = 96,         // 96..104 by chassis, then the special units below
    kFormer = 105,
    kColonyPod = 106,
    kProbe = 107,
    kCrawler = 108,
    kTransport = 109,
    kSeaFormer = 110,
    kSeaColony = 158,
    kArtifact = 111,
    kMindWorms = 112,
    kIsle = 113,
    kLocusts = 114,
    kSealurk = 115,
    kSporeLauncher = 116,
    kFungalTower = 117,
    kOgre = 118,
    kArmorBadge = 43,   // 43..47: light, medium, heavy, psi, pulse / resonance armour
    kWeaponPart = 88,   // 88..95: gun, cannon, laser, heavy beam, missiles, psi, resonance, warhead
    kReactor = 119,     // 119..122: fission, fusion, quantum, singularity
    kAbility = 123,     // 123..127, then 134..157: the 29 abilities in ABL_ID order
    kBase = 128,     // 128..130 by population; 131..133 sea bases
    kGlyph = 160,    // 160..169 '0'..'9', 170..195 'A'..'Z', 196 '-', 197 '*', 198 '/'
    kCellCount = 199,
};

// The eight screen directions N, NE, E, SE, S, SW, W, NW as map offsets (mapgeom.h: screen right
// is the map's north-east).
constexpr int32_t kDirX[8] = {-1, 0, 1, 2, 1, 0, -1, -2};
constexpr int32_t kDirY[8] = {-1, -2, -1, 0, 1, 2, 1, 0};

Buffer g_sheet;
std::vector<uint8_t> g_raw;  // the sheet as loaded, before palette matching
TopdownArt g_art;
bool g_ready = false;
uint8_t g_matched_for[256][3];  // the game palette the sheet was last matched against
bool g_matched = false;
constexpr uint8_t kKey = 9;  // transparent (raw 255; the art pixel offset makes it 9 in game-index sheets)
// Faction colour markers after matching: system colour slots no game art uses.
constexpr uint8_t kFill = 1, kFrame = 2, kShadow = 3;

int32_t trunc_div4(int32_t v) { return (v + ((v >> 31) & 3)) >> 2; }

// Tile size for a zoom. The map's zoom runs from -14 to 16 in steps of 2 (16 steps). From the
// art's own size up, every step is a whole multiple of the art, so its pixels stay square: the
// default zoom 0 draws the art at twice its size, the interface's pixel size (16-pixel art: 32-pixel
// tiles; 1x to 10x). The six steps below shrink it for an overview. Other callers (a fixed
// ZoomNum / ZoomDenom) get the isometric renderer's q * 4 snapped to the art's cell.
int32_t tile_size_for_zoom(int32_t zoom) {
    const int32_t step = std::max(0, std::min(15, (zoom + 14) / 2)), art = std::max(1, g_art.cell_width);
    if (ZoomNum < 1) return step >= 6 ? art * (step - 5) : std::max(2, art * (step + 1) / 8);
    int32_t size = std::max(1, trunc_div4(ZoomNum * 0x32 / ZoomDenom + 1)) * 4;
    int32_t cell = std::max(1, g_art.cell_width);
    if (size >= cell) return (size + cell / 2) / cell * cell;
    if (size >= cell / 2) return std::max(4, cell / 2);
    return std::max(4, cell / 4);
}

int32_t wrap_x(int32_t x) {
    if ((MapToggleFlat & 1) != 0 || MapAreaX <= 0) return x;
    return (x % MapAreaX + MapAreaX) % MapAreaX;
}

MAP* tile_at(int32_t x, int32_t y) {
    x = wrap_x(x);
    if (y < 0 || y >= MapAreaY || x < 0 || x >= MapAreaX) return nullptr;
    return &MapTiles[MapHalfX * y + (x >> 1)];
}

bool is_ocean(const MAP* sq) { return (sq->climate & 0xE0) < 0x60; }
bool omniscient(int32_t f) { return f >= 0 && (Factions[f].player_flags & 0x200) != 0; }
bool knows(const MAP* sq, int32_t f) {
    return f < 0 || (GameState & STATE_OMNISCIENT_VIEW) || omniscient(f) || (sq->visibility & (1u << (f & 31)));
}
// Items as faction f knows them (mapterrain.cpp's known_items: a dword per faction after the tile).
uint32_t known_items(const MAP* sq, int32_t f) {
    if (f < 0 || omniscient(f)) return sq->items;
    return *reinterpret_cast<const uint32_t*>(reinterpret_cast<const uint8_t*>(sq) + 0xC + f * 4);
}
// A tile the faction has never seen. As in the isometric renderer, the RULES_NO_UNITY_SURVEY bit
// (despite its name) shows such tiles as bare terrain instead of leaving them black.
bool unexplored(const MAP* sq, int32_t f) { return !(GameRules & RULES_NO_UNITY_SURVEY) && !knows(sq, f); }

mapgeom::TopdownView view(uint8_t* win) {
    mapgeom::TopdownView v;
    v.center_x = map_win(win).center_x;
    v.center_y = map_win(win).center_y;
    v.tile = std::max(1, map_win(win).tile_w);
    MapWinNative* n = ui_mapwin_native(win);
    v.width = n ? n->graphic().width : 0;
    v.height = n ? -n->graphic().height : 0;
    v.map_width = MapAreaX;
    v.map_height = MapAreaY;
    v.flat = (MapToggleFlat & 1) != 0;
    return v;
}

// Matches the sheet's own palette to the game palette (again whenever the game palette changes,
// e.g. after a gamma change).
void match_palette() {
    if (!g_art.sheet_palette) return;
    if (g_matched && std::memcmp(g_matched_for, GamePalette.rgb, sizeof(g_matched_for)) == 0) return;
    uint8_t map[256];
    for (int32_t i = 0; i < 256; i++)
        map[i] = (uint8_t)Palette_get_nearest_palette_index(&GamePalette, g_sheet.colors[i][0], g_sheet.colors[i][1],
                                                            g_sheet.colors[i][2], 1);
    map[255] = kKey;
    map[254] = kFill;
    map[253] = kFrame;
    map[252] = kShadow;
    for (size_t i = 0; i < g_raw.size(); i++) g_sheet.storage[i] = map[g_raw[i]];
    std::memcpy(g_matched_for, GamePalette.rgb, sizeof(g_matched_for));
    g_matched = true;
}

int32_t cell_count() {
    return g_ready ? g_art.columns * (g_sheet.height / std::max(1, g_art.cell_height)) : 0;
}

// Draws the art rectangle (ax, ay, aw, ah) of a cell so that the cell's art pixel (ax, ay) lands at
// art position (ox, oy) of the destination square (tx, ty, size s). Art pixels are scaled to s / cell
// width with nearest sampling; transparent pixels are skipped and the faction markers take faction
// f's colours (or every opaque pixel `ink`, when that is set).
void blit(Buffer* dest, int32_t index, int32_t tx, int32_t ty, int32_t s, int32_t f = 0, int32_t ax = 0,
          int32_t ay = 0, int32_t aw = -1, int32_t ah = -1, int32_t ox = 0, int32_t oy = 0, int32_t ink = -1) {
    if (index < 0 || index >= cell_count()) return;
    const int32_t cw = g_art.cell_width, ch = g_art.cell_height;
    if (aw < 0) aw = cw;
    if (ah < 0) ah = ch;
    const int32_t sx0 = (index % g_art.columns) * cw, sy0 = (index / g_art.columns) * ch;
    const uint8_t fill = (uint8_t)FactionColorFill[f & 7], frame = (uint8_t)FactionColorFrame[f & 7],
                  shadow = (uint8_t)FactionColorShadow[f & 7];
    auto to_px = [&](int32_t a, int32_t t, int32_t c) { return t + a * s / c; };
    int32_t l = std::max(to_px(ox, tx, cw), dest->clip.left), r = std::min(to_px(ox + aw, tx, cw), dest->clip.right);
    int32_t t = std::max(to_px(oy, ty, ch), dest->clip.top), b = std::min(to_px(oy + ah, ty, ch), dest->clip.bottom);
    for (int32_t y = t; y < b; y++) {
        int32_t sy = sy0 + (y - ty) * ch / s - oy + ay;
        const uint8_t* src = g_sheet.data + (size_t)sy * g_sheet.stride;
        uint8_t* dst = dest->data + (size_t)y * dest->stride;
        for (int32_t x = l; x < r; x++) {
            uint8_t p = src[sx0 + (x - tx) * cw / s - ox + ax];
            if (p == kKey) continue;
            if (ink >= 0) p = (uint8_t)ink;
            else if (p == kFill) p = fill;
            else if (p == kFrame) p = frame;
            else if (p == kShadow) p = shadow;
            dst[x] = p;
        }
    }
}

// Art-pixel rectangle in faction or palette colour.
void art_rect(Buffer* dest, int32_t tx, int32_t ty, int32_t s, int32_t ax, int32_t ay, int32_t aw, int32_t ah,
              int32_t color) {
    const int32_t cw = g_art.cell_width, ch = g_art.cell_height;
    UiRect r{tx + ax * s / cw, ty + ay * s / ch, tx + (ax + aw) * s / cw, ty + (ay + ah) * s / ch};
    r.left = std::max(r.left, dest->clip.left);
    r.top = std::max(r.top, dest->clip.top);
    r.right = std::min(r.right, dest->clip.right);
    r.bottom = std::min(r.bottom, dest->clip.bottom);
    for (int32_t y = r.top; y < r.bottom; y++) std::memset(dest->data + (size_t)y * dest->stride + r.left, color,
                                                         (size_t)std::max(0, r.right - r.left));
}

// Darkens every other art pixel (a checkerboard dither) of the square: the fog of war over tiles
// the viewer does not currently see.
void dither_dark(Buffer* dest, int32_t tx, int32_t ty, int32_t s) {
    const int32_t cw = g_art.cell_width;
    int32_t l = std::max(tx, dest->clip.left), r = std::min(tx + s, dest->clip.right);
    int32_t t = std::max(ty, dest->clip.top), b = std::min(ty + s, dest->clip.bottom);
    for (int32_t y = t; y < b; y++) {
        uint8_t* dst = dest->data + (size_t)y * dest->stride;
        int32_t ay = (y - ty) * cw / s;
        for (int32_t x = l; x < r; x++)
            if ((((x - tx) * cw / s + ay) & 1) == 0) dst[x] = ShadowTable[dst[x]];
    }
}

// The game palette lightened by a third (the sunlit rims of the relief), rebuilt when the palette
// changes.
const uint8_t* light_table() {
    static uint8_t table[256], built_for[sizeof(GamePalette.rgb)];
    static bool built = false;
    if (!built || std::memcmp(built_for, GamePalette.rgb, sizeof(built_for)) != 0) {
        Palette_create_table(&GamePalette, table, 0, 256, 35);
        std::memcpy(built_for, GamePalette.rgb, sizeof(built_for));
        built = true;
    }
    return table;
}

// Translates the art rectangle (ax, ay, aw, ah) of the square through a colour table: every art
// pixel, or (checker) every other one.
void shade_rect(Buffer* dest, int32_t tx, int32_t ty, int32_t s, int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                const uint8_t* table, bool checker) {
    const int32_t cw = g_art.cell_width;
    const int32_t l = std::max(tx + ax * s / cw, dest->clip.left), r = std::min(tx + (ax + aw) * s / cw, dest->clip.right);
    const int32_t t = std::max(ty + ay * s / cw, dest->clip.top), b = std::min(ty + (ay + ah) * s / cw, dest->clip.bottom);
    for (int32_t y = t; y < b; y++) {
        uint8_t* dst = dest->data + (size_t)y * dest->stride;
        const int32_t v = (y - ty) * cw / s;
        for (int32_t x = l; x < r; x++)
            if (!checker || (((x - tx) * cw / s + v) & 1) == 0) dst[x] = table[dst[x]];
    }
}

// Black or white, whichever contrasts more with faction f's flag fill.
int32_t contrast_ink(int32_t f) {
    const uint8_t* c = GamePalette.rgb[FactionColorFill[f & 7] & 0xFF];
    const bool light = c[0] * 3 + c[1] * 6 + c[2] > 1300;
    return light ? Palette_get_nearest_palette_index(&GamePalette, 0, 0, 0, 1)
                 : Palette_get_nearest_palette_index(&GamePalette, 255, 255, 255, 1);
}

// Text in the sheet's pixel font at art position (ax, ay) (in colour `ink` when set); returns the
// width in art pixels.
int32_t glyphs(Buffer* dest, const char* text, int32_t tx, int32_t ty, int32_t s, int32_t ax, int32_t ay,
               bool measure = false, int32_t ink = -1) {
    int32_t x = ax;
    for (const char* c = text; *c; c++) {
        int32_t g = -1;
        char ch = *c;
        if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
        if (ch >= '0' && ch <= '9') g = kGlyph + (ch - '0');
        else if (ch >= 'A' && ch <= 'Z') g = kGlyph + 10 + (ch - 'A');
        else if (ch == '-') g = kGlyph + 36;
        else if (ch == '*') g = kGlyph + 37;
        else if (ch == '/') g = kGlyph + 38;
        if (g >= 0 && !measure) blit(dest, g, tx, ty, s, 0, 0, 0, 3, 5, x, ay, ink);
        x += 4;
    }
    return x - ax - 1;
}

// The neighbour across screen direction d (0 = up, clockwise), or nullptr off the map.
MAP* neighbour(int32_t x, int32_t y, int32_t d) { return tile_at(x + kDirX[d], y + kDirY[d]); }

// Relief between land tiles of different altitude, lit from the top left. A raised tile is
// bevelled: along a lower neighbour below, a cliff face two art rows per 1000 m (at most four) in
// shadow with darker streaks under a sunlit rim; along a lower neighbour above or to the left, a
// sunlit edge (a solid row or column, then a dithered one per further level); along a lower
// neighbour to the right, a shaded edge. A tile below its upper or left neighbour lies in that
// one's shadow: a solid row or column, then a dithered band as wide as the cliff.
void draw_relief(Buffer* dest, int32_t x, int32_t y, int32_t px, int32_t py, int32_t s, int32_t f) {
    MAP* sq = tile_at(x, y);
    const int32_t n = g_art.cell_width, alt = sq->climate >> 5;
    const uint8_t* light = light_table();
    for (int32_t e = 0; e < 4; e++) {
        MAP* nb = neighbour(x, y, e * 2);
        if (!nb || is_ocean(nb) || unexplored(nb, f)) continue;
        const int32_t dh = alt - (nb->climate >> 5);
        if (!dh) continue;
        const int32_t lv = std::min(2, std::abs(dh)), k = lv * 2;
        switch (e) {
        case 0:  // up
            if (dh > 0) {
                shade_rect(dest, px, py, s, 0, 0, n, 1, light, false);
                shade_rect(dest, px, py, s, 0, 1, n, lv, light, true);
            } else {
                shade_rect(dest, px, py, s, 0, 0, n, 1, ShadowTable, false);
                shade_rect(dest, px, py, s, 0, 1, n, k, ShadowTable, true);
            }
            break;
        case 1:  // right
            if (dh > 0) {
                shade_rect(dest, px, py, s, n - 1, 0, 1, n, ShadowTable, false);
                shade_rect(dest, px, py, s, n - 1 - lv, 0, lv, n, ShadowTable, true);
            }
            break;
        case 2:  // down: the cliff face
            if (dh > 0) {
                shade_rect(dest, px, py, s, 0, n - k, n, k, ShadowTable, false);
                for (int32_t u = 1; u < n; u += 3)
                    shade_rect(dest, px, py, s, u, n - k + (u & 1), 1, k - (u & 1), ShadowTable, false);
                shade_rect(dest, px, py, s, 0, n - k - 1, n, 1, light, false);
            }
            break;
        default:  // left
            if (dh > 0) {
                shade_rect(dest, px, py, s, 0, 0, 1, n, light, false);
                shade_rect(dest, px, py, s, 1, 0, lv, n, light, true);
            } else {
                shade_rect(dest, px, py, s, 0, 0, 1, n, ShadowTable, false);
                shade_rect(dest, px, py, s, 1, 0, k, n, ShadowTable, true);
            }
            break;
        }
    }
}

int32_t variant(int32_t x, int32_t y) { return ((x * 7 + y * 13 + (x >> 2) * 5) >> 1) & 1; }

// The ground cell of a tile as faction f knows it (-1: unexplored), and a key that is equal for
// tiles of the same kind of ground (their variants differ only in texture).
int32_t ground_cell(const MAP* sq, int32_t f, int32_t x, int32_t y, int32_t* kind = nullptr) {
    if (!sq || unexplored(sq, f)) return -1;
    const bool surveyed_only = !knows(sq, f);
    const uint32_t items = surveyed_only ? 0 : known_items(sq, f);
    const int32_t var = variant(x, y);
    int32_t k, cell;
    if (items & BIT_FUNGUS) {
        k = 100 + is_ocean(sq);
        cell = is_ocean(sq) ? kFungusSea : kFungusLand;
    } else if (is_ocean(sq)) {
        k = 10 + std::min(2, sq->climate >> 5);
        cell = kOcean + (k - 10) + var * 3;
    } else {
        k = surveyed_only ? 0 : std::min(2, (sq->climate & 0x18) >> 3);
        cell = kLand + k + var * 3;
    }
    if (kind) *kind = k;
    return cell;
}

// Draws the art pixels (u, v) of a cell for which mask(u, v) holds, in `ink` if given.
template <class Mask>
void blit_mask(Buffer* dest, int32_t index, int32_t tx, int32_t ty, int32_t s, Mask mask, int32_t ink = -1) {
    if (index < 0 || index >= cell_count()) return;
    const int32_t cw = g_art.cell_width, ch = g_art.cell_height;
    const int32_t sx0 = (index % g_art.columns) * cw, sy0 = (index / g_art.columns) * ch;
    const int32_t l = std::max(tx, dest->clip.left), r = std::min(tx + s, dest->clip.right);
    const int32_t t = std::max(ty, dest->clip.top), b = std::min(ty + s, dest->clip.bottom);
    for (int32_t y = t; y < b; y++) {
        const int32_t v = (y - ty) * ch / s;
        const uint8_t* src = g_sheet.data + (size_t)(sy0 + v) * g_sheet.stride + sx0;
        uint8_t* dst = dest->data + (size_t)y * dest->stride;
        for (int32_t x = l; x < r; x++) {
            const int32_t u = (x - tx) * cw / s;
            if (!mask(u, v)) continue;
            const uint8_t p = src[u];
            if (p == kKey && ink < 0) continue;
            dst[x] = ink >= 0 ? (uint8_t)ink : p;
        }
    }
}

// Rounded coast corners: the corner of the square at diagonal c (0 up-right, clockwise) is cut on
// a circle of radius kRound art pixels. corner_dist is the distance of art pixel (u, v) from the
// circle's centre, or -1 outside the corner's kRound x kRound square.
constexpr int32_t kRound = 4;
float corner_dist(int32_t c, int32_t u, int32_t v) {
    const int32_t n = g_art.cell_width;
    const bool right = c == 0 || c == 1, down = c == 1 || c == 2;
    if (right ? u < n - kRound : u >= kRound) return -1;
    if (down ? v < n - kRound : v >= kRound) return -1;
    const float cx = right ? n - kRound : kRound, cy = down ? n - kRound : kRound;
    const float dx = u + 0.5f - cx, dy = v + 0.5f - cy;
    return std::sqrt(dx * dx + dy * dy);
}

// The surf colour: the first opaque pixel of the top shore cell's edge row.
int32_t surf_color() {
    const int32_t cw = g_art.cell_width;
    const uint8_t* row = g_sheet.data + (size_t)((kShore / g_art.columns) * g_art.cell_height) * g_sheet.stride +
                         (kShore % g_art.columns) * cw;
    for (int32_t u = 0; u < cw; u++)
        if (row[u] != kKey) return row[u];
    return -1;
}

void draw_connections(Buffer* dest, int32_t x, int32_t y, int32_t tx, int32_t ty, int32_t s, int32_t f,
                      uint32_t bit, int32_t first, int32_t centre) {
    bool link[8];
    for (int32_t d = 0; d < 8; d++) {
        MAP* n = neighbour(x, y, d);
        uint32_t ni = n ? known_items(n, f) : 0;
        link[d] = (ni & bit) || (ni & BIT_BASE_IN_TILE);
    }
    bool any = false;
    for (int32_t d = 0; d < 8; d++) {
        // A diagonal link is left out when an edge neighbour already joins the two tiles: dense
        // networks draw as a grid, not a lattice.
        if (!link[d] || ((d & 1) && (link[d - 1] || link[(d + 1) & 7]))) continue;
        blit(dest, first + d, tx, ty, s);
        any = true;
    }
    if (!any || centre >= 0) blit(dest, centre, tx, ty, s);
}

}  // namespace

bool MapTopdown_init(const TopdownArt& art) {
    g_art = art;
    Buffer_ctor(&g_sheet);
    g_ready = false;
    g_matched = false;
    int32_t err = art.sheet.empty() || art.cell_width < 1 || art.cell_height < 1 || art.columns < 1
                      ? 1
                      : art.sheet_palette ? Buffer_load_pcx(&g_sheet, art.sheet.c_str(), nullptr, 0, 256)
                                          : Buffer_load_pcx(&g_sheet, art.sheet.c_str(), nullptr, 10, 0xEC);
    if (err != 0) {
        std::fprintf(stderr, "mods: cannot load top-down tilesheet %s\n", art.sheet.c_str());
        return false;
    }
    if (g_sheet.width < art.columns * art.cell_width || g_sheet.height < art.cell_height) {
        std::fprintf(stderr, "mods: tilesheet %s is smaller than its cell grid\n", art.sheet.c_str());
        return false;
    }
    g_raw = g_sheet.storage;
    g_ready = true;
    if (cell_count() < kCellCount)
        std::fprintf(stderr, "mods: tilesheet %s has %d cells of %d; the missing ones are not drawn\n",
                     art.sheet.c_str(), cell_count(), (int)kCellCount);
    return true;
}

bool MapTopdown_active(uint8_t* win) {
    // Only the map views (the main view and the detail views); the interface's other pictures of
    // the map use the MapTopdown_ui functions.
    if (ui_map_style() != MapStyle::kTopdown || !win) return false;
    for (uint8_t* w : MapWins)
        if (w == win) return true;
    return false;
}

int32_t MapTopdown_key_dir(int32_t iso_dir) {
    // The isometric view's screen right is map east (dir 1); here it is north-east (dir 0).
    return ui_map_style() == MapStyle::kTopdown && iso_dir >= 0 ? (iso_dir + 7) & 7 : iso_dir;
}

void MapTopdown_zoom_processing(uint8_t* win) {
    int32_t s = tile_size_for_zoom(map_win(win).zoom);
    map_win(win).pixel_x = map_win(win).pixel_y = 0;
    map_win(win).q = std::max(1, s / 4);
    map_win(win).half_w = map_win(win).half_h = s / 2;
    map_win(win).quarter_w = s / 4;
    map_win(win).tile_w = map_win(win).tile_h = s;
    map_win(win).elev_scale = 0;
    map_win(win).unit_lift = map_win(win).unit_lift2 = 0;
    // The isometric fields describe a rectangle of map coordinates around the centre that is
    // certainly on screen (the diamond inscribed in the view): code that tests "is this tile in the
    // view" against them stays correct, if cautious. The top-down code tests the view exactly.
    mapgeom::TopdownView v = view(win);
    int32_t a0, a1, b0, b1;
    mapgeom::visible_cells(v, &a0, &a1, &b0, &b1);
    int32_t p = std::max(0, std::min(std::min(-a0, a1), std::min(-b0, b1)) - 1);
    int32_t cx = map_win(win).center_x, cy = map_win(win).center_y;
    map_win(win).origin_x = wrap_x(cx - p);
    map_win(win).origin_y = cy - p;
    map_win(win).cols_even = p + 1;
    map_win(win).cols_odd = std::max(1, p);
    map_win(win).rows_above = p;
    map_win(win).rows_below = p + 1;
    if (win == &MainConsole) {
        VisibleTiles.left = cx - p;
        VisibleTiles.right = cx + p;
        VisibleTiles.top = cy - p;
        VisibleTiles.bottom = cy + p;
    }
}

void MapTopdown_tile_to_point(uint8_t* win, int32_t x, int32_t y, int32_t* px, int32_t* py) {
    mapgeom::tile_to_point(view(win), x, y, px, py);
}

int32_t MapTopdown_point_to_tile(uint8_t* win, int32_t px, int32_t py, int32_t* out_x, int32_t* out_y) {
    return mapgeom::point_to_tile(view(win), px, py, out_x, out_y) ? 0 : 1;
}

bool MapTopdown_tile_in_view(uint8_t* win, int32_t x, int32_t y, int32_t margin) {
    return mapgeom::tile_in_view(view(win), x, y, margin);
}

void MapTopdown_for_each_tile(uint8_t* win, void (*fn)(void* ctx, int32_t x, int32_t y), void* ctx) {
    mapgeom::TopdownView v = view(win);
    int32_t a0, a1, b0, b1;
    mapgeom::visible_cells(v, &a0, &a1, &b0, &b1);
    for (int32_t b = b0; b <= b1; b++)
        for (int32_t a = a0; a <= a1; a++) {
            int32_t x, y;
            if (mapgeom::cell_to_tile(v, a, b, &x, &y)) fn(ctx, x, y);
        }
}

void MapTopdown_scroll(uint8_t* win, int32_t cells_right, int32_t cells_down) {
    int32_t x = map_win(win).center_x + cells_right + cells_down;
    int32_t y = map_win(win).center_y + cells_down - cells_right;
    y = std::max(0, std::min(MapAreaY - 1, y));
    if (MapToggleFlat & 1) x = std::max(0, std::min(MapAreaX - 1, x));
    if ((x ^ y) & 1) x = x > 0 ? x - 1 : x + 1;
    pfncMoveMap(win, wrap_x(x), y, 1);
}

void MapTopdown_view_corners(uint8_t* win, int32_t xs[4], int32_t ys[4]) {
    mapgeom::TopdownView v = view(win);
    int32_t a0, a1, b0, b1;
    mapgeom::visible_cells(v, &a0, &a1, &b0, &b1);
    const int32_t as[4] = {a0, a1 + 1, a1 + 1, a0}, bs[4] = {b0, b0, b1 + 1, b1 + 1};
    for (int32_t i = 0; i < 4; i++) {
        xs[i] = v.center_x + as[i] + bs[i];
        ys[i] = v.center_y + bs[i] - as[i];
    }
}

namespace {
int32_t draw_tile(Buffer* dest, uint8_t* win, int32_t f, int32_t zoom, int32_t s, int32_t x, int32_t y, int32_t px,
                  int32_t py);
}  // namespace

int32_t MapTopdown_gen_tile(Buffer* dest, uint8_t* win, int32_t f, int32_t options, int32_t zoom, int32_t x, int32_t y,
                            int32_t px, int32_t py) {
    (void)options;
    return draw_tile(dest, win, f, zoom, win ? map_win(win).tile_w : tile_size_for_zoom(zoom), x, y, px, py);
}

namespace {
int32_t draw_tile(Buffer* dest, uint8_t* win, int32_t f, int32_t zoom, int32_t s, int32_t x, int32_t y, int32_t px,
                  int32_t py) {
    MAP* sq = tile_at(x, y);
    if (!sq || !g_ready) return 0;
    match_palette();
    if (px >= dest->clip.right || py >= dest->clip.bottom || px + s <= dest->clip.left || py + s <= dest->clip.top)
        return 1;  // outside a partial redraw

    // The rest of the UI uses TileCorners in W, N, E, S order: TL, TR, BR, BL of the square.
    const int32_t corners[4][2] = {{px, py}, {px + s, py}, {px + s, py + s}, {px, py + s}};
    std::memcpy(TileCorners, corners, sizeof(corners));
    if (win == &MainConsole && MapWinCursorX[MapWinCursorIndex] == x && MapWinCursorY[MapWinCursorIndex] == y)
        std::memcpy(CursorTileCorners, corners, sizeof(corners));

    if (unexplored(sq, f)) {
        blit(dest, kUnexplored, px, py, s);
        return 1;
    }
    const bool ocean = is_ocean(sq);
    const bool surveyed_only = !knows(sq, f);  // bare terrain from the Unity survey
    const uint32_t items = surveyed_only ? 0 : known_items(sq, f);
    const int32_t alt = sq->climate >> 5;
    const int32_t rain = surveyed_only ? 0 : std::min(2, (sq->climate & 0x18) >> 3);
    const int32_t rocky = surveyed_only ? 0 : sq->val3 >> 6;
    const int32_t var = variant(x, y);

    // Ground.
    if (items & BIT_FUNGUS) blit(dest, ocean ? kFungusSea : kFungusLand, px, py, s);
    else if (ocean) blit(dest, kOcean + std::min(2, alt) + var * 3, px, py, s);
    else blit(dest, kLand + rain + var * 3, px, py, s);

    // Land meeting other land: a short dither of each neighbour's ground into this tile's edge.
    int32_t kind = 0;
    ground_cell(sq, f, x, y, &kind);
    if (!ocean)
        for (int32_t e = 0; e < 4; e++) {
            const int32_t nx = x + kDirX[e * 2], ny = y + kDirY[e * 2];
            MAP* n = tile_at(nx, ny);
            int32_t nk = 0, cell = ground_cell(n, f, nx, ny, &nk);
            if (cell < 0 || is_ocean(n) || nk == kind) continue;
            const int32_t last = g_art.cell_width - 1;
            blit_mask(dest, cell, px, py, s, [&](int32_t u, int32_t v) {
                const int32_t k = e == 0 ? v : e == 1 ? last - u : e == 2 ? last - v : u;
                const int32_t i = (e & 1) ? v : u;
                return (k == 0 && ((i + e) & 1) == 0) || (k == 1 && (i & 3) == ((e & 2) ? 3 : 1));
            });
        }

    // Coasts: surf on the water side of every land edge, and corners rounded where land and water
    // turn a corner together.
    bool land_at[8];
    for (int32_t d = 0; d < 8; d++) {
        MAP* n = neighbour(x, y, d);
        land_at[d] = n ? !is_ocean(n) : !ocean;
    }
    const int32_t surf = surf_color();
    if (ocean) {
        // A land tile across edge e rounds its corner (and the surf stops short of it) when the
        // water continues round that corner.
        bool cut[4];
        for (int32_t c = 0; c < 4; c++) {
            const int32_t d = c * 2 + 1;
            cut[c] = !land_at[d];
        }
        for (int32_t e = 0; e < 4; e++) {
            if (!land_at[e * 2]) continue;
            const int32_t ca = (e + 3) & 3, cb = e;  // the corners at either end of edge e
            const bool trim_a = cut[ca] && !land_at[(e * 2 + 6) & 7], trim_b = cut[cb] && !land_at[(e * 2 + 2) & 7];
            blit_mask(dest, kShore + e, px, py, s, [&](int32_t u, int32_t v) {
                return !(trim_a && corner_dist(ca, u, v) >= 0) && !(trim_b && corner_dist(cb, u, v) >= 0);
            });
        }
        for (int32_t c = 0; c < 4; c++) {
            const int32_t d = c * 2 + 1;
            if (land_at[d] && !land_at[d - 1] && !land_at[(d + 1) & 7]) blit(dest, kShoreCorner + c, px, py, s);
            if (land_at[d - 1] && land_at[(d + 1) & 7]) {
                // Land on both sides: the water's corner rounded off with the land's ground.
                int32_t cell = -1;
                for (int32_t dd : {d - 1, (d + 1) & 7})
                    if (cell < 0) cell = ground_cell(neighbour(x, y, dd), f, x + kDirX[dd], y + kDirY[dd]);
                if (cell >= 0) blit_mask(dest, cell, px, py, s, [&](int32_t u, int32_t v) { return corner_dist(c, u, v) > kRound; });
                if (surf >= 0)
                    blit_mask(dest, cell, px, py, s, [&](int32_t u, int32_t v) {
                        const float r = corner_dist(c, u, v);
                        return r > kRound - 1.2f && r <= kRound;
                    }, surf);
            }
        }
    } else {
        for (int32_t c = 0; c < 4; c++) {
            const int32_t d = c * 2 + 1;
            if (land_at[d - 1] || land_at[(d + 1) & 7] || land_at[d]) continue;
            // Water on both sides and across the corner: the land's corner rounded off.
            const int32_t dd = d - 1, cell = ground_cell(neighbour(x, y, dd), f, x + kDirX[dd], y + kDirY[dd]);
            if (cell >= 0) blit_mask(dest, cell, px, py, s, [&](int32_t u, int32_t v) { return corner_dist(c, u, v) > kRound; });
            if (surf >= 0)
                blit_mask(dest, kOcean, px, py, s, [&](int32_t u, int32_t v) {
                    const float r = corner_dist(c, u, v);
                    return r > kRound && r <= kRound + 1.2f;
                }, surf);
        }
    }

    // Relief, vegetation, rivers.
    if (!ocean && !(items & BIT_FUNGUS)) {
        if (rocky == 2) blit(dest, kRocks, px, py, s);  // (no peaks by altitude: cell 18 is not drawn)
        else if (rocky == 1) blit(dest, kHills, px, py, s);
    }
    if (!ocean && (items & BIT_RIVER)) {
        bool any = false;
        for (int32_t d = 0; d < 8; d++) {
            MAP* n = neighbour(x, y, d);
            if (!n) continue;
            // Rivers join rivers along edges, and run into the sea across an edge.
            bool join = (n->items & BIT_RIVER) || ((d & 1) == 0 && is_ocean(n));
            if ((d & 1) && (n->items & BIT_RIVER)) {
                // Diagonal: only when the two edge tiles between do not already carry it.
                MAP* l = neighbour(x, y, d - 1);
                MAP* r = neighbour(x, y, (d + 1) & 7);
                join = !(l && (l->items & BIT_RIVER)) && !(r && (r->items & BIT_RIVER));
            }
            if (join) {
                blit(dest, kRiver + d, px, py, s);
                any = true;
            }
        }
        blit(dest, kRiverCentre, px, py, s);
        (void)any;
    }
    if ((items & BIT_FOREST) && !ocean) blit(dest, kForest + var, px, py, s);

    // Improvements.
    if (ocean) {
        if (items & BIT_FARM) blit(dest, kKelp, px, py, s);
        if (items & BIT_SOLAR) blit(dest, kTidal, px, py, s);
        if (items & BIT_MINE) blit(dest, kPlatform, px, py, s);
    } else {
        if (items & BIT_FARM) blit(dest, (items & BIT_SOIL_ENRICHER) ? kEnricher : kFarm, px, py, s);
        if (items & BIT_MINE) blit(dest, kMine, px, py, s);
        if (items & BIT_SOLAR) blit(dest, kSolar, px, py, s);
        if (items & BIT_CONDENSER) blit(dest, kCondenser, px, py, s);
        if (items & BIT_ECH_MIRROR) blit(dest, kMirror, px, py, s);
        if (items & BIT_THERMAL_BORE) blit(dest, kBorehole, px, py, s);
        if (items & BIT_BUNKER) blit(dest, kBunker, px, py, s);
        if (items & BIT_AIRBASE) blit(dest, kAirbase, px, py, s);
    }
    if (items & BIT_SENSOR) blit(dest, kSensor, px, py, s);
    if ((items & (BIT_ROAD | BIT_MAGTUBE)) && !ocean && !(items & BIT_BASE_IN_TILE)) {
        if (items & BIT_ROAD) draw_connections(dest, x, y, px, py, s, f, BIT_ROAD | BIT_MAGTUBE, kRoad, -1);
        if (items & BIT_MAGTUBE) draw_connections(dest, x, y, px, py, s, f, BIT_MAGTUBE, kTube, -1);
    }

    if (!ocean) draw_relief(dest, x, y, px, py, s, f);

    // Resources and specials.
    if (zoom > -8 && !surveyed_only) {
        int32_t bonus = bonus_at(x, y);
        if (bonus >= 1 && bonus <= 3) blit(dest, kBonus + bonus - 1, px, py, s);
        else if (bonus == 4) blit(dest, kSpecial, px, py, s);
        if (goody_at(x, y)) blit(dest, kPod, px, py, s);
        if (sq->items & BIT_MONOLITH) blit(dest, kMonolith, px, py, s);
    }

    // Territory: a dotted line in the owner's colour along borders with other territory.
    int32_t owner = sq->owner;
    if (owner > 0 && owner < 8) {
        const int32_t cw = g_art.cell_width;
        for (int32_t e = 0; e < 4; e++) {
            MAP* n = neighbour(x, y, e * 2);
            if (n && n->owner == owner) continue;
            for (int32_t i = 0; i < cw; i += 2) {
                int32_t ax = e == 1 ? cw - 1 : e == 3 ? 0 : i, ay = e == 0 ? 0 : e == 2 ? cw - 1 : i;
                art_rect(dest, px, py, s, ax, ay, 1, 1, FactionColorFill[owner]);
            }
        }
    }

    // Fog of war: dithered when not currently seen, with a dark fringe toward unexplored tiles.
    for (int32_t e = 0; e < 4; e++) {
        MAP* n = neighbour(x, y, e * 2);
        if (n && unexplored(n, f)) blit(dest, kFogEdge + e, px, py, s);
    }
    if (f >= 1 && !(GameState & STATE_OMNISCIENT_VIEW) && !omniscient(f) &&
        (GameMorePreferences & MPREF_MAP_SHOW_FOG_WAR) && zoom > -8 && !MapWin_tile_seen_now(x, y, f))
        dither_dark(dest, px, py, s);
    return 1;
}

// ---- unit designs: the chassis or role sprite and its module overlays ---------------------------

int32_t ability_cell(int32_t id) { return id < 5 ? kAbility + id : 134 + (id - 5); }

// The overlay cell of a weapon (-1: none drawn: the non-combat modules have their own sprites).
int32_t weapon_cell(int32_t w) {
    if (w < 0 || w >= 26) return -1;
    const CWeapon& wp = Weapon[w];
    if (w == WPN_PSI_ATTACK || wp.offense_value < 0) return kWeaponPart + 5;
    if (w == WPN_RESONANCE_LASER || w == WPN_RESONANCE_BOLT) return kWeaponPart + 6;
    if (w == WPN_CONVENTIONAL_PAYLOAD || w == WPN_TECTONIC_PAYLOAD || w == WPN_FUNGAL_PAYLOAD ||
        w == WPN_PLANET_BUSTER)
        return kWeaponPart + 7;
    switch (wp.mode) {
    case WMODE_PROJECTILE: return kWeaponPart + (wp.offense_value >= 4 ? 1 : 0);
    case WMODE_ENERGY: return kWeaponPart + (wp.offense_value >= 8 ? 3 : 2);
    case WMODE_MISSILE: return kWeaponPart + 4;
    default: return -1;
    }
}

// The armour badge cell (-1: unarmoured).
int32_t armor_cell(int32_t a) {
    if (a < 0 || a >= 14) return -1;
    if (a >= ARM_PULSE_3_ARMOR) return kArmorBadge + 4;
    const int32_t d = Armor[a].defense_value;
    if (d < 0 || a == ARM_PSI_DEFENSE) return kArmorBadge + 3;
    return d >= 6 ? kArmorBadge + 2 : d >= 4 ? kArmorBadge + 1 : d >= 2 ? kArmorBadge : -1;
}

// Where a chassis holds its weapon: the art position of the 8 x 4 weapon strip, and whether the
// muzzle points right.
struct Mount {
    int8_t x, y;
    bool right;
};
constexpr Mount kMount[9] = {{8, 7, true},  {8, 3, true}, {2, 3, false}, {2, 4, false}, {1, 4, false},
                             {1, 9, false}, {8, 8, true}, {8, 3, true},  {8, 6, true}};

// The sprite of a unit design: by unit or role for the special units, else by chassis; `chassis`
// is true when the sprite is a chassis one (the modules are drawn over it).
int32_t design_cell(int32_t unit_id, bool* chassis) {
    const UNIT& u = Units[unit_id];
    const int32_t triad = Chassis[u.chassis_id].triad;
    int32_t cell = kUnit + std::min<int32_t>(u.chassis_id, 8);
    *chassis = false;
    switch (unit_id) {
    case BSC_MIND_WORMS: return kMindWorms;
    case BSC_ISLE_OF_THE_DEEP: return kIsle;
    case BSC_LOCUSTS_OF_CHIRON: return kLocusts;
    case BSC_SEALURK: return kSealurk;
    case BSC_SPORE_LAUNCHER: return kSporeLauncher;
    case BSC_FUNGAL_TOWER: return kFungalTower;
    case BSC_BATTLE_OGRE_MK1:
    case BSC_BATTLE_OGRE_MK2:
    case BSC_BATTLE_OGRE_MK3: return kOgre;
    default: break;
    }
    switch (u.weapon_id) {
    case WPN_COLONY_MODULE: return triad == TRIAD_SEA ? kSeaColony : kColonyPod;
    case WPN_TERRAFORMING_UNIT: return triad == TRIAD_SEA ? kSeaFormer : kFormer;
    case WPN_PROBE_TEAM:
        if (triad == TRIAD_LAND) return kProbe;
        break;
    case WPN_SUPPLY_TRANSPORT:
        if (triad == TRIAD_LAND) return kCrawler;
        break;
    case WPN_TROOP_TRANSPORT:
        if (triad == TRIAD_SEA) return kTransport;
        break;
    case WPN_ALIEN_ARTIFACT: return kArtifact;
    default: break;
    }
    *chassis = true;
    return cell;
}

// A unit design on a square of size s: its sprite (faction f's colours), the weapon at the chassis'
// mount, the armour badge at the bottom right and up to two ability badges at the bottom left.
void draw_design(Buffer* dest, int32_t unit_id, int32_t f, int32_t px, int32_t py, int32_t s) {
    if (!g_ready || unit_id < 0) return;
    match_palette();
    const UNIT& u = Units[unit_id];
    bool chassis = false;
    const int32_t cell = design_cell(unit_id, &chassis);
    blit(dest, cell, px, py, s, f);
    if (cell >= kMindWorms && cell <= kOgre && cell != kArtifact) return;  // native life: no modules
    if (chassis) {
        const int32_t w = weapon_cell(u.weapon_id);
        const Mount& m = kMount[std::min<int32_t>(u.chassis_id, 8)];
        if (w >= 0) blit(dest, w, px, py, s, f, m.right ? 8 : 0, 0, 8, 4, m.x, m.y);
    }
    const int32_t a = armor_cell(u.armor_id);
    if (a >= 0) blit(dest, a, px, py, s, f, 0, 0, 5, 6, 11, 10);
    if (s < 24) return;
    int32_t shown = 0;
    for (int32_t id = 0; id < 29 && shown < 2; id++)
        if (u.ability_flags & (1u << id)) blit(dest, ability_cell(id), px, py, s, f, 0, 0, 5, 5, 5 * shown++, 11);
}

// A module's large picture centred on a square of size s (MapTopdown_draw_part).
void draw_part(Buffer* dest, int32_t kind, int32_t id, int32_t f, int32_t px, int32_t py, int32_t s) {
    if (!g_ready) return;
    match_palette();
    const int32_t k = std::max(1, s / 16);
    auto region = [&](int32_t cell, int32_t ax, int32_t ay, int32_t aw, int32_t ah, int32_t scale) {
        if (cell < 0) return;
        const int32_t kk = std::max(1, k * scale);
        const int32_t tx = px + (s - aw * kk) / 2 - ax * kk, ty = py + (s - ah * kk) / 2 - ay * kk;
        blit(dest, cell, tx, ty, kk * 16, f, ax, ay, aw, ah, ax, ay);
    };
    switch (kind) {
    case 0: region(kUnit + std::min<int32_t>(id, 8), 0, 0, 16, 16, 1); break;
    case 1: {
        if (weapon_cell(id) >= 0) {
            region(weapon_cell(id), 0, 6, 16, 8, 1);
            break;
        }
        // A non-combat module: the sprite of the units that carry it.
        int32_t cell = -1;
        switch (id) {
        case WPN_COLONY_MODULE: cell = kColonyPod; break;
        case WPN_TERRAFORMING_UNIT: cell = kFormer; break;
        case WPN_TROOP_TRANSPORT: cell = kTransport; break;
        case WPN_SUPPLY_TRANSPORT: cell = kCrawler; break;
        case WPN_PROBE_TEAM: cell = kProbe; break;
        case WPN_ALIEN_ARTIFACT: cell = kArtifact; break;
        default: break;
        }
        region(cell, 0, 0, 16, 16, 1);
        break;
    }
    case 2: region(armor_cell(id), 5, 2, 10, 12, 1); break;
    case 3: region(id >= 1 && id <= 4 ? kReactor + id - 1 : -1, 0, 0, 16, 16, 1); break;
    case 4: region(id >= 0 && id < 29 ? ability_cell(id) : -1, 0, 0, 5, 5, 2); break;
    default: break;
    }
}

void draw_unit(Buffer* dest, int32_t v, int32_t px, int32_t py, int32_t s, bool flag = true) {
    if (!g_ready || v < 0) return;
    match_palette();
    const VEH& veh = Vehs[v];
    const UNIT& u = Units[veh.unit_id];
    const int32_t f = veh.faction_id & 7;
    draw_design(dest, veh.unit_id, f, px, py, s);
    if (!flag) return;

    // The flag: faction colours, the order letter, a second flag edge for a stack and the health bar.
    // Column 0 is the health bar's; the flag is 7 x 9 from column 1, its 3 x 5 letter centred a
    // pixel clear of the frame on every side.
    const bool stack = veh.next_veh_id_stack >= 0 || veh.prev_veh_id_stack >= 0;
    if (stack) art_rect(dest, px, py, s, 2, 1, 7, 9, FactionColorShadow[f]);
    art_rect(dest, px, py, s, 1, 0, 7, 9, FactionColorFrame[f]);
    art_rect(dest, px, py, s, 2, 1, 5, 7, FactionColorFill[f]);
    char letter[2] = {0, 0};
    if (f == CurrentPlayerFaction || (GameState & STATE_OMNISCIENT_VIEW)) {
        int32_t order = std::max(0, std::min<int32_t>(0x1D, (int8_t)veh.order));
        const char* l = Order[order].letter;
        letter[0] = l ? l[0] : 0;
        if (veh.state & 0x4000) letter[0] = '/';
        if (veh.state & 0x200) letter[0] = veh.order_auto_type == 0xB ? '*' : 'A';
    }
    if (letter[0] && letter[0] != ' ' && s >= 24) glyphs(dest, letter, px, py, s, 3, 2, false, contrast_ink(f));
    int32_t max_hp = u.plan == PLAN_ARTIFACT ? 1 : std::max(1, std::min<int32_t>(100, u.reactor_id)) * 10;
    int32_t hp = std::max(0, max_hp - (int32_t)veh.damage_taken);
    if (hp < max_hp) {
        int32_t color = hp * 3 < max_hp ? 0xF9 : hp * 3 < max_hp * 2 ? 0xFB : 0xFA;
        // A vertical bar left of the flag, filled from the bottom.
        const int32_t fill = std::max(1, hp * 9 / max_hp);
        art_rect(dest, px, py, s, 0, 0, 1, 9, 0);
        art_rect(dest, px, py, s, 0, 9 - fill, 1, fill, color);
    }
}

void draw_base_marker(Buffer* dest, int32_t b, int32_t px, int32_t py, int32_t s) {
    if (!g_ready || b < 0) return;
    match_palette();
    const BASE& base = Bases[b];
    MAP* sq = tile_at(base.x, base.y);
    const int32_t pop = base.pop_size, f = base.faction_id & 7;
    const int32_t size = pop < 4 ? 0 : pop < 8 ? 1 : 2;
    blit(dest, kBase + size + (sq && is_ocean(sq) ? 3 : 0), px, py, s, f);
    if (s < 24) return;
    // The population in a box in the faction's colours, as the isometric base marker.
    char text[8];
    std::snprintf(text, sizeof(text), "%d", std::max(0, pop));
    // The digits sit a pixel clear of the frame, in black or white, whichever stands out more.
    int32_t w = glyphs(dest, text, px, py, s, 0, 0, true);
    art_rect(dest, px, py, s, 0, 0, w + 4, 9, FactionColorFrame[f]);
    art_rect(dest, px, py, s, 1, 1, w + 2, 7, FactionColorFill[f]);
    glyphs(dest, text, px, py, s, 2, 2, false, contrast_ink(f));
}

// ---- the overview map (one block of k x k pixels per tile) ----------------------------------------

// The average colour of a cell's opaque pixels, as a game palette index (255: none), for the
// current game palette.
uint8_t g_avg[kCellCount];
uint8_t g_avg_for[256][3];
bool g_avg_ok = false;

uint8_t avg_color(int32_t index) {
    match_palette();
    if (!g_avg_ok || std::memcmp(g_avg_for, GamePalette.rgb, sizeof(g_avg_for)) != 0) {
        for (int32_t i = 0; i < kCellCount; i++) {
            g_avg[i] = 255;
            if (i >= cell_count()) continue;
            const int32_t cw = g_art.cell_width, ch = g_art.cell_height;
            const int32_t sx0 = (i % g_art.columns) * cw, sy0 = (i / g_art.columns) * ch;
            int32_t sum[3] = {0, 0, 0}, n = 0;
            for (int32_t y = 0; y < ch; y++)
                for (int32_t x = 0; x < cw; x++) {
                    uint8_t p = g_sheet.data[(size_t)(sy0 + y) * g_sheet.stride + sx0 + x];
                    if (p == kKey || p == kFill || p == kFrame || p == kShadow) continue;
                    for (int32_t c = 0; c < 3; c++) sum[c] += GamePalette.rgb[p][c];
                    n++;
                }
            if (n)
                g_avg[i] = (uint8_t)Palette_get_nearest_palette_index(&GamePalette, sum[0] / n, sum[1] / n,
                                                                      sum[2] / n, 1);
        }
        std::memcpy(g_avg_for, GamePalette.rgb, sizeof(g_avg_for));
        g_avg_ok = true;
    }
    return g_avg[index];
}

// The colour of a tile on the overview map as faction f knows it.
uint8_t overview_color(int32_t x, int32_t y, int32_t f) {
    MAP* sq = tile_at(x, y);
    if (!sq) return 0;
    if (unexplored(sq, f)) return (uint8_t)Palette_get_nearest_palette_index(&GamePalette, 0, 0, 0, 1);
    if ((sq->items & BIT_BASE_IN_TILE) && knows(sq, f)) {
        int32_t b = base_at(x, y);
        if (b >= 0) return (uint8_t)FactionColorFill[Bases[b].faction_id & 7];
    }
    const bool ocean = is_ocean(sq), surveyed_only = !knows(sq, f);
    const uint32_t items = surveyed_only ? 0 : known_items(sq, f);
    const int32_t alt = sq->climate >> 5, rocky = surveyed_only ? 0 : sq->val3 >> 6;
    const int32_t rain = surveyed_only ? 0 : std::min(2, (sq->climate & 0x18) >> 3);
    uint8_t c = 255;
    if (items & BIT_FUNGUS) c = avg_color(ocean ? kFungusSea : kFungusLand);
    else if (ocean) c = avg_color(kOcean + std::min(2, alt));
    else if (rocky == 2) c = avg_color(kRocks);
    else if (items & BIT_FOREST) c = avg_color(kForest);
    if (c == 255) c = avg_color(kLand + rain);
    return c == 255 ? 0 : c;
}

mapgeom::TopdownView overview_view(const TopdownOverview& o) {
    mapgeom::TopdownView v;
    v.center_x = o.center_x;
    v.center_y = o.center_y;
    v.tile = std::max(1, o.k);
    v.width = o.width;
    v.height = o.height;
    v.map_width = MapAreaX;
    v.map_height = MapAreaY;
    v.flat = (MapToggleFlat & 1) != 0;
    return v;
}
}  // namespace

void MapTopdown_draw_veh(Buffer* dest, uint8_t* win, int32_t v, int32_t px, int32_t py) {
    draw_unit(dest, v, px, py, map_win(win).tile_w);
}

void MapTopdown_draw_base(Buffer* dest, uint8_t* win, int32_t b, int32_t px, int32_t py) {
    draw_base_marker(dest, b, px, py, map_win(win).tile_w);
}

bool MapTopdown_ui() { return ui_map_style() == MapStyle::kTopdown && g_ready; }

int32_t MapTopdown_ui_size() { return std::max(1, g_art.cell_width) * 2; }

void MapTopdown_draw_tile(Buffer* dest, int32_t f, int32_t x, int32_t y, int32_t px, int32_t py, int32_t s) {
    draw_tile(dest, nullptr, f, 0, s, x, y, px, py);
}

void MapTopdown_draw_unit(Buffer* dest, int32_t veh_id, int32_t px, int32_t py, int32_t s, bool flag) {
    draw_unit(dest, veh_id, px, py, s, flag);
}

void MapTopdown_draw_design(Buffer* dest, int32_t unit_id, int32_t faction, int32_t px, int32_t py, int32_t s) {
    draw_design(dest, unit_id, faction & 7, px, py, s);
}

void MapTopdown_draw_part(Buffer* dest, int32_t kind, int32_t id, int32_t faction, int32_t px, int32_t py, int32_t s) {
    draw_part(dest, kind, id, faction & 7, px, py, s);
}

void MapTopdown_draw_base_marker(Buffer* dest, int32_t base_id, int32_t px, int32_t py, int32_t s) {
    draw_base_marker(dest, base_id, px, py, s);
}

void MapTopdown_draw_yields(Buffer* dest, int32_t px, int32_t py, int32_t s, const int32_t yields[3]) {
    if (!g_ready) return;
    // Nutrients, minerals, energy: the amounts in the resources' colours on a black strip along the
    // bottom of the square (a grey 0 when the tile yields nothing).
    static const uint8_t kRgb[4][3] = {{96, 216, 64}, {112, 160, 255}, {255, 216, 64}, {144, 144, 144}};
    char text[3][8];
    int32_t w[3], total = 1;
    for (int32_t t = 0; t < 3; t++) {
        std::snprintf(text[t], sizeof(text[t]), "%d", std::max(0, yields[t]));
        w[t] = yields[t] > 0 ? glyphs(dest, text[t], px, py, s, 0, 0, true) + 1 : 0;
        total += w[t];
    }
    const bool none = total == 1;
    if (none) total = 5;
    const int32_t cw = g_art.cell_width, ch = g_art.cell_height, top = ch - 7;
    int32_t x = std::max(0, (cw - total) / 2);
    art_rect(dest, px, py, s, x, top, total, 7, 0);
    auto color = [](int32_t t) {
        return Palette_get_nearest_palette_index(&GamePalette, kRgb[t][0], kRgb[t][1], kRgb[t][2], 1);
    };
    if (none) {
        glyphs(dest, "0", px, py, s, x + 1, top + 1, false, color(3));
        return;
    }
    for (int32_t t = 0; t < 3; t++) {
        if (!w[t]) continue;
        glyphs(dest, text[t], px, py, s, x + 1, top + 1, false, color(t));
        x += w[t];
    }
}

TopdownOverview MapTopdown_overview_fit(int32_t left, int32_t top, int32_t width, int32_t height, int32_t cx,
                                        int32_t cy) {
    TopdownOverview o;
    o.left = left;
    o.top = top;
    o.width = width;
    o.height = height;
    if ((cx ^ cy) & 1) cx = cx > 0 ? cx - 1 : cx + 1;
    o.center_x = cx;
    o.center_y = cy;
    // The whole planet turned by 45 degrees is a diamond (MapAreaX + MapAreaY) / 2 cells tall: the
    // largest whole block size at which it fits the height. A round map repeats to the sides.
    o.k = std::max(1, height / std::max(1, (MapAreaX + MapAreaY) / 2 + 1));
    return o;
}

void MapTopdown_draw_overview(Buffer* dest, const TopdownOverview& o, int32_t f) {
    if (!g_ready) return;
    const mapgeom::TopdownView v = overview_view(o);
    int32_t a0, a1, b0, b1;
    mapgeom::visible_cells(v, &a0, &a1, &b0, &b1);
    const UiRect pane{o.left, o.top, o.left + o.width, o.top + o.height};
    const int32_t black = Palette_get_nearest_palette_index(&GamePalette, 0, 0, 0, 1);
    for (int32_t b = b0; b <= b1; b++)
        for (int32_t a = a0; a <= a1; a++) {
            int32_t x, y, px, py;
            mapgeom::cell_to_point(v, a, b, &px, &py);
            const uint8_t c = mapgeom::cell_to_tile(v, a, b, &x, &y) ? overview_color(x, y, f) : (uint8_t)black;
            const int32_t l = std::max(pane.left, o.left + px), r = std::min(pane.right, o.left + px + v.tile);
            const int32_t t = std::max(pane.top, o.top + py), btm = std::min(pane.bottom, o.top + py + v.tile);
            for (int32_t yy = t; yy < btm; yy++)
                if (r > l) std::memset(dest->data + (size_t)yy * dest->stride + l, c, (size_t)(r - l));
        }
}

void MapTopdown_overview_to_point(const TopdownOverview& o, int32_t x, int32_t y, int32_t* px, int32_t* py) {
    mapgeom::tile_to_point(overview_view(o), x, y, px, py);
    *px += o.left;
    *py += o.top;
}

bool MapTopdown_overview_to_tile(const TopdownOverview& o, int32_t px, int32_t py, int32_t* x, int32_t* y) {
    return mapgeom::point_to_tile(overview_view(o), px - o.left, py - o.top, x, y);
}

void MapTopdown_overview_draw_view(Buffer* dest, const TopdownOverview& o, uint8_t* win) {
    // The main view's rectangle (the copies of the land a map width away on a round map keep none).
    if (!win || !MapTopdown_active(win) || !ui_mapwin_native(win)) return;
    const mapgeom::TopdownView mv = view(win);
    int32_t px, py;
    MapTopdown_overview_to_point(o, mv.center_x, mv.center_y, &px, &py);
    const int32_t k = std::max(1, o.k), s = std::max(1, mv.tile);
    const int32_t w = mv.width * k / s, h = mv.height * k / s;
    const int32_t l = px + k / 2 - w / 2, t = py + k / 2 - h / 2;
    const UiRect clip{o.left, o.top, o.left + o.width, o.top + o.height};
    const UiRect saved = dest->clip;
    Buffer_set_clip(dest, &clip);
    Buffer_hline_2(dest, l, l + w - 1, t, 0xFF);
    Buffer_hline_2(dest, l, l + w - 1, t + h - 1, 0xFF);
    Buffer_vline_2(dest, l, t, t + h - 1, 0xFF);
    Buffer_vline_2(dest, l + w - 1, t, t + h - 1, 0xFF);
    Buffer_set_clip(dest, &saved);
}

void MapTopdown_draw_cursor(Buffer* dest, uint8_t* win, int32_t x, int32_t y) {
    if (!MapTopdown_tile_in_view(win, x, y, 0)) return;
    int32_t px, py;
    MapTopdown_tile_to_point(win, x, y, &px, &py);
    const int32_t s = map_win(win).tile_w, k = std::max(1, s / std::max(1, g_art.cell_width));
    // A solid white frame, one art pixel thick, edged with black on both sides so it shows on any
    // terrain (the blink timer draws it every other phase).
    auto frame = [&](int32_t i, int32_t color) {
        Buffer_hline_2(dest, px + i, px + s - 1 - i, py + i, color);
        Buffer_hline_2(dest, px + i, px + s - 1 - i, py + s - 1 - i, color);
        Buffer_vline_2(dest, px + i, py + i, py + s - 1 - i, color);
        Buffer_vline_2(dest, px + s - 1 - i, py + i, py + s - 1 - i, color);
    };
    const int32_t black = Palette_get_nearest_palette_index(&GamePalette, 0, 0, 0, 1);
    frame(0, black);
    for (int32_t i = 1; i <= k; i++) frame(i, 0xFF);
    frame(k + 1, black);
}
