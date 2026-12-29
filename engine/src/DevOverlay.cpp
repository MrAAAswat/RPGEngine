#include "DevOverlay.hpp"

#include "Core/Context.hpp"
#include "GameInput.hpp"
#include "pch.hpp"   // SDL, GLEW, ImGui

#include <algorithm>

namespace {

// An SDL event watch: while the overlay is on the screen ImGui gets the events
// PTSD keeps for the game (those with the mouse off ImGui's windows; PTSD
// gives it the others itself), so the overlay knows where the mouse is.
int ForwardToImGui(void* data, SDL_Event* event) {
    const auto* overlay = static_cast<const DevOverlay*>(data);
    if (overlay->TakesEvents() && !ImGui::GetIO().WantCaptureMouse) ImGui_ImplSDL2_ProcessEvent(event);
    return 0;
}

}  // namespace

DevOverlay::Show DevOverlay::Initially(bool scripted, bool asked, bool debugBuild) {
    if (asked) return Show::SHOWN;
    if (scripted) return Show::OFF;   // a dump is the same with it or without, but it costs time
    return debugBuild ? Show::HIDDEN : Show::OFF;
}

void DevOverlay::AddPane(const std::string& name, Draw draw, When when) {
    for (auto& pane : m_Panes)
        if (pane.name == name) {
            pane.draw = std::move(draw);
            pane.when = std::move(when);
            return;
        }
    m_Panes.push_back({name, std::move(draw), std::move(when)});
}

std::vector<std::string> DevOverlay::Panes() const {
    std::vector<std::string> names;
    for (const auto& pane : m_Panes) names.push_back(pane.name);
    return names;
}

std::vector<std::string> DevOverlay::PanesNow(const DevContext& context) const {
    std::vector<std::string> names;
    for (const auto& pane : m_Panes)
        if (!pane.when || pane.when(context)) names.push_back(pane.name);
    return names;
}

void DevOverlay::Toggle() {
    if (m_Show == Show::SHOWN) {
        m_Show = Show::HIDDEN;
        m_Settle = 3;   // ImGui frames without windows, until it lets the mouse and the keys go
    } else if (m_Show == Show::HIDDEN) {
        m_Show = Show::SHOWN;
    }
}

void DevOverlay::HandedOver(bool debugBuild) {
    if (m_Show == Show::OFF && debugBuild) m_Show = Show::HIDDEN;
}

DevOverlay::~DevOverlay() {
    if (m_Installed) SDL_DelEventWatch(ForwardToImGui, this);
}

void DevOverlay::Install() {
    if (m_Installed || m_Show == Show::OFF) return;
    m_Installed = true;
    ImGui::GetIO().IniFilename = nullptr;   // where its windows were isn't kept
    SDL_AddEventWatch(ForwardToImGui, this);
}

void DevOverlay::Frame(DevContext& context) {
    if (m_Show == Show::OFF) return;
    Install();
    for (auto& watch : m_Watches) watch(context);
    if (GameInput::IsKeyDown(Util::Keycode::F1)) Toggle();
    if (m_Show != Show::SHOWN) {
        if (m_Settle > 0) {   // an empty frame: nothing drawn
            --m_Settle;
            Core::Context::GetInstance()->Setup();
            ImGui::Render();
        }
        GameInput::SetKeysTaken(false);
        return;
    }

    Core::Context::GetInstance()->Setup();
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos(ImVec2(8, 8), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(420, std::max(200.0f, screen.y - 16)), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowBgAlpha(0.88f);
    // No keyboard navigation: the game keeps its keys unless a widget is in use.
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing;
    if (ImGui::Begin("Developer (F1 hides it)", nullptr, flags)) {
        for (auto& pane : m_Panes) {
            if (pane.when && !pane.when(context)) continue;
            ImGui::PushID(pane.name.c_str());
            if (!m_OpenOnly.empty()) ImGui::SetNextItemOpen(pane.name == m_OpenOnly, ImGuiCond_Once);
            if (ImGui::CollapsingHeader(pane.name.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) pane.draw(context);
            ImGui::PopID();
        }
    }
    ImGui::End();
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    GameInput::SetKeysTaken(ImGui::GetIO().WantCaptureKeyboard);
}
