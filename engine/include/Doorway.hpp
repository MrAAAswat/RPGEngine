#pragma once
// Coming to a map through a door (pure): which way somebody then faces.
#include <glm/vec2.hpp>

#include <functional>

namespace Doorway {
// Away from the door beside the cell they arrive on, so into the room, whichever way they went in.
// `facing`: one cell the way they face now (y down). With doors on several sides they keep it if a door
// is behind them; without a door beside them, always.
inline glm::ivec2 WayIn(const std::function<bool(int dx, int dy)>& isDoor, glm::ivec2 facing) {
    if (isDoor(-facing.x, -facing.y)) return facing;
    for (const glm::ivec2 door : {glm::ivec2(0, -1), glm::ivec2(0, 1), glm::ivec2(-1, 0), glm::ivec2(1, 0)})
        if (isDoor(door.x, door.y)) return {-door.x, -door.y};
    return facing;
}
}  // namespace Doorway
