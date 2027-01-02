#pragma once
// Clicks in ImGui windows drawn without a screen, by an item's label. An item is named by the
// labels and numbers it stands under (each PushID) and then its own:
//   Click(frame, "/endings_", {0, "x"});                     the button "x" under PushID(0)
//   Pick(frame, "/endings_", {"##when"}, {"gets an item"});   opens a list and picks from it
// `frame` draws one frame. A greyed item is clicked too: whether it is grey isn't seen here.
#include <gtest/gtest.h>
#include <imgui.h>
#include <imgui_internal.h>

#include <functional>
#include <initializer_list>
#include <string>

namespace ImGuiClick {

struct Part {
    Part(const char* l) : label(l) {}
    Part(int n) : number(n) {}
    const char* label = nullptr;
    int number = 0;
};
using Path = std::initializer_list<Part>;

// The window drawn last frame with `name` in its name, or "/name" for a child window of its own
// (not one inside it); the front one of several.
inline ImGuiWindow* Window(const std::string& name) {
    ImGuiContext& g = *ImGui::GetCurrentContext();
    for (int i = g.Windows.Size - 1; i >= 0; --i) {
        const std::string full = g.Windows[i]->Name;
        const size_t slash = full.rfind('/'), at = full.find(name, name[0] == '/' && slash != std::string::npos ? slash : 0);
        if (g.Windows[i]->Active && at != std::string::npos && (name[0] == '/' || slash == std::string::npos || slash < at)) return g.Windows[i];
    }
    return nullptr;
}

inline ImGuiID Id(const ImGuiWindow& window, Path path) {
    ImGuiID id = window.ID;
    for (const Part& part : path) id = part.label ? ImHashStr(part.label, 0, id) : ImHashData(&part.number, sizeof part.number, id);
    return id;
}

// False (and the test fails) if there is no such item.
inline bool Click(const std::function<void()>& frame, const std::string& window, Path path) {
    const ImGuiWindow* w = Window(window);
    EXPECT_NE(w, nullptr) << "no window " << window;
    if (!w) return false;
    ImGui::ClearActiveID();
    const ImGuiID id = Id(*w, path);
    ImGui::ActivateItemByID(id);
    ImGui::GetCurrentContext()->NavNextActivateFlags = ImGuiActivateFlags_PreferInput;   // a text box: to type in it
    frame();
    const bool there = ImGui::GetCurrentContext()->LastActiveId == id;
    EXPECT_TRUE(there) << "nothing to click: \"" << ((path.end() - 1)->label ? (path.end() - 1)->label : "a number") << "\" in " << window;
    frame();
    return there;
}

inline bool Pick(const std::function<void()>& frame, const std::string& window, Path list, Path option) {
    return Click(frame, window, list) && Click(frame, "##Combo_", option);
}

}  // namespace ImGuiClick
