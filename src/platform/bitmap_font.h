// Bitmap fonts a mod provides in place of the game's TrueType fonts ([font] in mod.ini).
//
// A face is a set of 1-bit glyphs of one cell height, drawn at whole multiples of its size so the
// pixels stay square. When faces are set, the platform's font_open / font_metrics /
// font_text_width / font_render (ui_platform.h) use them for every face name the game asks for.
// Nothing here needs SDL, so the rules are unit-testable.
#pragma once
#include <array>
#include <cstdint>
#include <vector>

#include "platform/ui_platform.h"

namespace platform {

struct BitmapFace {
    int32_t height = 0;  // cell rows
    int32_t ascent = 0;  // rows above the baseline
    std::array<int32_t, 256> width{};  // ink columns per character (0: no glyph)
    std::array<std::vector<uint8_t>, 256> bits;  // width * height, row-major, 1 = ink
    int32_t space = 3;  // advance of a character without ink (space)
    int32_t offset_y = -1;  // screen pixels the ink is drawn below the text position (-1: the default)
    int32_t min_pixels = 0;  // the smallest font size (em pixels) the face is picked for
};

// Replaces the faces (none: the TrueType fonts are used again), drawn at `scale` screen pixels per
// font pixel. Open handles keep the scale they were opened with.
void set_bitmap_faces(std::vector<BitmapFace> faces, int32_t scale = 1, int32_t offset_x = 0, int32_t offset_y = 0);
bool bitmap_fonts_active();

// The face (index into the set faces, smallest first) and scale a font of `pixels` em height is
// drawn with: the tallest face whose cell, at the set scale, is at most pixels; else the smallest.
// Every text is drawn at the same scale, so its pixels match the rest of the art.
struct BitmapPick {
    int32_t face = 0, scale = 1;
};
BitmapPick bitmap_pick(int32_t pixels);

// The font_* functions for bitmap handles (handles from bitmap_font_open are >= kBitmapHandleBase).
constexpr int32_t kBitmapHandleBase = 0x40000000;
int32_t bitmap_font_open(int32_t pixels, bool bold, bool underline);
void bitmap_font_close(int32_t handle);
// Screen pixels per font pixel of a handle (1 for any other font): text shadows step by it.
int32_t bitmap_font_scale(int32_t handle);
// The screen pixels a handle's ink is drawn below the text position ([font] offset; 0 for others).
// Text centred on its capitals' height subtracts it, so labels sit mid-button.
int32_t bitmap_font_offset_y(int32_t handle);
// How far right of a text's measured middle its ink's middle lies: the ink offset less half the
// spacing column every measured width ends with (0 for other fonts).
int32_t bitmap_font_ink_shift_x(int32_t handle);
bool bitmap_font_metrics(int32_t handle, FontMetrics* out);
int32_t bitmap_font_text_width(int32_t handle, const char* text, int32_t len);
bool bitmap_font_render(int32_t handle, const char* text, int32_t len, std::vector<uint8_t>* mask, int32_t* w,
                        int32_t* h);

}  // namespace platform
