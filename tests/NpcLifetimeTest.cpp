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
