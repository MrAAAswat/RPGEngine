#pragma once
// Where the game draws things on a map, as pure maths (used by Map
// and the map preview): every sprite is centred on its cell's centre plus its offset, Y up,
// at image size times its draw scale.
#include "GameConfig.hpp"
#include "MapCatalog.hpp"

#include <glm/vec2.hpp>

struct WorldRect {
    float cx = 0, cy = 0, w = 0, h = 0;   // centre and size in world units, Y up
};

namespace MapLayout {
// The centre of cell (x, y) at the game's starting camera.
glm::vec2 CellCentre(int x, int y);
// The rectangle the game draws `e` in when it sits in cell (x, y) and its image is imageW x imageH pixels.
WorldRect Place(const CatalogEntry& e, int x, int y, int imageW, int imageH);

// Character's constructor draws every character this much above the point it is
// given (Character.cpp:6). NPCs and the moving car are characters; MapCatalog
// includes it in their offsetY.
constexpr float CHARACTER_LIFT = 24.0f;

// How far off-screen the game keeps things drawn, measured from their centre (Map.cpp:516, 532).
constexpr float CULL_MARGIN_PROPS = 6 * GameConfig::EFFECTIVE_TILE_SIZE;
constexpr float CULL_MARGIN_TILES = 2 * GameConfig::EFFECTIVE_TILE_SIZE;
}  // namespace MapLayout
