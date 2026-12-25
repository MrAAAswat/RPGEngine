#pragma once
// Where the map is seen from (phase 36): the offset between a place on the map and where it is
// on the screen, whose middle is (0, 0) as PTSD draws it. Map::Move and Map::WarpTo move it.
//
// Things on the map keep their place on the screen (Map::Move adds each step to them too), and
// MapRenderer draws them with ScreenProjection: an offset added when drawing gives other floats
// after a walk, so other pixels where a picture's edge falls on a pixel's centre. The offset
// takes the camera out again where the map itself is wanted (Map::Placed, the parity check).
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>

class Camera {
public:
    glm::vec2 Offset() const { return m_Offset; }        // screen = place on the map + offset
    glm::vec2 Centre() const { return -m_Offset; }       // the place on the map in the screen's middle
    glm::vec2 ToScreen(glm::vec2 onMap) const { return onMap + m_Offset; }
    glm::vec2 ToMap(glm::vec2 onScreen) const { return onScreen - m_Offset; }
    void Move(float dx, float dy) {   // the map moves by (dx, dy) on the screen
        m_Offset.x += dx;
        m_Offset.y += dy;
    }
    void Reset() { m_Offset = {0.0f, 0.0f}; }

    // PTSD's projection and view (Util::ConvertToUniformBufferData), to the same floats:
    // pixels from the screen's middle, Y up, z from -100 to 100.
    static glm::mat4 ScreenProjection();
    // The offset that puts cell (x, y) in the screen's middle, as Map::WarpTo moves from the
    // start: minus MapLayout::CellCentre.
    static glm::vec2 OffsetOnCell(int x, int y);

private:
    glm::vec2 m_Offset{0.0f, 0.0f};
};
