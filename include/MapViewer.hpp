#pragma once
// The map viewer window (RPGEngine --map-view MAP): shows a map as the game
// draws it, redraws when its files are saved, and says what is under the
// mouse. A development tool, not a game screen: it has its own event loop and
// reads the mouse from ImGui. The logic is in MapViewerModel.
#include "MapViewerModel.hpp"

#include <string>
#include <vector>

class MapViewer {
public:
    struct Shot {
        std::string file;      // "" = a normal window; otherwise draw in a hidden window, save this PNG and return
        int x = -1, y = -1;    // the cell to point at, as clicking it does; -1 = none
        bool camera = false;   // with the "screen" toggle on
    };
    int Run(const std::string& map, const Shot& shot);

private:
    void Show(const std::string& map);
    void Upload();
    void DrawFrame();
    void DrawToolbar();
    void DrawMap(float width, float height);
    // What pointing at a cell shows: the cell, the footprint of the prop there, and the game's screen.
    // `originX, originY`: the picture's top-left corner in the window.
    void DrawPointer(float originX, float originY, int x, int y);
    void DrawProblems(float height);
    void CentreOn(int x, int y);

    MapViewerModel m_Model{"", ""};
    std::vector<std::string> m_Maps;
    std::string m_Map;
    unsigned int m_Texture = 0;
    int m_MaxTexture = 0;
    bool m_Fit = true;
    float m_Zoom = 1.0f;
    float m_PanX = 0, m_PanY = 0;          // the picture's top-left corner inside the view
    int m_MarkedX = -1, m_MarkedY = -1;    // the cell of the clicked problem
    int m_PinnedX = -1, m_PinnedY = -1;    // the clicked cell: pointed at whenever the mouse isn't on the map
    bool m_Dragged = false;                // the mouse moved since its button went down
    int m_CentreX = -1, m_CentreY = -1;    // centre this cell on the next frame
};

// What --map-view does: shows `map`, in the viewer that is already open if
// there is one. Returns the exit code.
int RunMapViewer(const std::string& target, const MapViewer::Shot& shot);
