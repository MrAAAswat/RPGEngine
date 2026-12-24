#pragma once
// The story view (RPGEngine --story-view): the story's situations as blocks
// on a timeline, one lane per quest, an arrow from each situation to those that
// come after it; for a game without story.json, a view derived from its data.
// Clicking a block or a name shows where it is set and read, and each of
// those places opens in VS Code. It only reads, and reads the files again
// when they are saved. A tool window with its own event loop and ImGui, like
// the map viewer; the logic is in StoryViewerModel.
#include "ContentTools.hpp"
#include "StoryViewerModel.hpp"

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

struct ImFont;

class StoryViewer {
public:
    struct Shot {
        std::string file;     // "" = a normal window; otherwise draw hidden, save this PNG and return
        std::string select;   // select this first: "situation:solved", "flag:met_ta1", or a block's name
    };
    // Exit code: 0, 1 if the window or the PNG fails, 2 if `select` names nothing.
    int Run(const Shot& shot);

private:
    using Stamps = std::map<std::string, std::pair<std::uintmax_t, long long>>;   // file -> size, time
    static Stamps StampsOf(const std::string& root);

    void LoadFont();
    // Reads the files again. While story.json can't be read, keeps what it showed.
    void Reload(bool first);
    void DrawFrame();
    void DrawToolbar();
    void DrawCanvas(float width, float height);
    void DrawDetails(float width, float height);
    void DrawFindings(float height);
    void Choose(const std::string& id);   // select from the panels, remembering the last for "back"
    void Open(const StoryRef& ref);        // in VS Code
    void Copy(const StoryRef& ref);        // "path:line:col" to the clipboard

    std::unique_ptr<ContentTools::GameRuleSet> m_Game;
    std::unique_ptr<StoryViewerModel> m_Model;   // (its rules and story are m_Game's)
    Stamps m_Stamps;
    std::string m_Root, m_Title, m_Status;
    std::vector<std::string> m_Back;   // what was selected before
    ImFont* m_Font = nullptr;          // the blocks' words; null: ImGui's own font
    char m_Find[64] = "";
    bool m_Fit = true;
    float m_Zoom = 1, m_PanX = 0, m_PanY = 0;
    bool m_Dragged = false;
    std::string m_CentreOn;   // a block to bring into view on the next frame
};

int RunStoryViewer(const StoryViewer::Shot& shot);
