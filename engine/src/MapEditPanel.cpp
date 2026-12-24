#include "MapEditPanel.hpp"

#include "ContentTools.hpp"
#include "GameConfig.hpp"
#include "ToolWindow.hpp"
#include "pch.hpp"   // ImGui

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace {

constexpr int THUMBNAIL = 40;
const ImVec4 RED(1.0f, 0.45f, 0.4f, 1.0f), DIM(0.65f, 0.65f, 0.65f, 1.0f), YELLOW(1.0f, 0.85f, 0.4f, 1.0f);

ImTextureID ImGuiTexture(unsigned int id) { return reinterpret_cast<ImTextureID>(static_cast<intptr_t>(id)); }

}  // namespace

bool MapEditPanel::DrawTools(MapViewerModel& model) {
    const std::string off = model.WhyNotEditable();
    if (!off.empty()) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(RED, "%s", off.c_str());
        return false;
    }
    bool first = true;   // each item after the first goes on the same line if it fits
    auto next = [&](float width, float gap = -1.0f) {
        if (!first) ToolWindow::SameLineIfFits(width, gap);
        first = false;
    };
    auto tool = [&](const char* label, Tool value, const char* help) {
        next(ToolWindow::CheckWidth(label));
        if (ImGui::RadioButton(label, m_Tool == value)) m_Tool = value;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", help);
    };
    tool("Ground", Tool::GROUND, "Choose a floor tile in the list, then drag over cells");
    tool("Select", Tool::SELECT, "Click a prop, NPC or item; click again for the one behind it; drag it to move it");
    tool("Place", Tool::PLACE, "Choose a prop, NPC or item in the list, then click cells");
    tool("Walls", Tool::WALLS, "Drag to block empty cells (999); start on a wall to remove walls");
    tool("Warp", Tool::WARP, "Click a door, open the other map, click the door it leads to");

    bool changed = false;
    auto button = [&](const char* label, bool enabled, bool (MapViewerModel::*action)(), float gap = -1.0f) {
        next(ToolWindow::ButtonWidth(label), gap);
        ImGui::BeginDisabled(!enabled);
        if (ImGui::Button(label)) changed |= (model.*action)();
        ImGui::EndDisabled();
    };
    button("Undo", model.CanUndo(), &MapViewerModel::Undo, 24);
    button("Redo", model.CanRedo(), &MapViewerModel::Redo);
    button("Undo all", model.CanUndo(), &MapViewerModel::UndoAll);
    next(ToolWindow::ButtonWidth("New map..."));
    if (ImGui::Button("New map...")) m_Forms.OpenNewMap(m_Tile >= 0 ? m_Tile : 0);
    const std::string saved = "every change is saved in " + model.LayerCsv(m_Tool == Tool::GROUND);
    next(ImGui::CalcTextSize(saved.c_str()).x, 16);
    ImGui::TextColored(DIM, "%s", saved.c_str());
    return changed;
}

void MapEditPanel::DrawList(MapViewerModel& model) {
    const bool ground = m_Tool == Tool::GROUND;
    ImGui::BeginDisabled(!model.WhyNotEditable().empty());
    if (ImGui::Button(ground ? "+ New tile..." : "+ New prop...", ImVec2(-1, 0))) {
        AssetForm form;
        form.ground = ground;
        if (ground) form.kind = AssetForm::FLAT;
        m_Forms.OpenAsset(model, form);
    }
    if (!ground && ImGui::Button("+ New person...", ImVec2(-1, 0))) m_Forms.OpenPerson(model);
    ImGui::EndDisabled();
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##search", "search: name or id", m_Search, sizeof(m_Search));
    const auto props = ground ? MapEditor::Tiles(model.Catalog(), m_Search) : MapEditor::Placeable(model.Catalog(), m_Search);
    if (props.empty()) ImGui::TextColored(DIM, ground ? "no tile matches" : "no prop matches");
    if (ground && ImGui::Selectable("no tile (removes it)", m_Tile == MapEditor::NO_TILE)) HoldTile(MapEditor::NO_TILE);
    ImGui::BeginChild(ground ? "tiles" : "props");
    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImGuiListClipper clipper;   // pictures are only made for the rows that are seen
    clipper.Begin(static_cast<int>(props.size()), THUMBNAIL + 6.0f);
    while (clipper.Step())
        for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
            const CatalogEntry& e = *props[i];
            ImGui::PushID(e.id);
            const ImVec2 at = ImGui::GetCursorScreenPos();
            const ImVec2 spacing = ImGui::GetStyle().ItemSpacing;
            const bool held = ground ? m_Tile == e.id : m_Tool == Tool::PLACE && m_Prop == e.id;
            if (ImGui::Selectable("##prop", held, 0, ImVec2(0, THUMBNAIL + 6.0f - spacing.y))) ground ? HoldTile(e.id) : Hold(e.id);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%d %s\n%s", e.id, e.label.c_str(),
                                  e.walkable ? "can be walked on" : ground ? "blocks the player" : "solid: blocks the cell its id is in");
            auto it = m_Thumbnails.find({ground, e.id});
            if (it == m_Thumbnails.end()) it = m_Thumbnails.emplace(std::pair{ground, e.id}, ViewerTexture::Make(model.Thumbnail(e, THUMBNAIL))).first;
            draw->AddImage(ImGuiTexture(it->second.id), ImVec2(at.x + 2, at.y), ImVec2(at.x + 2 + THUMBNAIL, at.y + THUMBNAIL));
            const std::string id = std::to_string(e.id) + (ground && !e.walkable ? "  blocks" : "");
            draw->AddText(ImVec2(at.x + THUMBNAIL + 10, at.y + 3), IM_COL32_WHITE, id.c_str());
            const std::string label = (e.kind == EntryKind::NPC ? "NPC: " : e.kind == EntryKind::ITEM ? "item: " : "") + e.label;
            draw->AddText(ImVec2(at.x + THUMBNAIL + 10, at.y + 20), IM_COL32(190, 190, 190, 255), label.c_str());
            ImGui::PopID();
        }
    ImGui::EndChild();
}

bool MapEditPanel::DrawSelection(MapViewerModel& model) {
    const Scene& scene = model.CurrentScene();
    const MapCatalog& catalog = model.Catalog();
    auto change = [&](int id, bool ground) {   // for the ones made with the form
        const CatalogEntry* e = catalog.Find(id, ground);
        if (!e || !AssetRegistry::CanChange(*e)) return;
        ImGui::Spacing();
        ImGui::BeginDisabled(!model.WhyNotEditable().empty());
        if (ImGui::Button(ground ? "Change this tile..." : "Change this prop...")) m_Forms.OpenAsset(model, AssetRegistry::FormOf(*e));
        ImGui::EndDisabled();
    };
    if (m_Tool == Tool::PLACE) {
        if (!m_NewPerson.is_null()) {
            ImGui::TextWrapped("In hand: a new person,\n%s\n\nClick a cell to place them. Esc puts them away.",
                               m_NewPerson.value("name", std::string()).c_str());
            return false;
        }
        if (m_Prop == 0) ImGui::TextWrapped("Choose a prop, NPC or item in the list.");
        else ImGui::TextWrapped("In hand:\n%s\n\nClick a cell to place it. Esc puts it away.", MapEditor::Name(catalog, m_Prop).c_str());
        const CatalogEntry* held = catalog.Find(m_Prop, false);
        if (held && held->kind == EntryKind::NPC) {
            ImGui::Spacing();
            int like = m_LikeThis ? 1 : 0;
            ImGui::RadioButton("Same person", &like, 0);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("They stand in one more place: one person, the same words and quest flags");
            ImGui::RadioButton("New person like this", &like, 1);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("A copy with its own id: the same looks, words and quest flags, to change after");
            m_LikeThis = like == 1;
            if (m_LikeThis) {
                ImGui::SetNextItemWidth(-1);
                ImGui::InputTextWithHint("##likename", "their name", m_LikeName, sizeof(m_LikeName));
            }
        }
        change(m_Prop, false);
        return false;
    }
    if (m_Tool == Tool::GROUND) {
        auto name = [&](int id) {
            const CatalogEntry* e = catalog.Find(id, true);
            return id == MapEditor::NO_TILE ? "no tile" : std::to_string(id) + " " + (e ? e->label : "(unknown id)");
        };
        if (m_Tile == NOTHING) ImGui::TextWrapped("Choose a tile in the list, or Alt+click one on the map.");
        else ImGui::TextWrapped("In hand:\n%s\n\nDrag over cells to paint them. Alt+click takes the tile from the map.", name(m_Tile).c_str());
        change(m_Tile, true);
        ImGui::Spacing();
        ImGui::Checkbox("fill the area", &m_Fill);
        ImGui::TextWrapped("A click then changes every joined cell that has the same tile.");
        ImGui::Spacing();
        ImGui::TextColored(DIM, "The map is %d x %d cells.", scene.w, scene.h);
        ImGui::TextWrapped(model.NamedBy().empty() ? "Paint outside it to make it bigger."
                                                   : "Paint past its right or bottom edge to make it bigger.");
        if (under.x >= 0 && under.y >= 0 && under.x < scene.w && under.y < scene.h) {
            ImGui::Spacing();
            ImGui::TextColored(DIM, "ground at %d,%d:", under.x, under.y);
            ImGui::TextWrapped("%s", name(MapGrid::CellAt(scene.ground, under.x, under.y, MapEditor::NO_TILE)).c_str());
        }
        return false;
    }
    if (m_Tool == Tool::WARP) return DrawWarps(model);
    if (m_Tool == Tool::WALLS) {
        ImGui::TextWrapped("Drag over empty cells to block them.\n\nStart on a wall to remove walls.");
        return false;
    }
    if (m_Clicked.x >= 0 && m_Clicked.x < scene.w && m_Clicked.y < scene.h) {   // connections.txt is typed by hand
        const std::string place = scene.map + " " + std::to_string(m_Clicked.x) + " " + std::to_string(m_Clicked.y);
        if (ImGui::Button(("Copy \"" + place + "\"").c_str())) {
            ImGui::SetClipboardText(place.c_str());
            model.statusLine = "copied " + place + ", for a warp in connections.txt: FROM x y -> TO x y";
        }
        ImGui::Spacing();
    }
    const Footprint art = MapEditor::FootprintIn(scene, m_Selected.x, m_Selected.y);
    if (art.id == 0) {
        m_Selected = {-1, -1};
        ImGui::TextWrapped("Click a prop, NPC or item on the map to select it. Drag it to move it.");
        return false;
    }
    const auto walls = MapEditor::WallsUnder(scene, m_Selected.x, m_Selected.y);
    ImGui::TextWrapped("%s", MapEditor::Name(catalog, art.id).c_str());
    ImGui::TextColored(DIM, "id in cell %d,%d", m_Selected.x, m_Selected.y);
    const CatalogEntry* entry = catalog.Find(art.id, false);
    if (entry && entry->kind == EntryKind::NPC) DrawPerson(model, art.id, m_Selected);
    if (entry && entry->kind == EntryKind::NPC && entry->patrols)
        ImGui::TextWrapped("It patrols: its patrol cells are in npcs.json, and don't move with it.");
    else if (entry && entry->kind == EntryKind::NPC && entry->moves)
        ImGui::TextWrapped("It wanders around where it stands.");
    ImGui::TextColored(DIM, "Drag it to move it.");
    if (art.cells.size() > 1)
        ImGui::TextWrapped("covers %d cells, %d can be walked on", static_cast<int>(art.cells.size()), static_cast<int>(art.walkable.size()));
    if (!walls.own.empty() || !walls.shared.empty())
        ImGui::TextWrapped("walls: %d its own, %d also under other props", static_cast<int>(walls.own.size()), static_cast<int>(walls.shared.size()));
    ImGui::Spacing();
    const bool editable = model.WhyNotEditable().empty();
    bool changed = false;
    ImGui::BeginDisabled(!editable);
    if (ImGui::Button("Delete"))
        changed = model.Do(WithNote(model, MapEditor::Delete(scene, catalog, m_Selected.x, m_Selected.y, m_WithWalls), art.id, m_Selected, true));
    if (!changed && !walls.own.empty()) ImGui::Checkbox("with its own walls", &m_WithWalls);
    if (!changed && entry && entry->kind == EntryKind::PROP && art.cells.size() > 1) {
        ImGui::Spacing();
        if (ImGui::Button("Wall green")) changed = model.Do(MapEditor::WallGreen(scene, catalog, m_Selected.x, m_Selected.y));
        ImGui::TextWrapped("Blocks the green cells. Not for trees and roofs: the player walks behind those.");
    }
    ImGui::EndDisabled();
    if (!changed) change(art.id, false);
    return changed;
}

const std::vector<std::string>& MapEditPanel::Flags(const MapViewerModel& model) {
    if (m_Game && m_FlagsGeneration != model.Generation()) {
        m_FlagsGeneration = model.Generation();
        const auto names = m_Game->Story().Names("flag");
        m_Flags.assign(names.begin(), names.end());
    }
    return m_Flags;
}

bool MapEditPanel::DrawForms(MapViewerModel& model) {
    if (m_Game && m_PersonWindow.Draw(model, m_Game->Get(), Flags(model))) return true;
    const auto done = m_Forms.Draw(model);
    if (done == MapForms::Done::PERSON) {
        m_NewPerson = NpcEditor::NewEntry(m_Forms.Person());
        m_Tool = Tool::PLACE;
        m_Prop = 0;
        model.statusLine = "click a cell to place " + m_Forms.Person().name;
        return false;
    }
    if (done == MapForms::Done::MAP) {
        m_MapToOpen = m_Forms.MapName();
        m_Tool = Tool::GROUND;
    }
    if (done != MapForms::Done::ASSET) return false;
    ForgetTextures();
    m_Search[0] = '\0';
    if (m_Forms.Asset().ground) HoldTile(m_Forms.Asset().id);
    else Hold(m_Forms.Asset().id);
    return true;
}

std::string MapEditPanel::TakeMapToOpen() { return std::exchange(m_MapToOpen, ""); }

bool MapEditPanel::DrawWarps(MapViewerModel& model) {
    const WarpEnd& from = model.WarpFrom();
    const std::string here = model.CurrentScene().map;
    if (from.map.empty()) {
        ImGui::TextWrapped("Click a door, or a wall or edge cell where a door should be. The warp starts in front of it.");
    } else {
        ImGui::TextWrapped("From %s %d,%d.", from.map.c_str(), from.stand.x, from.stand.y);
        ImGui::Spacing();
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##other", "open the other map...", ImGuiComboFlags_HeightLarge)) {
            if (ImGui::IsWindowAppearing()) m_Maps = model.Maps();
            for (const auto& name : m_Maps)
                if (ImGui::Selectable(name.c_str(), name == here)) m_MapToOpen = name;
            ImGui::EndCombo();
        }
        ImGui::Checkbox("both ways", &m_BothWays);
        ImGui::TextWrapped(m_BothWays ? "Then click the door it leads to." : "Then click the cell where the player lands.");
        ImGui::Spacing();
        if (ImGui::Button("Cancel")) model.CancelWarp();
    }
    ImGui::Spacing();
    ImGui::Separator();
    bool changed = false;
    const auto warps = model.WarpsHere();
    if (warps.empty()) ImGui::TextColored(DIM, "No warp joins this map yet.");
    ImGui::BeginDisabled(!model.WhyNotEditable().empty());
    for (size_t i = 0; i < warps.size() && !changed; ++i) {
        const auto& w = warps[i];
        const bool out = w.from == here;
        ImGui::PushID(static_cast<int>(i));
        ImGui::TextWrapped("%s %s", out ? "to" : "from", (out ? w.to : w.from).c_str());
        ImGui::TextColored(DIM, "%d,%d -> %d,%d", w.fx, w.fy, w.tx, w.ty);
        if (ImGui::SmallButton("Open")) m_MapToOpen = out ? w.to : w.from;
        ImGui::SameLine();
        if (ImGui::SmallButton("Remove")) changed = model.RemoveWarp(w);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Also removes the way back. The doors (990) stay.");
        ImGui::PopID();
    }
    ImGui::EndDisabled();
    return changed;
}

bool MapEditPanel::Keys(MapViewerModel& model) {
    const ImGuiIO& io = ImGui::GetIO();
    if (io.WantTextInput || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup)) return false;
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        m_Stroke.clear();
        m_Grab = {-1, -1};
        m_Selected = {-1, -1};
        model.CancelWarp();
        m_NewPerson = nullptr;
        m_Tool = Tool::SELECT;
    }
    if (!m_Stroke.empty()) return false;
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Z)) return io.KeyShift ? model.Redo() : model.Undo();
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Y)) return model.Redo();
    if (ImGui::IsKeyPressed(ImGuiKey_Delete, false) && m_Tool == Tool::SELECT && m_Selected.x >= 0 && m_Grab.x < 0) {
        const int id = MapGrid::CellAt(model.CurrentScene().props, m_Selected.x, m_Selected.y, -1);
        return model.Do(WithNote(model, MapEditor::Delete(model.CurrentScene(), model.Catalog(), m_Selected.x, m_Selected.y, m_WithWalls),
                                 id, m_Selected, true));
    }
    return false;
}

// What an NPC is, read-only: their entry in a few lines, where they stand, and what is wrong with it.
void MapEditPanel::DrawPerson(MapViewerModel& model, int id, glm::ivec2 cell) {
    if (m_InspectedId != id || m_InspectedGeneration != model.Generation()) {
        m_InspectedId = id;
        m_InspectedGeneration = model.Generation();
        m_Summary = NpcEditor::Summary(nlohmann::json::parse(model.NpcEntry(id).dump()));
        m_Warnings = model.NpcWarnings(id);
    }
    for (const auto& [what, value] : m_Summary) {
        ImGui::TextColored(DIM, "%s:", what.c_str());
        const bool beside = ImGui::GetItemRectSize().x < ImGui::GetContentRegionAvail().x * 0.45f;
        if (beside) ImGui::SameLine();   // else under it, or the value would wrap a letter a line
        else ImGui::Indent();
        ImGui::TextWrapped("%s", value.c_str());
        if (!beside) ImGui::Unindent();
    }
    const auto elsewhere = model.PlacesOf(id, cell);
    if (elsewhere.empty()) {
        ImGui::TextColored(DIM, "Stands only here.");
    } else {
        std::string places;
        for (const auto& p : elsewhere) places += "\n  " + p;
        ImGui::TextWrapped("Stands in %d places; also:%s", static_cast<int>(elsewhere.size()) + 1, places.c_str());
    }
    ImGui::PushStyleColor(ImGuiCol_Text, YELLOW);
    for (const auto& w : m_Warnings) ImGui::TextWrapped("%s", w.c_str());
    ImGui::PopStyleColor();
    if (m_Game && ImGui::Button("Edit this person...", ImVec2(-1, 0))) m_PersonWindow.Open(id);
    ImGui::Spacing();
}

MapEdit MapEditPanel::WithNote(const MapViewerModel& model, MapEdit edit, int id, glm::ivec2 cell, bool deleting) {
    const CatalogEntry* e = model.Catalog().Find(id, false);
    if (edit.cells.empty() || !e || e->kind != EntryKind::NPC) return edit;
    edit.message += MapEditor::NpcNote(e, model.PlacesOf(id, cell), deleting);
    return edit;
}

bool MapEditPanel::Press(MapViewerModel& model, glm::ivec2 cell) {
    if (m_Tool == Tool::SELECT) {
        m_Clicked = cell;
        const auto there = MapEditor::Pick(model.CurrentScene(), cell.x, cell.y);
        // On what is selected: it may be dragged; if it isn't, the click selects the one behind it.
        m_Cycle = std::find(there.begin(), there.end(), m_Selected) != there.end();
        if (!m_Cycle) Select(model, cell);
        m_Grab = m_Selected.x >= 0 ? cell : glm::ivec2(-1, -1);
        m_MoveTo = m_Selected;
    } else if (m_Tool == Tool::WARP) {
        return model.WarpFrom().map.empty() ? model.StartWarp(cell) : model.FinishWarp(cell, m_BothWays);
    } else if (m_Tool == Tool::WALLS) {
        m_Stroke = {cell};
    } else if (m_Tool == Tool::GROUND) {
        const Scene& scene = model.CurrentScene();
        if (ImGui::GetIO().KeyAlt) {
            if (cell.x >= 0 && cell.y >= 0 && cell.x < scene.w && cell.y < scene.h)
                HoldTile(MapGrid::CellAt(scene.ground, cell.x, cell.y, MapEditor::NO_TILE));
        } else if (m_Tile == NOTHING) {
            model.statusLine = "choose a tile in the list first";
        } else if (m_Fill && cell.x >= 0 && cell.y >= 0 && cell.x < scene.w && cell.y < scene.h) {
            return model.Do(MapEditor::PaintGround(scene, model.Catalog(), m_Tile, MapEditor::SameGround(scene, cell.x, cell.y)));
        } else {
            m_Stroke = {cell};
        }
    } else if (!m_NewPerson.is_null()) {
        int id = 0;
        if (!model.PlacePerson(m_NewPerson, cell, &id)) return true;   // the files were read again
        m_NewPerson = nullptr;
        Hold(id);
        return true;
    } else if (m_Prop == 0) {
        model.statusLine = "choose a prop in the list first";
    } else if (const CatalogEntry* e = model.Catalog().Find(m_Prop, false); m_LikeThis && e && e->kind == EntryKind::NPC) {
        if (std::string(m_LikeName).find_first_not_of(' ') == std::string::npos) {
            model.statusLine = "give the new person a name first";
            return false;
        }
        int id = 0;
        if (!model.PlacePerson(NpcEditor::LikeThis(model.NpcEntry(m_Prop), m_LikeName), cell, &id)) return true;
        m_LikeThis = false;
        m_LikeName[0] = '\0';
        Hold(id);
        return true;
    } else {
        return model.Do(WithNote(model, MapEditor::Place(model.CurrentScene(), model.Catalog(), m_Prop, cell.x, cell.y), m_Prop, cell, false));
    }
    return false;
}

void MapEditPanel::Drag(glm::ivec2 cell) {
    if (m_Grab.x >= 0) {   // the selection follows the mouse, by whole cells
        m_MoveTo = m_Selected + (cell - m_Grab);
        return;
    }
    if (m_Stroke.empty() || cell == m_Stroke.back()) return;
    // A fast mouse skips cells: fill in the line between.
    const glm::ivec2 from = m_Stroke.back(), step = cell - from;
    const int n = std::max(std::abs(step.x), std::abs(step.y));
    for (int i = 1; i <= n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(n);
        m_Stroke.push_back(from + glm::ivec2(std::lround(static_cast<float>(step.x) * t), std::lround(static_cast<float>(step.y) * t)));
    }
}

bool MapEditPanel::Release(MapViewerModel& model) {
    if (m_Grab.x >= 0) {
        m_Grab = {-1, -1};
        if (m_MoveTo == m_Selected) {   // a click, not a drag
            if (m_Cycle) Select(model, m_Clicked);
            return false;
        }
        const bool moved = model.Do(MapEditor::Move(model.CurrentScene(), model.Catalog(), m_Selected, m_MoveTo, m_WithWalls));
        if (moved) m_Selected = m_Clicked = m_MoveTo;
        return moved;
    }
    if (m_Stroke.empty()) return false;
    const MapEdit edit = m_Tool == Tool::GROUND
                             ? MapEditor::PaintGround(model.CurrentScene(), model.Catalog(), m_Tile, m_Stroke, model.NamedBy())
                             : MapEditor::PaintWalls(model.CurrentScene(), m_Stroke);
    m_Stroke.clear();
    return model.Do(edit);
}

void MapEditPanel::Select(const MapViewerModel& model, glm::ivec2 cell) {
    m_Selected = MapEditor::PickNext(model.CurrentScene(), cell.x, cell.y, m_Selected);
}

void MapEditPanel::Hold(int prop) {
    m_Prop = prop;
    m_NewPerson = nullptr;
    m_Tool = Tool::PLACE;
}

void MapEditPanel::HoldTile(int tile) {
    m_Tile = tile;
    m_Tool = Tool::GROUND;
}

void MapEditPanel::Shift(glm::ivec2 by) {
    for (glm::ivec2* cell : {&m_Selected, &m_Clicked})
        if (cell->x >= 0) *cell += by;
}

void MapEditPanel::NewMap() {
    m_Selected = m_Clicked = m_Grab = {-1, -1};
    m_Stroke.clear();
}

ViewerTexture MapEditPanel::Art(MapViewerModel& model, int id, bool ground) {
    const CatalogEntry* e = model.Catalog().Find(id, ground);
    if (!e) return {};
    auto it = m_Art.find({ground, id});
    if (it == m_Art.end()) it = m_Art.emplace(std::pair{ground, id}, ViewerTexture::Make(model.Art(*e))).first;
    return it->second;
}

void MapEditPanel::ForgetTextures() {
    for (auto* textures : {&m_Thumbnails, &m_Art}) {
        for (auto& [key, texture] : *textures) texture.Free();
        textures->clear();
    }
    m_Forms.ForgetTextures();
}
