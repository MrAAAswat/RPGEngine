// The map's camera (phase 36): the screen's projection is PTSD's to the float, and the
// camera Map::WarpTo puts on a cell has that cell in the middle, as the map preview's
// CameraView assumes.
#include "Camera.hpp"
#include "MapLayout.hpp"
#include "Util/Transform.hpp"
#include "Util/TransformUtils.hpp"

#include <gtest/gtest.h>

TEST(CameraTest, MatchesTransformUtilsAtOrigin) {
    Util::Transform transform;
    transform.translation = {12.5f, -40.0f};
    const glm::mat4 ptsd = Util::ConvertToUniformBufferData(transform, {16, 24}, 0.5f).m_Projection;
    const glm::mat4 mine = Camera::ScreenProjection();
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r) EXPECT_EQ(mine[c][r], ptsd[c][r]) << c << "," << r;   // the same floats
}

TEST(CameraTest, CentredOnPlayerMatchesCameraView) {
    for (const auto& [x, y] : {std::pair{0, 0}, {14, 52}, {3, 7}, {49, 66}}) {
        Camera camera;
        const glm::vec2 offset = Camera::OffsetOnCell(x, y);
        camera.Move(offset.x, offset.y);   // as Map::WarpTo moves it after a map is loaded
        const glm::vec2 cell = MapLayout::CellCentre(x, y);
        EXPECT_EQ(camera.Centre(), cell) << x << "," << y;
        EXPECT_EQ(camera.ToScreen(cell), glm::vec2(0.0f, 0.0f)) << x << "," << y;   // the player's cell in the middle
        const glm::vec2 world = cell + glm::vec2{100.0f, -36.0f};
        EXPECT_EQ(camera.ToMap(camera.ToScreen(world)), world) << x << "," << y;
    }
}

TEST(CameraTest, MovesAddUpAndResetGoesBack) {
    Camera camera;
    camera.Move(-10.0f, 4.0f);
    camera.Move(2.5f, 0.5f);
    EXPECT_EQ(camera.Offset(), glm::vec2(-7.5f, 4.5f));
    EXPECT_EQ(camera.ToScreen({7.5f, 0.0f}), glm::vec2(0.0f, 4.5f));
    camera.Reset();
    EXPECT_EQ(camera.Offset(), glm::vec2(0.0f, 0.0f));
}
