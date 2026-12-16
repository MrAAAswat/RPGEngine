#pragma once
// Draw depth: the game's z formulas, and one well-defined back-to-front order
// for a whole-map image, which has no camera (design spec §3.3).
//
// In the game a dynamic sprite's z depends on its height on screen, so its
// order against fixed-z things changes as the camera moves. The map image
// shows each dynamic sprite as seen with the camera on its own cell, and
// CheckPairs names every overlapping pair whose order the image can't promise.
#include "MapLayout.hpp"

#include <string>
#include <vector>

struct Sprite {
    int id = 0;
    EntryKind kind = EntryKind::PROP;
    int x = 0, y = 0;     // its cell
    WorldRect rect;       // where it is drawn (MapLayout::Place)
    float baseZ = 0;
    bool dynamicZ = false;
    float imageH = 0;     // image height in pixels (the z formulas use it)
    size_t order = 0;     // the order it was added in (ties among fixed z)
};

struct PairWarning {
    size_t a = 0, b = 0;  // indices into the sprites given to CheckPairs
    std::string text;
};

namespace DepthOrder {
// The game's formulas, word for word: Prop::Update (Prop.cpp:63-88) and
// Character::Update (Character.cpp:66-94). footY and worldX are relative to
// the camera; spriteH is the image height times GameConfig::SCALE.
float PropZ(float base, float footY, int gridX, int gridY, float spriteH);
float CharacterZ(float base, float footY, float worldX, int gridY, float spriteH);

// A sprite's z with the camera on its own cell. Fixed-z sprites: their base z.
float ZNear(const Sprite& s);
// A sprite's z with the camera at the world origin; only differences between
// dynamic sprites matter, and those don't depend on the camera.
float CameraFreeZ(const Sprite& s);

// Indices of `sprites`, back to front.
std::vector<size_t> MapOrder(const std::vector<Sprite>& sprites);
// Overlapping pairs the image can't draw in the game's order for every camera:
// equal z, an order that depends on the camera, or a conflict between two
// dynamic sprites. One warning per pair of ids.
std::vector<PairWarning> CheckPairs(const std::vector<Sprite>& sprites);
}  // namespace DepthOrder
