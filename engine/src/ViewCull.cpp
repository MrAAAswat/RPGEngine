#include "ViewCull.hpp"

#include <cmath>

namespace ViewCull {

ViewRect Window() { return {0.0f, 0.0f, 640.0f, 360.0f}; }

bool InView(const ViewRect& view, glm::vec2 centre, glm::vec2 size, float margin) {
    return std::fabs(centre.x - view.cx) < view.halfW + margin + size.x / 2 &&
           std::fabs(centre.y - view.cy) < view.halfH + margin + size.y / 2;
}

}  // namespace ViewCull
