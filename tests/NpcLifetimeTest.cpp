// NPCs are owned by Map and destroyed when a level loads. Anything that keeps
// one longer (App's open dialogue, the map's approaching NPC) holds a
// weak_ptr, so it sees "gone" instead of a dangling pointer.
//
// Map itself can't be built here: its constructor loads tile images, which
// needs an OpenGL window. These tests cover the NPC side.
#include "NPC.hpp"
#include "TestHelpers.hpp"

namespace {
// An NPC without sprites (invisible), so no window is needed.
std::shared_ptr<NPC> MakeNpc() { return std::make_shared<NPC>(0.0f, 0.0f, "NONE", false); }
}  // namespace

TEST(NpcLifetimeTest, NpcHandsOutItsOwningPointer) {
    // NPC::Update passes shared_from_this() to the map; that only works for
    // NPCs made with make_shared, as Map does.
    auto npc = MakeNpc();
    EXPECT_EQ(npc->shared_from_this(), npc);
    EXPECT_EQ(npc.use_count(), 1);
}

TEST(NpcLifetimeTest, AKeptWeakPointerExpiresWithTheNpc) {
    auto npc = MakeNpc();
    std::weak_ptr<NPC> kept = npc->shared_from_this();   // like App::m_ActiveNPC
    ASSERT_EQ(kept.lock(), npc);

    npc.reset();   // the level is unloaded
    EXPECT_TRUE(kept.expired());
    EXPECT_EQ(kept.lock(), nullptr);
}

// Culling (phase 32) only hides an NPC that is there; it never shows one that isn't.
TEST(NpcLifetimeTest, HiddenByConfigNeverShown) {
    auto npc = MakeNpc();   // "visible": false
    npc->SetInView(true);
    EXPECT_FALSE(npc->IsVisible());
    npc->SetInView(false);
    EXPECT_FALSE(npc->IsVisible());
}

TEST(NpcLifetimeTest, OffTheScreenAShownNpcIsHiddenAndComesBack) {
    auto npc = std::make_shared<NPC>(0.0f, 0.0f, "NONE", true);   // no pictures: nothing to load
    ASSERT_TRUE(npc->IsVisible());
    npc->SetInView(false);
    EXPECT_FALSE(npc->IsVisible());
    EXPECT_FALSE(npc->InView());
    npc->SetInView(true);
    EXPECT_TRUE(npc->IsVisible());
}
