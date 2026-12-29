#include "MapEditPanel.hpp"

#include "ContentTools.hpp"
#include "GameConfig.hpp"
#include "ToolWindow.hpp"
#include "pch.hpp"   // ImGui

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <set>

namespace {

constexpr int THUMBNAIL = 40;
const ImVec4 RED(1.0f, 0.45f, 0.4f, 1.0f), DIM(0.65f, 0.65f, 0.65f, 1.0f), YELLOW(1.0f, 0.85f, 0.4f, 1.0f);

ImTextureID ImGuiTexture(unsigned int id) { return reinterpret_cast<ImTextureID>(static_cast<intptr_t>(id)); }

bool Contains(const std::vector<glm::ivec2>& cells, glm::ivec2 cell) {
    return std::find(cells.begin(), cells.end(), cell) != cells.end();
}

// ImGui's key for a key of EditorKeys::Table().
ImGuiKey KeyNamed(const std::string& name) {
    if (name.size() == 1 && name[0] >= 'A' && name[0] <= 'Z') return static_cast<ImGuiKey>(ImGuiKey_A + (name[0] - 'A'));
    if (name == "Left") return ImGuiKey_LeftArrow;
    if (name == "Right") return ImGuiKey_RightArrow;
    if (name == "Up") return ImGuiKey_UpArrow;
    if (name == "Down") return ImGuiKey_DownArrow;
    if (name == "Delete") return ImGuiKey_Delete;
    if (name == "Escape") return ImGuiKey_Escape;
    return ImGuiKey_None;
}

// "6 things and 2 walls"
std::string Things(size_t things, size_t walls) {
    auto count = [](size_t n, const char* what) { return std::to_string(n) + " " + what + (n == 1 ? "" : "s"); };
    if (things == 0) return count(walls, "wall");
    return count(things, "thing") + (walls ? " and " + count(walls, "wall") : "");
}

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
    using EditorKeys::Action;
    auto tool = [&](const char* label, Tool value, Action key, const char* help) {
        next(ToolWindow::CheckWidth(label));
        if (ImGui::RadioButton(label, m_Tool == value)) SetTool(value);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s (key: %s)", help, EditorKeys::KeyOf(key).c_str());
    };
    tool("Ground", Tool::GROUND, Action::GROUND_TOOL, "Choose a floor tile in the palette, then drag over cells");
    tool("Select", Tool::SELECT, Action::SELECT_TOOL,
         "Click a prop, NPC or item; click again for the one behind it; drag it to move it.\n"
         "Drag over the floor (or Shift+drag) to select a rectangle");
    tool("Place", Tool::PLACE, Action::PLACE_TOOL, "Choose a prop, NPC or item in the palette, then click cells");
    tool("Walls", Tool::WALLS, Action::WALLS_TOOL,
         model.simple ? "Drag over empty cells so the player can't walk there; start on a wall to take walls away"
                      : "Drag to block empty cells (999); start on a wall to remove walls");
    tool("Warp", Tool::WARP, Action::WARP_TOOL, "Click a door, open the other map, click the door it leads to");
    tool("Zones", Tool::ZONE, Action::ZONES_TOOL,
         "Drag over cells to make a zone: an area that triggers can wait for (ZoneEntered).\n"
         "Click a zone to select it; drag its edges or corners to resize it, its inside to move it");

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
    const std::string saved = model.simple ? std::string("every change is saved as you make it")
                                           : "every change is saved in " + (m_Tool == Tool::ZONE ? model.Root() + "/data/zones.json"
                                                                                               : model.LayerCsv(m_Tool == Tool::GROUND));
    next(ImGui::CalcTextSize(saved.c_str()).x, 16);
    ImGui::TextColored(DIM, "%s", saved.c_str());
    return changed;
}

void MapEditPanel::DrawList(MapViewerModel& model) {
    using MapEditor::PaletteTab;
    std::optional<PaletteTab> wanted;   // the tab of what was taken in hand elsewhere: a key, a drop, the toolbar
    if (m_FollowHeld) {
        if (m_Tool == Tool::GROUND) wanted = PaletteTab::TILES;
        else if (const CatalogEntry* e = model.Catalog().Find(m_Prop, false); m_Tool == Tool::PLACE && e)
            wanted = MapEditor::TabOf(*e);
        m_FollowHeld = false;
    }
    if (!ImGui::BeginTabBar("palette")) return;
    for (PaletteTab tab : {PaletteTab::PEOPLE, PaletteTab::PROPS, PaletteTab::ITEMS, PaletteTab::TILES}) {
        if (!ImGui::BeginTabItem(MapEditor::TabName(tab), nullptr, wanted == tab ? ImGuiTabItemFlags_SetSelected : 0)) continue;
        DrawTab(model, tab);
        ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
}

void MapEditPanel::DrawTab(MapViewerModel& model, MapEditor::PaletteTab tab) {
    using MapEditor::PaletteTab;
    const bool ground = tab == PaletteTab::TILES;
    ImGui::BeginDisabled(!model.WhyNotEditable().empty());
    if (tab == PaletteTab::PEOPLE && ImGui::Button("+ New person...", ImVec2(-1, 0))) m_Forms.OpenPerson(model);
    if (tab == PaletteTab::PEOPLE && ImGui::Button("Import pictures...", ImVec2(-1, 0))) m_Forms.OpenImport(model, {});
    if (tab == PaletteTab::PEOPLE && ImGui::IsItemHovered())
        ImGui::SetTooltip("Make a new look for people from PNG pictures (you can also drop them on the window)");
    if ((tab == PaletteTab::PROPS || ground) && ImGui::Button(ground ? "+ New tile..." : "+ New prop...", ImVec2(-1, 0))) {
        AssetForm form;
        form.ground = ground;
        if (ground) form.kind = AssetForm::FLAT;
        m_Forms.OpenAsset(model, form);
    }
    ImGui::EndDisabled();
    if (tab == PaletteTab::ITEMS) {
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(DIM, "Things the player picks up. They are written in items.json.");
        ImGui::PopTextWrapPos();
    }
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##search", "search: name or id", m_Search, sizeof(m_Search));
    const auto entries = MapEditor::Palette(model.Catalog(), tab, m_Search);
    if (entries.empty()) ImGui::TextColored(DIM, "nothing here matches");
    if (ground && ImGui::Selectable("no tile (removes it)", m_Tile == MapEditor::NO_TILE)) HoldTile(MapEditor::NO_TILE);
    ImGui::BeginChild("entries");
    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImGuiListClipper clipper;   // pictures are only made for the rows that are seen
    clipper.Begin(static_cast<int>(entries.size()), THUMBNAIL + 6.0f);
    while (clipper.Step())
        for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
            const CatalogEntry& e = *entries[i];
            ImGui::PushID(e.id);
            const ImVec2 at = ImGui::GetCursorScreenPos();
            const ImVec2 spacing = ImGui::GetStyle().ItemSpacing;
            const bool held = ground ? m_Tile == e.id : m_Tool == Tool::PLACE && m_Prop == e.id && !Pasting();
            const std::string name = MapEditor::DisplayName(e);
            if (ImGui::Selectable("##entry", held, 0, ImVec2(0, THUMBNAIL + 6.0f - spacing.y))) {
                ground ? HoldTile(e.id) : Hold(e.id);
                m_FollowHeld = false;   // its tab is in front already
            }
            if (ImGui::BeginDragDropSource()) {   // onto the map
                const int payload[2] = {e.id, ground ? 1 : 0};
                ImGui::SetDragDropPayload(DRAG_TYPE, payload, sizeof(payload));
                ImGui::Text("%s", name.c_str());
                ImGui::TextColored(DIM, "drop it on a cell of the map");
                ImGui::EndDragDropSource();
            } else if (ImGui::IsItemHovered()) {
                const std::string id = model.simple ? "" : " (" + std::to_string(e.id) + ")";
                ImGui::SetTooltip("%s%s\n%s\nClick it, then click cells; or drag it onto the map.", name.c_str(), id.c_str(),
                                  e.walkable ? "can be walked on" : ground ? "blocks the player" : "solid: blocks the cell it stands in");
            }
            auto it = m_Thumbnails.find({ground, e.id});
            if (it == m_Thumbnails.end()) it = m_Thumbnails.emplace(std::pair{ground, e.id}, ViewerTexture::Make(model.Thumbnail(e, THUMBNAIL))).first;
            draw->AddImage(ImGuiTexture(it->second.id), ImVec2(at.x + 2, at.y), ImVec2(at.x + 2 + THUMBNAIL, at.y + THUMBNAIL));
            draw->AddText(ImVec2(at.x + THUMBNAIL + 10, at.y + 3), IM_COL32_WHITE, name.c_str());
            // The id, dimmed; what a person says first; whether a tile blocks.
            std::string detail = model.simple ? "" : std::to_string(e.id);
            if (ground && !e.walkable) detail += detail.empty() ? "blocks" : "  blocks";
            if (e.kind == EntryKind::NPC && !e.opening.empty()) detail += (detail.empty() ? "\"" : "  \"") + e.opening + "\"";
            draw->AddText(ImVec2(at.x + THUMBNAIL + 10, at.y + 20), IM_COL32(150, 150, 150, 255), detail.c_str());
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
    if (Pasting()) {
        size_t walls = 0;
        for (const auto& c : m_Clip.cells) walls += c.id == GameConfig::PROP_INVISIBLE_WALL ? 1 : 0;
        ImGui::TextWrapped("In hand: what was copied, %s in %d x %d cells.\n\nClick where its top-left corner goes; "
                           "the red ones can't go there. Esc puts it away.",
                           Things(m_Clip.cells.size() - walls, walls).c_str(), m_Clip.w, m_Clip.h);
        return false;
    }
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
    if (m_Tool == Tool::ZONE) return DrawZones(model);
    if (m_Tool == Tool::WALLS) {
        ImGui::TextWrapped("Drag over empty cells to block them.\n\nStart on a wall to remove walls.");
        return false;
    }
    if (!m_Group.empty()) return DrawGroup(model);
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
    const CatalogEntry* named = catalog.Find(art.id, false);
    ImGui::TextWrapped("%s", model.simple && named ? MapEditor::DisplayName(*named).c_str() : MapEditor::Name(catalog, art.id).c_str());
    ImGui::TextColored(DIM, model.simple ? "at %d,%d" : "id in cell %d,%d", m_Selected.x, m_Selected.y);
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
    if (done == MapForms::Done::PICTURES || done == MapForms::Done::GAME) return true;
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
    using EditorKeys::Action;
    for (const auto& s : EditorKeys::Table()) {
        const ImGuiKey key = KeyNamed(s.key);
        // Undo, redo and the arrows repeat while held; the rest once a press.
        const bool repeat = s.action == Action::UNDO || s.action == Action::REDO || s.action == Action::NUDGE_LEFT ||
                            s.action == Action::NUDGE_RIGHT || s.action == Action::NUDGE_UP || s.action == Action::NUDGE_DOWN;
        if (key != ImGuiKey_None && s.ctrl == io.KeyCtrl && s.shift == io.KeyShift && ImGui::IsKeyPressed(key, repeat))
            return Act(model, s.action);
    }
    return false;
}

bool MapEditPanel::Act(MapViewerModel& model, EditorKeys::Action action) {
    using EditorKeys::Action;
    const bool busy = !m_Stroke.empty() || m_Grab.x >= 0 || m_GroupGrab.x >= 0 || m_Rubber || m_ZoneDrawing ||
                      m_ZoneGrip != ZoneEditor::NONE;   // the mouse is at work
    if (action == Action::PUT_AWAY) {
        m_Stroke.clear();
        m_Grab = m_GroupGrab = {-1, -1};
        m_Rubber = m_ZoneDrawing = false;
        m_ZoneGrip = ZoneEditor::NONE;
        m_Zone.clear();
        m_Selected = {-1, -1};
        ForgetGroup();
        model.CancelWarp();
        m_NewPerson = nullptr;
        m_Pasting = false;
        m_Tool = Tool::SELECT;
        return false;
    }
    if (busy) return false;
    if (m_Tool == Tool::ZONE && (action == Action::REMOVE || action == Action::FRAME || action == Action::NUDGE_LEFT ||
                                 action == Action::NUDGE_RIGHT || action == Action::NUDGE_UP || action == Action::NUDGE_DOWN))
        return ActOnZone(model, action);
    const Scene& scene = model.CurrentScene();
    switch (action) {
    case Action::SELECT_TOOL: SetTool(Tool::SELECT); return false;
    case Action::PLACE_TOOL: SetTool(Tool::PLACE); return false;
    case Action::GROUND_TOOL: SetTool(Tool::GROUND); return false;
    case Action::WALLS_TOOL: SetTool(Tool::WALLS); return false;
    case Action::WARP_TOOL: SetTool(Tool::WARP); return false;
    case Action::ZONES_TOOL: SetTool(Tool::ZONE); return false;
    case Action::UNDO: return model.Undo();
    case Action::REDO: return model.Redo();
    case Action::COPY: {
        const auto cells = SelectedCells();
        if (cells.empty()) {
            model.statusLine = "select something to copy first";
            return false;
        }
        m_Clip = MapEditor::Copy(scene, cells, m_WithWalls);
        size_t walls = 0;
        for (const auto& c : m_Clip.cells) walls += c.id == GameConfig::PROP_INVISIBLE_WALL ? 1 : 0;
        model.statusLine = "copied " + Things(m_Clip.cells.size() - walls, walls) + ": " + EditorKeys::KeyOf(Action::PASTE) +
                           " takes them in hand, and a click puts them down";
        return false;
    }
    case Action::PASTE:
        if (m_Clip.Empty()) {
            model.statusLine = "nothing was copied: select something and press " + EditorKeys::KeyOf(Action::COPY);
            return false;
        }
        m_Tool = Tool::PLACE;
        m_Pasting = true;
        m_NewPerson = nullptr;
        model.statusLine = "click where the top-left corner of what was copied goes; Esc puts it away";
        return false;
    case Action::REMOVE: return DeleteSelected(model);
    case Action::FRAME: {
        glm::ivec2 low(0, 0), high(scene.w - 1, scene.h - 1);   // nothing selected: the whole map
        bool first = true;
        for (const auto& cell : SelectedCells())   // with all of their art
            for (const auto& c : MapEditor::FootprintIn(scene, cell.x, cell.y).cells) {
                low = first ? c : glm::min(low, c);
                high = first ? c : glm::max(high, c);
                first = false;
            }
        m_Frame = std::pair{low, high};
        return false;
    }
    case Action::NUDGE_LEFT: return Nudge(model, {-1, 0});
    case Action::NUDGE_RIGHT: return Nudge(model, {1, 0});
    case Action::NUDGE_UP: return Nudge(model, {0, -1});
    case Action::NUDGE_DOWN: return Nudge(model, {0, 1});
    default: return false;
    }
}

void MapEditPanel::SetTool(Tool tool) {
    m_Tool = tool;
    if (tool != Tool::PLACE) m_Pasting = false;
    m_FollowHeld = true;   // the palette shows the tab of what the tool uses
}

bool MapEditPanel::Nudge(MapViewerModel& model, glm::ivec2 by) {
    if (m_Tool != Tool::SELECT) return false;
    const Scene& scene = model.CurrentScene();
    if (!m_Group.empty()) {
        if (!model.Do(MapEditor::MoveMany(scene, model.Catalog(), m_Group, by, m_WithWalls))) return false;   // the status says why
        ShiftGroup(by);
        return true;
    }
    if (m_Selected.x < 0) return false;
    if (!model.Do(MapEditor::Move(scene, model.Catalog(), m_Selected, m_Selected + by, m_WithWalls))) return false;
    m_Selected += by;
    m_Clicked = m_Selected;
    return true;
}

bool MapEditPanel::DeleteSelected(MapViewerModel& model) {
    if (m_Tool != Tool::SELECT) return false;
    const Scene& scene = model.CurrentScene();
    if (!m_Group.empty()) {
        MapEdit edit = MapEditor::DeleteMany(scene, model.Catalog(), m_Group, m_WithWalls);
        if (!edit.cells.empty()) edit.message += GoneNote(model, m_Group);
        if (!model.Do(edit)) return false;
        ForgetGroup();
        return true;
    }
    if (m_Selected.x < 0) return false;
    const int id = MapGrid::CellAt(scene.props, m_Selected.x, m_Selected.y, -1);
    return model.Do(WithNote(model, MapEditor::Delete(scene, model.Catalog(), m_Selected.x, m_Selected.y, m_WithWalls), id, m_Selected, true));
}

std::string MapEditPanel::GoneNote(const MapViewerModel& model, const std::vector<glm::ivec2>& cells) {
    const Scene& scene = model.CurrentScene();
    std::set<int> people;
    for (const auto& c : cells) {
        const int id = MapGrid::CellAt(scene.props, c.x, c.y, -1);
        const CatalogEntry* e = model.Catalog().Find(id, false);
        if (e && e->kind == EntryKind::NPC) people.insert(id);
    }
    std::vector<std::string> gone;
    for (int id : people) {
        bool elsewhere = false;   // a place that isn't being emptied
        for (const auto& place : model.PlacesOf(id, {-1, -1})) {
            bool deleted = false;
            for (const auto& c : cells)
                deleted |= place == scene.map + " " + std::to_string(c.x) + "," + std::to_string(c.y);
            elsewhere |= !deleted;
        }
        if (!elsewhere) gone.push_back(MapEditor::Name(model.Catalog(), id));
    }
    if (gone.empty()) return "";
    std::string names;
    for (size_t i = 0; i < gone.size(); ++i) names += (i == 0 ? "" : i + 1 == gone.size() ? " and " : ", ") + gone[i];
    return "; " + names + " stood nowhere else: gone from the game (Ctrl+Z puts them back)";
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
        const bool shift = ImGui::GetIO().KeyShift;
        // On one of a rectangle's things: they are dragged together (a click selects that one alone).
        if (!shift && std::any_of(there.begin(), there.end(), [&](glm::ivec2 c) { return Contains(m_Group, c); })) {
            m_GroupGrab = cell;
            m_GroupBy = {0, 0};
            return false;
        }
        ForgetGroup();
        if (shift || there.empty()) {   // the floor, or Shift: a rectangle
            m_Selected = {-1, -1};
            m_Rubber = true;
            m_RectA = m_RectB = cell;
            return false;
        }
        // On what is selected: it may be dragged; if it isn't, the click selects the one behind it.
        m_Cycle = std::find(there.begin(), there.end(), m_Selected) != there.end();
        if (!m_Cycle) Select(model, cell);
        m_Grab = m_Selected.x >= 0 ? cell : glm::ivec2(-1, -1);
        m_MoveTo = m_Selected;
    } else if (m_Tool == Tool::WARP) {
        return model.WarpFrom().map.empty() ? model.StartWarp(cell) : model.FinishWarp(cell, m_BothWays);
    } else if (m_Tool == Tool::ZONE) {
        return PressZone(model, cell);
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
    } else if (Pasting()) {
        return model.Do(MapEditor::Stamp(model.CurrentScene(), model.Catalog(), m_Clip, cell));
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
    if (m_ZoneDrawing) {
        m_ZoneB = cell;
        return;
    }
    if (m_ZoneGrip != ZoneEditor::NONE) {
        m_ZoneTo = at;
        return;
    }
    if (m_Rubber) {
        m_RectB = cell;
        return;
    }
    if (m_GroupGrab.x >= 0) {
        m_GroupBy = cell - m_GroupGrab;
        return;
    }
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
    if (m_ZoneDrawing || m_ZoneGrip != ZoneEditor::NONE) return ReleaseZone(model);
    if (m_Rubber) {
        m_Rubber = false;
        SelectRect(model, m_RectA, m_RectB);
        return false;
    }
    if (m_GroupGrab.x >= 0) {
        const glm::ivec2 by = m_GroupBy;
        m_GroupGrab = {-1, -1};
        m_GroupBy = {0, 0};
        if (by == glm::ivec2(0, 0)) {   // a click: that one alone
            ForgetGroup();
            Select(model, m_Clicked);
            return false;
        }
        if (!model.Do(MapEditor::MoveMany(model.CurrentScene(), model.Catalog(), m_Group, by, m_WithWalls))) return false;
        ShiftGroup(by);
        return true;
    }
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

void MapEditPanel::SelectRect(const MapViewerModel& model, glm::ivec2 a, glm::ivec2 b) {
    const Scene& scene = model.CurrentScene();
    const auto cells = MapEditor::InRect(scene, a, b);
    ForgetGroup();
    m_Selected = {-1, -1};
    if (cells.size() == 1) m_Selected = m_Clicked = cells[0];
    if (cells.size() < 2) return;
    m_Group = cells;
    m_RectA = glm::max(glm::min(a, b), glm::ivec2(0, 0));
    m_RectB = glm::min(glm::max(a, b), glm::ivec2(scene.w - 1, scene.h - 1));
}

std::vector<glm::ivec2> MapEditPanel::SelectedCells() const {
    if (!m_Group.empty()) return m_Group;
    if (m_Selected.x >= 0) return {m_Selected};
    return {};
}

bool MapEditPanel::Rect(glm::ivec2& low, glm::ivec2& high) const {
    if (m_Rubber) {
        low = glm::min(m_RectA, m_RectB);
        high = glm::max(m_RectA, m_RectB);
        return true;
    }
    if (m_Group.empty() || m_RectA.x < 0) return false;
    low = m_RectA + m_GroupBy;
    high = m_RectB + m_GroupBy;
    return true;
}

std::optional<std::pair<glm::ivec2, glm::ivec2>> MapEditPanel::TakeFrame() {
    auto frame = m_Frame;
    m_Frame.reset();
    return frame;
}

bool MapEditPanel::Drop(MapViewerModel& model, int id, bool ground, glm::ivec2 cell) {
    if (ground) {
        HoldTile(id);
        return model.Do(MapEditor::PaintGround(model.CurrentScene(), model.Catalog(), id, {cell}, model.NamedBy()));
    }
    Hold(id);
    return model.Do(WithNote(model, MapEditor::Place(model.CurrentScene(), model.Catalog(), id, cell.x, cell.y), id, cell, false));
}

void MapEditPanel::Prune(const MapViewerModel& model) {
    if (m_Group.empty() || m_GroupGrab.x >= 0) return;
    const Scene& scene = model.CurrentScene();
    m_Group.erase(std::remove_if(m_Group.begin(), m_Group.end(),
                                 [&](glm::ivec2 c) { return MapGrid::CellAt(scene.props, c.x, c.y, -1) <= 0; }),
                  m_Group.end());
    if (m_Group.size() >= 2) return;
    if (m_Group.size() == 1) m_Selected = m_Group[0];
    ForgetGroup();
}

void MapEditPanel::ShiftGroup(glm::ivec2 by) {
    for (auto& c : m_Group) c += by;
    if (m_RectA.x >= 0) {
        m_RectA += by;
        m_RectB += by;
    }
}

void MapEditPanel::ForgetGroup() {
    m_Group.clear();
    m_RectA = m_RectB = {-1, -1};
    m_GroupGrab = {-1, -1};
    m_GroupBy = {0, 0};
}

bool MapEditPanel::DrawGroup(MapViewerModel& model) {
    const Scene& scene = model.CurrentScene();
    const MapCatalog& catalog = model.Catalog();
    ImGui::Text("%d things selected", static_cast<int>(m_Group.size()));
    if (m_RectA.x >= 0) ImGui::TextColored(DIM, "in the rectangle %d,%d to %d,%d", m_RectA.x, m_RectA.y, m_RectB.x, m_RectB.y);
    // How many of each, by name, a line a kind.
    std::map<MapEditor::PaletteTab, std::map<std::string, int>> kinds;
    int walls = 0;
    for (const auto& c : m_Group) {
        const int id = MapGrid::CellAt(scene.props, c.x, c.y, -1);
        const CatalogEntry* e = catalog.Find(id, false);
        if (id == GameConfig::PROP_INVISIBLE_WALL) ++walls;
        else if (e) ++kinds[MapEditor::TabOf(*e)][MapEditor::DisplayName(*e)];
        else ++kinds[MapEditor::PaletteTab::PROPS][std::to_string(id) + " (unknown id)"];
    }
    ImGui::Spacing();
    ImGui::PushTextWrapPos(0);
    for (const auto& [tab, names] : kinds) {
        std::string line;
        for (const auto& [name, n] : names) line += (line.empty() ? "" : ", ") + (n > 1 ? std::to_string(n) + " " : "") + name;
        ImGui::TextColored(DIM, "%s:", MapEditor::TabName(tab));
        ImGui::SameLine();
        ImGui::TextUnformatted(line.c_str());
    }
    if (walls > 0) ImGui::TextColored(DIM, "Walls: %d", walls);
    ImGui::Spacing();
    using EditorKeys::Action;
    ImGui::TextColored(DIM, "Drag one of them to move them all, or use the arrow keys. %s copies them, %s shows them all.",
                       EditorKeys::KeyOf(Action::COPY).c_str(), EditorKeys::KeyOf(Action::FRAME).c_str());
    ImGui::PopTextWrapPos();
    ImGui::Spacing();
    bool changed = false;
    ImGui::BeginDisabled(!model.WhyNotEditable().empty());
    if (ImGui::Button("Delete them")) changed = DeleteSelected(model);
    ImGui::SameLine();
    if (ImGui::Button("Copy")) Act(model, Action::COPY);
    ImGui::EndDisabled();
    if (!changed && !MapEditor::OwnWalls(scene, m_Group).empty()) ImGui::Checkbox("with their own walls", &m_WithWalls);
    return changed;
}

void MapEditPanel::Hold(int prop) {
    m_Prop = prop;
    m_NewPerson = nullptr;
    m_Pasting = false;
    m_Tool = Tool::PLACE;
    m_FollowHeld = true;
}

void MapEditPanel::HoldTile(int tile) {
    m_Tile = tile;
    m_Pasting = false;
    m_Tool = Tool::GROUND;
    m_FollowHeld = true;
}

void MapEditPanel::Shift(glm::ivec2 by) {
    for (glm::ivec2* cell : {&m_Selected, &m_Clicked})
        if (cell->x >= 0) *cell += by;
    ShiftGroup(by);
}

void MapEditPanel::NewMap() {
    m_Selected = m_Clicked = m_Grab = {-1, -1};
    m_Stroke.clear();
    m_Rubber = m_ZoneDrawing = false;
    m_ZoneGrip = ZoneEditor::NONE;
    m_Zone.clear();
    ForgetGroup();   // what was copied stays: it can go into another map
}

// ---- The Zones tool ----

void MapEditPanel::SelectZone(const std::string& id) {
    m_Zone = id;
    m_ZoneGrip = ZoneEditor::NONE;
}

bool MapEditPanel::SelectZoneAt(const MapViewerModel& model, glm::ivec2 cell) {
    const Zone* z = ZoneEditor::At(model.CurrentScene().zones, model.CurrentScene().map, cell);
    SelectZone(z ? z->id : "");
    return z != nullptr;
}

const Zone* MapEditPanel::FindZone(const MapViewerModel& model) const {
    if (m_Zone.empty()) return nullptr;
    for (const auto& z : model.CurrentScene().zones)
        if (z.id == m_Zone) return &z;
    return nullptr;
}

bool MapEditPanel::ZoneDrag(const MapViewerModel& model, Zone& zone, bool& drawing) const {
    drawing = m_ZoneDrawing;
    if (m_ZoneDrawing) {
        const Scene& s = model.CurrentScene();
        const glm::ivec2 low(0, 0), high(s.w - 1, s.h - 1);
        zone = ZoneEditor::Spanning("", s.map, glm::clamp(m_ZoneA, low, high), glm::clamp(m_ZoneB, low, high));
        return true;
    }
    const Zone* z = FindZone(model);
    if (m_ZoneGrip == ZoneEditor::NONE || !z) return false;
    zone = ZoneEditor::Dragged(*z, m_ZoneGrip, m_ZoneFrom, m_ZoneTo);
    return true;
}

const std::vector<std::string>& MapEditPanel::SelectedZoneUsers(MapViewerModel& model) {
    if (m_ZoneInfoOf != m_Zone || m_ZoneInfoGeneration != model.Generation()) {
        m_ZoneInfoOf = m_Zone;
        m_ZoneInfoGeneration = model.Generation();
        m_AllZones = model.AllZones();
        m_ZoneUsers = m_Zone.empty() ? std::vector<std::string>{} : model.ZoneUsers(m_Zone);
    }
    return m_ZoneUsers;
}

bool MapEditPanel::PressZone(MapViewerModel& model, glm::ivec2 cell) {
    const Scene& scene = model.CurrentScene();
    // The selected zone's edges reach a little outside it: those first.
    const Zone* z = FindZone(model);
    int grip = z ? ZoneEditor::GripAt(*z, at) : ZoneEditor::NONE;
    if (grip == ZoneEditor::NONE && (z = ZoneEditor::At(scene.zones, scene.map, cell)) != nullptr) {   // another zone
        SelectZone(z->id);
        grip = ZoneEditor::GripAt(*z, at);
        if (grip == ZoneEditor::NONE) grip = ZoneEditor::MOVE;   // (`at` is a cell's middle in a screenshot)
    }
    if (z && grip != ZoneEditor::NONE) {
        m_ZoneGrip = grip;
        m_ZoneFrom = m_ZoneTo = at;
        return false;
    }
    if (cell.x < 0 || cell.y < 0 || cell.x >= scene.w || cell.y >= scene.h) return false;
    // The floor: a new zone is dragged out; a click makes one of a cell, or lets the selected one go.
    m_ZoneLetGo = !m_Zone.empty();
    m_Zone.clear();
    m_ZoneDrawing = true;
    m_ZoneA = m_ZoneB = cell;
    return false;
}

bool MapEditPanel::ReleaseZone(MapViewerModel& model) {
    if (m_ZoneDrawing) {
        Zone zone;
        bool drawing = true;
        ZoneDrag(model, zone, drawing);   // (while it is still being drawn)
        m_ZoneDrawing = false;
        if (m_ZoneLetGo && m_ZoneA == m_ZoneB) return false;   // a click on the floor while one was selected
        zone.id = ZoneEditor::FreeId(model.AllZones());
        if (!model.AddZone(zone)) return true;   // the files may have been read again
        SelectZone(zone.id);
        m_FocusZoneName = true;
        model.statusLine += ": type its name in the Inspector";
        return true;
    }
    const Zone* z = FindZone(model);
    const int grip = m_ZoneGrip;
    m_ZoneGrip = ZoneEditor::NONE;
    if (!z) return false;
    const Zone to = ZoneEditor::Dragged(*z, grip, m_ZoneFrom, m_ZoneTo);
    if (to.x == z->x && to.y == z->y && to.w == z->w && to.h == z->h) return false;   // a click
    model.ChangeZone(z->id, to);   // (refused: the status says why)
    return true;
}

bool MapEditPanel::ActOnZone(MapViewerModel& model, EditorKeys::Action action) {
    using EditorKeys::Action;
    const Zone* z = FindZone(model);
    const Scene& scene = model.CurrentScene();
    if (action == Action::FRAME) {
        m_Frame = z ? std::pair{glm::ivec2(z->x, z->y), glm::ivec2(z->x + z->w - 1, z->y + z->h - 1)}
                    : std::pair{glm::ivec2(0, 0), glm::ivec2(scene.w - 1, scene.h - 1)};
        return false;
    }
    if (!z) {
        model.statusLine = "click a zone to select it first";
        return false;
    }
    const std::string id = z->id;
    if (action == Action::REMOVE) {
        if (!model.RemoveZone(id)) return true;
        m_Zone.clear();
        return true;
    }
    Zone to = *z;
    to.x += action == Action::NUDGE_LEFT ? -1 : action == Action::NUDGE_RIGHT ? 1 : 0;
    to.y += action == Action::NUDGE_UP ? -1 : action == Action::NUDGE_DOWN ? 1 : 0;
    model.ChangeZone(id, to);
    return true;
}

bool MapEditPanel::DrawZones(MapViewerModel& model) {
    const Scene& scene = model.CurrentScene();
    const Zone* zone = FindZone(model);
    if (!zone) {
        m_Zone.clear();
        ImGui::TextWrapped("Drag over cells to make a zone: an area of the map that a trigger in triggers.json can wait "
                           "for (on ZoneEntered, when the player stands still in it). Click a zone to select it.");
        if (!scene.zones.empty()) {
            ImGui::SeparatorText("Zones of this map");
            for (const auto& z : scene.zones) {
                ImGui::PushID(z.id.c_str());
                if (ImGui::Selectable((z.id + "  " + std::to_string(z.w) + "x" + std::to_string(z.h) + " at " + std::to_string(z.x) +
                                       "," + std::to_string(z.y)).c_str())) {
                    SelectZone(z.id);
                    m_Frame = std::pair{glm::ivec2(z.x, z.y), glm::ivec2(z.x + z.w - 1, z.y + z.h - 1)};
                }
                ImGui::PopID();
            }
        }
        return false;
    }
    const Zone shown = *zone;   // (the scene is replaced when a change is written)
    if (m_ZoneNameOf != shown.id) {
        std::snprintf(m_ZoneName, sizeof m_ZoneName, "%s", shown.id.c_str());
        m_ZoneNameOf = shown.id;
    }
    SelectedZoneUsers(model);   // (and m_AllZones)
    bool changed = false;
    const bool editable = model.WhyNotEditable().empty();
    ImGui::TextColored(DIM, "zone");
    ImGui::BeginDisabled(!editable);
    if (m_FocusZoneName) {
        ImGui::SetKeyboardFocusHere();
        m_FocusZoneName = false;
    }
    ImGui::SetNextItemWidth(-1);
    const bool enter = ImGui::InputText("##zone name", m_ZoneName, sizeof m_ZoneName, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::EndDisabled();
    const std::string typed = m_ZoneName;
    const std::string problem = typed == shown.id ? "" : ZoneEditor::IdProblem(typed, m_AllZones, shown.id);
    if (!problem.empty()) ImGui::TextColored(RED, "%s", problem.c_str());
    else if (typed != shown.id) ImGui::TextColored(DIM, "Enter renames it, and in every trigger that waits for it");
    if (enter && typed != shown.id && problem.empty() && model.RenameZone(shown.id, typed)) {
        SelectZone(typed);
        m_ZoneNameOf = typed;
        changed = true;
    }
    ImGui::TextWrapped("%d x %d cells at %d,%d", shown.w, shown.h, shown.x, shown.y);
    if (m_ZoneUsers.empty())
        ImGui::TextColored(DIM, "No trigger waits for it yet: in triggers.json, \"on\": \"ZoneEntered\", \"zone\": \"%s\".",
                           shown.id.c_str());
    else
        ImGui::TextWrapped("%s", ZoneEditor::UsedByText(m_ZoneUsers).c_str());
    for (const auto& d : scene.diagnostics)
        if (d.text.rfind("zone \"" + shown.id + "\"", 0) == 0) ImGui::TextColored(d.error ? RED : YELLOW, "%s", d.text.c_str());
    ImGui::Spacing();
    ImGui::TextColored(DIM, "Drag an edge or a corner to resize it, the inside to move it; the arrow keys move it a cell.");
    ImGui::BeginDisabled(!editable);
    if (!changed && ImGui::Button("Delete")) {
        changed = true;
        if (model.RemoveZone(shown.id)) m_Zone.clear();
    }
    ImGui::EndDisabled();
    return changed;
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
