// Bitmap fonts from mods (platform/bitmap_font.h): face choice, widths and rendering.
#include <doctest/doctest.h>

#include "platform/bitmap_font.h"

namespace {

// A face of `height` rows whose only glyph is 'I': a 1-column bar, `ascent` rows above the baseline.
platform::BitmapFace bar_face(int32_t height, int32_t ascent) {
    platform::BitmapFace f;
    f.height = height;
    f.ascent = ascent;
    f.space = 2;
    f.width['I'] = 1;
    f.bits['I'].assign((size_t)height, 0);
    for (int32_t y = 1; y < ascent; y++) f.bits['I'][(size_t)y] = 1;
    return f;
}

}  // namespace

TEST_CASE("bitmap fonts: face and scale for a size") {
    platform::set_bitmap_faces({bar_face(8, 7), bar_face(6, 5)}, 2);
    REQUIRE(platform::bitmap_fonts_active());
    // Faces are sorted by height: 0 is the small face, 1 the regular one; both at the set 2x.
    auto pick = [](int32_t px) {
        platform::BitmapPick p = platform::bitmap_pick(px);
        return p.face * 100 + p.scale;
    };
    CHECK(pick(8) == 2);     // nothing fits: the smallest face
    CHECK(pick(12) == 2);    // small, 6 rows at 2x
    CHECK(pick(15) == 2);
    CHECK(pick(16) == 102);  // regular, 8 rows at 2x
    CHECK(pick(40) == 102);  // the scale never changes
    platform::set_bitmap_faces({});
    CHECK_FALSE(platform::bitmap_fonts_active());
}

TEST_CASE("bitmap fonts: metrics, widths and the rendered mask agree") {
    platform::set_bitmap_faces({bar_face(10, 8)}, 2);
    int32_t h = platform::bitmap_font_open(20, true, false);  // bold is not synthesised
    REQUIRE(h >= platform::kBitmapHandleBase);
    platform::FontMetrics m;
    REQUIRE(platform::bitmap_font_metrics(h, &m));
    CHECK(m.ascent == 16);
    CHECK(m.descent == 4);
    CHECK(m.height == 20);
    // "I I": glyph (1) + spacing (1), space (2), glyph + spacing: 6 art pixels, 12 at 2x.
    CHECK(platform::bitmap_font_text_width(h, "I I", 3) == 12);
    // Characters without a glyph are drawn as '?', or as a space when there is no '?' either.
    CHECK(platform::bitmap_font_text_width(h, "x", 1) == 4);
    std::vector<uint8_t> mask;
    int32_t w = 0, hh = 0;
    REQUIRE(platform::bitmap_font_render(h, "I I", 3, &mask, &w, &hh));
    CHECK(w == 12);
    CHECK(hh == 20);
    auto at = [&](int32_t x, int32_t y) { return mask[(size_t)y * w + x]; };
    CHECK(at(0, 2) == 1);   // the first bar, art row 1 at 2x
    CHECK(at(1, 3) == 1);
    CHECK(at(2, 3) == 0);   // spacing
    CHECK(at(8, 10) == 1);  // the second bar starts at art column 4
    CHECK(at(0, 0) == 0);   // art row 0 is empty
    platform::bitmap_font_close(h);
    CHECK_FALSE(platform::bitmap_font_metrics(h, &m));
    platform::set_bitmap_faces({});
}
