// Map style selection (see mapstyle.h).
#include "ui/mapstyle.h"

namespace {
MapStyle g_style = MapStyle::kIsometric;
}

void ui_set_map_style(MapStyle style) { g_style = style; }

MapStyle ui_map_style() { return g_style; }
