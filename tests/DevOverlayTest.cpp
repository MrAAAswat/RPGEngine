// The developer overlay without a window: its panes in the order added, when
// it is there at all, and what the engine's panes say.
#include "DevOverlay.hpp"
#include "DevPanes.hpp"
#include "GameContext.hpp"
#include "GameFlags.hpp"
#include "Playtest.hpp"
#include "TestHelpers.hpp"
#include "pch.hpp"   // SDL, ImGui

#include <nlohmann/json.hpp>

using json = nlohmann::json;
using Lines = std::vector<std::string>;

namespace {

class StillGame : public PlaytestHost {
public:
    json state = {{"state", "TITLE"}};
    json Snapshot() const override { return state; }
    bool SaveScreenshot(const std::string&, int&) override { return false; }
    std::string Do(const json&) override { return ""; }
    std::vector<std::string> CheckMap(const std::string&) override { return {}; }
};

}  // namespace

TEST(DevOverlayTest, PanesInRegistrationOrder) {
    Rules rules;
    StillGame host;
    DevStats stats;
    DevContext context{nullptr, rules, host, stats};
    DevOverlay overlay;
    DevPanes::AddEnginePanes(overlay);
    overlay.AddPane("Lights", [](DevContext&) {});    // a game's own, after the engine's
    overlay.AddPane("Drawing", [](DevContext&) {});   // a second "Drawing" takes the first one's place
    EXPECT_EQ(overlay.Panes(), (Lines{"Frame times", "Drawing", "Game state", "Events", "Story", "Lights"}));
    // Before App::Start there is no game: neither its state nor its story has anything to show.
    EXPECT_EQ(overlay.PanesNow(context), (Lines{"Frame times", "Drawing", "Events", "Lights"}));
    TestCharacter player;
    GameContext game(player);
    context.game = &game;   // a game without a story.json
    EXPECT_EQ(overlay.PanesNow(context), (Lines{"Frame times", "Drawing", "Game state", "Events", "Lights"}));
}

TEST(DevOverlayTest, OffInScriptedRunsUnlessAsked) {
    using Show = DevOverlay::Show;
    // A scripted run: only with --overlay (its dumps are taken before it is drawn).
    EXPECT_EQ(DevOverlay::Initially(true, false, true), Show::OFF);
    EXPECT_EQ(DevOverlay::Initially(true, true, false), Show::SHOWN);
    // A real game: F1 shows it in Debug builds; --overlay shows it in any build.
    EXPECT_EQ(DevOverlay::Initially(false, false, true), Show::HIDDEN);
    EXPECT_EQ(DevOverlay::Initially(false, false, false), Show::OFF);
    EXPECT_EQ(DevOverlay::Initially(false, true, false), Show::SHOWN);

    DevOverlay overlay;
    overlay.SetState(DevOverlay::Initially(true, false, true));
    overlay.Toggle();   // F1 does nothing while it is off
    EXPECT_EQ(overlay.State(), Show::OFF);
    EXPECT_FALSE(overlay.TakesEvents());
    overlay.HandedOver(true);   // `play`: the player has a Debug game now
    EXPECT_EQ(overlay.State(), Show::HIDDEN);
    overlay.Toggle();
    EXPECT_EQ(overlay.State(), Show::SHOWN);
    overlay.Toggle();
    EXPECT_EQ(overlay.State(), Show::HIDDEN);
    EXPECT_TRUE(overlay.TakesEvents());   // a few empty ImGui frames, so it lets go of the mouse
}

TEST(DevOverlayTest, PanesSayFramesDrawingStateAndEvents) {
    InitDatabasesOnce();
    GameFlags::Flags.clear();
    DevStats stats;
    for (float ms : {10.0f, 20.0f, 30.0f, 40.0f}) stats.frames.Add(ms);
    for (float ms : {1.0f, 2.0f, 3.0f, 4.0f}) stats.work.Add(ms);
    const Lines frames = DevPanes::FrameLines(stats);
    EXPECT_EQ(frames, (Lines{"the last 4 frames, in ms (game: updating and drawing it)",
                             "frame    25.00 mean   40.00 p95   40.00 max", "game      2.50 mean    4.00 p95    4.00 max"}));

    const json snapshot = {{"state", "OVERWORLD"}, {"map", "NTUT"}, {"x", 12}, {"y", 30}, {"facing", "Down"},
                           {"render", {{"tiles", 300}, {"props", 40}, {"npcs", 3}, {"items", 1}, {"vehicles", 1},
                                       {"drawn", 345}, {"objects", 2600}, {"drawCalls", 380}, {"sceneObjects", 2700}}}};
    EXPECT_EQ(DevPanes::DrawLines(snapshot),
              (Lines{"OVERWORLD on NTUT at 12,30, facing Down", "map: 300 tiles, 40 props, 3 people, 1 items, 1 vehicles",
                     "     345 drawn of 2600 on the map", "renderer: 380 draw calls, 2700 objects in the scene"}));

    TestCharacter player;
    player.SetMoney(50);
    GameContext game(player);
    DevPanes::EventFeed feed(3);
    feed.Note(1, game);   // from now on it keeps what the game emits
    game.SetFlag("met_ta1");
    game.SetFlag("met_ta1");   // no change: no event
    game.SetFlag("door_open", false);
    feed.Note(2, game);
    game.TakeEvents();   // the game handling them doesn't take them from the feed
    game.Emit({"MapEntered", {{"map", "NTUT"}}});
    game.Emit({"ZoneEntered", {{"map", "NTUT"}, {"zone", "gate"}}});
    feed.Note(3, game);
    EXPECT_EQ(feed.Lines(), (Lines{"frame 3: ZoneEntered map=NTUT zone=gate", "frame 3: MapEntered map=NTUT",
                                   "frame 2: FlagChanged flag=met_ta1 value=true"}));   // the last 3

    const Lines state = DevPanes::StateLines(game);
    ASSERT_GE(state.size(), 4u);
    EXPECT_EQ(state[0], "money 50");
    EXPECT_EQ(state[1], "no items");
    EXPECT_EQ(state[2], "1 flags set:");
    EXPECT_EQ(state[3], "  met_ta1");
    EXPECT_EQ(state[4], "cleared: door_open");
    GameFlags::Flags.clear();
}

// Closing a game's window sends events after the overlay and ImGui are gone.
TEST(DevOverlayTest, TakesNoEventsOnceItIsGone) {
    ImGui::CreateContext();
    {
        DevOverlay overlay;
        overlay.SetState(DevOverlay::Show::SHOWN);
        overlay.Install();
    }
    ImGui::DestroyContext();
    int watches = 0;
    SDL_Event event{};
    event.type = SDL_USEREVENT;
    const SDL_EventFilter count = [](void* n, SDL_Event*) { return ++*static_cast<int*>(n); };
    SDL_AddEventWatch(count, &watches);
    SDL_PushEvent(&event);   // asserted in ImGui::GetIO
    EXPECT_EQ(watches, 1);
    SDL_FlushEvent(SDL_USEREVENT);
    SDL_DelEventWatch(count, &watches);
}
