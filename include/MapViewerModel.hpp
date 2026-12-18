#pragma once
// The map viewer's logic without its window (MapViewer draws it): the picture
// of one map, redrawn when a file it depends on changes; what is under the
// mouse; and the two small files that keep it to one window.
#include "MapPreview.hpp"

#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <vector>

class MapViewerModel {
public:
    // mapviewDir: where viewer.lock and viewer.request go.
    MapViewerModel(std::string resourceRoot, std::string mapviewDir);

    // The maps on disk now, without the ones MapGenerator makes.
    std::vector<std::string> Maps() const;
    // Shows `map`. If there is no such map, keeps the current one, says so in
    // statusLine and returns false.
    bool Open(const std::string& map);
    // Redraws if a file the picture depends on changed; true if one did. If a
    // file is broken (perhaps half-written), the last good picture stays and
    // Problems() says why.
    bool Poll();
    // Draws again after `options` changed.
    void Redraw();

    const Rgba& Picture() const { return m_Picture; }
    const Scene& CurrentScene() const { return m_Scene; }
    const std::vector<Diagnostic>& Problems() const { return m_Problems; }
    // The map's two CSVs, the data files, and every image on the map; sorted.
    std::vector<std::string> Dependencies() const;
    // "x 23, y 42 | ground 4 Concrete.png | prop 562 NTUT BUILDING7, 12x8 cells, solid", then a line for each
    // warp here, each prop whose art reaches here, and the cells its art covers; "" outside the map.
    std::string HoverText(int x, int y) const;
    // The footprint to outline for a cell: of the prop placed there, else of the front one whose art
    // covers it. id 0 if there is none.
    Footprint FootprintAt(int x, int y) const;
    // The cell at a pixel of Picture(); may be outside the map.
    glm::ivec2 CellAtPixel(float px, float py) const;

    RenderOptions options;
    bool showCamera = false;  // hovering also says what the game's screen shows from there
    std::string statusLine;   // "redrawn 0.12 s after NTUT_props.csv changed"

    // ---- One window ----

    // Writes viewer.lock with `pid`; false if a viewer that is still running has it.
    bool ClaimLock(int pid, const std::function<bool(int)>& processAlive);
    void ReleaseLock();   // only if this object claimed it
    // Asks the open viewer to show `map`.
    void WriteRequest(const std::string& map) const;
    bool RequestPending() const;
    std::string TakeRequest();   // the requested map, once; "" if none
    // Is `pid` a running RPGEngine program? (Process ids are reused, so the name is checked too.)
    static bool ViewerProcessAlive(int pid);
    static int CurrentProcessId();

private:
    using FileTimes = std::map<std::string, std::filesystem::file_time_type>;
    FileTimes ReadTimes(const std::vector<std::string>& files) const;
    void Rebuild();
    std::string CellText(int x, int y) const;

    std::string m_Root, m_Dir, m_Map;
    MapCatalog m_Catalog;
    ColorGrade m_Grade;
    PngIO m_Images;
    Scene m_Scene;
    Rgba m_Picture;
    std::vector<Diagnostic> m_Problems;
    FileTimes m_Times;
    int m_LockPid = 0;
};
