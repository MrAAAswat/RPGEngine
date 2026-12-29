#pragma once
// The developer overlay: small ImGui windows ("panes") drawn over the running
// game, for whoever makes it: frame times, what was drawn, the flags and items,
// the last events, the story's situations. A pane is a name and a function
// that draws it with ImGui; the engine adds its own (DevPanes) and a game can
// add more with AddPane.
//
// It is drawn after the play script has checked and dumped the frame
// (Playtest::EndFrame) and the colour grade, just before the frame is shown,
// so it is on the screen but never in a dump. It is off in scripted runs
// unless --overlay is given, and in a real game it is hidden until F1 shows it
// (Debug builds, or any build with --overlay). Over the overlay the mouse is
// its own (PTSD gives ImGui the events then), and while one of its widgets
// has the keyboard the game gets no keys (GameInput::SetKeysTaken).
//
// Everything but Frame and Install is pure: the tests use it without a window.
#include "RenderStats.hpp"

#include <functional>
#include <string>
#include <vector>

class GameContext;
class Rules;
class PlaytestHost;

// What the overlay keeps about the frames that went before.
struct DevStats {
    FrameTimes frames{120};   // the whole frame, the wait for the next one included (ms)
    FrameTimes work{120};     // updating and drawing the game, before the overlay (ms)
    size_t frame = 0;         // frames drawn so far
};

// What a pane can see and do.
struct DevContext {
    GameContext* game;     // null before the game has started (App::Start)
    const Rules& rules;    // the game's conditions and effects
    PlaytestHost& host;    // the state as a play script sees it (Snapshot), and its `do`
    const DevStats& stats;
};

class DevOverlay {
public:
    DevOverlay() = default;
    ~DevOverlay();   // takes back what Install gave SDL: the window sends events until it is gone
    DevOverlay(const DevOverlay&) = delete;
    DevOverlay& operator=(const DevOverlay&) = delete;

    enum class Show {
        OFF,      // not there: no ImGui frame, no key to show it
        HIDDEN,   // F1 shows it
        SHOWN,
    };
    // How it starts: a scripted run has it only with --overlay (`asked`); a
    // real game has it shown with --overlay, else hidden in Debug builds.
    static Show Initially(bool scripted, bool asked, bool debugBuild);
    static constexpr const char* TOGGLE_KEY = "F1";

    using Draw = std::function<void(DevContext&)>;
    using When = std::function<bool(const DevContext&)>;
    // Adds a pane, drawn after those added before; `when` (none: always) says
    // whether it has anything to show now. A second pane with a name replaces
    // the first, in its place.
    void AddPane(const std::string& name, Draw draw, When when = nullptr);
    using Watch = std::function<void(DevContext&)>;
    // Runs every frame the overlay isn't off, shown or hidden: what a pane
    // keeps from frame to frame (the events of the last frames).
    void AddWatch(Watch watch) { m_Watches.push_back(std::move(watch)); }
    std::vector<std::string> Panes() const;                       // in the order added
    std::vector<std::string> PanesNow(const DevContext& context) const;   // those whose `when` holds

    Show State() const { return m_Show; }
    void SetState(Show show) { m_Show = show; }
    // F1: shown <-> hidden; nothing when off.
    void Toggle();
    // A scripted run handed to the player (`play`): from now on a real game.
    void HandedOver(bool debugBuild);
    // Only this pane open at first, the others folded (--overlay-pane NAME).
    void OpenOnly(const std::string& name) { m_OpenOnly = name; }
    // Whether ImGui is running frames now (shown, or letting go after F1 hid it).
    bool TakesEvents() const { return m_Show == Show::SHOWN || m_Settle > 0; }

    // ---- With a window (ImGui and SDL) ----
    // Lets ImGui have the window's events while the overlay is shown (an SDL
    // event watch); call once, after the window is made, if it isn't OFF.
    void Install();
    // Reads F1, then (when shown) draws the panes over the frame just drawn.
    void Frame(DevContext& context);

private:
    struct Pane {
        std::string name;
        Draw draw;
        When when;
    };
    std::vector<Pane> m_Panes;
    std::vector<Watch> m_Watches;
    Show m_Show = Show::OFF;
    int m_Settle = 0;   // empty ImGui frames still to run after hiding, so it lets the mouse and keys go
    bool m_Installed = false;
    std::string m_OpenOnly;
};
