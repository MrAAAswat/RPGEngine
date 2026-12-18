#pragma once
// The editing part of the map viewer's window: the tools, the list of props
// and what is selected. The rules are in MapEditor, the files in
// MapViewerModel; this only turns the mouse and the keys into their calls.
#include "MapViewerModel.hpp"

#include <map>
#include <string>
#include <vector>

class MapEditPanel {
public:
    enum class Tool { SELECT, PLACE, WALLS };

    // All of these return true if the map changed and has to be shown again.
    bool DrawTools(MapViewerModel& model);       // one row
    void DrawList(MapViewerModel& model);        // search and props
    bool DrawSelection(MapViewerModel& model);   // what is selected and its buttons
    bool Keys(MapViewerModel& model);            // Ctrl+Z, Ctrl+Y, Delete, Esc
    // The left mouse button on the map.
    bool Press(MapViewerModel& model, glm::ivec2 cell);
    void Drag(glm::ivec2 cell);
    bool Release(MapViewerModel& model);

    void Select(const MapViewerModel& model, glm::ivec2 cell);   // the next thing there
    void Hold(int prop);                                         // the Place tool with this prop
    Tool CurrentTool() const { return m_Tool; }
    int Prop() const { return m_Prop; }
    glm::ivec2 Selected() const { return m_Selected; }
    const std::vector<glm::ivec2>& Stroke() const { return m_Stroke; }

    struct Texture {
        unsigned int id = 0;   // 0: the prop has no image
        int w = 0, h = 0;
    };
    // The prop's art at full size, to draw under the mouse.
    Texture Art(MapViewerModel& model, int prop);
    // Another map is shown: nothing is selected.
    void NewMap();
    // The images, the data or the grade changed, or the window closes.
    void ForgetTextures();

private:
    static Texture Upload(const Rgba& image);

    Tool m_Tool = Tool::SELECT;
    int m_Prop = 0;
    glm::ivec2 m_Selected{-1, -1};
    std::vector<glm::ivec2> m_Stroke;   // of the wall tool, while the button is down
    bool m_WithWalls = true;
    char m_Search[64] = "";
    std::map<int, Texture> m_Thumbnails, m_Art;
};
