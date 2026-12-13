// Mod discovery and manifest parsing (OpenSMAC's graphics-mod support).
//
// A mod is a folder below the mods root with a mod.ini ([mod] and [tiles] sections). Nothing here
// needs SDL or the UI, so the rules are unit-testable; the app turns the result into the art-path
// override (platform/win32.h) and the map style (ui/mapstyle.h).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace mods {

enum class Style { kIsometric, kTopdown };

struct Mod {
    std::string dir;  // host path to the folder (absolute when discovered by load)
    std::string name;
    std::string version;
    std::string description;
    bool enabled = true;
    Style style = Style::kIsometric;
    int32_t pixelate = 0;  // requested screen pixel scale (1..8), 0 = no opinion
    std::string tiles_file = "topdown.pcx";  // relative to dir
    int32_t tile_width = 32, tile_height = 32, tile_columns = 8;
    bool tile_sheet_palette = false;  // [tiles] palette=sheet (default palette=game)
    // [art] palette=sheet: the mod's replacement PCX files bring their own palettes (matched to the
    // game palette on load) and may keep pixels of the file they replace (default palette=game).
    bool art_sheet_palette = false;
    // [art] pixelate: game art files (names, '*' wildcards, any case) drawn as 2 x 2 pixel blocks.
    std::vector<std::string> art_pixelate;
    // [font] faces=FILE:ASCENT,...: bitmap font sheets (16 x 16 cells of the 256 cp1252
    // characters) that replace the game's fonts, with the rows above each one's baseline.
    // Optional further fields, FILE:ASCENT:DY:MIN: the face's own vertical ink offset (empty: [font]
    // offset's), and the smallest font size in pixels it is used for (smaller sizes get the next
    // smaller face).
    struct FontFace {
        std::string file;
        int32_t ascent = 0;
        int32_t offset_y = -1;  // -1: [font] offset's
        int32_t min_pixels = 0;
    };
    std::vector<FontFace> fonts;
    int32_t font_scale = 1;  // [font] scale: screen pixels per font pixel (1..8)
    // [font] offset=X,Y: screen pixels the ink is drawn right of and below the text position (0..4
    // each), the side bearing and internal leading the game's own fonts have and the game's
    // layout allows for; widths and line metrics are unchanged.
    int32_t font_offset_x = 0, font_offset_y = 0;
};

struct Loaded {
    std::vector<Mod> mods;  // active mods, lowest priority first
    std::vector<std::string> warnings;
    Style style = Style::kIsometric;
    int32_t pixelate = 1;  // highest-priority active mod's screen pixel scale
    int style_mod = -1;  // index of the mod that selected the style, or -1
    int tiles_mod = -1;  // index of the mod whose tilesheet the map uses, or -1
    int fonts_mod = -1;  // index of the highest-priority mod with [font] faces, or -1
};

// Parses path as a mod.ini. On false, *error says why and the mod must be skipped; *warning (when
// given) receives non-fatal problems (an unknown map style, for example).
bool parse_manifest(const std::string& path, Mod* out, std::string* error, std::string* warning);

// Scans the immediate subdirectories of root (empty: no mods), sorted case-insensitively by folder
// name. Invalid or disabled mods are skipped with a warning. The first active mod that asks for a
// non-isometric style provides the tilesheet; conflicting ones are reported and ignored.
Loaded load(const std::string& root);

// The host path of a file inside a mod (no traversal: the caller supplies manifest values).
std::string file_path(const Mod& m, const std::string& file);

}  // namespace mods
