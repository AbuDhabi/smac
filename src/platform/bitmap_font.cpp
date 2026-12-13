#include "platform/bitmap_font.h"

#include <algorithm>
#include <map>

namespace platform {

namespace {

std::vector<BitmapFace> g_faces;

struct Open {
    int32_t face, scale;
    bool underline;
};
std::map<int32_t, Open> g_open;
int32_t g_next = kBitmapHandleBase;

const Open* find(int32_t handle) {
    auto it = g_open.find(handle);
    return it == g_open.end() || it->second.face >= (int32_t)g_faces.size() ? nullptr : &it->second;
}

// A character's glyph: its own, else '?' (characters the face does not draw).
uint8_t glyph_of(const BitmapFace& f, uint8_t c) {
    if (c == ' ' || f.width[c] > 0) return c;
    return f.width['?'] > 0 ? '?' : c;
}

// The pen advance of c in art pixels: ink and one column of spacing. Bold is not synthesised: a
// smeared pixel font fills its letters' holes, and the faces are drawn heavy enough.
int32_t advance(const BitmapFace& f, uint8_t c) {
    c = glyph_of(f, c);
    if (f.width[c] <= 0) return f.space;
    return f.width[c] + 1;
}

}  // namespace

void set_bitmap_faces(std::vector<BitmapFace> faces) {
    std::sort(faces.begin(), faces.end(), [](const BitmapFace& a, const BitmapFace& b) { return a.height < b.height; });
    g_faces = std::move(faces);
}

bool bitmap_fonts_active() { return !g_faces.empty(); }

BitmapPick bitmap_pick(int32_t pixels) {
    BitmapPick best;
    int32_t best_h = 0;
    for (int32_t i = 0; i < (int32_t)g_faces.size(); i++)
        for (int32_t s = 1; s <= (i + 1 == (int32_t)g_faces.size() ? 8 : 1); s++) {  // only the largest face scales
            int32_t h = g_faces[i].height * s;
            if (h <= pixels && h > best_h) {
                best_h = h;
                best = {i, s};
            }
        }
    return best;
}

int32_t bitmap_font_open(int32_t pixels, bool, bool underline) {
    if (g_faces.empty() || pixels <= 0) return 0;
    BitmapPick p = bitmap_pick(pixels);
    int32_t h = g_next++;
    g_open[h] = {p.face, p.scale, underline};
    return h;
}

void bitmap_font_close(int32_t handle) { g_open.erase(handle); }

bool bitmap_font_metrics(int32_t handle, FontMetrics* out) {
    const Open* o = find(handle);
    if (!o) return false;
    const BitmapFace& f = g_faces[(size_t)o->face];
    out->ascent = f.ascent * o->scale;
    out->descent = (f.height - f.ascent) * o->scale;
    out->height = f.height * o->scale;
    out->internal_leading = 0;
    out->external_leading = o->scale;  // one art row between lines
    return true;
}

int32_t bitmap_font_text_width(int32_t handle, const char* text, int32_t len) {
    const Open* o = find(handle);
    if (!o || !text) return 0;
    const BitmapFace& f = g_faces[(size_t)o->face];
    int32_t w = 0;
    for (int32_t i = 0; i < len; i++) w += advance(f, (uint8_t)text[i]);
    return w * o->scale;
}

bool bitmap_font_render(int32_t handle, const char* text, int32_t len, std::vector<uint8_t>* mask, int32_t* w,
                        int32_t* h) {
    *w = *h = 0;
    const Open* o = find(handle);
    if (!o || !text || len <= 0) return false;
    const BitmapFace& f = g_faces[(size_t)o->face];
    const int32_t s = o->scale;
    int32_t aw = 0;
    for (int32_t i = 0; i < len; i++) aw += advance(f, (uint8_t)text[i]);
    if (aw <= 0 || f.height <= 0) return false;
    *w = aw * s;
    *h = f.height * s;
    mask->assign((size_t)*w * *h, 0);
    auto ink = [&](int32_t ax, int32_t ay) {
        for (int32_t y = ay * s; y < ay * s + s; y++)
            for (int32_t x = ax * s; x < ax * s + s; x++)
                if (x < *w && y < *h) (*mask)[(size_t)y * *w + x] = 1;
    };
    int32_t pen = 0;
    for (int32_t i = 0; i < len; i++) {
        uint8_t c = glyph_of(f, (uint8_t)text[i]);
        const int32_t gw = f.width[c];
        for (int32_t y = 0; y < f.height && gw > 0; y++)
            for (int32_t x = 0; x < gw; x++)
                if (f.bits[c][(size_t)y * gw + x]) ink(pen + x, y);
        pen += advance(f, (uint8_t)text[i]);
    }
    if (o->underline && f.ascent < f.height)
        for (int32_t x = 0; x < aw; x++) ink(x, f.ascent);
    return true;
}

}  // namespace platform
