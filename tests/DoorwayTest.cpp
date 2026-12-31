// Which way the player faces when they come through a door.
#include "Doorway.hpp"

#include <gtest/gtest.h>

#include <vector>

namespace {
const glm::ivec2 UP(0, -1), DOWN(0, 1), LEFT(-1, 0), RIGHT(1, 0);

glm::ivec2 WayIn(const std::vector<glm::ivec2>& doors, glm::ivec2 facing) {
    return Doorway::WayIn([&](int dx, int dy) {
        for (const auto& door : doors)
            if (door == glm::ivec2(dx, dy)) return true;
        return false;
    }, facing);
}
}  // namespace

TEST(DoorwayTest, AwayFromTheDoorWhicheverWayTheyWentIn) {
    for (const glm::ivec2 facing : {UP, DOWN, LEFT, RIGHT}) {
        EXPECT_EQ(WayIn({LEFT}, facing), RIGHT);
        EXPECT_EQ(WayIn({RIGHT}, facing), LEFT);
        EXPECT_EQ(WayIn({UP}, facing), DOWN);
        EXPECT_EQ(WayIn({DOWN}, facing), UP);
    }
}

TEST(DoorwayTest, WithoutADoorTheyKeepTheirWay) {
    for (const glm::ivec2 facing : {UP, DOWN, LEFT, RIGHT}) EXPECT_EQ(WayIn({}, facing), facing);
}

TEST(DoorwayTest, InACornerWithTwoDoorsTheOneBehindThemCounts) {
    EXPECT_EQ(WayIn({UP, LEFT}, RIGHT), RIGHT);
    EXPECT_EQ(WayIn({UP, LEFT}, DOWN), DOWN);
    EXPECT_EQ(WayIn({UP, LEFT}, UP), DOWN);
}
