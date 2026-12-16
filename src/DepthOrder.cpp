#include "DepthOrder.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <sstream>
#include <tuple>

namespace DepthOrder {

float PropZ(float base, float footY, int gridX, int gridY, float spriteH) {
    float yOffset = footY / 1000.0f;
    float heightWeight = spriteH * 0.00002f;
    float tiebreak = 0.0f;
    if (gridY >= 0 && gridX >= 0) {
        int cantorKey = (gridX + gridY) * (gridX + gridY + 1) / 2 + gridY;
        tiebreak = cantorKey * 0.000001f + heightWeight;
    }
    return base - yOffset + tiebreak;
}

float CharacterZ(float base, float footY, float worldX, int gridY, float spriteH) {
    float yOffset = footY / 1000.0f;
    float heightWeight = spriteH * 0.00002f;
    float tiebreak;
    if (gridY >= 0) {
        float gridYContribution = (gridY % 1000) * 0.000001f;
        float xContribution = std::fmod(worldX * 0.0000001f, 0.00000001f);
        tiebreak = gridYContribution + xContribution + heightWeight;
    } else {
        float posKey = worldX + footY * 1000.0f;
        tiebreak = std::fmod(posKey * 0.0001f, 1.0f) + heightWeight;
    }
    return base - yOffset + tiebreak;
}

namespace {

// z with the camera centred on (camX, camY) in world units.
float ZSeenFrom(const Sprite& s, float camX, float camY) {
    if (!s.dynamicZ) return s.baseZ;
    const float footY = s.rect.cy - camY, worldX = s.rect.cx - camX;
    const float spriteH = s.imageH * GameConfig::SCALE;
    if (s.kind == EntryKind::NPC) return CharacterZ(s.baseZ, footY, worldX, s.y, spriteH);
    return PropZ(s.baseZ, footY, s.x, s.y, spriteH);
}

// Distinct fixed z values, ascending.
std::vector<float> StaticValues(const std::vector<Sprite>& sprites) {
    std::set<float> values;
    for (const auto& s : sprites)
        if (!s.dynamicZ) values.insert(s.baseZ);
    return {values.begin(), values.end()};
}

// How many fixed z values lie below a dynamic sprite seen from itself.
int Band(const std::vector<float>& values, float zNear) {
    return static_cast<int>(std::lower_bound(values.begin(), values.end(), zNear) - values.begin());
}

const char* KindName(EntryKind k) {
    switch (k) {
        case EntryKind::TILE: return "tile";
        case EntryKind::NPC: return "NPC";
        case EntryKind::ITEM: return "item";
        default: return "prop";
    }
}

std::string Name(const Sprite& s) {
    std::ostringstream out;
    out << KindName(s.kind) << ' ' << s.id << " (x " << s.x << ", y " << s.y << ")";
    return out.str();
}

bool Overlap(const WorldRect& a, const WorldRect& b) {
    const float ox = std::min(a.cx + a.w / 2, b.cx + b.w / 2) - std::max(a.cx - a.w / 2, b.cx - b.w / 2);
    const float oy = std::min(a.cy + a.h / 2, b.cy + b.h / 2) - std::max(a.cy - a.h / 2, b.cy - b.h / 2);
    return ox >= 1.0f && oy >= 1.0f;
}

// The warning for an overlapping pair, or "" if the image's order holds for every camera.
std::string PairProblem(const Sprite& a, const Sprite& b, const std::vector<float>& values) {
    const std::string pair = "draw order of " + Name(a) + " and " + Name(b);
    auto equal = [&](float z) {
        std::ostringstream out;
        out << pair << ": equal z " << z << ": the game may draw either on top";
        return out.str();
    };
    if (!a.dynamicZ && !b.dynamicZ) return a.baseZ == b.baseZ ? equal(a.baseZ) : "";
    if (a.dynamicZ != b.dynamicZ) {
        const Sprite& d = a.dynamicZ ? a : b;
        const Sprite& s = a.dynamicZ ? b : a;
        const float zNear = ZNear(d);
        if (zNear == s.baseZ) return equal(zNear);
        // Over the screen's height the dynamic z moves by about (360 + half its height) / 1000.
        if (std::fabs(zNear - s.baseZ) < (360.0f + d.rect.h / 2) / 1000.0f)
            return pair + " depends on where the camera is; the image shows the order seen from " + KindName(d.kind) +
                   " " + std::to_string(d.id);
        return "";
    }
    const int bandA = Band(values, ZNear(a)), bandB = Band(values, ZNear(b));
    if (bandA == bandB) return "";
    if ((bandA < bandB) == (CameraFreeZ(a) < CameraFreeZ(b))) return "";
    return pair + " depends on where the camera is; the image puts " + Name(bandA < bandB ? a : b) + " behind";
}

}  // namespace

float ZNear(const Sprite& s) {
    const glm::vec2 cell = MapLayout::CellCentre(s.x, s.y);
    return ZSeenFrom(s, cell.x, cell.y);
}

float CameraFreeZ(const Sprite& s) { return ZSeenFrom(s, 0.0f, 0.0f); }

std::vector<size_t> MapOrder(const std::vector<Sprite>& sprites) {
    const std::vector<float> values = StaticValues(sprites);
    // Fixed value v_i sorts at 2i (then in the order added); a dynamic sprite in
    // band b sorts at 2b - 1, between the fixed values around it (then by z).
    std::vector<std::tuple<int, float, size_t, size_t>> keys;
    keys.reserve(sprites.size());
    for (size_t i = 0; i < sprites.size(); ++i) {
        const Sprite& s = sprites[i];
        if (s.dynamicZ) {
            keys.emplace_back(2 * Band(values, ZNear(s)) - 1, CameraFreeZ(s), s.order, i);
        } else {
            const int index = Band(values, s.baseZ);   // its own position among the values
            keys.emplace_back(2 * index, 0.0f, s.order, i);
        }
    }
    std::sort(keys.begin(), keys.end());
    std::vector<size_t> order;
    order.reserve(keys.size());
    for (const auto& k : keys) order.push_back(std::get<3>(k));
    return order;
}

std::vector<PairWarning> CheckPairs(const std::vector<Sprite>& sprites) {
    const std::vector<float> values = StaticValues(sprites);
    // Bucket sprites by the cells their rectangle covers, so only neighbours are compared.
    const float pitch = GameConfig::EFFECTIVE_TILE_SIZE;
    auto column = [&](float wx) { return static_cast<int>(std::floor((wx - GameConfig::CAMERA_START_X) / pitch + 0.5f)); };
    auto row = [&](float wy) { return static_cast<int>(std::floor((GameConfig::CAMERA_START_Y - wy) / pitch + 0.5f)); };
    std::map<std::pair<int, int>, std::vector<size_t>> buckets;
    for (size_t i = 0; i < sprites.size(); ++i) {
        const WorldRect& r = sprites[i].rect;
        for (int cy = row(r.cy + r.h / 2); cy <= row(r.cy - r.h / 2); ++cy)
            for (int cx = column(r.cx - r.w / 2); cx <= column(r.cx + r.w / 2); ++cx) buckets[{cx, cy}].push_back(i);
    }

    std::vector<PairWarning> warnings;
    std::set<std::pair<size_t, size_t>> checked;
    std::set<std::pair<int, int>> warnedIds;
    for (const auto& [cell, members] : buckets)
        for (size_t m = 0; m < members.size(); ++m)
            for (size_t n = m + 1; n < members.size(); ++n) {
                const size_t i = std::min(members[m], members[n]), j = std::max(members[m], members[n]);
                if (!checked.insert({i, j}).second) continue;
                const Sprite &a = sprites[i], &b = sprites[j];
                if (a.kind == EntryKind::TILE && b.kind == EntryKind::TILE) continue;
                const std::pair<int, int> ids{std::min(a.id, b.id), std::max(a.id, b.id)};
                if (warnedIds.count(ids) || !Overlap(a.rect, b.rect)) continue;
                std::string text = PairProblem(a, b, values);
                if (text.empty()) continue;
                warnedIds.insert(ids);
                warnings.push_back({i, j, std::move(text)});
            }
    return warnings;
}

}  // namespace DepthOrder
