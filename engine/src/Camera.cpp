#include "Camera.hpp"

#include "GameConfig.hpp"
#include "config.hpp"

#include <glm/gtc/matrix_transform.hpp>

glm::mat4 Camera::ScreenProjection() {
    // As Util::ConvertToUniformBufferData builds it, to the same floats.
    constexpr glm::mat4 eye(1.F);
    constexpr float nearClip = -100;
    constexpr float farClip = 100;
    const auto projection = glm::ortho<float>(0.0F, 1.0F, 0.0F, 1.0F, nearClip, farClip);
    const auto view = glm::scale(eye, {1.F / WINDOW_WIDTH, 1.F / WINDOW_HEIGHT, 1.F}) *
                      glm::translate(eye, {WINDOW_WIDTH / 2, WINDOW_HEIGHT / 2, 0});
    return projection * view;
}

glm::vec2 Camera::OffsetOnCell(int x, int y) {
    // Map::WarpTo's shift (MapLayout::CellCentre), taken away.
    const float shiftX = GameConfig::CAMERA_START_X + (x * GameConfig::EFFECTIVE_TILE_SIZE);
    const float shiftY = GameConfig::CAMERA_START_Y - (y * GameConfig::EFFECTIVE_TILE_SIZE);
    return {-shiftX, -shiftY};
}
