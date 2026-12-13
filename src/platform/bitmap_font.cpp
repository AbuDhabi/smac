#include "platform/bitmap_font.h"

#include <algorithm>
#include <map>

namespace platform {

namespace {

std::vector<BitmapFace> g_faces;
int32_t g_scale = 1;
int32_t g_off_x = 0, g_off_y = 0;  // ink offset in screen pixels ([font] offset)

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

void set_bitmap_faces(std::vector<BitmapFace> faces, int32_t scale, int32_t offset_x, int32_t offset_y) {
    g_scale = std::max(1, scale);
    g_off_x = std::max(0, offset_x);
    g_off_y = std::max(0, offset_y);
    std::sort(faces.begin(), faces.end(), [](const BitmapFace& a, const BitmapFace& b) { return a.height < b.height; });
    g_faces = std::move(faces);
}

bool bitmap_fonts_active() { return !g_faces.empty(); }

BitmapPick bitmap_pick(int32_t pixels) {
    BitmapPick best{0, g_scale};
    for (int32_t i = 0; i < (int32_t)g_faces.size(); i++)
        if (g_faces[i].height * g_scale <= pixels && (i == 0 || g_faces[i].min_pixels <= pixels)) best.face = i;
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

int32_t bitmap_font_scale(int32_t handle) {
    const Open* o = find(handle);
    return o ? o->scale : 1;
}

int32_t bitmap_font_offset_y(int32_t handle) {
    const Open* o = find(handle);
    if (!o) return 0;
    const BitmapFace& f = g_faces[(size_t)o->face];
    return f.offset_y >= 0 ? f.offset_y : g_off_y;
}

int32_t bitmap_font_ink_shift_x(int32_t handle) {
    const Open* o = find(handle);
    return o ? g_off_x - o->scale / 2 : 0;
}

bool bitmap_font_metrics(int32_t handle, FontMetrics* out) {
    const Open* o = find(handle);
    if (!o) return false;
    const BitmapFace& f = g_faces[(size_t)o->face];
    // (The ink offset does not count: the game's boxes of three or four lines are sized for its
    // fonts' line pitch, which the faces match without it.)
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
    // The mask is the offset larger: the ink starts (g_off_x, g_off_y) into it.
    *w = aw * s + g_off_x;
    const int32_t oy = f.offset_y >= 0 ? f.offset_y : g_off_y;
    *h = f.height * s + oy;
    mask->assign((size_t)*w * *h, 0);
    auto ink = [&](int32_t ax, int32_t ay) {
        for (int32_t y = ay * s + oy; y < ay * s + s + oy; y++)
            for (int32_t x = ax * s + g_off_x; x < ax * s + s + g_off_x; x++)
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
