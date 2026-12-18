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
    // screenshot: "" = a normal window; otherwise draw `map` in a hidden
    // window, save it to this PNG and return.
    int Run(const std::string& map, const std::string& screenshot = "");

private:
    void Show(const std::string& map);
    void Upload();
    void DrawFrame();
    void DrawToolbar();
    void DrawMap(float width, float height);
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
    int m_CentreX = -1, m_CentreY = -1;    // centre this cell on the next frame
};

// What --map-view does: shows `map`, in the viewer that is already open if
// there is one. Returns the exit code.
int RunMapViewer(const std::string& target, const std::string& screenshot);
