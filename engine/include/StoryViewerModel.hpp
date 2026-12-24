#pragma once
// What the story view (RPGEngine --story-view) shows, without a window: the
// story as blocks (StoryGraph) and where they go (StoryLayout), which blocks
// can never be reached (StoryReach), the problems --check finds in the
// outline, the selected block or thing, what the side panel says about it, and
// where each of its uses is in its file. StoryViewer draws it.
#include "ContentTools.hpp"
#include "StoryGraph.hpp"
#include "StoryIndex.hpp"
#include "StoryLayout.hpp"
#include "StoryReach.hpp"

#include <memory>
#include <optional>
#include <string>
#include <vector>

class StoryViewerModel {
public:
    struct Finding {
        std::string text;
        bool problem = true;   // false: a warning
        std::string node;      // the block it is about (NodeIn), or ""
    };
    struct Use {
        std::string verb;    // "set by", "read by", "cleared by", "started by"
        std::string label;   // "NPC 101 (TA0) on Class12F then"
        StoryRef where;
        bool live = true;    // false: on an NPC that stands on no map
    };
    struct Details {
        std::string id, topic, name;   // "flag:met_ta1", "flag", "met_ta1"
        bool block = false;            // it is a block of the graph
        std::string title, about, lane;
        bool ends = false;
        std::vector<std::string> before, after;   // the blocks joined to it
        std::vector<std::string> when;            // its conditions in words, one per entry
        std::vector<std::string> things;          // what they read, and the registry's flags for it ("flag:x")
        std::string badge;                        // why it can never be reached, or ""
        std::vector<Use> uses;                    // where it is set, read, cleared or started
        StoryRef where;                           // where it is written (a situation), or an empty ref
    };

    // Shows this content: `story`'s situations, or a view derived from `index`
    // if it has none, with what `reach` says can be got. `rules` and `story`
    // must outlive the model. Keeps the selection if it is still there.
    void Show(const Rules& rules, const Story& story, StoryIndex index, StoryReach reach,
              std::vector<Finding> findings);
    // Everything `game`'s files say (under `root`), as --check reads them:
    // story.json's problems and the outline's (ContentTools::CheckStoryOutline).
    void Load(const ContentTools::GameRuleSet& game, const std::string& root);

    const StoryGraph& Graph() const { return m_Graph; }
    const StoryLayout& Layout() const { return m_Layout; }
    const std::vector<Finding>& Findings() const { return m_Findings; }
    bool Derived() const { return m_Graph.derived; }
    const StoryIndex* Index() const { return m_Index.get(); }   // null before Show
    // Why a block can never be reached, or "" if it can.
    std::string Badge(const std::string& node) const;

    // Selects a block or any thing by its id: "situation:solved", "flag:met_ta1",
    // or a block's name alone ("solved"). False, and nothing changes, if nothing has it.
    bool Select(const std::string& id);
    void ClearSelection() { m_Selected.clear(); }
    const std::string& Selected() const { return m_Selected; }
    // The full id Select would choose for `id`, or "".
    std::string Resolve(const std::string& id) const;
    Details Describe(const std::string& id) const;
    // The blocks whose id, title or about contain `text`, ignoring case.
    std::vector<std::string> Matching(const std::string& text) const;

    // Where a place is written: an absolute file and a 1-based line and column.
    struct Spot {
        std::string file;
        int line = 1, col = 1;
    };
    static std::optional<Spot> Locate(const std::string& root, const StoryRef& ref);
    // The link that opens VS Code there: "vscode://file/C:/x/data/npcs.json:12:5".
    static std::string VsCodeUrl(const Spot& spot);
    // The block a finding is about: the first `situation "x"` in it gives
    // "situation:x"; a `flag "x"` gives "flag:x". "" if neither.
    static std::string NodeIn(const std::string& text);

private:
    bool Known(const std::string& id) const;   // a block, or a thing something uses

    const Rules* m_Rules = nullptr;
    const Story* m_Story = nullptr;
    std::unique_ptr<StoryIndex> m_Index;   // (a StoryIndex can't be assigned: it keeps its rules)
    StoryReach m_Reach;
    StoryGraph m_Graph;
    StoryLayout m_Layout;
    std::vector<Finding> m_Findings;
    std::string m_Selected;
};
