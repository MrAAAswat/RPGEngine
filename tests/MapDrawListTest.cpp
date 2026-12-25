// What the map draws in a frame, in which order and in how many calls (phase 36): the
// order PTSD's renderer had (by z, the one added last on top among equal z, as the map
// preview's DepthOrder draws them), PTSD's model matrix, and one call per run of a page.
#include "DepthOrder.hpp"
#include "MapDrawList.hpp"
#include "Util/Transform.hpp"
#include "Util/TransformUtils.hpp"

#include <gtest/gtest.h>

#include <vector>

namespace {

DrawSource At(float z, int page = 0) {
    DrawSource s;
    s.size = {16, 16};
    s.scale = {4, 4};
    s.z = z;
    s.spot.page = page;
    s.spot.width = s.spot.height = 16;
    return s;
}

std::vector<size_t> SourcesOf(const std::vector<BatchSprite>& sprites) {
    std::vector<size_t> order;
    for (const auto& s : sprites) order.push_back(s.source);
    return order;
}

}  // namespace

TEST(MapDrawListTest, ZMatchesDepthOrder) {
    // Fixed-z sprites as the preview orders them (DepthOrder::MapOrder) and as the batch does.
    const std::vector<float> zs = {0.5f, 0.0f, 0.85f, 0.1f, 0.3f, 1.2f};
    std::vector<Sprite> sprites;
    std::vector<DrawSource> sources;
    for (size_t i = 0; i < zs.size(); ++i) {
        Sprite s;
        s.baseZ = zs[i];
        s.order = i;
        s.x = static_cast<int>(i);
        sprites.push_back(s);
        sources.push_back(At(zs[i]));
    }
    EXPECT_EQ(SourcesOf(MapDrawList::Build(sources)), DepthOrder::MapOrder(sprites));
}

TEST(MapDrawListTest, EqualZKeepsSpawnOrder) {
    // Equal z: PTSD's renderer draws the one added last first, and the depth test keeps the
    // first fragment at a depth, so it stays on top: the one the preview paints last.
    const std::vector<DrawSource> sources = {At(0.1f), At(0.1f), At(0.5f), At(0.1f)};
    EXPECT_EQ(SourcesOf(MapDrawList::Build(sources)), (std::vector<size_t>{3, 1, 0, 2}));
    std::vector<Sprite> sprites(3);
    for (size_t i = 0; i < 3; ++i) {
        sprites[i].baseZ = 0.1f;
        sprites[i].order = i;
    }
    EXPECT_EQ(DepthOrder::MapOrder(sprites).back(), 2u);                                     // painted last, on top
    EXPECT_EQ(SourcesOf(MapDrawList::Build({At(0.1f), At(0.1f), At(0.1f)})).front(), 2u);  // drawn first, on top
}

TEST(MapDrawListTest, ModelMatchesGameObjectDraw) {
    DrawSource s = At(0.42f);
    s.translation = {-319.5f, 287.9f};
    s.size = {16, 24};
    s.pivot = {2, -3};
    Util::Transform t;
    t.translation = s.translation;
    t.scale = s.scale;
    auto data = Util::ConvertToUniformBufferData(t, s.size, s.z);   // GameObject::Draw's two steps
    data.m_Model = glm::translate(data.m_Model, glm::vec3{s.pivot / s.size, 0} * -1.0F);
    const glm::mat4 model = MapDrawList::Model(s);
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r) EXPECT_EQ(model[c][r], data.m_Model[c][r]) << c << "," << r;
}

TEST(MapDrawListTest, RunsSplitWherePagesChange) {
    // Back to front: two on page 0, two drawn alone, one on page 0, two on page 1.
    const std::vector<DrawSource> sources = {At(0.0f, 0), At(0.1f, 0),  At(0.2f, -1), At(0.3f, -1),
                                             At(0.4f, 0), At(0.5f, 1), At(0.6f, 1)};
    const auto runs = MapDrawList::Runs(MapDrawList::Build(sources));
    struct Want {
        int page;
        size_t first, count;
    };
    const std::vector<Want> want = {{0, 0, 2}, {-1, 2, 1}, {-1, 3, 1}, {0, 4, 1}, {1, 5, 2}};
    ASSERT_EQ(runs.size(), want.size());
    for (size_t i = 0; i < runs.size(); ++i) {
        EXPECT_EQ(runs[i].page, want[i].page) << i;
        EXPECT_EQ(runs[i].first, want[i].first) << i;
        EXPECT_EQ(runs[i].count, want[i].count) << i;
    }
    EXPECT_TRUE(MapDrawList::Runs({}).empty());
}

TEST(MapDrawListTest, UnturnedModelIsGlmsToTheBit) {
    // Without a turn Model writes the products out; across sizes, scales, pivots and places
    // (halves, thirds, negatives) each float is the one glm's steps give.
    for (const glm::vec2 size : {glm::vec2{16, 16}, {27, 37}, {79, 5}, {336, 240}})
        for (const glm::vec2 scale : {glm::vec2{3, 3}, {1, 1}, {2.5f, -3}})
            for (const glm::vec2 pivot : {glm::vec2{0, 0}, {2, -3}, {-7.5f, 11}})
                for (const glm::vec2 at : {glm::vec2{-319.5f, 287.9f}, {0.1f, -0.3f}, {1234.567f, -2048.25f}}) {
                    DrawSource s = At(0.37f);
                    s.translation = at;
                    s.scale = scale;
                    s.size = size;
                    s.pivot = pivot;
                    Util::Transform t;
                    t.translation = at;
                    t.scale = scale;
                    auto data = Util::ConvertToUniformBufferData(t, size, s.z);
                    data.m_Model = glm::translate(data.m_Model, glm::vec3{pivot / size, 0} * -1.0F);
                    const glm::mat4 model = MapDrawList::Model(s);
                    for (int c = 0; c < 4; ++c)
                        for (int r = 0; r < 4; ++r) EXPECT_EQ(model[c][r], data.m_Model[c][r]) << c << "," << r;
                }
}
