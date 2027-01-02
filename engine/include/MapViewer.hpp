#pragma once
// The studio (RPGEngine --map-view MAP): a window of docked panels (EditorShell)
// around a map shown as the game draws it, redrawn when its files are saved,
// saying what is under the mouse: Map, Palette, Inspector, Problems, History
// and Story. A development tool, not a game screen: it has its own event loop
// and reads the mouse from ImGui. The logic is in MapViewerModel. The Map
// panel's EDIT switch turns it into the map editor (MapEditPanel).
#include "ContentTools.hpp"
#include "EditorShell.hpp"
#include "LiveRules.hpp"
#include "MapEditPanel.hpp"
#include "MapViewerModel.hpp"
#include "StoryState.hpp"
#include "SystemFont.hpp"

#include <memory>
#include <optional>
#include <set>

#include <string>
#include <utility>
#include <vector>

class MapViewer {
public:
    struct Shot {
        std::string file;      // "" = a normal window; otherwise draw in a hidden window, save this PNG and return
        int x = -1, y = -1;    // the cell to point at, as clicking it does; -1 = none
        bool camera = false;   // with the "screen" toggle on
        int prop = 0;          // this prop in hand, over that cell
        int tile = -1;         // or this ground tile
        std::optional<std::set<std::string>> state;   // the map at this moment of the story (these flags set)
        bool person = false;   // with the NPC at (x, y) in the person window
        bool play = false;     // with the "Play from here" menu of (x, y) open
        std::string select;    // the Story panel in front, with this selected (StoryPanel::Select); or
                               // "X,Y:X,Y": what that rectangle holds selected on the map (editing)
        std::string reveal;    // a StoryRef: shown on the map, as the Story panel's "map" buttons do
        bool guide = false;    // with the first-run guide open (a screenshot leaves it out)
        std::string tool;      // with that editing tool (select, place, ground, walls, warp, zone); the zone
                               // tool selects the zone at (x, y)
        bool simple = false;   // simple mode on (View > Simple mode)
        std::string form;      // "game": the title and menu form open; editing
        std::string import;    // the pictures form open with these PNGs (a folder or a file); editing
    };
    // editCopy: edit a Resources folder a build copied (MapViewerModel::editCopy).
    // `named`: somebody asked for `map`. If not, a viewer that is open already only comes to the front.
    int Run(const std::string& map, const Shot& shot, bool edit, bool editCopy = false, bool named = true);

private:
    void Show(const std::string& map);
    void Upload();
    void AddPanels();
    void DrawFrame();
    void DrawMapPanel();
    // The Zones tool's drawing over the map: the zone dragged out or moved, the selected one's handles, hover words.
    void DrawZoneTool(float originX, float originY, int x, int y);
    void DrawPalette();
    void DrawInspector();
    void DrawHistory();
    // Reveal's last step: shows `place` (its map, its cells outlined) in the Map panel.
    void ShowPlace(const MapPlace& place);
    void DrawToolbar();
    void DrawMap(float width, float height);
    // What pointing at a cell shows: the cell, the footprint of the prop there, and the game's screen.
    // `originX, originY`: the picture's top-left corner in the window.
    void DrawPointer(float originX, float originY, int x, int y);
    // Its walkable cells in green, an orange outline, a dot on the cell with its id;
    // `quiet`: a thin outline and the dot only (one of many selected).
    void DrawFootprint(float originX, float originY, const Footprint& art, bool quiet = false);
    // The cells with a problem: a red (error) or yellow (warning) corner and outline.
    void DrawProblemMarks(float originX, float originY);
    // The cell a new game starts on, outlined in green under a tag "start". Drawn over the picture,
    // which stays what --map-image makes. Nothing for a game without a game.json.
    void DrawStartMark(float originX, float originY);
    void AddLetters();   // those the next frame shows and the editor's fonts lack
    void TitleWindow();   // with the game's title, which may have changed
    void DrawGuide();   // the first-run guide's cards
    void DrawKeys();    // Help > Keys: EditorKeys::Table()
    // Shows the cells low..high (both in it) as big as fits, on the next frame.
    void Frame(glm::ivec2 low, glm::ivec2 high);
    // What is selected, the prop in hand over cell (x, y), and the wall stroke.
    void DrawEditing(float originX, float originY, int x, int y);
    void SetEditing(bool on);
    void DrawProblems();
    void CentreOn(int x, int y);
    void DrawStory();   // the toolbar's story moment
    void SetStory(std::optional<std::set<std::string>> flags);
    void DrawPlayMenu();     // a right-click's menu: Play from here
    void PlayFrom(int x, int y);

    MapViewerModel m_Model{"", ""};
    std::vector<std::string> m_Maps;
    std::string m_Map;
    std::string m_WindowTitle;
    SystemFont m_Letters;
    std::string m_Typed;     // since the last frame
    int m_LettersOf = -1;    // the model's generation whose data files' letters were added
    unsigned int m_Texture = 0;
    int m_MaxTexture = 0;
    int m_TextureW = 0, m_TextureH = 0;   // the picture's size in m_Texture; 0 = nothing uploaded
    MapEditPanel m_Panel;
    EditorShell m_Shell;
    EditorContext m_Context;
    class StoryPanel* m_Story = nullptr;   // in m_Shell
    bool m_Changed = false;                // a panel changed the map this frame: upload it
    std::vector<glm::ivec2> m_Revealed;    // cells a panel asked to see (Reveal), outlined
    std::unique_ptr<LiveRules> m_Rules;   // the game's rules, for forms and story moments; made again as files change
    void UseRules();                      // gives them to whatever points into them
    std::unique_ptr<StoryState> m_State;                 // the moment shown; null: every NPC, as their texture
    bool m_Editing = false;
    std::vector<std::string> m_DroppedFiles;   // files dropped on the window this frame
    std::vector<std::string> m_Plain;      // the problems in plain words, for simple mode
    int m_PlainGeneration = -1;            // of the model, when m_Plain was made
    bool m_WallsBefore = true;             // the "walls" toggle before editing, which always shows them
    bool m_Fit = true;
    float m_Zoom = 1.0f;
    float m_PanX = 0, m_PanY = 0;          // the picture's top-left corner inside the view
    int m_MarkedX = -1, m_MarkedY = -1;    // the cell of the clicked problem
    int m_PinnedX = -1, m_PinnedY = -1;    // the clicked cell: pointed at whenever the mouse isn't on the map
    bool m_Dragged = false;                // the mouse moved since its button went down
    int m_CentreX = -1, m_CentreY = -1;    // centre this cell on the next frame
    bool m_ShowProblems = true;            // problems marked on the map
    glm::ivec2 m_FrameLow{-1, -1}, m_FrameHigh{-1, -1};   // F: show these cells on the next frame
    int m_Guide = -1;                      // the guide's card shown; -1: none
    bool m_GuideWanted = false;            // open it on the next frame
    bool m_KeysOpen = false;
    std::optional<std::pair<int, bool>> m_Drag;      // a palette entry (id, ground) dragged over the map
    std::optional<std::pair<int, bool>> m_Dropped;   // and dropped on it this frame
    int m_PlayX = -1, m_PlayY = -1;        // the right-clicked cell (Play from here)
    bool m_PlayWanted = false;             // open its menu this frame
    float m_PlayAtX = -1, m_PlayAtY = -1;  // where (screen pixels); -1: beside the cell
};

// What --map-view does: shows the map `target` names, in the viewer that is already
// open if there is one. Returns the exit code. "": the map a new game starts on, else
// the first (GameEditor::MapToOpen).
int RunMapViewer(const std::string& target, const MapViewer::Shot& shot, bool edit, bool editCopy = false);
