#include "ViewCull.hpp"

#include <cmath>

namespace ViewCull {

ViewRect Window() { return {0.0f, 0.0f, 640.0f, 360.0f}; }

bool InViewAcross(const ViewRect& view, float x, float width, float margin) {
    return std::fabs(x - view.cx) < view.halfW + margin + width / 2;
}

bool InViewUp(const ViewRect& view, float y, float height, float margin) {
    return std::fabs(y - view.cy) < view.halfH + margin + height / 2;
}

bool InView(const ViewRect& view, glm::vec2 centre, glm::vec2 size, float margin) {
    return InViewAcross(view, centre.x, size.x, margin) && InViewUp(view, centre.y, size.y, margin);
}

}  // namespace ViewCull
