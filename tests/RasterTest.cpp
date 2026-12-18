// Raster: headless RGBA drawing used by the map preview (no SDL, no GL).
#include "Raster.hpp"

#include <gtest/gtest.h>
#include <cmath>
#include <string>

namespace {
constexpr uint32_t RED = 0xFFFF0000, GREEN = 0xFF00FF00, BLACK = 0xFF000000, WHITE = 0xFFFFFFFF;

int Channel(uint32_t argb, int shift) { return static_cast<int>((argb >> shift) & 0xFF); }

Rgba RedGreen() {   // 2x1: red, green
    Rgba src = Rgba::Blank(2, 1);
    src.px[0] = RED;
    src.px[1] = GREEN;
    return src;
}
}  // namespace

TEST(RasterTest, BlitScale1LandsOnExpectedPixels) {
    Rgba dst = Rgba::Blank(4, 3);
    Raster::Blit(dst, RedGreen(), 1, 1, 1);
    EXPECT_EQ(dst.At(1, 1), RED);
    EXPECT_EQ(dst.At(2, 1), GREEN);
    EXPECT_EQ(dst.At(0, 0), 0u);
    EXPECT_EQ(dst.At(3, 1), 0u);
    EXPECT_EQ(dst.At(1, 2), 0u);
}

TEST(RasterTest, BlitScale2And3And4LandOnExpectedPixels) {
    for (int scale : {2, 3, 4}) {
        Rgba dst = Rgba::Blank(1 + 2 * scale + 1, 1 + scale + 1);
        Raster::Blit(dst, RedGreen(), 1, 1, scale);
        for (int y = 1; y <= scale; ++y)
            for (int x = 1; x <= scale; ++x) {
                EXPECT_EQ(dst.At(x, y), RED) << "scale " << scale << " at " << x << "," << y;
                EXPECT_EQ(dst.At(x + scale, y), GREEN) << "scale " << scale;
            }
        EXPECT_EQ(dst.At(0, 0), 0u) << "scale " << scale;
        EXPECT_EQ(dst.At(1 + 2 * scale, 1), 0u) << "scale " << scale;
        EXPECT_EQ(dst.At(1, 1 + scale), 0u) << "scale " << scale;
    }
}

TEST(RasterTest, BlitIsClipped) {
    Rgba dst = Rgba::Blank(2, 2);
    Rgba src = Rgba::Blank(3, 3, RED);
    Raster::Blit(dst, src, -1, -1, 1);
    EXPECT_EQ(dst.At(0, 0), RED);
    EXPECT_EQ(dst.At(1, 1), RED);
    Raster::Blit(dst, src, 5, 5, 2);   // entirely outside: nothing happens
    EXPECT_EQ(dst.At(5, 5), 0u);       // At outside the image is 0
}

TEST(RasterTest, AlphaOver) {
    Rgba dst = Rgba::Blank(1, 1, BLACK);
    Raster::Fill(dst, 0, 0, 1, 1, 0x80FFFFFF);   // 50% white
    const uint32_t p = dst.At(0, 0);
    EXPECT_EQ(Channel(p, 24), 255);
    for (int shift : {16, 8, 0}) EXPECT_NEAR(Channel(p, shift), 128, 1);

    Rgba clear = Rgba::Blank(1, 1);   // transparent destination takes the source as it is
    Raster::Fill(clear, 0, 0, 1, 1, 0x80FFFFFF);
    EXPECT_EQ(Channel(clear.At(0, 0), 24), 128);
    EXPECT_EQ(Channel(clear.At(0, 0), 16), 255);
}

TEST(RasterTest, HatchAndOutlinePixels) {
    Rgba box = Rgba::Blank(4, 4);
    Raster::Outline(box, 0, 0, 4, 4, RED);
    for (int i = 0; i < 4; ++i) {
        EXPECT_EQ(box.At(i, 0), RED);
        EXPECT_EQ(box.At(i, 3), RED);
        EXPECT_EQ(box.At(0, i), RED);
        EXPECT_EQ(box.At(3, i), RED);
    }
    EXPECT_EQ(box.At(1, 1), 0u);
    EXPECT_EQ(box.At(2, 2), 0u);

    Rgba hatch = Rgba::Blank(6, 6);
    Raster::Hatch(hatch, 0, 0, 6, 6, RED, 3);
    int set = 0;
    for (uint32_t p : hatch.px) set += p == RED;
    EXPECT_GT(set, 0);
    EXPECT_LT(set, 36);   // lines, not a fill
    EXPECT_EQ(hatch.At(0, 0), RED);   // the "\" diagonal through the corner
    EXPECT_EQ(hatch.At(1, 1), RED);
}

TEST(RasterTest, DashedOutlineHasGaps) {
    Rgba box = Rgba::Blank(12, 12);
    Raster::DashedOutline(box, 0, 0, 12, 12, RED);
    int top = 0;
    for (int x = 0; x < 12; ++x) top += box.At(x, 0) == RED;
    EXPECT_GT(top, 0);
    EXPECT_LT(top, 12);
    EXPECT_EQ(box.At(5, 5), 0u);
}

TEST(RasterTest, LineAndRing) {
    Rgba img = Rgba::Blank(10, 10);
    Raster::Line(img, 0, 0, 9, 9, RED);
    for (int i = 0; i < 10; ++i) EXPECT_EQ(img.At(i, i), RED);
    Rgba ring = Rgba::Blank(11, 11);
    Raster::Ring(ring, 5, 5, 4, RED);
    EXPECT_EQ(ring.At(9, 5), RED);
    EXPECT_EQ(ring.At(5, 1), RED);
    EXPECT_EQ(ring.At(5, 5), 0u);
}

TEST(RasterTest, EveryGlyphIs3x5) {
    const std::string glyphs = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ?>.,-:";
    for (char c : glyphs) {
        Rgba img = Rgba::Blank(5, 6);
        Raster::Text(img, 0, 0, std::string(1, c), RED);
        int set = 0;
        for (int y = 0; y < 6; ++y)
            for (int x = 0; x < 5; ++x)
                if (img.At(x, y) == RED) {
                    ++set;
                    EXPECT_LT(x, 3) << "glyph '" << c << "'";
                    EXPECT_LT(y, 5) << "glyph '" << c << "'";
                }
        EXPECT_GT(set, 0) << "glyph '" << c << "' is empty";
    }
}

TEST(RasterTest, LowerCaseAndUnknownCharacters) {
    Rgba lower = Rgba::Blank(4, 5), upper = Rgba::Blank(4, 5);
    Raster::Text(lower, 0, 0, "a", RED);
    Raster::Text(upper, 0, 0, "A", RED);
    EXPECT_EQ(lower.px, upper.px);

    Rgba unknown = Rgba::Blank(4, 5), question = Rgba::Blank(4, 5);
    Raster::Text(unknown, 0, 0, "~", RED);
    Raster::Text(question, 0, 0, "?", RED);
    EXPECT_EQ(unknown.px, question.px);
}

TEST(RasterTest, TextWidth) {
    Rgba img = Rgba::Blank(20, 10);
    EXPECT_EQ(Raster::Text(img, 0, 0, "AB", RED), 7);
    EXPECT_EQ(Raster::Text(img, 0, 0, "AB", RED, 2), 14);
    EXPECT_EQ(Raster::Text(img, 0, 0, "", RED), 0);
}

TEST(RasterTest, ApplyGradeMatchesColorGradeGray) {
    ColorGrade noir;
    noir.mode = ColorGrade::Mode::NOIR;
    noir.tint[0] = 1.0f;
    noir.tint[1] = 0.9f;
    noir.tint[2] = 0.8f;
    Rgba img = Rgba::Blank(1, 1, 0x80C86432);   // alpha 128, rgb (200, 100, 50)
    Raster::ApplyGrade(img, noir);
    const float gray = noir.Gray(200 / 255.0f, 100 / 255.0f, 50 / 255.0f);
    const uint32_t p = img.At(0, 0);
    EXPECT_EQ(Channel(p, 24), 128);
    EXPECT_EQ(Channel(p, 16), static_cast<int>(std::lround(255 * gray * 1.0f)));
    EXPECT_EQ(Channel(p, 8), static_cast<int>(std::lround(255 * gray * 0.9f)));
    EXPECT_EQ(Channel(p, 0), static_cast<int>(std::lround(255 * gray * 0.8f)));

    ColorGrade none;   // mode NONE leaves the art as it is
    Rgba same = Rgba::Blank(1, 1, 0x80C86432);
    Raster::ApplyGrade(same, none);
    EXPECT_EQ(same.At(0, 0), 0x80C86432u);
}

TEST(RasterTest, ApplyGradeLeavesTransparentPixels) {
    ColorGrade noir;
    noir.mode = ColorGrade::Mode::NOIR;
    Rgba img = Rgba::Blank(1, 1, 0x00FF0000);
    Raster::ApplyGrade(img, noir);
    EXPECT_EQ(img.At(0, 0), 0x00FF0000u);
}

TEST(RasterTest, SpaceIsBlankAndNamesKeepTheirMarks) {
    const Rgba blank = Rgba::Blank(4, 5);
    Rgba space = Rgba::Blank(4, 5), question = Rgba::Blank(4, 5);
    Raster::Text(space, 0, 0, " ", 0xFFFF0000);
    EXPECT_EQ(space.px, blank.px);
    Raster::Text(question, 0, 0, "?", 0xFFFF0000);
    for (const char* c : {"_", "'", "!", "(", ")", "/", "+"}) {   // in file names, labels and dialogue
        Rgba glyph = Rgba::Blank(4, 5);
        Raster::Text(glyph, 0, 0, c, 0xFFFF0000);
        EXPECT_NE(glyph.px, question.px) << c;
        EXPECT_NE(glyph.px, blank.px) << c;
    }
}
