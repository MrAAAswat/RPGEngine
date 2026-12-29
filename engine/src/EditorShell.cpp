#include "EditorShell.hpp"

#include "pch.hpp"   // ImGui
#include <imgui_internal.h>   // the DockBuilder

#include <algorithm>
#include <cstring>
#include <filesystem>

// [Studio][Settings] in the layout's file: one key=value a line.
struct StudioSettings {
    static void* Open(ImGuiContext*, ImGuiSettingsHandler* handler, const char* name) {
        return std::strcmp(name, "Settings") == 0 ? handler->UserData : nullptr;
    }
    static void Line(ImGuiContext*, ImGuiSettingsHandler*, void* entry, const char* line) {
        const char* equals = std::strchr(line, '=');
        if (!equals || equals == line) return;
        static_cast<EditorShell*>(entry)->m_Remembered[std::string(line, equals)] = equals + 1;
    }
    static void Write(ImGuiContext*, ImGuiSettingsHandler* handler, ImGuiTextBuffer* out) {
        const auto* shell = static_cast<const EditorShell*>(handler->UserData);
        if (shell->m_Remembered.empty()) return;
        out->append("[Studio][Settings]\n");
        for (const auto& [key, value] : shell->m_Remembered) out->appendf("%s=%s\n", key.c_str(), value.c_str());
        out->append("\n");
    }
};

EditorShell::~EditorShell() {
    if (!ImGui::GetCurrentContext()) return;
    ImGuiIO& io = ImGui::GetIO();
    if (!m_Ini.empty() && io.IniFilename == m_Ini.c_str()) {
        ImGui::SaveIniSettingsToDisk(m_Ini.c_str());
        io.IniFilename = nullptr;   // ImGui would write it again at the end, from a string that is gone
    }
    if (m_Handler) ImGui::RemoveSettingsHandler("Studio");   // it points at this shell
}

void EditorShell::AddHelp(std::string label, std::function<void()> action) { m_Help.emplace_back(std::move(label), std::move(action)); }

void EditorShell::AddItem(std::string menu, std::string label, std::function<void()> action, std::function<std::string()> whyNot) {
    auto it = std::find_if(m_Menus.begin(), m_Menus.end(), [&](const auto& m) { return m.first == menu; });
    if (it == m_Menus.end()) it = m_Menus.insert(it, {std::move(menu), {}});
    it->second.push_back({std::move(label), std::move(action), std::move(whyNot)});
}

void EditorShell::AddSwitch(std::string label, std::string key, std::string tooltip) {
    m_Switches.push_back({std::move(label), std::move(key), std::move(tooltip)});
}

std::string EditorShell::Remembered(const std::string& key) const {
    const auto it = m_Remembered.find(key);
    return it == m_Remembered.end() ? "" : it->second;
}

void EditorShell::Remember(const std::string& key, const std::string& value) {
    if (Remembered(key) == value) return;
    m_Remembered[key] = value;
    if (ImGui::GetCurrentContext() && !m_Ini.empty()) ImGui::MarkIniSettingsDirty();
}

void EditorShell::Add(std::unique_ptr<EditorPanel> panel) { m_Panels.push_back(std::move(panel)); }

EditorPanel* EditorShell::Find(const std::string& title) const {
    for (const auto& p : m_Panels)
        if (title == p->Title()) return p.get();
    return nullptr;
}

void EditorShell::Focus(const std::string& title) {
    if (EditorPanel* p = Find(title)) {
        p->open = true;
        m_Focus.push_back(title);
    }
}

void EditorShell::KeepLayoutIn(const std::string& path) {
    m_Ini = path;
    if (!path.empty()) {
        std::error_code ec;
        if (const auto folder = std::filesystem::u8path(path).parent_path(); !folder.empty())
            std::filesystem::create_directories(folder, ec);
        if (!m_Handler) {   // before the file is read, at the first frame
            ImGuiSettingsHandler handler;
            handler.TypeName = "Studio";
            handler.TypeHash = ImHashStr("Studio");
            handler.ReadOpenFn = StudioSettings::Open;
            handler.ReadLineFn = StudioSettings::Line;
            handler.WriteAllFn = StudioSettings::Write;
            handler.UserData = this;
            ImGui::AddSettingsHandler(&handler);
            m_Handler = true;
        }
    }
    ImGui::GetIO().IniFilename = m_Ini.empty() ? nullptr : m_Ini.c_str();
}

void EditorShell::Layout(unsigned int dock, float width, float height) {
    ImGui::DockBuilderRemoveNode(dock);
    ImGui::DockBuilderAddNode(dock, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(dock, ImVec2(width, height));
    ImGuiID centre = dock;
    const ImGuiID left = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Left, 0.19f, nullptr, &centre);
    const ImGuiID right = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Right, 0.27f, nullptr, &centre);
    const ImGuiID bottom = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Down, 0.22f, nullptr, &centre);
    std::vector<ImGuiID> placed;   // the first panel of each place is the tab shown there
    std::string keyboard;          // and the first in the middle has the keyboard
    for (const auto& p : m_Panels) {
        const EditorPanel::Dock home = p->Home();
        const ImGuiID node = home == EditorPanel::Dock::LEFT    ? left
                             : home == EditorPanel::Dock::RIGHT  ? right
                             : home == EditorPanel::Dock::BOTTOM ? bottom
                                                                 : centre;
        ImGui::DockBuilderDockWindow(p->Title(), node);
        if (std::find(placed.begin(), placed.end(), node) != placed.end()) continue;
        placed.push_back(node);
        if (ImGuiDockNode* n = ImGui::DockBuilderGetNode(node))   // a window's tab id, as ImGuiWindow makes it
            n->SelectedTabId = ImHashStr("#TAB", 0, ImHashStr(p->Title()));
        if (home == EditorPanel::Dock::CENTRE) keyboard = p->Title();
    }
    ImGui::DockBuilderFinish(dock);
    for (const auto& p : m_Panels) p->open = true;
    // (Each new window takes the keyboard as it appears, and a tab with the keyboard comes to the front.)
    if (!keyboard.empty()) m_Focus.insert(m_Focus.begin(), keyboard);   // before any asked for already
}

std::string EditorShell::FocusedPanel() const {
    const ImGuiWindow* nav = ImGui::GetCurrentContext() ? ImGui::GetCurrentContext()->NavWindow : nullptr;
    if (!nav || !nav->RootWindow) return "";
    for (const auto& p : m_Panels)
        if (std::strcmp(nav->RootWindow->Name, p->Title()) == 0) return p->Title();
    return "";
}

void EditorShell::Draw(EditorContext& context, const std::string& status, const std::function<void()>& overlay) {
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    ImGui::SetNextWindowViewport(viewport->ID);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::Begin("studio", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoBringToFrontOnFocus |
                     ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_MenuBar);
    ImGui::PopStyleVar(3);
    if (ImGui::BeginMenuBar()) {
        if (ImGui::BeginMenu("View")) {
            for (const auto& p : m_Panels)
                if (ImGui::MenuItem(p->Title(), nullptr, p->open)) {
                    if (p->open) p->open = false;
                    else Focus(p->Title());
                }
            ImGui::Separator();
            if (ImGui::MenuItem("Reset the layout")) m_Reset = true;
            if (!m_Switches.empty()) ImGui::Separator();
            for (const auto& s : m_Switches) {
                if (ImGui::MenuItem(s.label.c_str(), nullptr, On(s.key))) Set(s.key, !On(s.key));
                if (ImGui::IsItemHovered() && !s.tooltip.empty()) ImGui::SetTooltip("%s", s.tooltip.c_str());
            }
            ImGui::EndMenu();
        }
        for (const auto& [menu, items] : m_Menus) {
            if (!ImGui::BeginMenu(menu.c_str())) continue;
            for (const auto& item : items) {
                const std::string why = item.whyNot ? item.whyNot() : "";
                if (ImGui::MenuItem(item.label.c_str(), nullptr, false, why.empty())) item.action();
                if (!why.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s", why.c_str());
            }
            ImGui::EndMenu();
        }
        if (!m_Help.empty() && ImGui::BeginMenu("Help")) {
            for (const auto& [label, action] : m_Help)
                if (ImGui::MenuItem(label.c_str()) && action) action();
            ImGui::EndMenu();
        }
        ImGui::EndMenuBar();
    }
    const float line = ImGui::GetTextLineHeightWithSpacing();
    const ImVec2 room = ImGui::GetContentRegionAvail();
    const ImVec2 size(room.x, std::max(room.y - line - 6.0f, 100.0f));
    const ImGuiID dock = ImGui::GetID("studio dock");
    // The default layout: the first time without a studio.ini, for screenshots, or when asked.
    if (m_Reset || (!m_Laid && (m_Ini.empty() || !ImGui::DockBuilderGetNode(dock)))) Layout(dock, size.x, size.y);
    m_Laid = true;
    m_Reset = false;
    ImGui::DockSpace(dock, size);
    ImGui::SetCursorPos(ImVec2(8.0f, ImGui::GetCursorPosY() + 2.0f));
    ImGui::TextUnformatted(status.c_str());
    if (overlay) overlay();
    ImGui::End();

    for (const auto& p : m_Panels) {
        if (!p->open) continue;
        if (ImGui::Begin(p->Title(), &p->open)) p->Draw(context);   // a tab behind another isn't drawn
        ImGui::End();
    }
    // After every panel, so that no window appearing takes it back; its tab comes to the front next frame.
    for (const auto& title : m_Focus) ImGui::SetWindowFocus(title.c_str());
    m_Focus.clear();
}
