#include "MapForms.hpp"

#include "GameConfig.hpp"
#include "GameEditor.hpp"
#include "MapLayout.hpp"
#include "pch.hpp"   // ImGui

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>

namespace {

constexpr const char *MAP_FORM = "New map", *ASSET_FORM = "###asset", *PERSON_FORM = "New person",
                     *IMPORT_FORM = "Import pictures", *GAME_FORM = "Title and menu";
const char* const FACINGS[] = {"Down", "Up", "Left", "Right"};
const char* const FRAMES[] = {"standing", "step 2", "step 3"};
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

void MapForms::OpenPerson(const MapViewerModel& model) {
    m_PersonForm = PersonForm{};
    m_Name[0] = m_Search[0] = m_Lines[0] = '\0';
    m_Sprites = model.Sprites();
    ForgetTextures();
    m_OpenPerson = true;
}

void MapForms::OpenGame(const MapViewerModel& model) {
    m_GameWas = model.Game();
    std::snprintf(m_Title, sizeof(m_Title), "%s", m_GameWas.title.c_str());
    m_TitleTyped = false;
    m_Bag = m_GameWas.bag;
    m_Money = m_GameWas.money;
    m_OpenGame = true;
}

void MapForms::OpenImport(const MapViewerModel& model, const std::vector<std::string>& files, bool forPerson) {
    m_Picks.clear();
    for (auto& [file, art] : m_PickArt) art.Free();
    m_PickArt.clear();
    m_ImportName[0] = m_ImportPath[0] = '\0';
    m_NameTyped = false;
    m_Existing = model.SpriteFiles();
    m_ImportForPerson = forPerson;
    m_OpenImport = true;
    AddPictures(files);
}

void MapForms::AddPictures(const std::vector<std::string>& files) {
    namespace fs = std::filesystem;
    std::vector<std::string> pngs;
    for (const auto& f : files) {
        std::error_code ec;
        const fs::path p = fs::u8path(f);
        if (!fs::is_directory(p, ec)) {
            pngs.push_back(p.generic_u8string());
            continue;
        }
        std::vector<std::string> inside;
        for (const auto& e : fs::directory_iterator(p, ec))
            if (Lower(e.path().extension().u8string()) == ".png") inside.push_back(e.path().generic_u8string());
        std::sort(inside.begin(), inside.end());
        pngs.insert(pngs.end(), inside.begin(), inside.end());
    }
    using SpriteImport::Dir;
    for (const auto& file : pngs) {
        if (std::any_of(m_Picks.begin(), m_Picks.end(), [&](const SpriteImport::Pick& k) { return k.file == file; })) continue;
        if (const auto guess = SpriteImport::Guess(file)) {
            m_Picks.push_back(*guess);
            continue;
        }
        SpriteImport::Pick pick{file, Dir::DOWN, 1};   // its name says nothing: the first way not chosen yet
        for (const Dir d : {Dir::DOWN, Dir::UP, Dir::LEFT, Dir::RIGHT})
            if (std::none_of(m_Picks.begin(), m_Picks.end(), [&](const SpriteImport::Pick& k) { return k.dir == d && k.frame == 1; })) {
                pick.dir = d;
                break;
            }
        m_Picks.push_back(pick);
    }
    if (!m_NameTyped) {
        std::vector<std::string> names;
        for (const auto& k : m_Picks) names.push_back(k.file);
        std::snprintf(m_ImportName, sizeof(m_ImportName), "%s", SpriteImport::NameFrom(names).c_str());
    }
}

MapForms::Done MapForms::DrawImport(MapViewerModel& model) {
    CentreNextWindow();
    if (!ImGui::BeginPopupModal(IMPORT_FORM, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
        m_ImportShown = false;
        return Done::NOTHING;
    }
    m_ImportShown = true;
    Done done = Done::NOTHING;
    ImGui::PushTextWrapPos(560);
    ImGui::TextWrapped("A person's look is four pictures, one for each way they face, and two steps for each if they walk. "
                       "Drop PNG files on the window, or type where they are (a folder adds every PNG in it).");
    ImGui::SetNextItemWidth(460);
    const bool entered = ImGui::InputTextWithHint("##where", "a folder or a PNG file", m_ImportPath, sizeof(m_ImportPath),
                                                  ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    if ((ImGui::Button("Add") || entered) && m_ImportPath[0] != '\0') {
        AddPictures({m_ImportPath});
        m_ImportPath[0] = '\0';
    }
    ImGui::Spacing();
    ImGui::SetNextItemWidth(240);
    if (ImGui::InputText("name", m_ImportName, sizeof(m_ImportName))) m_NameTyped = true;
    ImGui::SameLine();
    ImGui::TextColored(DIM, "what people choose the look by");
    const std::string name = m_ImportName;

    // A row per picture: what it looks like, which way it faces, and the file it becomes.
    const float rowHeight = 56.0f;
    ImGui::BeginChild("pictures", ImVec2(560, std::min(4.0f, std::max(1.0f, static_cast<float>(m_Picks.size()))) * (rowHeight + 6.0f)),
                      ImGuiChildFlags_Border);
    if (m_Picks.empty()) ImGui::TextColored(DIM, "No pictures yet.");
    for (size_t i = 0; i < m_Picks.size(); ++i) {
        SpriteImport::Pick& pick = m_Picks[i];
        ImGui::PushID(static_cast<int>(i));
        auto it = m_PickArt.find(pick.file);
        if (it == m_PickArt.end()) it = m_PickArt.emplace(pick.file, ViewerTexture::Make(model.PictureArt(pick.file))).first;
        const ViewerTexture& art = it->second;
        if (art.id != 0) {
            const float zoom = std::min(rowHeight / static_cast<float>(art.h), 48.0f / static_cast<float>(art.w));
            ImGui::Image(ImGuiTexture(art.id), ImVec2(static_cast<float>(art.w) * zoom, static_cast<float>(art.h) * zoom));
        } else {
            ImGui::Dummy(ImVec2(48, rowHeight));
        }
        ImGui::SameLine(64);
        ImGui::BeginGroup();
        ImGui::TextUnformatted(std::filesystem::u8path(pick.file).filename().u8string().c_str());
        int dir = static_cast<int>(pick.dir), frame = pick.frame - 1;
        ImGui::SetNextItemWidth(90);
        if (ImGui::Combo("##faces", &dir, FACINGS, 4)) pick.dir = static_cast<SpriteImport::Dir>(dir);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(100);
        if (ImGui::Combo("##frame", &frame, FRAMES, 3)) pick.frame = frame + 1;
        ImGui::SameLine();
        if (!name.empty()) ImGui::TextColored(DIM, "becomes %s", SpriteImport::Target(name, pick.dir, pick.frame).c_str());
        ImGui::EndGroup();
        ImGui::SameLine(520);
        bool gone = ImGui::SmallButton("x");
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Leave this picture out");
        ImGui::PopID();
        if (gone) {
            m_Picks.erase(m_Picks.begin() + static_cast<std::ptrdiff_t>(i));
            break;
        }
    }
    ImGui::EndChild();

    const SpriteImport::Plan plan =
        SpriteImport::Make(name, m_Picks, m_Existing, [&model](const std::string& file) { return model.PictureOf(file); });
    for (const auto& n : plan.notes) ImGui::TextColored(YELLOW, "%s", n.c_str());
    std::string problem = model.WhyNotEditable();   // or the plan's problems, one a line
    if (problem.empty())
        for (size_t i = 0; i < plan.problems.size(); ++i) problem += (i ? "\n" : "") + plan.problems[i];
    if (problem.empty() && plan.copies.empty()) problem = "choose the pictures";
    const bool import = SaveOrCancel(problem, "Import");
    ImGui::PopTextWrapPos();
    if (import) {
        if (model.ImportSprites(plan, name)) {
            m_Imported = name;
            done = Done::PICTURES;
            ImGui::CloseCurrentPopup();
            if (m_ImportForPerson) {
                OpenPerson(model);
                m_PersonForm.texture = name;
            }
        }
    }
    ImGui::EndPopup();
    return done;
}

MapForms::Done MapForms::Draw(MapViewerModel& model) {
    if (m_OpenMap) ImGui::OpenPopup(MAP_FORM);
    if (m_OpenAsset) ImGui::OpenPopup(ASSET_FORM);
    if (m_OpenPerson) ImGui::OpenPopup(PERSON_FORM);
    if (m_OpenImport) ImGui::OpenPopup(IMPORT_FORM);
    if (m_OpenGame) ImGui::OpenPopup(GAME_FORM);
    m_OpenMap = m_OpenAsset = m_OpenPerson = m_OpenImport = m_OpenGame = false;
    if (const Done done = DrawNewMap(model); done != Done::NOTHING) return done;
    if (const Done done = DrawPerson(model); done != Done::NOTHING) return done;
    if (const Done done = DrawImport(model); done != Done::NOTHING) return done;
    if (const Done done = DrawGame(model); done != Done::NOTHING) return done;
    return DrawAsset(model);
}

MapForms::Done MapForms::DrawGame(MapViewerModel& model) {
    CentreNextWindow();
    if (!ImGui::BeginPopupModal(GAME_FORM, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings))
        return Done::NOTHING;
    Done done = Done::NOTHING;
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(320);
    ImGui::InputText("title", m_Title, sizeof(m_Title), ImGuiInputTextFlags_AutoSelectAll);
    if (ImGui::IsItemEdited()) m_TitleTyped = true;
    ImGui::TextColored(DIM, "On the game's first page and its window. Saves stay when it changes.");
    ImGui::Spacing();
    ImGui::Checkbox("The start menu has a bag", &m_Bag);
    ImGui::Checkbox("The start menu shows money", &m_Money);
    // Only what was changed here: the file may have been changed outside since the form opened.
    GameFile to = model.Game();
    if (m_TitleTyped) to.title = m_Title;
    if (m_Bag != m_GameWas.bag) to.bag = m_Bag;
    if (m_Money != m_GameWas.money) to.money = m_Money;
    std::string problem = model.WhyNotGame();
    if (problem.empty()) problem = GameEditor::TitleProblem(to.title);
    const bool enter = ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false);
    if (SaveOrCancel(problem, "Save") || (enter && problem.empty())) {
        if (model.SetGame(to)) {
            done = Done::GAME;
            ImGui::CloseCurrentPopup();
        }
    }
    ImGui::EndPopup();
    return done;
}

MapForms::Done MapForms::DrawPerson(MapViewerModel& model) {
    CentreNextWindow();
    if (!ImGui::BeginPopupModal(PERSON_FORM, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings))
        return Done::NOTHING;
    Done done = Done::NOTHING;
    // Left: the pictures; right: who they are.
    ImGui::BeginChild("sprites", ImVec2(220, 360));
    if (model.simple) ImGui::TextWrapped("Looks: choose one, or import new pictures.");
    else ImGui::TextWrapped("Looks: a picture in Resources/npcs (NAME_Down.png, and _Up, _Left, _Right to walk).");
    if (ImGui::Button("Import pictures...")) {
        ImGui::CloseCurrentPopup();
        OpenImport(model, {}, true);
    }
    ImGui::SameLine();
    if (ImGui::Button("Refresh")) m_Sprites = model.Sprites();
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##find", "search", m_Search, sizeof(m_Search));
    ImGui::BeginChild("list");
    for (const auto& sprite : m_Sprites)
        if (Lower(sprite).find(Lower(m_Search)) != std::string::npos && ImGui::Selectable(sprite.c_str(), sprite == m_PersonForm.texture))
            m_PersonForm.texture = sprite;
    ImGui::EndChild();
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginGroup();
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(240);
    ImGui::InputText("name", m_Name, sizeof(m_Name));
    m_PersonForm.name = m_Name;
    ImGui::TextColored(DIM, "For you and the editor; the game doesn't show it.");
    ImGui::SetNextItemWidth(120);
    if (ImGui::BeginCombo("faces", m_PersonForm.facing.c_str())) {
        for (const char* f : FACINGS)
            if (ImGui::Selectable(f, m_PersonForm.facing == f)) m_PersonForm.facing = f;
        ImGui::EndCombo();
    }
    ImGui::Checkbox("walks around where they stand", &m_PersonForm.wanders);
    ImGui::TextUnformatted("What they say (a line each; may be empty):");
    ImGui::InputTextMultiline("##lines", m_Lines, sizeof(m_Lines), ImVec2(320, 90));
    m_PersonForm.lines.clear();
    for (std::string rest = m_Lines; !rest.empty();) {
        const size_t end = rest.find('\n');
        std::string line = rest.substr(0, end);
        if (line.find_first_not_of(" \r") != std::string::npos) m_PersonForm.lines.push_back(line);
        rest = end == std::string::npos ? "" : rest.substr(end + 1);
    }
    // The picture, facing as chosen.
    const std::string shown = m_PersonForm.texture + "_" + m_PersonForm.facing;
    if (m_Shown != shown) {
        m_Picture.Free();
        m_Shown = shown;
        if (!m_PersonForm.texture.empty()) {   // as the game picks it (NpcSprite); the sprite's Down picture if the facing has none
            std::error_code ec;
            CatalogEntry e;
            e.images = {MapCatalog::NpcSprite(model.Catalog().root + "/npcs/" + m_PersonForm.texture, m_PersonForm.facing,
                                              [&ec](const std::string& path) { return std::filesystem::exists(std::filesystem::u8path(path), ec); })};
            if (e.images[0].empty()) e.images[0] = model.Catalog().root + "/npcs/" + m_PersonForm.texture + "_Down.png";
            m_Picture = ViewerTexture::Make(model.Art(e));
        }
    }
    if (m_Picture.id != 0) {
        const float zoom = 3.0f;
        ImGui::Image(ImGuiTexture(m_Picture.id), ImVec2(static_cast<float>(m_Picture.w) * zoom, static_cast<float>(m_Picture.h) * zoom));
    } else {
        ImGui::Dummy(ImVec2(48, 72));
    }
    ImGui::TextColored(DIM, "Quest flags, looks and conversations come after,\nwhen you select them on the map.");
    ImGui::EndGroup();
    if (SaveOrCancel(NpcEditor::Problem(m_PersonForm, model.Catalog(), m_Sprites), "Place them...")) {
        done = Done::PERSON;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
    return done;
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
    for (auto& [file, art] : m_PickArt) art.Free();
    m_PickArt.clear();
}
