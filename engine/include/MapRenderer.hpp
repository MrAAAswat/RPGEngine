#pragma once
// Draws the map and the player with a SpriteBatch (phase 36); App calls it before PTSD's
// renderer draws the screens over them (their z, 80 and more, is above anything on a map).
// Everything is where it stands on the screen (Camera says why). In the order PTSD's renderer had them (the player first, then the map's things as they
// were added), so ties in z come out as they did.
//
// The ground (phase 37) is the map's MapGroundMesh: uploaded once when a map loads, it takes
// the tiles' place in that order as one sprite per z-group, so a group still comes out
// between the things above and under it; each frame only the rows of tiles near the window
// are drawn from it. If its pictures aren't all on one atlas page, the tiles are drawn as
// sprites again, one by one, as before.
#include "MapDrawList.hpp"
#include "SpriteBatch.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

namespace Core {
class Drawable;
}
namespace Util {
class Image;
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
    void AddGround(const Map& map);
    bool GroundReady(const Map& map);   // the ground's buffer is this map's (made if not)
    TextureAtlas::Spot SpotOf(const std::shared_ptr<Core::Drawable>& drawable);
    TextureAtlas::Spot SpotOfImage(const std::shared_ptr<Util::Image>& image);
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
    // The ground's buffer: the mesh it was made for, whether it is drawn from it, its page,
    // and the water animation's frames' spots.
    std::uint64_t m_GroundVersion = 0;
    bool m_GroundBuffered = false;
    GroundFrame m_GroundFrame;
};
