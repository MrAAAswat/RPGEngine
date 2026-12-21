#include "MapLayout.hpp"

namespace MapLayout {

glm::vec2 CellCentre(int x, int y) {
    return {GameConfig::CAMERA_START_X + x * GameConfig::EFFECTIVE_TILE_SIZE,
            GameConfig::CAMERA_START_Y - y * GameConfig::EFFECTIVE_TILE_SIZE};
}

WorldRect Place(const CatalogEntry& e, int x, int y, int imageW, int imageH) {
    const glm::vec2 c = CellCentre(x, y);
    return {c.x + e.offsetX, c.y + e.offsetY, imageW * e.drawScale, imageH * e.drawScale};
}

}  // namespace MapLayout
