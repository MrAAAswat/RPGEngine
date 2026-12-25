#pragma once
// What the game's window shows, and what is near enough to it to be drawn (phase 32).
// Map hides everything else each frame: tiles, props and the car by their centre, as it
// always has, and people and things on the ground by their size. Positions are relative to
// the camera, as Map keeps them: the player is in the middle.
#include "GameConfig.hpp"

#include <glm/vec2.hpp>

namespace ViewCull {

struct ViewRect {
    float cx = 0, cy = 0;        // its centre
    float halfW = 0, halfH = 0;  // half its width and height
};

// The game's window, centred on the camera.
ViewRect Window();

// Whether something drawn centred at `centre`, `size` big, comes within `margin` of the view.
// Touching the margin's edge is out. A size of 0 tests the centre alone.
bool InView(const ViewRect& view, glm::vec2 centre, glm::vec2 size, float margin);
// Its two halves: across (x) and up (y). InView is both (MapGroundMesh culls whole columns
// and rows of tiles with them).
bool InViewAcross(const ViewRect& view, float x, float width, float margin);
bool InViewUp(const ViewRect& view, float y, float height, float margin);

// How far off the window things stay drawn.
constexpr float MARGIN_TILES = 2 * GameConfig::EFFECTIVE_TILE_SIZE;   // by their centre
constexpr float MARGIN_PROPS = 6 * GameConfig::EFFECTIVE_TILE_SIZE;   // by their centre: props and the car
constexpr float MARGIN_PEOPLE = 1 * GameConfig::EFFECTIVE_TILE_SIZE;  // by their size: NPCs and items

}  // namespace ViewCull
