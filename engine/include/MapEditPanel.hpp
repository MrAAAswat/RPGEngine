#pragma once
// The editing part of the map viewer's window: the tools, the list of props
// and what is selected. The rules are in MapEditor, the files in
// MapViewerModel; this only turns the mouse and the keys into their calls.
#include "MapForms.hpp"
#include "MapViewerModel.hpp"
#include "PersonWindow.hpp"
#include "ViewerTexture.hpp"

namespace ContentTools {
class GameRuleSet;
}

#include <map>
#include <string>
#include <utility>
#include <vector>

class MapEditPanel {
public:
    enum class Tool { SELECT, PLACE, WALLS, GROUND, WARP };

    // All of these return true if the map changed and has to be shown again.
    bool DrawTools(MapViewerModel& model);       // one row
    void DrawList(MapViewerModel& model);        // search and props, or ground tiles
    bool DrawSelection(MapViewerModel& model);   // what is selected and its buttons
    bool DrawForms(MapViewerModel& model);       // the open form, if any
    // A map the window has to open (one was made, or a warp leads there): its name, once; "" if none.
    std::string TakeMapToOpen();
    bool LandingOnly() const { return !m_BothWays; }   // the Warp tool's second click is only a landing
    bool Keys(MapViewerModel& model);            // Ctrl+Z, Ctrl+Y, Delete, Esc; not while a form is open
    // The left mouse button on the map.
    bool Press(MapViewerModel& model, glm::ivec2 cell);
    void Drag(glm::ivec2 cell);
    bool Release(MapViewerModel& model);

    void Select(const MapViewerModel& model, glm::ivec2 cell);   // the next thing there
    void Hold(int prop);                                         // the Place tool with this prop
    void HoldTile(int tile);                                     // the Ground tool with this tile; NO_TILE removes
    Tool CurrentTool() const { return m_Tool; }
    int Prop() const { return m_Prop; }
    int Tile() const { return m_Tile; }
    glm::ivec2 under{-1, -1};   // the cell the mouse is on, set by the window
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
    void UseGame(const ContentTools::GameRuleSet* game) { m_Game = game; }
    const ContentTools::GameRuleSet* Game() const { return m_Game; }
    // Every flag the story names (StoryIndex), read again when the files change.
    const std::vector<std::string>& Flags(const MapViewerModel& model);
    void OpenPerson(int id) { m_PersonWindow.Open(id); }

private:
    static constexpr int NOTHING = -2;   // no tile chosen yet (-1 is "no tile")

    PersonWindow m_PersonWindow;
    const ContentTools::GameRuleSet* m_Game = nullptr;
    std::vector<std::string> m_Flags;
    int m_FlagsGeneration = -1;

    Tool m_Tool = Tool::SELECT;
    int m_Prop = 0;
    int m_Tile = NOTHING;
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
};
