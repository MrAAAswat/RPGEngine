// What is near enough to the game's window to be drawn (phase 32).
#include "ViewCull.hpp"

#include <gtest/gtest.h>

TEST(ViewCull, WindowIsTheGameScreenAroundTheCamera) {
    const ViewCull::ViewRect w = ViewCull::Window();
    EXPECT_FLOAT_EQ(w.cx, 0.0f);
    EXPECT_FLOAT_EQ(w.cy, 0.0f);
    EXPECT_FLOAT_EQ(w.halfW, 640.0f);
    EXPECT_FLOAT_EQ(w.halfH, 360.0f);
}

TEST(ViewCull, InsideMargin) {
    const ViewCull::ViewRect w = ViewCull::Window();
    EXPECT_TRUE(ViewCull::InView(w, {0, 0}, {0, 0}, 0));
    EXPECT_TRUE(ViewCull::InView(w, {700, 0}, {0, 0}, 100));     // off the screen, within the margin
    EXPECT_FALSE(ViewCull::InView(w, {760, 0}, {0, 0}, 100));
    EXPECT_TRUE(ViewCull::InView(w, {-700, -400}, {0, 0}, 100));
    EXPECT_FALSE(ViewCull::InView(w, {0, -470}, {0, 0}, 100));
}

TEST(ViewCull, EdgeIsExclusive) {
    const ViewCull::ViewRect w = ViewCull::Window();
    EXPECT_FALSE(ViewCull::InView(w, {740, 0}, {0, 0}, 100));   // exactly on the margin's edge
    EXPECT_TRUE(ViewCull::InView(w, {739.9f, 0}, {0, 0}, 100));
    EXPECT_FALSE(ViewCull::InView(w, {0, 360}, {0, 0}, 0));
}

TEST(ViewCull, TallSpriteUsesSize) {
    // A sprite whose centre is below the screen but whose top reaches into it is in view.
    const ViewCull::ViewRect w = ViewCull::Window();
    EXPECT_FALSE(ViewCull::InView(w, {0, -660}, {0, 0}, 0));
    EXPECT_TRUE(ViewCull::InView(w, {0, -660}, {48, 640}, 0));    // its top edge at -340
    EXPECT_FALSE(ViewCull::InView(w, {0, -720}, {48, 640}, 0));   // its top edge at -400: below
    EXPECT_TRUE(ViewCull::InView(w, {0, -720}, {48, 640}, 50));   // within the margin
}

TEST(ViewCull, CentreOnlyIsTheOldTileTest) {
    // Tiles and props are culled as before: their centre strictly inside window + margin.
    const ViewCull::ViewRect w = ViewCull::Window();
    const float m = ViewCull::MARGIN_TILES;
    for (float x : {-900.0f, -767.8f, -767.7f, -100.0f, 0.0f, 640.0f, 767.7f, 767.8f, 800.0f}) {
        const bool old = x > -(640.0f + m) && x < (640.0f + m);
        EXPECT_EQ(ViewCull::InView(w, {x, 0}, {0, 0}, m), old) << x;
    }
}
