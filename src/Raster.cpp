#include "Raster.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

Rgba Rgba::Blank(int w, int h, uint32_t fill) {
    Rgba img;
    img.w = std::max(w, 0);
    img.h = std::max(h, 0);
    img.px.assign(static_cast<size_t>(img.w) * img.h, fill);
    return img;
}

uint32_t Rgba::At(int x, int y) const {
    if (x < 0 || y < 0 || x >= w || y >= h) return 0;
    return px[static_cast<size_t>(y) * w + x];
}

namespace {

// Source-over blending of `src` onto the pixel at (x, y); outside the image does nothing.
void Plot(Rgba& dst, int x, int y, uint32_t src) {
    if (x < 0 || y < 0 || x >= dst.w || y >= dst.h) return;
    const uint32_t sa = src >> 24;
    if (sa == 0) return;
    uint32_t& d = dst.px[static_cast<size_t>(y) * dst.w + x];
    if (sa == 255) {
        d = src;
        return;
    }
    const uint32_t da = d >> 24;
    const uint32_t outA = sa + da * (255 - sa) / 255;
    if (outA == 0) {
        d = 0;
        return;
    }
    uint32_t out = outA << 24;
    for (int shift : {16, 8, 0}) {
        const uint32_t sc = (src >> shift) & 0xFF, dc = (d >> shift) & 0xFF;
        const uint32_t c = (sc * sa + dc * da * (255 - sa) / 255 + outA / 2) / outA;
        out |= std::min<uint32_t>(c, 255) << shift;
    }
    d = out;
}

// 3x5 glyphs, 15 bits each: bit 14 is the top-left pixel, rows of 3 bits.
uint16_t Glyph(char c) {
    switch (c) {
        case '0': return 0b111'101'101'101'111;
        case '1': return 0b010'110'010'010'111;
        case '2': return 0b111'001'111'100'111;
        case '3': return 0b111'001'111'001'111;
        case '4': return 0b101'101'111'001'001;
        case '5': return 0b111'100'111'001'111;
        case '6': return 0b111'100'111'101'111;
        case '7': return 0b111'001'010'010'010;
        case '8': return 0b111'101'111'101'111;
        case '9': return 0b111'101'111'001'111;
        case 'A': return 0b010'101'111'101'101;
        case 'B': return 0b110'101'110'101'110;
        case 'C': return 0b011'100'100'100'011;
        case 'D': return 0b110'101'101'101'110;
        case 'E': return 0b111'100'110'100'111;
        case 'F': return 0b111'100'110'100'100;
        case 'G': return 0b011'100'101'101'011;
        case 'H': return 0b101'101'111'101'101;
        case 'I': return 0b111'010'010'010'111;
        case 'J': return 0b001'001'001'101'010;
        case 'K': return 0b101'101'110'101'101;
        case 'L': return 0b100'100'100'100'111;
        case 'M': return 0b101'111'111'101'101;
        case 'N': return 0b110'101'101'101'101;
        case 'O': return 0b010'101'101'101'010;
        case 'P': return 0b110'101'110'100'100;
        case 'Q': return 0b010'101'101'110'011;
        case 'R': return 0b110'101'110'101'101;
        case 'S': return 0b011'100'010'001'110;
        case 'T': return 0b111'010'010'010'010;
        case 'U': return 0b101'101'101'101'111;
        case 'V': return 0b101'101'101'101'010;
        case 'W': return 0b101'101'111'111'101;
        case 'X': return 0b101'101'010'101'101;
        case 'Y': return 0b101'101'010'010'010;
        case 'Z': return 0b111'001'010'100'111;
        case '>': return 0b100'010'001'010'100;
        case '.': return 0b000'000'000'000'010;
        case ',': return 0b000'000'000'010'100;
        case '-': return 0b000'000'111'000'000;
        case ':': return 0b000'010'000'010'000;
        case ' ': return 0;
        case '_': return 0b000'000'000'000'111;
        case '\'': return 0b010'010'000'000'000;
        case '!': return 0b010'010'010'000'010;
        case '(': return 0b001'010'010'010'001;
        case ')': return 0b100'010'010'010'100;
        case '/': return 0b001'001'010'100'100;
        case '+': return 0b000'010'111'010'000;
        default:  return 0b111'001'010'000'010;   // '?'
    }
}

}  // namespace

namespace Raster {

void Blit(Rgba& dst, const Rgba& src, int x, int y, int scale) {
    if (scale < 1) return;
    const int x0 = std::max(x, 0), y0 = std::max(y, 0);
    const int x1 = std::min(x + src.w * scale, dst.w), y1 = std::min(y + src.h * scale, dst.h);
    for (int dy = y0; dy < y1; ++dy)
        for (int dx = x0; dx < x1; ++dx) Plot(dst, dx, dy, src.At((dx - x) / scale, (dy - y) / scale));
}

void Fill(Rgba& dst, int x, int y, int w, int h, uint32_t argb) {
    const int x0 = std::max(x, 0), y0 = std::max(y, 0);
    const int x1 = std::min(x + w, dst.w), y1 = std::min(y + h, dst.h);
    for (int py = y0; py < y1; ++py)
        for (int px = x0; px < x1; ++px) Plot(dst, px, py, argb);
}

void Hatch(Rgba& dst, int x, int y, int w, int h, uint32_t argb, int spacing) {
    if (spacing < 1) spacing = 1;
    for (int py = 0; py < h; ++py)
        for (int px = 0; px < w; ++px)
            if (((px - py) % spacing + spacing) % spacing == 0) Plot(dst, x + px, y + py, argb);
}

void Outline(Rgba& dst, int x, int y, int w, int h, uint32_t argb) {
    if (w <= 0 || h <= 0) return;
    for (int i = 0; i < w; ++i) {
        Plot(dst, x + i, y, argb);
        if (h > 1) Plot(dst, x + i, y + h - 1, argb);
    }
    for (int i = 1; i < h - 1; ++i) {
        Plot(dst, x, y + i, argb);
        if (w > 1) Plot(dst, x + w - 1, y + i, argb);
    }
}

void DashedOutline(Rgba& dst, int x, int y, int w, int h, uint32_t argb) {
    if (w <= 0 || h <= 0) return;
    auto on = [](int i) { return i % 4 < 2; };   // 2 on, 2 off
    for (int i = 0; i < w; ++i)
        if (on(i)) {
            Plot(dst, x + i, y, argb);
            if (h > 1) Plot(dst, x + i, y + h - 1, argb);
        }
    for (int i = 1; i < h - 1; ++i)
        if (on(i)) {
            Plot(dst, x, y + i, argb);
            if (w > 1) Plot(dst, x + w - 1, y + i, argb);
        }
}

void Line(Rgba& dst, int x0, int y0, int x1, int y1, uint32_t argb) {
    // Bresenham.
    const int dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    const int dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    while (true) {
        Plot(dst, x0, y0, argb);
        if (x0 == x1 && y0 == y1) break;
        const int e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

void Ring(Rgba& dst, int cx, int cy, int r, uint32_t argb) {
    // Midpoint circle; each point drawn once.
    if (r <= 0) {
        Plot(dst, cx, cy, argb);
        return;
    }
    int x = r, y = 0, err = 1 - r;
    while (x >= y) {
        const int pts[8][2] = {{x, y}, {y, x}, {-y, x}, {-x, y}, {-x, -y}, {-y, -x}, {y, -x}, {x, -y}};
        for (int i = 0; i < 8; ++i) {
            // Skip duplicates where the octants meet.
            bool seen = false;
            for (int j = 0; j < i; ++j) seen |= pts[j][0] == pts[i][0] && pts[j][1] == pts[i][1];
            if (!seen) Plot(dst, cx + pts[i][0], cy + pts[i][1], argb);
        }
        ++y;
        if (err < 0) {
            err += 2 * y + 1;
        } else {
            --x;
            err += 2 * (y - x) + 1;
        }
    }
}

int Text(Rgba& dst, int x, int y, const std::string& s, uint32_t argb, int scale) {
    if (s.empty() || scale < 1) return 0;
    int cx = x;
    for (char c : s) {
        const char upper = (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
        const uint16_t bits = Glyph(upper);
        for (int row = 0; row < 5; ++row)
            for (int col = 0; col < 3; ++col)
                if (bits & (1u << (14 - (row * 3 + col)))) Fill(dst, cx + col * scale, y + row * scale, scale, scale, argb);
        cx += 4 * scale;
    }
    return static_cast<int>(s.size()) * 4 * scale - scale;
}

void ApplyGrade(Rgba& img, const ColorGrade& g) {
    if (g.mode != ColorGrade::Mode::NOIR) return;
    for (uint32_t& p : img.px) {
        const uint32_t a = p >> 24;
        if (a == 0) continue;
        const float gray = g.Gray(((p >> 16) & 0xFF) / 255.0f, ((p >> 8) & 0xFF) / 255.0f, (p & 0xFF) / 255.0f);
        uint32_t out = a << 24;
        const int shifts[3] = {16, 8, 0};
        for (int i = 0; i < 3; ++i) {
            const long c = std::lround(255.0f * gray * g.tint[i]);
            out |= static_cast<uint32_t>(std::clamp<long>(c, 0, 255)) << shifts[i];
        }
        p = out;
    }
}

}  // namespace Raster
