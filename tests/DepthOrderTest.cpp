// DepthOrder: the game's z formulas and the draw order of a whole-map image.
#include "DepthOrder.hpp"
#include "GameConfig.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <cmath>
#include <random>
#include <set>

namespace {

// Copies of the game's code, so a change to either side is noticed.
// Prop::Update, src/Prop.cpp:63-88 (translation.y = footY, m_Drawable->GetSize().y * SCALE = spriteH).
float GamePropZ(float base, float footY, int gridX, int gridY, float spriteH) {
    float yOffset = footY / 1000.0f;
    float heightWeight = spriteH * 0.00002f;
    float tiebreak = 0.0f;
    if (gridY >= 0 && gridX >= 0) {
        int cantorKey = (gridX + gridY) * (gridX + gridY + 1) / 2 + gridY;
        tiebreak = cantorKey * 0.000001f + heightWeight;
    }
    return base - yOffset + tiebreak;
}

// Character::Update, src/Character.cpp:66-94 (translation.x = worldX).
float GameCharacterZ(float base, float footY, float worldX, int gridY, float spriteH) {
    float yOffset = footY / 1000.0f;
    float heightWeight = spriteH * 0.00002f;
    float tiebreak;
    if (gridY >= 0) {
        float gridYContribution = (gridY % 1000) * 0.000001f;
        float xContribution = fmod(worldX * 0.0000001f, 0.00000001f);
        tiebreak = gridYContribution + xContribution + heightWeight;
    } else {
        float posKey = worldX + footY * 1000.0f;
        tiebreak = fmod(posKey * 0.0001f, 1.0f) + heightWeight;
    }
    return base - yOffset + tiebreak;
}

Sprite Make(int id, EntryKind kind, int x, int y, WorldRect rect, float baseZ, bool dynamicZ) {
    Sprite s;
    s.id = id;
    s.kind = kind;
    s.x = x;
    s.y = y;
    s.rect = rect;
    s.baseZ = baseZ;
    s.dynamicZ = dynamicZ;
    s.imageH = rect.h / GameConfig::SCALE;
    return s;
}

std::vector<Sprite> Numbered(std::vector<Sprite> v) {
    for (size_t i = 0; i < v.size(); ++i) v[i].order = i;
    return v;
}

// Position of each sprite in the back-to-front order.
std::vector<size_t> Ranks(const std::vector<size_t>& order) {
    std::vector<size_t> rank(order.size());
    for (size_t i = 0; i < order.size(); ++i) rank[order[i]] = i;
    return rank;
}

bool Overlap(const WorldRect& a, const WorldRect& b) {
    const float ox = std::min(a.cx + a.w / 2, b.cx + b.w / 2) - std::max(a.cx - a.w / 2, b.cx - b.w / 2);
    const float oy = std::min(a.cy + a.h / 2, b.cy + b.h / 2) - std::max(a.cy - a.h / 2, b.cy - b.h / 2);
    return ox >= 1.0f && oy >= 1.0f;
}

}  // namespace

TEST(DepthOrderTest, PropZMatchesGameCode) {
    for (float base : {0.3f, 0.5f, 0.8f})
        for (float footY : {-500.0f, 0.0f, 37.5f, 900.0f})
            for (auto g : {std::pair{0, 0}, std::pair{3, 7}, std::pair{40, 66}, std::pair{-1, -1}})
                for (float h : {64.0f, 304.0f * 4})
                    EXPECT_FLOAT_EQ(DepthOrder::PropZ(base, footY, g.first, g.second, h),
                                    GamePropZ(base, footY, g.first, g.second, h));
}

TEST(DepthOrderTest, CharacterZMatchesGameCode) {
    for (float base : {0.3f, 0.5f, 0.8f})
        for (float footY : {-500.0f, 0.0f, 37.5f, 900.0f})
            for (float worldX : {-288.0f, 0.0f, 351.5f})
                for (int gridY : {0, 7, 66, -1})
                    for (float h : {96.0f, 136.0f})
                        EXPECT_FLOAT_EQ(DepthOrder::CharacterZ(base, footY, worldX, gridY, h),
                                        GameCharacterZ(base, footY, worldX, gridY, h));
}

TEST(DepthOrderTest, BuildingInRowZeroDrawsAboveItsTiles) {
    // Seen from the map's centre a 0.8 building in row 0 would get z ~ 0.8 - 2.1
    // and sink under the floor; seen from itself it is above the 0-z tiles.
    std::vector<Sprite> sprites;
    for (int y = 0; y < 67; y += 33) sprites.push_back(Make(1, EntryKind::TILE, 0, y, {-288, 288 - y * 63.9f, 64, 64}, 0.0f, false));
    sprites.push_back(Make(562, EntryKind::PROP, 0, 0, {-288, 288, 512, 512}, 0.8f, true));
    sprites = Numbered(sprites);
    const auto rank = Ranks(DepthOrder::MapOrder(sprites));
    for (size_t i = 0; i + 1 < sprites.size(); ++i) EXPECT_LT(rank[i], rank.back()) << "tile " << i;
}

TEST(DepthOrderTest, CriticFixtureR4) {
    // A: dynamic 0.8, row 0, tall. B: dynamic 0.3, row 20. S: static 0.4 over both.
    const float y20 = 288 - 20 * 63.9f;
    std::vector<Sprite> sprites = Numbered({
        Make(1, EntryKind::PROP, 0, 0, {-288, 288, 64, 400}, 0.8f, true),          // A
        Make(2, EntryKind::PROP, 0, 20, {-288, y20, 64, 64}, 0.3f, true),          // B
        Make(3, EntryKind::PROP, 0, 10, {-288, (288 + y20) / 2, 200, 1500}, 0.4f, false),  // S
    });
    const auto rank = Ranks(DepthOrder::MapOrder(sprites));
    EXPECT_LT(rank[1], rank[2]);   // B under S
    EXPECT_LT(rank[2], rank[0]);   // A over S
}

TEST(DepthOrderTest, EqualZOverlapWarns) {
    std::vector<Sprite> sprites = Numbered({
        Make(10, EntryKind::PROP, 0, 0, {0, 0, 64, 64}, 0.1f, false),
        Make(11, EntryKind::ITEM, 0, 0, {10, 0, 48, 48}, 0.1f, false),
    });
    const auto warnings = DepthOrder::CheckPairs(sprites);
    ASSERT_EQ(warnings.size(), 1u);
    EXPECT_NE(warnings[0].text.find("equal z 0.1"), std::string::npos) << warnings[0].text;
    EXPECT_NE(warnings[0].text.find("prop 10 (x 0, y 0)"), std::string::npos) << warnings[0].text;
    EXPECT_NE(warnings[0].text.find("item 11 (x 0, y 0)"), std::string::npos) << warnings[0].text;
}

TEST(DepthOrderTest, TilesDontWarnAboutEachOther) {
    std::vector<Sprite> sprites = Numbered({
        Make(1, EntryKind::TILE, 0, 0, {0, 0, 64, 64}, 0.0f, false),
        Make(1, EntryKind::TILE, 1, 0, {63.9f, 0, 64, 64}, 0.0f, false),
    });
    EXPECT_TRUE(DepthOrder::CheckPairs(sprites).empty());
}

TEST(DepthOrderTest, OneWarningPerIdPair) {
    std::vector<Sprite> sprites;
    for (int x = 0; x < 3; ++x) {
        sprites.push_back(Make(999, EntryKind::PROP, x, 0, {x * 63.9f, 0, 64, 64}, 0.1f, false));
        sprites.push_back(Make(20, EntryKind::PROP, x, 0, {x * 63.9f + 5, 0, 64, 64}, 0.1f, false));
    }
    sprites = Numbered(sprites);
    int pair = 0;
    for (const auto& w : DepthOrder::CheckPairs(sprites))
        pair += w.text.find("prop 999") != std::string::npos && w.text.find("prop 20 ") != std::string::npos;
    EXPECT_EQ(pair, 1);
}

// A sprite far off the map (a mistyped offset) leaves the others judged the same.
TEST(DepthOrderTest, ASpriteFarAwayChangesNothingElse) {
    std::vector<Sprite> near;
    for (int x = 0; x < 3; ++x) {
        near.push_back(Make(999, EntryKind::PROP, x, 0, {x * 63.9f, 0, 64, 64}, 0.1f, false));
        near.push_back(Make(20, EntryKind::PROP, x, 0, {x * 63.9f + 5, 0, 64, 64}, 0.1f, false));
        near.push_back(Make(1, EntryKind::TILE, x, 0, {x * 63.9f, 0, 64, 64}, 0.1f, false));
    }
    std::vector<Sprite> far = near;
    far.push_back(Make(30, EntryKind::PROP, 0, 0, {64.0f * 1000000, -64.0f * 100000, 64, 64}, 0.1f, false));
    near = Numbered(near);
    far = Numbered(far);
    const auto a = DepthOrder::CheckPairs(near), b = DepthOrder::CheckPairs(far);
    ASSERT_EQ(a.size(), b.size());
    ASSERT_FALSE(a.empty());
    for (size_t i = 0; i < a.size(); ++i) {
        EXPECT_EQ(a[i].a, b[i].a);
        EXPECT_EQ(a[i].b, b[i].b);
        EXPECT_EQ(a[i].text, b[i].text);
    }
}

TEST(DepthOrderTest, CameraDependentPairWarns) {
    // An NPC whose z seen from itself is just above a static 0.5 prop it overlaps.
    std::vector<Sprite> sprites = Numbered({
        Make(104, EntryKind::NPC, 4, 5, {0, 0, 64, 96}, 0.5f, true),
        Make(11, EntryKind::PROP, 4, 6, {0, -20, 64, 64}, 0.5f, false),
    });
    const auto warnings = DepthOrder::CheckPairs(sprites);
    ASSERT_EQ(warnings.size(), 1u);
    EXPECT_NE(warnings[0].text.find("depends on where the camera is"), std::string::npos) << warnings[0].text;
}

TEST(DepthOrderTest, PropertyEveryOverlapIsOrderedOrWarned) {
    // For any overlapping pair the image uses the game's order as spec §3.3
    // defines it, or CheckPairs names the pair.
    std::mt19937 rng(12345);
    std::uniform_int_distribution<int> cell(0, 6), size(1, 6), kind(0, 3), coin(0, 1);
    const float bases[] = {0.0f, 0.1f, 0.3f, 0.4f, 0.5f, 0.8f};
    std::uniform_int_distribution<int> baseIdx(0, 5), firstRow(0, 60);
    for (int round = 0; round < 100; ++round) {
        std::vector<Sprite> sprites;
        const int n = 2 + round % 11;
        // Each round sits somewhere down a tall map, so a sprite's z seen from
        // itself and its z seen from the top of the map differ a lot.
        const int top = firstRow(rng);
        for (int i = 0; i < n; ++i) {
            const int x = cell(rng), y = top + cell(rng);
            const EntryKind k = static_cast<EntryKind>(kind(rng));
            const bool dynamic = (k == EntryKind::PROP || k == EntryKind::NPC) && coin(rng);
            const float w = size(rng) * 16.0f, h = size(rng) * 16.0f;
            sprites.push_back(Make(100 + i, k, x, y, {-288 + x * 63.9f, 288 - y * 63.9f, w, h},
                                   k == EntryKind::TILE ? 0.0f : bases[baseIdx(rng)], dynamic));
        }
        sprites = Numbered(sprites);
        const auto rank = Ranks(DepthOrder::MapOrder(sprites));
        std::set<std::pair<int, int>> warned;
        for (const auto& w : DepthOrder::CheckPairs(sprites)) {
            warned.insert({sprites[w.a].id, sprites[w.b].id});
            warned.insert({sprites[w.b].id, sprites[w.a].id});
        }
        for (size_t i = 0; i < sprites.size(); ++i)
            for (size_t j = i + 1; j < sprites.size(); ++j) {
                const Sprite &a = sprites[i], &b = sprites[j];
                if (a.kind == EntryKind::TILE && b.kind == EntryKind::TILE) continue;
                if (!Overlap(a.rect, b.rect)) continue;
                // The game's order: dynamic-dynamic by camera-free z; dynamic-static
                // by z seen from the dynamic sprite; static-static by z.
                const float za = a.dynamicZ ? (b.dynamicZ ? DepthOrder::CameraFreeZ(a) : DepthOrder::ZNear(a)) : a.baseZ;
                const float zb = b.dynamicZ ? (a.dynamicZ ? DepthOrder::CameraFreeZ(b) : DepthOrder::ZNear(b)) : b.baseZ;
                if (za == zb || (rank[i] < rank[j]) == (za < zb)) continue;
                EXPECT_TRUE(warned.count({a.id, b.id}))
                    << "round " << round << ": sprites " << a.id << " and " << b.id << " are out of order and not warned";
            }
        // Equal-z overlapping pairs must be warned too.
        for (size_t i = 0; i < sprites.size(); ++i)
            for (size_t j = i + 1; j < sprites.size(); ++j) {
                const Sprite &a = sprites[i], &b = sprites[j];
                if (a.kind == EntryKind::TILE && b.kind == EntryKind::TILE) continue;
                if (a.dynamicZ || b.dynamicZ || a.baseZ != b.baseZ || !Overlap(a.rect, b.rect)) continue;
                EXPECT_TRUE(warned.count({a.id, b.id})) << "round " << round << ": equal z not warned";
            }
    }
}
