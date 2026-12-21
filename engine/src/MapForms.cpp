#include "MapForms.hpp"

#include "GameConfig.hpp"
#include "MapLayout.hpp"
#include "pch.hpp"   // ImGui

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>

namespace {

constexpr const char *MAP_FORM = "New map", *ASSET_FORM = "###asset";
const ImVec4 RED(1.0f, 0.45f, 0.4f, 1.0f), YELLOW(1.0f, 0.85f, 0.4f, 1.0f), DIM(0.65f, 0.65f, 0.65f, 1.0f);

ImTextureID ImGuiTexture(unsigned int id) { return reinterpret_cast<ImTextureID>(static_cast<intptr_t>(id)); }

std::string Lower(std::string text) {
    for (char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return text;
}

// The problem in red, then Save (off while there is one) and Cancel. True if Save was clicked.
bool SaveOrCancel(const std::string& problem, const char* save) {
    ImGui::Spacing();
    ImGui::TextColored(RED, "%s", problem.c_str());
    ImGui::BeginDisabled(!problem.empty());
    const bool clicked = ImGui::Button(save, ImVec2(140, 0));
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Cancel", ImVec2(100, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) ImGui::CloseCurrentPopup();
    return clicked;
}

void CentreNextWindow() {
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowBgAlpha(1.0f);   // the map behind it would show through
}

}  // namespace

void MapForms::OpenNewMap(int tile) {
    m_Map = NewMap{};
    m_Map.tile = tile;
    m_Name[0] = '\0';
    m_OpenMap = true;
}

void MapForms::OpenAsset(const MapViewerModel& model, const AssetForm& form) {
    m_Asset = form;
    std::snprintf(m_Name, sizeof(m_Name), "%s", form.name.c_str());
    m_Search[0] = '\0';
    m_Images = AssetRegistry::Images(model.Catalog(), form.ground);
    ForgetTextures();
    m_OpenAsset = true;
}

MapForms::Done MapForms::Draw(MapViewerModel& model) {
    if (m_OpenMap) ImGui::OpenPopup(MAP_FORM);
    if (m_OpenAsset) ImGui::OpenPopup(ASSET_FORM);
    m_OpenMap = m_OpenAsset = false;
    if (const Done done = DrawNewMap(model); done != Done::NOTHING) return done;
    return DrawAsset(model);
}

MapForms::Done MapForms::DrawNewMap(MapViewerModel& model) {
    CentreNextWindow();
    if (!ImGui::BeginPopupModal(MAP_FORM, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings))
        return Done::NOTHING;
    Done done = Done::NOTHING;
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(260);
    ImGui::InputText("name", m_Name, sizeof(m_Name));
    m_Map.name = m_Name;
    ImGui::SetNextItemWidth(120);
    ImGui::InputInt("cells wide", &m_Map.w);
    ImGui::SetNextItemWidth(120);
    ImGui::InputInt("cells high", &m_Map.h);
    const RenderOptions plain;
    const auto screen = MapPreview::CameraView(model.CurrentScene(), plain, 0, 0);
    const float cell = GameConfig::EFFECTIVE_TILE_SIZE / GameConfig::SCALE * static_cast<float>(plain.scale);
    ImGui::TextColored(DIM, "The game's screen shows about %.0f x %.0f cells.", static_cast<float>(screen.w) / cell, static_cast<float>(screen.h) / cell);
    const CatalogEntry* tile = model.Catalog().Find(m_Map.tile, true);
    ImGui::SetNextItemWidth(260);
    if (ImGui::BeginCombo("floor", tile ? (std::to_string(tile->id) + " " + tile->label).c_str() : "choose a tile", ImGuiComboFlags_HeightLarge)) {
        for (const auto* e : MapEditor::Tiles(model.Catalog(), "")) {
            const std::string label = std::to_string(e->id) + " " + e->label + (e->walkable ? "" : "  (blocks)");
            if (ImGui::Selectable(label.c_str(), e->id == m_Map.tile)) m_Map.tile = e->id;
        }
        ImGui::EndCombo();
    }
    ImGui::TextColored(DIM, "The size can't be changed here later.");
    if (SaveOrCancel(NewMaps::Problem(m_Map, model.Catalog()), "Make the map") && model.Create(m_Map)) {
        done = Done::MAP;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
    return done;
}

MapForms::Done MapForms::DrawAsset(MapViewerModel& model) {
    CentreNextWindow();
    const std::string title = std::string(m_Asset.id == 0 ? "New " : "Change ") + (m_Asset.ground ? "tile" : "prop") + ASSET_FORM;
    if (!ImGui::BeginPopupModal(title.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings))
        return Done::NOTHING;
    Done done = Done::NOTHING;
    ImGui::BeginChild("pictures", ImVec2(250, 400));
    DrawPictures(model);
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginGroup();
    if (m_Asset.ground) {
        int blocks = m_Asset.kind == AssetForm::SOLID;
        ImGui::RadioButton("floor: can be walked on", &blocks, 0);
        ImGui::RadioButton("blocks the player, such as water", &blocks, 1);
        m_Asset.kind = blocks ? AssetForm::SOLID : AssetForm::FLAT;
    } else {
        ImGui::SetNextItemWidth(240);
        ImGui::InputText("name", m_Name, sizeof(m_Name));
        m_Asset.name = m_Name;
        int kind = m_Asset.kind;
        ImGui::RadioButton("stands up, solid: table, building", &kind, AssetForm::SOLID);
        ImGui::RadioButton("stands up, can be walked through", &kind, AssetForm::WALK_THROUGH);
        ImGui::RadioButton("flat on the floor: rug, marking", &kind, AssetForm::FLAT);
        m_Asset.kind = static_cast<AssetForm::Kind>(kind);
        // (Always two lines, so that the buttons below stay where they are.)
        ImGui::TextColored(DIM, kind == AssetForm::SOLID ? "Blocks only the cell with its id (orange);\nWall green blocks the rest once it is placed."
                                : kind == AssetForm::FLAT ? "Drawn under people and furniture.\n "
                                                          : "Such as a tree top: the player is in front of it\nor behind it, and it never blocks.");
    }
    DrawPosition(model);
    ImGui::EndGroup();
    if (SaveOrCancel(model.Problem(m_Asset), m_Asset.id == 0 ? "Add it" : "Save") && model.Save(m_Asset)) {
        done = Done::ASSET;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
    return done;
}

void MapForms::DrawPictures(MapViewerModel& model) {
    const std::string folder = std::string("Resources/") + (m_Asset.ground ? "tiles" : "props");
    ImGui::TextWrapped("Your own picture: copy the PNG into %s, then Refresh.", folder.c_str());
    if (ImGui::Button("Refresh")) m_Images = AssetRegistry::Images(model.Catalog(), m_Asset.ground);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##find", "search", m_Search, sizeof(m_Search));
    ImGui::BeginChild("files");
    for (const auto& file : m_Images) {
        if (Lower(file.name).find(Lower(m_Search)) == std::string::npos) continue;
        if (file.used) ImGui::PushStyleColor(ImGuiCol_Text, DIM);
        if (ImGui::Selectable((file.name + (file.used ? "  (used)" : "")).c_str(), file.name == m_Asset.image)) {
            // The picture's name is suggested until another one is typed.
            auto stem = [](const std::string& image) { return std::filesystem::u8path(image).stem().u8string(); };
            const bool suggest = m_Name[0] == '\0' || m_Name == stem(m_Asset.image);
            m_Asset.image = file.name;
            m_Asset.right = m_Asset.up = 0;
            if (suggest) {
                std::snprintf(m_Name, sizeof(m_Name), "%s", stem(file.name).c_str());
                m_Asset.name = m_Name;
            }
        }
        if (file.used) ImGui::PopStyleColor();
    }
    ImGui::EndChild();
}

void MapForms::DrawPosition(MapViewerModel& model) {
    constexpr float SIZE = 250;
    const std::string folder = model.Catalog().root;
    if (m_Shown != m_Asset.image) {
        m_Picture.Free();
        m_Shown = m_Asset.image;
        CatalogEntry e;
        e.images = {folder + (m_Asset.ground ? "/tiles/" : "/props/") + m_Asset.image};
        if (!m_Shown.empty()) m_Picture = ViewerTexture::Make(model.Art(e));
    }
    if (m_Person.id == 0)
        for (const auto& npc : model.Catalog().Entries()) {   // any character, to show the size
            if (npc.kind != EntryKind::NPC || !npc.npcVisible) continue;
            std::error_code ec;
            CatalogEntry e;
            e.images = {MapCatalog::NpcSprite(npc.images[0], "Down", [&](const std::string& p) { return std::filesystem::exists(std::filesystem::u8path(p), ec); })};
            if (e.images[0].empty()) continue;
            m_Person = ViewerTexture::Make(model.Art(e));
            break;
        }

    ImGui::Spacing();
    if (!m_Asset.ground) ImGui::TextUnformatted("Position: drag the picture over the cells");
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("position", ImVec2(SIZE, SIZE));
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(at, ImVec2(at.x + SIZE, at.y + SIZE), IM_COL32(60, 60, 64, 255));
    if (m_Picture.id == 0) {   // as tall as with one
        if (!m_Asset.ground) ImGui::Dummy(ImVec2(0, 3 * ImGui::GetFrameHeightWithSpacing() - ImGui::GetStyle().ItemSpacing.y));
        return;
    }
    constexpr float CELL = 16;   // art pixels
    const float w = static_cast<float>(m_Picture.w), h = static_cast<float>(m_Picture.h);
    const float most = std::max({w + 2.0f * static_cast<float>(std::abs(m_Asset.right)), h + 2.0f * static_cast<float>(std::abs(m_Asset.up)), 5 * CELL});
    const float zoom = std::min(SIZE / most, 4.0f), cell = CELL * zoom;   // window pixels
    if (!m_Asset.ground && ImGui::IsItemActive()) {
        m_DragX += ImGui::GetIO().MouseDelta.x / zoom;
        m_DragY += ImGui::GetIO().MouseDelta.y / zoom;
        const float x = std::trunc(m_DragX), y = std::trunc(m_DragY);
        m_Asset.right += static_cast<int>(x);
        m_Asset.up -= static_cast<int>(y);
        m_DragX -= x;
        m_DragY -= y;
    } else {
        m_DragX = m_DragY = 0;
    }
    const ImVec2 mid(at.x + SIZE / 2, at.y + SIZE / 2);
    draw->PushClipRect(at, ImVec2(at.x + SIZE, at.y + SIZE), true);
    auto picture = [&](const ViewerTexture& t, float cx, float cy, ImU32 tint) {
        const float hw = static_cast<float>(t.w) * zoom / 2, hh = static_cast<float>(t.h) * zoom / 2;
        draw->AddImage(ImGuiTexture(t.id), ImVec2(cx - hw, cy - hh), ImVec2(cx + hw, cy + hh), ImVec2(0, 0), ImVec2(1, 1), tint);
    };
    if (m_Asset.ground)   // side by side, as it will be used
        for (int y = -1; y <= 1; ++y)
            for (int x = -1; x <= 1; ++x) picture(m_Picture, mid.x + static_cast<float>(x) * cell, mid.y + static_cast<float>(y) * cell, IM_COL32_WHITE);
    for (float line = std::fmod(SIZE / 2 + cell / 2, cell); line < SIZE; line += cell) {
        draw->AddLine(ImVec2(at.x + line, at.y), ImVec2(at.x + line, at.y + SIZE), IM_COL32(0, 0, 0, 90));
        draw->AddLine(ImVec2(at.x, at.y + line), ImVec2(at.x + SIZE, at.y + line), IM_COL32(0, 0, 0, 90));
    }
    const ImVec2 a(mid.x - cell / 2, mid.y - cell / 2), b(mid.x + cell / 2, mid.y + cell / 2);
    if (!m_Asset.ground) {
        picture(m_Picture, mid.x + static_cast<float>(m_Asset.right) * zoom, mid.y - static_cast<float>(m_Asset.up) * zoom, IM_COL32_WHITE);
        draw->AddRect(a, b, IM_COL32(255, 150, 0, 255), 0, 0, 2.0f);   // the cell with its id
    }
    if (m_Person.id != 0) {   // in the cell at the left edge, standing as the game draws people
        const float cells = std::floor((SIZE / 2 - cell / 2) / cell);
        picture(m_Person, mid.x - cells * cell, mid.y - MapLayout::CHARACTER_LIFT / GameConfig::SCALE * zoom, IM_COL32(255, 255, 255, 200));
    }
    draw->PopClipRect();
    if (m_Asset.ground) return;
    ImGui::SetNextItemWidth(110);
    ImGui::InputInt("pixels right", &m_Asset.right);
    ImGui::SetNextItemWidth(110);
    ImGui::InputInt("pixels up", &m_Asset.up);
    CatalogEntry e;
    e.images = {m_Asset.image};
    const std::string tall = MapPreview::TallPropWarning(e, {0, 0, w * GameConfig::SCALE, h * GameConfig::SCALE});
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(YELLOW, "%s", tall.empty() ? "" : "Big picture: it will pop in at the screen's edge.");
}

void MapForms::ForgetTextures() {
    m_Picture.Free();
    m_Person.Free();
    m_Shown.clear();
}
