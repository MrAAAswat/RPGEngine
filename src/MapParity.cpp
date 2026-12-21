#include "MapParity.hpp"

#include "DepthOrder.hpp"
#include "GameConfig.hpp"

#include <cmath>
#include <map>
#include <sstream>
#include <tuple>

namespace MapParity {
namespace {

const char* Noun(EntryKind kind) {
    switch (kind) {
        case EntryKind::TILE: return "tile";
        case EntryKind::NPC: return "NPC";
        case EntryKind::ITEM: return "item";
        default: return "prop";
    }
}

bool Near(float a, float b, float by) { return std::fabs(a - b) <= by; }

float DepthOf(const Sprite& s, const PlacedObject& o) {
    if (!s.dynamicZ) return s.baseZ;
    const float spriteH = s.imageH * GameConfig::SCALE;
    if (s.kind == EntryKind::NPC) return DepthOrder::CharacterZ(s.baseZ, o.footY, o.worldX, s.y, spriteH);
    return DepthOrder::PropZ(s.baseZ, o.footY, s.x, s.y, spriteH);
}

}  // namespace

std::vector<std::string> Differences(const Scene& scene, const std::vector<PlacedObject>& placed,
                                     const std::function<bool(int, int)>& walkable,
                                     const std::function<bool(int, int)>& sometimes) {
    std::vector<std::string> found;
    auto say = [&](const char* noun, int id, int x, int y, const std::string& what) {
        std::ostringstream out;
        out << scene.map << ": " << noun << ' ' << id << " at " << x << ',' << y << ": " << what;
        found.push_back(out.str());
    };
    using Key = std::tuple<bool, int, int>;   // one tile and one other thing per cell
    std::map<Key, const PlacedObject*> inGame;
    for (const auto& o : placed) inGame[{o.kind == EntryKind::TILE, o.x, o.y}] = &o;

    for (const auto& s : scene.sprites) {
        const auto it = inGame.find({s.kind == EntryKind::TILE, s.x, s.y});
        if (it == inGame.end() || it->second->id != s.id) {
            say(Noun(s.kind), s.id, s.x, s.y, "only in the preview");
            continue;
        }
        const PlacedObject& o = *it->second;
        inGame.erase(it);
        std::ostringstream what;
        if (!Near(o.cx, s.rect.cx, 0.1f) || !Near(o.cy, s.rect.cy, 0.1f))
            what << "the game draws it at " << o.cx << ',' << o.cy << ", the preview at " << s.rect.cx << ',' << s.rect.cy;
        else if (!Near(o.w, s.rect.w, 0.1f) || !Near(o.h, s.rect.h, 0.1f))
            what << "it is " << o.w << 'x' << o.h << " in the game, " << s.rect.w << 'x' << s.rect.h << " in the preview";
        else if (const float z = DepthOf(s, o); !std::isnan(o.z) && !Near(o.z, z, 0.00002f))
            what << "its depth is " << o.z << " in the game, " << z << " in the preview";
        if (!what.str().empty()) say(Noun(s.kind), s.id, s.x, s.y, what.str());
    }
    for (const auto& [key, o] : inGame) say(Noun(o->kind), o->id, o->x, o->y, "only in the game");

    for (int y = 0; y < scene.h; ++y)
        for (int x = 0; x < scene.w; ++x) {
            const bool blocked = scene.blocked[static_cast<size_t>(y) * scene.w + x] != 0;
            if (walkable(x, y) != blocked || (!blocked && sometimes(x, y))) continue;
            std::ostringstream out;
            out << scene.map << ": cell " << x << ',' << y << ": the player " << (blocked ? "can" : "can't")
                << " go there in the game, but " << (blocked ? "can't" : "can") << " in the preview";
            found.push_back(out.str());
        }
    return found;
}

}  // namespace MapParity
