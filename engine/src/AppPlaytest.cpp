// App as a PlaytestHost: the state a play script checks, screenshots, and the
// script's debug commands (flag, give, warp, action).
#include "App.hpp"
#include "Core/Context.hpp"
#include "ContentTools.hpp"
#include "GameSettings.hpp"
#include "MapParity.hpp"
#include "PngIO.hpp"
#include "ResourcePaths.hpp"
#include <SDL_image.h>
#include <cmath>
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
        case App::State::SCREEN:         return "SCREEN";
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
    state["settings"] = GameSettings::Display().ToJson();   // the window: fullscreen, vsync, scale, size
    state["settings"]["volume"] = GameSettings::GetVolume();
    if (!InOverworldStates(m_CurrentState)) return state;   // no game loaded yet

    state["map"] = fs::u8path(m_Map->GetCurrentLevelPath()).filename().u8string();
    state["x"] = m_Character->GetGridX();
    state["y"] = m_Character->GetGridY();
    state["facing"] = DirectionName(m_Character->GetFacingDirection());
    state["moving"] = m_Character->IsMoving();
    // How far the map is drawn from where it stands with the player's cell in the middle, in
    // whole pixels: [0, 0] unless a step is under way.
    const glm::vec2 off = m_Map->GetCamera().Offset() - Camera::OffsetOnCell(m_Character->GetGridX(), m_Character->GetGridY());
    state["offset"] = {std::lround(off.x), std::lround(off.y)};
    state["approaching"] = m_Map->IsNPCApproachActive();   // an NPC who saw the player walks up
    state["music"] = nullptr;   // the file that plays; null: a map without music
    if (!m_CurrentBGMPath.empty()) state["music"] = fs::u8path(m_CurrentBGMPath).filename().u8string();
    state["dialogue"] = nullptr;
    state["screen"] = nullptr;
    if (m_CurrentState == State::SCREEN) {
        state["screen"] = m_Screens.at(m_Screen)->State();
        state["screen"]["name"] = m_Screen;
    }
    state["choices"] = json::array();
    state["choice"] = nullptr;
    if (m_CurrentState == State::DIALOGUE) {
        state["dialogue"] = m_Dialogue->Line();
        state["choices"] = m_Dialogue->Options();
        if (!m_Dialogue->Options().empty()) state["choice"] = m_Dialogue->Options()[static_cast<size_t>(m_DialogueScreen->Selected())];
    }
    state["money"] = m_Game->Money();
    state["flags"] = json::object();
    for (const auto& [name, value] : m_Game->Flags()) state["flags"][name] = value;
    state["items"] = json::object();
    for (const auto& [name, data] : m_Character->GetInventory())
        if (data.quantity > 0) state["items"][name] = data.quantity;
    state["modules"] = m_Game->SaveModules();   // e.g. modules.casebook.clues
    const Map::DrawCounts drawn = m_Map->DrawnCounts();   // what this frame drew of the map
    state["render"] = {{"tiles", drawn.tiles}, {"props", drawn.props},     {"npcs", drawn.npcs},
                       {"items", drawn.items}, {"vehicles", drawn.vehicles}, {"drawn", drawn.Drawn()},
                       {"objects", drawn.objects}};
    // The draw calls of the last frame: the map's batch (a call per atlas page run) and each
    // screen object PTSD's renderer drew; everything both went through, drawn or not.
    if (m_Renderer) {
        state["render"]["drawCalls"] = m_Renderer->LastFrame().drawn + m_MapRenderer.DrawCalls() + m_MapEffects.DrawCalls();
        state["render"]["mapDrawCalls"] = m_MapRenderer.DrawCalls();
        state["render"]["sceneObjects"] = m_Renderer->LastFrame().objects + m_MapRenderer.Objects();   // a leak shows here
        state["render"]["lights"] = m_MapEffects.Lights();             // in the light map (a lit map only)
        state["render"]["particles"] = m_MapEffects.ParticlesDrawn();  // on the screen
    }
    return state;
}

bool App::SaveScreenshot(const std::string& pngPath, int& missingTexturePixels) {
    // The frame just drawn, in the virtual screen (1280x720 whatever the
    // window's size); without one, still in the back buffer.
    const auto context = Core::Context::GetInstance();
    int w = static_cast<int>(context->GetWindowWidth());
    int h = static_cast<int>(context->GetWindowHeight());
    std::vector<unsigned char> pixels;
    if (m_ScreenTarget) {
        w = m_ScreenTarget->Width();
        h = m_ScreenTarget->Height();
        m_ScreenTarget->Read(pixels);
    } else {
        pixels.resize(static_cast<size_t>(w) * h * 4);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    }
    // Count in the ungraded frame: a colour grade turns the pink gray.
    std::vector<unsigned char> ungraded;
    int uw = 0, uh = 0;
    if (m_GradePass && m_GradePass->ReadUngraded(ungraded, uw, uh))
        missingTexturePixels = CountMissingTexturePixels(ungraded.data(), static_cast<size_t>(uw) * uh);
    else
        missingTexturePixels = CountMissingTexturePixels(pixels.data(), static_cast<size_t>(w) * h);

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

std::string App::WhyNotInOverworld() const {
    if (m_CurrentState == State::UPDATE) return "";
    std::string now = StateName(m_CurrentState);
    if (m_CurrentState == State::SCREEN && m_Screen == ENDING_SCREEN) now = "the ending " + m_Endings->State().value("id", json()).dump();
    return "only in the overworld (now " + now + ")";
}

std::string App::Do(const json& effects) {
    if (const std::string why = WhyNotInOverworld(); !why.empty()) return why;
    std::vector<std::string> errors;
    const Effects parsed = m_Rules.ParseEffects(effects, "do", errors);
    if (!errors.empty()) return errors.front();
    RunEffects(parsed);
    return "";
}

std::string App::Talk(int npc) {
    if (const std::string why = WhyNotInOverworld(); !why.empty()) return why;
    if (m_Character->IsLocked()) return "somebody is walking up to the player";   // as Z does nothing then
    const auto who = m_Map->FindNPC(npc);
    if (!who)
        return "NPC " + std::to_string(npc) + " isn't on " + fs::u8path(m_Map->GetCurrentLevelPath()).filename().u8string() + " now";
    m_Character->StopMoving();
    TalkTo(who);
    return "";
}

std::string App::Interact(int x, int y) {
    if (const std::string why = WhyNotInOverworld(); !why.empty()) return why;
    if (m_Character->IsLocked()) return "somebody is walking up to the player";
    if (!m_Map->GetNPCAt(x, y) && m_Map->GetPropType(x, y) <= 0)
        return "nothing at " + std::to_string(x) + "," + std::to_string(y) + " on " +
               fs::u8path(m_Map->GetCurrentLevelPath()).filename().u8string();
    HandleOverworldInteraction(x, y);
    return "";
}

std::vector<std::string> App::CheckMap(const std::string& name) {
    std::vector<std::string> errors, found;
    if (m_CurrentState != State::UPDATE) return {std::string("only in the overworld (now ") + StateName(m_CurrentState) + ")"};
    const MapCatalog catalog = MapCatalog::Load(ResourcePaths::Root(), errors);
    if (!errors.empty()) return errors;
    const auto names = ContentTools::MapNames();
    if (name != "all" && std::find(names.begin(), names.end(), name) == names.end()) return {"there is no map \"" + name + "\""};
    static PngIO images;
    const auto warps = ContentTools::ReadWarps(nullptr);
    const std::string before = fs::u8path(m_Map->GetCurrentLevelPath()).filename().u8string();
    const int x = m_Character->GetGridX(), y = m_Character->GetGridY();
    auto show = [this](const std::string& map, int cx, int cy) {   // not Warp: looking at a map doesn't start its music
        m_Map->LoadLevel(ResourcePaths::Root() + "/maps/" + map);
        PlacePlayer(cx, cy);
    };
    for (const auto& map : names) {
        if ((name != "all" && map != name) || map.rfind("GENERATED_", 0) == 0) continue;
        const Scene scene = MapPreview::Build(map, catalog, images, warps);
        show(map, scene.w / 2, scene.h / 2);
        m_Map->SetPlayerGridPosition(-1, -1);   // out of the way
        // Positions as placed; depths after a frame, when they follow the height on the screen.
        auto placed = m_Map->Placed();
        m_Map->Update();
        const auto drawn = m_Map->Placed();
        for (size_t i = 0; i < placed.size(); ++i) placed[i].z = drawn[i].z;
        auto problems = MapParity::Differences(
            scene, placed, [&](int cx, int cy) { return m_Map->IsWalkable(cx, cy); },
            [&](int cx, int cy) { return m_Map->SomeoneAt(cx, cy); });
        if (problems.size() > 5) problems.resize(5);
        found.insert(found.end(), problems.begin(), problems.end());
    }
    show(before, x, y);
    m_Game->TakeEvents();   // looking at maps isn't entering them
    return found;
}
