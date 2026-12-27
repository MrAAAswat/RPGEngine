// Who sees what: one rule for the game, the preview and the story scripts.
#include "Sight.hpp"

#include <gtest/gtest.h>

namespace {
using Cells = std::vector<Sight::Cell>;
const Sight::Open EVERYWHERE = [](int, int) { return true; };
}  // namespace

TEST(SightTest, SeesStraightAheadNearestFirst) {
    EXPECT_EQ(Sight::Cells(5, 5, "Left", 3, EVERYWHERE), (Cells{{4, 5}, {3, 5}, {2, 5}}));
    EXPECT_EQ(Sight::Cells(5, 5, "RIGHT", 1, EVERYWHERE), (Cells{{6, 5}}));
    EXPECT_EQ(Sight::Cells(5, 5, "up", 2, EVERYWHERE), (Cells{{5, 4}, {5, 3}}));
    EXPECT_EQ(Sight::Cells(5, 5, "Down", 2, EVERYWHERE), (Cells{{5, 6}, {5, 7}}));
    EXPECT_EQ(Sight::Cells(5, 5, "", 1, EVERYWHERE), (Cells{{5, 6}}));   // npcs.json's default
}

TEST(SightTest, StopsAtTheFirstCellThatIsntOpen) {
    const Sight::Open wall = [](int x, int) { return x != 3; };
    EXPECT_EQ(Sight::Cells(5, 5, "Left", 4, wall), (Cells{{4, 5}}));   // not the open cells behind it
    EXPECT_EQ(Sight::Cells(4, 5, "Left", 4, wall), Cells{});
}

TEST(SightTest, NoRangeSeesNothing) {
    EXPECT_EQ(Sight::Cells(5, 5, "Left", 0, EVERYWHERE), Cells{});
    EXPECT_EQ(Sight::Cells(5, 5, "Left", -2, EVERYWHERE), Cells{});
}
