#pragma once
// The engine's panes of the developer overlay (DevOverlay): frame times, what
// was drawn, the game's flags, items, money and modules, the last events, and
// the story's situations.
// What each pane says is made here as lines of text, without ImGui, so the
// tests can read it; the panes draw those lines.
#include "DevOverlay.hpp"
#include "GameContext.hpp"

#include <nlohmann/json.hpp>
#include <deque>
#include <string>
#include <vector>

namespace DevPanes {

// How many frames, then "frame    16.67 mean   17.10 p95   20.33 max" and the same for the game's own work.
std::vector<std::string> FrameLines(const DevStats& stats);
// From the play scripts' state (PlaytestHost::Snapshot): where the player is,
// and the render counts ("map: 340 tiles, 41 props, 3 people, ...").
std::vector<std::string> DrawLines(const nlohmann::json& snapshot);
// Money, the items held, the flags set and cleared, each module's save section.
std::vector<std::string> StateLines(const GameContext& game);
// "FlagChanged flag=met_ta1 value=true"
std::string EventText(const GameEvent& event);

// The events of the last frames, each with the frame it came in.
class EventFeed {
public:
    explicit EventFeed(size_t keep = 40) : m_Keep(keep) {}
    // Takes the events `game` emitted since the last call (it asks the game to
    // keep its recent events the first time).
    void Note(size_t frame, GameContext& game);
    // Newest first: "frame 312: FlagChanged flag=met_ta1 value=true".
    std::vector<std::string> Lines() const;

private:
    size_t m_Keep;
    const GameContext* m_Game = nullptr;
    size_t m_Seen = 0;   // the game's Emitted() at the last call
    std::deque<std::string> m_Lines;   // oldest first
};

// Adds the engine's panes, in this order: Frame times, Drawing, Game state,
// Events, and Story (when the game has a story.json: the situations reached,
// what those that could come next still lack, and buttons that set the game
// up in a situation: StoryStatus).
void AddEnginePanes(DevOverlay& overlay);

}  // namespace DevPanes
