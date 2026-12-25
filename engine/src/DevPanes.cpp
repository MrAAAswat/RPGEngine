#include "DevPanes.hpp"

#include "Character.hpp"
#include "Playtest.hpp"
#include "Story.hpp"
#include "StoryStatus.hpp"
#include "pch.hpp"   // ImGui

#include <algorithm>
#include <cstdio>
#include <map>
#include <memory>
#include <optional>

using json = nlohmann::json;

namespace DevPanes {

namespace {

std::string Times(const char* what, const FrameTimes& times) {
    char line[160];
    std::snprintf(line, sizeof(line), "%-6s %7.2f mean %7.2f p95 %7.2f max", what, times.KeptMean(),
                  times.Percentile(95), times.Percentile(100));
    return line;
}

int Count(const json& object, const char* key) {
    const auto it = object.find(key);
    return it != object.end() && it->is_number_integer() ? it->get<int>() : 0;
}

void Lines(const std::vector<std::string>& lines) {
    for (const auto& line : lines) ImGui::TextWrapped("%s", line.c_str());
}

// ---- The Story pane ----

struct StoryPaneState {
    std::optional<StoryStatusTools::Ways> ways;   // found the first time a "set up" button is pressed
    std::string message;                          // what the last press did
};

std::string Named(const StoryStatus::Situation& s) {
    return (s.title.empty() ? s.id : s.title) + "  (" + s.id + (s.ends ? ", ends " : ", ") + s.quest + ")";
}

// A situation's line, after its "set up" button: the game as it is at the end
// of the story search's way to it.
void Row(DevContext& c, StoryPaneState& state, const StoryStatus::Situation& s) {
    ImGui::PushID(s.id.c_str());
    const bool pressed = ImGui::SmallButton("set up");
    ImGui::PopID();
    ImGui::SameLine();
    ImGui::TextUnformatted(Named(s).c_str());
    if (!pressed) return;
    if (c.host.Snapshot().value("state", std::string()) != "OVERWORLD") {
        state.message = "Set up works in the overworld: close what is open first.";
        return;
    }
    if (!state.ways) state.ways = StoryStatusTools::FindWays();   // the frame waits: a few seconds, once
    const auto way = state.ways->ways.find(s.id);
    if (way == state.ways->ways.end()) {
        const auto why = state.ways->noWay.find(s.id);
        state.message = "No way to \"" + s.id + "\" was found" + (why != state.ways->noWay.end() ? ": " + why->second : ".");
        return;
    }
    const std::string problem = StoryStatusTools::SetUp(*c.game, c.rules, way->second);
    state.message = !problem.empty() ? problem
                                     : "Set up \"" + s.id + "\": the flags, items, money and modules after " +
                                           std::to_string(way->second.actions.size()) + " steps of play (the player stays here)";
}

void StoryPane(DevContext& c, StoryPaneState& state) {
    const Story& story = *c.game->GetModule<Story>();
    const StoryStatus status = StoryStatusNow(story, c.rules, *c.game);
    ImGui::TextWrapped("%zu of %zu situations reached. \"set up\" puts the game in one, as the story search plays "
                       "there (the first press searches: a few seconds).",
                       status.reached.size(), story.Situations().size());
    if (!state.message.empty()) ImGui::TextWrapped("%s", state.message.c_str());
    if (ImGui::TreeNodeEx("Reached", ImGuiTreeNodeFlags_DefaultOpen)) {
        for (const auto& s : status.reached) {
            Row(c, state, s);
        }
        ImGui::TreePop();
    }
    if (ImGui::TreeNodeEx("Could come next", ImGuiTreeNodeFlags_DefaultOpen)) {
        for (const auto& s : status.next) {
            Row(c, state, s);
            for (const auto& m : s.missing) ImGui::TextWrapped("    still missing: %s", m.c_str());
            for (const auto& h : s.holding) ImGui::TextWrapped("    holds: %s", h.c_str());
            if (s.missing.empty()) ImGui::TextUnformatted("    ready: reached at the next overworld frame");
        }
        ImGui::TreePop();
    }
    if (ImGui::TreeNodeEx("Waiting for other situations")) {
        for (const auto& s : status.later) {
            std::string after;
            for (const auto& id : s.waitingFor) after += (after.empty() ? "" : ", ") + id;
            Row(c, state, s);
            ImGui::TextWrapped("    after %s", after.c_str());
        }
        ImGui::TreePop();
    }
}

}  // namespace

std::vector<std::string> FrameLines(const DevStats& stats) {
    if (stats.frames.Kept() == 0) return {"no frames yet"};
    return {"the last " + std::to_string(stats.frames.Kept()) + " frames, in ms (game: updating and drawing it)",
            Times("frame", stats.frames), Times("game", stats.work)};
}

std::vector<std::string> DrawLines(const json& snapshot) {
    std::vector<std::string> lines;
    std::string where = snapshot.value("state", std::string("?"));
    if (snapshot.contains("map"))
        where += " on " + snapshot.value("map", std::string()) + " at " + std::to_string(Count(snapshot, "x")) + "," +
                 std::to_string(Count(snapshot, "y")) + ", facing " + snapshot.value("facing", std::string());
    lines.push_back(where);
    const auto render = snapshot.find("render");
    if (render == snapshot.end() || !render->is_object()) {
        lines.push_back("no map drawn yet");
        return lines;
    }
    lines.push_back("map: " + std::to_string(Count(*render, "tiles")) + " tiles, " +
                    std::to_string(Count(*render, "props")) + " props, " + std::to_string(Count(*render, "npcs")) +
                    " people, " + std::to_string(Count(*render, "items")) + " items, " +
                    std::to_string(Count(*render, "vehicles")) + " vehicles");
    lines.push_back("     " + std::to_string(Count(*render, "drawn")) + " drawn of " +
                    std::to_string(Count(*render, "objects")) + " on the map");
    if (render->contains("drawCalls"))
        lines.push_back("renderer: " + std::to_string(Count(*render, "drawCalls")) + " draw calls, " +
                        std::to_string(Count(*render, "sceneObjects")) + " objects in the scene");
    return lines;
}

std::vector<std::string> StateLines(const GameContext& game) {
    std::vector<std::string> lines;
    lines.push_back("money " + std::to_string(game.Money()));
    std::map<std::string, int> items;
    for (const auto& [name, data] : game.Player().GetInventory())
        if (data.quantity > 0) items[name] = data.quantity;
    if (items.empty()) lines.push_back("no items");
    for (const auto& [name, count] : items) lines.push_back("item " + name + " x" + std::to_string(count));
    std::vector<std::string> set, cleared;
    for (const auto& [name, on] : game.Flags()) (on ? set : cleared).push_back(name);
    lines.push_back(std::to_string(set.size()) + " flags set" + (set.empty() ? "" : ":"));
    for (const auto& name : set) lines.push_back("  " + name);
    if (!cleared.empty()) {
        std::string line = "cleared:";
        for (const auto& name : cleared) line += " " + name;
        lines.push_back(line);
    }
    for (const auto& [key, data] : game.SaveModules()) {
        std::string text = data.dump();
        if (text.size() > 200) text = text.substr(0, 197) + "...";
        lines.push_back(key + ": " + text);
    }
    return lines;
}

std::string EventText(const GameEvent& event) {
    std::string text = event.type;
    for (const auto& [field, value] : event.fields) text += " " + field + "=" + value;
    return text;
}

void EventFeed::Note(size_t frame, GameContext& game) {
    if (m_Game != &game) {   // another game (or the first): start from what it emits from now
        m_Game = &game;
        game.KeepRecent(m_Keep);
        m_Seen = game.Emitted();
    }
    const size_t fresh = std::min(game.Emitted() - m_Seen, game.Recent().size());
    m_Seen = game.Emitted();
    const auto& recent = game.Recent();
    for (size_t i = recent.size() - fresh; i < recent.size(); ++i) {
        m_Lines.push_back("frame " + std::to_string(frame) + ": " + EventText(recent[i]));
        if (m_Lines.size() > m_Keep) m_Lines.pop_front();
    }
}

std::vector<std::string> EventFeed::Lines() const { return {m_Lines.rbegin(), m_Lines.rend()}; }

void AddEnginePanes(DevOverlay& overlay) {
    overlay.AddPane("Frame times", [](DevContext& c) {
        Lines(FrameLines(c.stats));
        const std::vector<float> times = c.stats.frames.InOrder();
        if (!times.empty())
            ImGui::PlotLines("##frames", times.data(), static_cast<int>(times.size()), 0, "ms per frame", 0.0f, 40.0f,
                             ImVec2(-1, 48));
    });
    overlay.AddPane("Drawing", [](DevContext& c) { Lines(DrawLines(c.host.Snapshot())); });
    overlay.AddPane(
        "Game state", [](DevContext& c) { Lines(StateLines(*c.game)); },
        [](const DevContext& c) { return c.game != nullptr; });
    auto feed = std::make_shared<EventFeed>();
    overlay.AddWatch([feed](DevContext& c) {
        if (c.game) feed->Note(c.stats.frame, *c.game);
    });
    overlay.AddPane("Events", [feed](DevContext&) {
        const auto lines = feed->Lines();
        if (lines.empty()) ImGui::TextUnformatted("none yet");
        Lines(lines);
    });
    // The story's situations, when the game has a story.json (phase 40).
    auto story = std::make_shared<StoryPaneState>();
    overlay.AddPane(
        "Story", [story](DevContext& c) { StoryPane(c, *story); },
        [](const DevContext& c) {
            const Story* s = c.game ? c.game->GetModule<Story>() : nullptr;
            return s && !s->Situations().empty();
        });
}

}  // namespace DevPanes
