#pragma once
// An RGBA image in memory and the drawing the map preview needs: scaled
// blits, fills, hatching, outlines, a 3x5 pixel font and the noir grade.
// No SDL or GL, so everything here is tested headlessly.
#include "ColorGrade.hpp"

#include <cstdint>
#include <string>
#include <vector>

// Pixels are 0xAARRGGBB, row-major, top row first.
struct Rgba {
    int w = 0, h = 0;
    std::vector<uint32_t> px;

    static Rgba Blank(int w, int h, uint32_t fill = 0);
    // The pixel at (x, y), or 0 outside the image.
    uint32_t At(int x, int y) const;
};

// All drawing is clipped to the destination and blends alpha-over.
namespace Raster {
// Draws `src` with its top-left at (x, y), each source pixel as a scale x scale block.
void Blit(Rgba& dst, const Rgba& src, int x, int y, int scale);
void Fill(Rgba& dst, int x, int y, int w, int h, uint32_t argb);
// "\" diagonals `spacing` pixels apart, one of them through the rectangle's top-left corner.
void Hatch(Rgba& dst, int x, int y, int w, int h, uint32_t argb, int spacing = 3);
void Outline(Rgba& dst, int x, int y, int w, int h, uint32_t argb);
void DashedOutline(Rgba& dst, int x, int y, int w, int h, uint32_t argb);
void Line(Rgba& dst, int x0, int y0, int x1, int y1, uint32_t argb);
void Ring(Rgba& dst, int cx, int cy, int r, uint32_t argb);
// 3x5 glyphs with a 1-pixel gap: digits, A-Z (lower case drawn as upper case)
// space and ? > . , - : _ ' ! ( ) / +; anything else is drawn as '?'. Returns the width drawn.
int Text(Rgba& dst, int x, int y, const std::string& s, uint32_t argb, int scale = 1);
// NOIR: each pixel becomes g.Gray(r, g, b) times the tint, alpha kept. NONE:
// no change. The vignette is left out (it belongs to the screen, not the map).
void ApplyGrade(Rgba& img, const ColorGrade& g);
}  // namespace Raster
