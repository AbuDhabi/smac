// Map style selected at startup from the active mod (graphics mods, docs/MODDING.md). Isometric is
// the default and the style of every existing code path, including the headless UI.
#pragma once
#include <cstdint>
#include <string>

enum class MapStyle { kIsometric, kTopdown };

struct TopdownArt {
    std::string sheet;  // host path of the mod's PCX tilesheet
    int32_t cell_width = 32;
    int32_t cell_height = 32;
    int32_t columns = 8;
};

void ui_set_map_style(MapStyle style);
MapStyle ui_map_style();
