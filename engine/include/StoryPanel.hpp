#pragma once
// The story view as a panel: story.json's situations as blocks on a timeline,
// one lane per quest, an arrow from each situation to those that come after it
// (for a game without story.json, a view derived from its data). Clicking a
// block or a name shows what it waits for and where it is set and read; each
// place opens in VS Code and, in the studio (--map-view), can be shown on the
// map. It only reads, and reads the files again when one is saved (Poll).
// --story-view shows it alone (StoryViewer); the logic is in StoryViewerModel.
#include "ContentTools.hpp"
#include "EditorShell.hpp"
#include "StoryViewerModel.hpp"

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

struct ImFont;

class StoryPanel : public EditorPanel {
public:
    // Reads the files under `root` and adds the blocks' font: make it before the first frame.
    explicit StoryPanel(std::string root);
    const char* Title() const override { return "Story"; }
    Dock Home() const override { return Dock::CENTRE; }
    void Draw(EditorContext& context) override;

    // Reads the files again if one changed (looks at most every half second); true if it did.
    bool Poll();
    // Selects a block or a thing (StoryViewerModel::Select) and brings it into view.
    bool Select(const std::string& id);
    const std::string& GameTitle() const { return m_Title; }

private:
    using Stamps = std::map<std::string, std::pair<std::uintmax_t, long long>>;   // file -> size, time
    static Stamps StampsOf(const std::string& root);

    void LoadFont();
    // Reads the files again. While story.json can't be read, keeps what it showed.
    void Reload(bool first);
    void DrawToolbar();
    void DrawCanvas(float width, float height);
    void DrawDetails(EditorContext& context, float width, float height);
    void DrawFindings(float height);
    void Choose(const std::string& id);   // select from the panels, remembering the last for "back"
    void Open(const StoryRef& ref);        // in VS Code
    void Copy(const StoryRef& ref);        // "path:line:col" to the clipboard

    std::string m_Root;
    std::unique_ptr<ContentTools::GameRuleSet> m_Game;
    std::unique_ptr<StoryViewerModel> m_Model;   // (its rules and story are m_Game's)
    Stamps m_Stamps;
    std::uint32_t m_LastPoll = 0;
    std::string m_Title, m_Status;
    std::vector<std::string> m_Back;   // what was selected before
    ImFont* m_Font = nullptr;          // the blocks' words; null: ImGui's own font
    char m_Find[64] = "";
    bool m_Fit = true;
    float m_Zoom = 1, m_PanX = 0, m_PanY = 0;
    bool m_Dragged = false;
    std::string m_CentreOn;   // a block to bring into view on the next frame
};
