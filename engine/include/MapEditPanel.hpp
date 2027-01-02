#pragma once
// The editing part of the map viewer's window: the tools, the list of props
// and what is selected. The rules are in MapEditor (and ZoneEditor), the files
// in MapViewerModel; this only turns the mouse and the keys into their calls.
#include "EditorKeys.hpp"
#include "MapForms.hpp"
#include "MapViewerModel.hpp"
#include "PersonWindow.hpp"
#include "ViewerTexture.hpp"

namespace ContentTools {
class GameRuleSet;
}

#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

class MapEditPanel {
public:
    enum class Tool { SELECT, PLACE, WALLS, GROUND, WARP, ZONE };

    // All of these return true if the map changed and has to be shown again.
    bool DrawTools(MapViewerModel& model);       // one row
    void DrawList(MapViewerModel& model);        // the palette: a tab each for people, props, items and tiles
    bool DrawSelection(MapViewerModel& model);   // what is selected and its buttons
    void OpenGame(const MapViewerModel& model) { m_Forms.OpenGame(model); }   // the title and menu form
    const std::string& TitleTyped() const { return m_Forms.Title(); }
    bool DrawForms(MapViewerModel& model);       // the open form, if any
    // A map the window has to open (one was made, or a warp leads there): its name, once; "" if none.
    std::string TakeMapToOpen();
    bool LandingOnly() const { return !m_BothWays; }   // the Warp tool's second click is only a landing
    // The keys of EditorKeys::Table(); not while a form is open or text is typed.
    bool Keys(MapViewerModel& model);
    bool Act(MapViewerModel& model, EditorKeys::Action action);   // what a key does
    void SetTool(Tool tool);
    // The left mouse button on the map.
    bool Press(MapViewerModel& model, glm::ivec2 cell);
    void Drag(glm::ivec2 cell);
    bool Release(MapViewerModel& model);

    void Select(const MapViewerModel& model, glm::ivec2 cell);   // the next thing there
    // Selects what the rectangle with corners a and b holds, as dragging it out with Select does:
    // one thing is selected as a click selects it; two or more are a group.
    void SelectRect(const MapViewerModel& model, glm::ivec2 a, glm::ivec2 b);
    // What is selected: the one thing, or a rectangle's; empty if nothing.
    std::vector<glm::ivec2> SelectedCells() const;
    const std::vector<glm::ivec2>& Group() const { return m_Group; }
    // Each frame: the group keeps the cells that still hold something (an undo may have emptied
    // some); one left is selected alone.
    void Prune(const MapViewerModel& model);
    // The rectangle to draw (corners, both in it): one being dragged out, or the group's,
    // where the group would go while it is dragged. False if there is none.
    bool Rect(glm::ivec2& low, glm::ivec2& high) const;
    bool Rubber() const { return m_Rubber; }   // a rectangle is being dragged out
    // While the Select tool drags the group: by how much.
    bool MovingGroup() const { return m_GroupGrab.x >= 0 && m_GroupBy != glm::ivec2(0, 0); }
    glm::ivec2 GroupBy() const { return m_GroupBy; }
    // Ctrl+V's: the Place tool puts down what Ctrl+C took.
    bool Pasting() const { return m_Tool == Tool::PLACE && m_Pasting && !m_Clip.Empty(); }
    const MapEditor::Clip& Clipboard() const { return m_Clip; }
    // The cells F asked to see (both corners in them), once.
    std::optional<std::pair<glm::ivec2, glm::ivec2>> TakeFrame();
    // A palette entry dropped on a cell: placed (a tile painted there) and held for the next clicks.
    bool Drop(MapViewerModel& model, int id, bool ground, glm::ivec2 cell);
    static constexpr const char* DRAG_TYPE = "palette entry";   // its payload: {id, ground}

    void Hold(int prop);                                         // the Place tool with this prop
    void HoldTile(int tile);                                     // the Ground tool with this tile; NO_TILE removes
    Tool CurrentTool() const { return m_Tool; }
    int Prop() const { return m_Prop; }
    int Tile() const { return m_Tile; }
    glm::ivec2 under{-1, -1};   // the cell the mouse is on, set by the window
    glm::vec2 at{-1, -1};       // the mouse on the map in cells (2.5: the middle of cell 2), set by the window

    // ---- The Zones tool ----
    const std::string& SelectedZone() const { return m_Zone; }
    void SelectZone(const std::string& id);
    // The zone at that cell selected, as a click selects it; false if there is none.
    bool SelectZoneAt(const MapViewerModel& model, glm::ivec2 cell);
    // The selected zone as the picture has it; null if none (or it is gone).
    const Zone* FindZone(const MapViewerModel& model) const;
    // While the Zones tool drags: the zone being dragged out, or the selected one where it
    // would go (`drawing` says which). False if it isn't dragging.
    bool ZoneDrag(const MapViewerModel& model, Zone& zone, bool& drawing) const;
    // The triggers that wait for the selected zone, read again when the files change.
    const std::vector<std::string>& SelectedZoneUsers(MapViewerModel& model);
    glm::ivec2 Selected() const { return m_Selected; }
    const std::vector<glm::ivec2>& Stroke() const { return m_Stroke; }
    // While the Select tool drags what is selected: where it was and where it would go.
    bool Moving() const { return m_Grab.x >= 0 && m_MoveTo != m_Selected; }
    glm::ivec2 MoveTo() const { return m_MoveTo; }
    bool WithWalls() const { return m_WithWalls; }

    // The art of a prop or ground tile at full size, to draw under the mouse.
    ViewerTexture Art(MapViewerModel& model, int id, bool ground);
    // The cells got new numbers: the map grew at the left or the top, or that was undone.
    void Shift(glm::ivec2 by);
    // Another map is shown: nothing is selected.
    void NewMap();
    // The images, the data or the grade changed, or the window closes.
    void ForgetTextures();

    // The game's rules, for the person window's rule forms and the story moments; null: neither.
    // The game's rules, for the forms. New ones (LiveRules) are taken at once: what was kept of the last goes.
    void UseGame(const ContentTools::GameRuleSet* game) {
        m_Game = game;
        m_FlagsGeneration = -1;
        m_PersonWindow.ReadAgain();
    }
    const ContentTools::GameRuleSet* Game() const { return m_Game; }
    const PersonWindow& Person() const { return m_PersonWindow; }
    // Every flag the story names (StoryIndex), read again when the files change.
    const std::vector<std::string>& Flags(const MapViewerModel& model);
    void OpenPerson(int id) { m_PersonWindow.Open(id); }
    std::string TakeConversation() { return m_PersonWindow.TakeConversation(); }   // to open in the Story panel
    // PNG files dropped on the window: to the pictures form (opened, or added to).
    void DropPictures(const MapViewerModel& model, const std::vector<std::string>& files) {
        if (m_Forms.ImportOpen()) m_Forms.AddPictures(files);
        else m_Forms.OpenImport(model, files);
    }

private:
    static constexpr int NOTHING = -2;   // no tile chosen yet (-1 is "no tile")

    PersonWindow m_PersonWindow;
    const ContentTools::GameRuleSet* m_Game = nullptr;
    std::vector<std::string> m_Flags;
    int m_FlagsGeneration = -1;

    Tool m_Tool = Tool::SELECT;
    int m_Prop = 0;
    int m_Tile = NOTHING;
    bool m_FollowHeld = false;          // show the palette's tab of what is in hand, next frame
    void DrawTab(MapViewerModel& model, MapEditor::PaletteTab tab);
    // Selecting many: a rectangle's things, and what Ctrl+C took.
    std::vector<glm::ivec2> m_Group;    // two or more; empty if one thing or none is selected
    glm::ivec2 m_RectA{-1, -1}, m_RectB{-1, -1};   // the rectangle being dragged out, or the group's
    bool m_Rubber = false;
    glm::ivec2 m_GroupGrab{-1, -1};     // where a drag of the group started; (-1, -1) if it isn't dragged
    glm::ivec2 m_GroupBy{0, 0};
    MapEditor::Clip m_Clip;
    bool m_Pasting = false;
    std::optional<std::pair<glm::ivec2, glm::ivec2>> m_Frame;
    bool DrawGroup(MapViewerModel& model);
    void ShiftGroup(glm::ivec2 by);
    void ForgetGroup();
    bool Nudge(MapViewerModel& model, glm::ivec2 by);
    bool DeleteSelected(MapViewerModel& model);
    // "; 101 TA0 stood nowhere else: they are gone from the game (Ctrl+Z puts them back)"
    static std::string GoneNote(const MapViewerModel& model, const std::vector<glm::ivec2>& cells);
    bool m_Fill = false;                // the Ground tool changes whole areas
    glm::ivec2 m_Selected{-1, -1};
    std::vector<glm::ivec2> m_Stroke;   // of Walls and Ground, while the button is down
    bool m_WithWalls = true;
    char m_Search[64] = "";
    glm::ivec2 m_Clicked{-1, -1};   // the last cell clicked with Select
    glm::ivec2 m_Grab{-1, -1};      // where the Select tool's drag started; (-1, -1) if it isn't dragging
    glm::ivec2 m_MoveTo{-1, -1};    // where the selection would go
    bool m_Cycle = false;           // the press was on the selection: if it doesn't move, select the one behind
    // `edit` with what to say about the NPC `id` in it, if it is one (MapEditor::NpcNote).
    static MapEdit WithNote(const MapViewerModel& model, MapEdit edit, int id, glm::ivec2 cell, bool deleting);
    MapForms m_Forms;
    nlohmann::ordered_json m_NewPerson;   // made with the New person form, placed with the next click; null if none
    bool m_LikeThis = false;              // placing an NPC makes a new person like it, named m_LikeName
    char m_LikeName[64] = "";
    // The selected NPC's entry, read again when it or the files change.
    int m_InspectedId = 0, m_InspectedGeneration = -1;
    std::vector<std::pair<std::string, std::string>> m_Summary;
    std::vector<std::string> m_Warnings;
    void DrawPerson(MapViewerModel& model, int id, glm::ivec2 cell);
    std::string m_MapToOpen;
    bool m_BothWays = true;
    std::vector<std::string> m_Maps;   // for the Warp tool's list
    bool DrawWarps(MapViewerModel& model);
    std::map<std::pair<bool, int>, ViewerTexture> m_Thumbnails, m_Art;   // by (ground, id): tiles have their own ids
    // The Zones tool.
    std::string m_Zone;                          // the selected zone's id; "" if none
    bool m_ZoneDrawing = false;                  // a new zone is dragged out, from m_ZoneA to m_ZoneB
    bool m_ZoneLetGo = false;                    // that press let a selected zone go: a click makes none
    glm::ivec2 m_ZoneA{-1, -1}, m_ZoneB{-1, -1};
    int m_ZoneGrip = -1;                         // the ZoneEditor::Grip being dragged; NONE if none
    glm::vec2 m_ZoneFrom{0, 0}, m_ZoneTo{0, 0};  // where that drag started and is now
    char m_ZoneName[64] = "";                    // the rename box
    std::string m_ZoneNameOf;                    // the zone the box was filled for
    bool m_FocusZoneName = false;                // a zone was just made: its name is typed next
    int m_ZoneInfoGeneration = -1;               // what the files say about the selected zone, read again when they change
    std::string m_ZoneInfoOf;
    std::vector<Zone> m_AllZones;
    std::vector<std::string> m_ZoneUsers;
    bool DrawZones(MapViewerModel& model);
    bool PressZone(MapViewerModel& model, glm::ivec2 cell);
    bool ReleaseZone(MapViewerModel& model);
    bool ActOnZone(MapViewerModel& model, EditorKeys::Action action);
};
