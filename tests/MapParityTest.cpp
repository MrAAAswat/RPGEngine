// The comparison behind the play-script command check_map.
#include "MapParity.hpp"
#include "DepthOrder.hpp"
#include "MapFixture.hpp"

namespace {

class MapParityTest : public ::testing::Test {
protected:
    // Everything in the scene, placed just as it says.
    std::vector<PlacedObject> AsInScene(const Scene& s) {
        std::vector<PlacedObject> all;
        for (const auto& p : s.sprites) {
            PlacedObject o{p.kind, p.id, p.x, p.y, p.rect.cx, p.rect.cy, p.rect.w, p.rect.h, p.baseZ, p.rect.cy, p.rect.cx};
            if (p.dynamicZ) o.z = DepthOrder::CameraFreeZ(p);
            all.push_back(o);
        }
        return all;
    }
    std::vector<std::string> Compare(const Scene& s, const std::vector<PlacedObject>& placed) {
        return MapParity::Differences(
            s, placed, [&](int x, int y) { return !s.blocked[static_cast<size_t>(y) * s.w + x] && !(x == odd.x && y == odd.y); },
            [&](int x, int y) { return x == sometimes.x && y == sometimes.y; });
    }
    Fixture f;
    glm::ivec2 odd{-1, -1}, sometimes{-1, -1};
};

}  // namespace

TEST_F(MapParityTest, TheSameIsTheSame) {
    const Scene s = f.Build("T");
    EXPECT_EQ(Compare(s, AsInScene(s)), std::vector<std::string>{});
}

TEST_F(MapParityTest, EachDifferenceIsNamed) {
    const Scene s = f.Build("T");
    auto placed = AsInScene(s);
    auto box = std::find_if(placed.begin(), placed.end(), [](const PlacedObject& o) { return o.kind == EntryKind::PROP && o.id == 7; });
    ASSERT_NE(box, placed.end());
    auto first = [&]() { const auto d = Compare(s, placed); return d.size() == 1 ? d[0] : std::to_string(d.size()) + " differences"; };
    box->cx += 4;
    EXPECT_NE(first().find("T: prop 7 at 1,0: the game draws it at"), std::string::npos) << first();
    box->cx -= 4;
    box->w += 4;
    EXPECT_NE(first().find("in the game,"), std::string::npos) << first();
    box->w -= 4;
    box->z += 0.1f;
    EXPECT_NE(first().find("depth"), std::string::npos) << first();
    placed.erase(box);
    EXPECT_NE(first().find("only in the preview"), std::string::npos) << first();
    placed = AsInScene(s);
    placed.push_back({EntryKind::ITEM, 300, 0, 0});
    EXPECT_NE(first().find("item 300 at 0,0: only in the game"), std::string::npos) << first();
}

TEST_F(MapParityTest, WhereThePlayerCanGo) {
    const Scene s = f.Build("T");
    odd = {2, 0};
    EXPECT_EQ(Compare(s, AsInScene(s)), std::vector<std::string>{"T: cell 2,0: the player can't go there in the game, but can in the preview"});
    sometimes = {2, 0};   // someone may be standing there
    EXPECT_EQ(Compare(s, AsInScene(s)), std::vector<std::string>{});
}
