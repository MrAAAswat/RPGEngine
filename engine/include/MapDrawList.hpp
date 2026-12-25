#pragma once
// What the map draws in a frame, back to front, and in how many draw calls (phase 36).
// Pure: SpriteBatch draws what this decides.
//
// The order is PTSD's renderer's: by z, and of equal z the one added last first, so that the
// depth test (GL_LESS: the first fragment at a depth stays) keeps it on top, as the map
// preview's painter's order does (DepthOrder::MapOrder). Sprites next to each other in that
// order whose pictures are on the same atlas page are one instanced draw call: within a call
// GL keeps the order of the instances, so the picture is the one separate calls draw.
#include "TextureAtlas.hpp"

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>

#include <cstddef>
#include <vector>

// One thing drawn this frame (visible, with a picture), as GameObject::Draw would draw it.
struct DrawSource {
    glm::vec2 translation{0.0f, 0.0f};   // on the screen
    glm::vec2 scale{1.0f, 1.0f};
    float rotation = 0.0f;
    glm::vec2 pivot{0.0f, 0.0f};
    glm::vec2 size{0.0f, 0.0f};          // its picture's size in pixels
    float z = 0.0f;
    TextureAtlas::Spot spot;             // where its picture is; on no page: drawn on its own
    int ground = -1;                     // >= 0: a z-group of the map's ground (MapGroundMesh), drawn
                                         // from the buffer made when the map loaded (phase 37)
};

struct BatchSprite {
    glm::mat4 model{1.0f};
    TextureAtlas::Spot spot;
    std::size_t source = 0;   // its index in the sources
    int ground = -1;          // as its source's
};

// Sprites [first, first + count) drawn by one call: the page's, or (page -1) one sprite
// drawn on its own by its own picture; or, `ground`, the ground's groups next to each other
// in the order, drawn from its buffer in one call (its groups follow each other there too).
struct DrawRun {
    int page = -1;
    std::size_t first = 0, count = 0;
    bool ground = false;
};

namespace MapDrawList {
// The model matrix PTSD's GameObject::Draw gives this transform, size and z.
glm::mat4 Model(const DrawSource& s);
// `sources`, in the order they were added, back to front as PTSD's renderer draws them.
std::vector<BatchSprite> Build(const std::vector<DrawSource>& sources);
// The draw calls for sprites in that order.
std::vector<DrawRun> Runs(const std::vector<BatchSprite>& sprites);
}  // namespace MapDrawList
