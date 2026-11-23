// Screen pixelation selected by graphics mods (docs/MODDING.md).
//
// The filter runs on the composed canvas just before it is shown (or saved as a screenshot): every
// scale x scale block of screen pixels is averaged and replaced by the nearest game-palette colour.
// The result is displayed at the original size, so each source pixel becomes a scale x scale block
// and thin one-pixel lines stay visible as scale-pixel lines. Layout, window sizes and hit testing
// are untouched; only the final image is quantised.
#pragma once

struct Buffer;
struct Palette;

// 1 (off) .. 8. Values outside the range are clamped. Defaults to 1, so a run without mods is
// unchanged.
void ui_set_pixel_scale(int scale);
int ui_pixel_scale();

// Pixelates canvas in place using the game palette. No-op when the scale is 1.
void ui_pixelate_canvas(Buffer* canvas, const Palette* palette);
