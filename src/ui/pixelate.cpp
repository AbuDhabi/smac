// Screen pixelation (see pixelate.h).
#include "ui/pixelate.h"

#include <algorithm>
#include <cstdint>

#include "ui/colortables.h"
#include "ui/gfx.h"

namespace {
int g_scale = 1;

// Average RGB (5 bits per channel) -> nearest game-palette index. The table is filled lazily: a
// typical screen uses a small fraction of the 32768 possible keys.
int16_t g_nearest[32 * 32 * 32];
bool g_nearest_ready = false;

int nearest_index(const Palette* palette, int r, int g, int b) {
    int key = (r >> 3) << 10 | (g >> 3) << 5 | (b >> 3);
    if (!g_nearest_ready) {
        std::fill(g_nearest, g_nearest + 32 * 32 * 32, (int16_t)-1);
        g_nearest_ready = true;
    }
    if (g_nearest[key] >= 0) return g_nearest[key];

    // Ignore the transparent key (9) and the palette-cycle slots: both are not real colours.
    int best = 0, best_d = 0x7FFFFFFF;
    for (int i = 0; i < 256; i++) {
        if (i == 9 || palette_cycle_excluded(palette, i)) continue;
        int dr = r - palette->rgb[i][0];
        int dg = g - palette->rgb[i][1];
        int db = b - palette->rgb[i][2];
        int d = dr * dr + dg * dg + db * db;
        if (d < best_d) {
            best_d = d;
            best = i;
        }
    }
    g_nearest[key] = (int16_t)best;
    return best;
}
}  // namespace

void ui_set_pixel_scale(int scale) { g_scale = std::max(1, std::min(8, scale)); }

int ui_pixel_scale() { return g_scale; }

void ui_pixelate_canvas(Buffer* canvas, const Palette* palette) {
    if (!canvas || !canvas->data || !palette || g_scale <= 1 || canvas->width <= 0 || canvas->height <= 0) return;
    const int scale = g_scale;
    for (int y = 0; y < canvas->height; y += scale) {
        const int bh = std::min(scale, canvas->height - y);
        for (int x = 0; x < canvas->width; x += scale) {
            const int bw = std::min(scale, canvas->width - x);
            int rr = 0, gg = 0, bb = 0, n = 0;
            for (int yy = 0; yy < bh; yy++) {
                const uint8_t* row = canvas->data + (size_t)(y + yy) * canvas->stride;
                for (int xx = 0; xx < bw; xx++) {
                    const uint8_t p = row[x + xx];
                    if (p == 9) continue;  // transparent key: not a colour
                    rr += palette->rgb[p][0];
                    gg += palette->rgb[p][1];
                    bb += palette->rgb[p][2];
                    n++;
                }
            }
            const uint8_t out = n == 0 ? 9 : (uint8_t)nearest_index(palette, (rr + n / 2) / n, (gg + n / 2) / n,
                                                                  (bb + n / 2) / n);
            for (int yy = 0; yy < bh; yy++) {
                uint8_t* row = canvas->data + (size_t)(y + yy) * canvas->stride;
                for (int xx = 0; xx < bw; xx++) row[x + xx] = out;
            }
        }
    }
}
