// Where the 1280x720 picture goes in a window of any size.
#include "PresentRect.hpp"

#include <gtest/gtest.h>

namespace {
PresentRect Rect(int x, int y, int w, int h) {
    PresentRect r;
    r.x = x;
    r.y = y;
    r.width = w;
    r.height = h;
    return r;
}
}  // namespace

TEST(PresentRectTest, Integer2xAt2560x1440) {
    EXPECT_EQ(PresentRect::For(2560, 1440, 1280, 720, ScaleMode::INTEGER), Rect(0, 0, 2560, 1440));
    EXPECT_EQ(PresentRect::For(2560, 1600, 1280, 720, ScaleMode::INTEGER), Rect(0, 80, 2560, 1440));
}

TEST(PresentRectTest, LetterboxAt1920x1080) {
    // Whole steps: 1x, black all around; fit: the window filled.
    EXPECT_EQ(PresentRect::For(1920, 1080, 1280, 720, ScaleMode::INTEGER), Rect(320, 180, 1280, 720));
    EXPECT_EQ(PresentRect::For(1920, 1080, 1280, 720, ScaleMode::FIT), Rect(0, 0, 1920, 1080));
    // A taller screen: bars above and below; a wider one: at the sides.
    EXPECT_EQ(PresentRect::For(1920, 1200, 1280, 720, ScaleMode::FIT), Rect(0, 60, 1920, 1080));
    EXPECT_EQ(PresentRect::For(3440, 1440, 1280, 720, ScaleMode::FIT), Rect(440, 0, 2560, 1440));
    EXPECT_EQ(PresentRect::For(1280, 720, 1280, 720, ScaleMode::FIT), Rect(0, 0, 1280, 720));
    EXPECT_EQ(PresentRect::For(1920, 1080, 1280, 720, ScaleMode::FIT).BottomY(1080), 0);
    EXPECT_EQ(Rect(0, 60, 1920, 1080).BottomY(1200), 60);
}

TEST(PresentRectTest, NeverBelow1x) {
    // A window smaller than the picture shows its middle at 1x, in whole steps.
    EXPECT_EQ(PresentRect::For(800, 600, 1280, 720, ScaleMode::INTEGER), Rect(-240, -60, 1280, 720));
    EXPECT_EQ(PresentRect::WholeScale(100, 100, 1280, 720), 1);
    EXPECT_EQ(PresentRect::WholeScale(3840, 2100, 1280, 720), 2);   // a 4K screen less its taskbar
    // Fit shrinks it instead.
    EXPECT_EQ(PresentRect::For(640, 480, 1280, 720, ScaleMode::FIT), Rect(0, 60, 640, 360));
}

TEST(PresentRectTest, ScaleModeNames) {
    ScaleMode mode = ScaleMode::FIT;
    EXPECT_TRUE(ParseScaleMode("integer", mode));
    EXPECT_EQ(mode, ScaleMode::INTEGER);
    EXPECT_TRUE(ParseScaleMode("fit", mode));
    EXPECT_EQ(mode, ScaleMode::FIT);
    EXPECT_FALSE(ParseScaleMode("Fit", mode));
    EXPECT_STREQ(ScaleModeName(ScaleMode::INTEGER), "integer");
}
