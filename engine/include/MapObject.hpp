#pragma once
// A thing drawn on the map (a tile, prop, item, NPC, the car, the player): a PTSD GameObject
// whose picture and pivot the map's batch reads (MapRenderer), since the map isn't drawn by
// PTSD's renderer any more (phase 36).
#include "Util/GameObject.hpp"

#include <memory>

class MapObject : public Util::GameObject {
public:
    using Util::GameObject::GameObject;
    const std::shared_ptr<Core::Drawable>& Drawable() const { return m_Drawable; }
    glm::vec2 Pivot() const { return m_Pivot; }
};
