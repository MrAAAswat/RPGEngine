#pragma once
// Draws the map and the player with a SpriteBatch (phase 36); App calls it before PTSD's
// renderer draws the screens over them (their z, 80 and more, is above anything on a map).
// Everything is where it stands on the screen (Camera says why). In the order PTSD's renderer had them (the player first, then the map's things as they
// were added), so ties in z come out as they did.
#include "MapDrawList.hpp"
#include "SpriteBatch.hpp"

#include <cstddef>
#include <memory>
#include <unordered_map>
#include <vector>

namespace Core {
class Drawable;
}
class Map;
class MapObject;

class MapRenderer {
public:
    void Draw(const Map& map, const MapObject* player);
    std::size_t DrawCalls() const { return m_Batch.DrawCalls(); }   // the last frame's
    std::size_t Objects() const { return m_Objects; }               // gone through, drawn or not
    int Pages() const { return m_Batch.Pages(); }

private:
    void Add(const MapObject& object);
    TextureAtlas::Spot SpotOf(const MapObject& object);
    // Each image's spot, found by its file once (SpriteBatch::SpotOf). The image is kept, so
    // no other image can come to have its address.
    struct Known {
        std::shared_ptr<const void> image;
        TextureAtlas::Spot spot;
    };
    std::unordered_map<const void*, Known> m_Known;
    SpriteBatch m_Batch;
    std::vector<DrawSource> m_Sources;
    std::vector<Core::Drawable*> m_Drawables;   // the sources' pictures
    std::size_t m_Objects = 0;
};
