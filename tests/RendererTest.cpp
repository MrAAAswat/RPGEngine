// PTSD's renderer as RPGEngine changed it (phase 30): back to front, equal z in
// a defined order, only what is visible and has something to draw, and one-pass
// removal. A fake drawable records what is drawn, so no GL is needed.
#include "Util/GameObject.hpp"
#include "Util/Renderer.hpp"

#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <vector>

namespace {

class Recorder : public Core::Drawable {
public:
    Recorder(std::vector<std::string>& log, std::string name) : m_Log(log), m_Name(std::move(name)) {}
    void Draw(const Core::Matrices&) override { m_Log.push_back(m_Name); }
    glm::vec2 GetSize() const override { return {16, 16}; }

private:
    std::vector<std::string>& m_Log;
    std::string m_Name;
};

class RendererTest : public ::testing::Test {
protected:
    std::shared_ptr<Util::GameObject> Make(const std::string& name, float z, bool visible = true) {
        return std::make_shared<Util::GameObject>(std::make_shared<Recorder>(drawn, name), z, glm::vec2{0, 0}, visible);
    }
    std::vector<std::string> Frame() {
        drawn.clear();
        renderer.Update();
        return drawn;
    }
    std::vector<std::string> drawn;
    Util::Renderer renderer;
};

using Names = std::vector<std::string>;

}  // namespace

TEST_F(RendererTest, DrawsBackToFront) {
    renderer.AddChildren({Make("front", 3), Make("back", 1), Make("middle", 2)});
    EXPECT_EQ(Frame(), (Names{"back", "middle", "front"}));
    EXPECT_EQ(renderer.LastFrame().objects, 3u);
    EXPECT_EQ(renderer.LastFrame().drawn, 3u);
}

TEST_F(RendererTest, OfEqualZTheLastAddedIsDrawnFirstToStayOnTop) {
    // The depth test keeps the first fragment at a depth: drawn first, "c" is the one seen
    // where the three overlap, as the map preview draws the last added on top.
    renderer.AddChildren({Make("a", 1), Make("b", 1), Make("under", 0), Make("c", 1)});
    EXPECT_EQ(Frame(), (Names{"under", "c", "b", "a"}));
    EXPECT_EQ(Frame(), (Names{"under", "c", "b", "a"}));   // and every frame the same
}

TEST_F(RendererTest, SkipsInvisibleButVisitsChildren) {
    auto parent = Make("hidden parent", 1, false);
    parent->AddChild(Make("child", 2));
    auto nothing = std::make_shared<Util::GameObject>(nullptr, 0.0f);   // nothing to draw
    renderer.AddChildren({parent, nothing, Make("shown", 0)});
    EXPECT_EQ(Frame(), (Names{"shown", "child"}));
    EXPECT_EQ(renderer.LastFrame().objects, 4u);
    EXPECT_EQ(renderer.LastFrame().drawn, 2u);
    parent->SetVisible(true);
    EXPECT_EQ(Frame(), (Names{"shown", "hidden parent", "child"}));
}

TEST_F(RendererTest, RemoveChildrenOnePass) {
    std::vector<std::shared_ptr<Util::GameObject>> all;
    for (int i = 0; i < 6; ++i) all.push_back(Make(std::to_string(i), static_cast<float>(i)));
    renderer.AddChildren(all);
    renderer.RemoveChildren({all[1], all[3], all[4]});
    EXPECT_EQ(Frame(), (Names{"0", "2", "5"}));
    renderer.RemoveChildren({all[1]});   // already gone: nothing happens
    renderer.RemoveChild(all[0]);
    EXPECT_EQ(Frame(), (Names{"2", "5"}));
}
