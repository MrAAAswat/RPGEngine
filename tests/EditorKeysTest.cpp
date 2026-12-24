// The map editor's keyboard shortcuts: one table, one key per tool, no key twice.
#include "EditorKeys.hpp"

#include <gtest/gtest.h>

#include <set>
#include <tuple>

using EditorKeys::Action;

TEST(ShortcutsTest, EveryToolHasOneKey) {
    const Action tools[] = {Action::SELECT_TOOL, Action::PLACE_TOOL, Action::GROUND_TOOL,
                            Action::WALLS_TOOL,  Action::WARP_TOOL,  Action::ZONES_TOOL};
    for (Action tool : tools) {
        int keys = 0;
        for (const auto& s : EditorKeys::Table())
            if (s.action == tool) {
                ++keys;
                EXPECT_FALSE(s.ctrl || s.shift) << s.key << ": a tool's key is a letter alone";
                EXPECT_EQ(s.key.size(), 1u) << s.key;
            }
        EXPECT_EQ(keys, 1) << EditorKeys::KeyOf(tool);
        EXPECT_TRUE(EditorKeys::IsTool(tool));
    }
    std::set<std::tuple<std::string, bool, bool>> seen;
    for (const auto& s : EditorKeys::Table()) {
        EXPECT_TRUE(seen.insert({s.key, s.ctrl, s.shift}).second) << EditorKeys::Written(s) << " does two things";
        EXPECT_FALSE(s.what.empty()) << EditorKeys::Written(s);
        EXPECT_EQ(EditorKeys::Find(s.key, s.ctrl, s.shift), s.action) << EditorKeys::Written(s);
    }
    EXPECT_FALSE(EditorKeys::IsTool(Action::UNDO));
}

TEST(ShortcutsTest, TheGuideNamesTheToolsKeys) {
    const auto cards = EditorKeys::Guide();
    ASSERT_EQ(cards.size(), 4u);
    std::string all;
    for (const auto& card : cards) {
        EXPECT_FALSE(card.title.empty());
        EXPECT_FALSE(card.text.empty());
        all += card.text;
    }
    for (const char* named : {"S Select", "P Place", "G Ground", "W Walls", "D Warp", "Z Zones", "Ctrl+Z", "Ctrl+C", "Ctrl+V", "Delete"})
        EXPECT_NE(all.find(named), std::string::npos) << named;
}

TEST(ShortcutsTest, KeysAreWrittenAsPeopleTypeThem) {
    EXPECT_EQ(EditorKeys::KeyOf(Action::SELECT_TOOL), "S");
    EXPECT_EQ(EditorKeys::KeyOf(Action::UNDO), "Ctrl+Z");
    EXPECT_EQ(EditorKeys::KeyOf(Action::REDO), "Ctrl+Y");   // the first of its two
    EXPECT_EQ(EditorKeys::Find("Z", true, true), Action::REDO);
    EXPECT_EQ(EditorKeys::Find("Z", false, false), Action::ZONES_TOOL);   // Z alone; with Ctrl it undoes
    EXPECT_EQ(EditorKeys::Find("Delete", false, false), Action::REMOVE);
}
