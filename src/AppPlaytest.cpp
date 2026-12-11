// App as a PlaytestHost: the state a play script checks, screenshots, and the
// script's debug commands (flag, give, warp, action).
#include "App.hpp"
#include "Core/Context.hpp"
#include "ItemDatabase.hpp"
#include "ResourcePaths.hpp"
#include <SDL_image.h>
#include <cstring>
#include <filesystem>

using json = nlohmann::json;
namespace fs = std::filesystem;

namespace {

const char* StateName(App::State state) {
    switch (state) {
        case App::State::START:          return "START";
        case App::State::UPDATE:         return "OVERWORLD";
        case App::State::TITLE:          return "TITLE";
        case App::State::DIALOGUE:       return "DIALOGUE";
        case App::State::START_MENU:     return "START_MENU";
        case App::State::INVENTORY_MENU: return "INVENTORY_MENU";
        case App::State::SHOP:           return "SHOP";
        case App::State::SETTINGS:       return "SETTINGS";
        case App::State::END:            return "END";
    }
    return "?";
}

const char* DirectionName(Character::Direction d) {
    switch (d) {
        case Character::Direction::UP:    return "Up";
        case Character::Direction::DOWN:  return "Down";
        case Character::Direction::LEFT:  return "Left";
        case Character::Direction::RIGHT: return "Right";
    }
    return "?";
}

bool InOverworldStates(App::State state) {
    return state != App::State::START && state != App::State::TITLE && state != App::State::END;
}

}  // namespace

json App::Snapshot() const {
    json state;
    state["state"] = StateName(m_CurrentState);
    if (!InOverworldStates(m_CurrentState)) return state;   // no game loaded yet

    state["map"] = fs::u8path(m_Map->GetCurrentLevelPath()).filename().u8string();
    state["x"] = m_Character->GetGridX();
    state["y"] = m_Character->GetGridY();
    state["facing"] = DirectionName(m_Character->GetFacingDirection());
    state["moving"] = m_Character->IsMoving();
    state["dialogue"] = nullptr;
    if (m_CurrentState == State::DIALOGUE && m_CurrentDialogueIndex < m_CurrentDialogueLines.size())
        state["dialogue"] = m_CurrentDialogueLines[m_CurrentDialogueIndex].text;
    state["money"] = m_Game->Money();
    state["flags"] = json::object();
    for (const auto& [name, value] : m_Game->Flags()) state["flags"][name] = value;
    state["items"] = json::object();
    for (const auto& [name, data] : m_Character->GetInventory())
        if (data.quantity > 0) state["items"][name] = data.quantity;
    return state;
}

bool App::SaveScreenshot(const std::string& pngPath) {
    // The frame just drawn is still in the back buffer (it is shown after this).
    const auto context = Core::Context::GetInstance();
    const int w = static_cast<int>(context->GetWindowWidth());
    const int h = static_cast<int>(context->GetWindowHeight());
    std::vector<unsigned char> pixels(static_cast<size_t>(w) * h * 4);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());

    // OpenGL rows go bottom-up; PNG rows top-down.
    std::vector<unsigned char> flipped(pixels.size());
    const size_t row = static_cast<size_t>(w) * 4;
    for (int y = 0; y < h; ++y)
        std::memcpy(&flipped[static_cast<size_t>(y) * row], &pixels[static_cast<size_t>(h - 1 - y) * row], row);
    for (size_t i = 3; i < flipped.size(); i += 4) flipped[i] = 255;   // no see-through PNGs

    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormatFrom(flipped.data(), w, h, 32, static_cast<int>(row),
                                                              SDL_PIXELFORMAT_ABGR8888);
    if (!surface) return false;
    const bool ok = IMG_SavePNG(surface, pngPath.c_str()) == 0;
    SDL_FreeSurface(surface);
    return ok;
}

std::string App::SetFlag(const std::string& name) {
    m_Game->SetFlag(name);
    return "";
}

std::string App::GiveItem(const std::string& name, int count) {
    if (!ItemDatabase::Has(name)) return "no item \"" + name + "\" in items.json";
    m_Game->GiveItem(name, ItemDatabase::GetProperties(name).category, count);
    return "";
}

std::string App::RunAction(const ActionCall& call) {
    if (m_CurrentState != State::UPDATE) return std::string("only in the overworld (now ") + StateName(m_CurrentState) + ")";
    if (!m_Actions.Has(call.name)) return "no action \"" + call.name + "\"";
    if (call.name == "WARP") {
        const auto warp = ParseWarp(call.args.data);
        if (!warp) return "bad warp target \"" + call.args.data + "\" (MAP X Y)";
        if (!fs::exists(fs::u8path(ResourcePaths::Root() + "/maps/" + warp->mapFile + "_ground.csv")))
            return "no map \"" + warp->mapFile + "\"";
    }
    RunNpcAction(call);
    return "";
}
