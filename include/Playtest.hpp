#pragma once
// Runs a play script (PlayScript.hpp) against the game: supplies its keys and
// a fixed frame time through GameInput, and checks and dumps the game's state.
// The game side is PlaytestHost, so the runner is tested without a window.
#include "ActionRegistry.hpp"
#include "GameInput.hpp"
#include "PlayScript.hpp"
#include <nlohmann/json.hpp>
#include <set>
#include <string>
#include <vector>

class PlaytestHost {
public:
    virtual ~PlaytestHost() = default;
    // The state dump: see PlayScript.hpp for the fields.
    virtual nlohmann::json Snapshot() const = 0;
    // Writes the frame just drawn as a PNG; false if it couldn't.
    virtual bool SaveScreenshot(const std::string& pngPath) = 0;
    // Debug commands. Return an error message, or "" when done.
    virtual std::string SetFlag(const std::string& name) = 0;
    virtual std::string GiveItem(const std::string& name, int count) = 0;
    virtual std::string RunAction(const ActionCall& call) = 0;
};

class Playtest : public InputSource {
public:
    static constexpr float FRAME_MS = 1000.0f / 60.0f;
    // A run that takes longer than this (10 minutes of game time) is stopped.
    static constexpr int MAX_FRAMES = 36000;

    // `outDir` receives dumps; it must exist.
    Playtest(PlayScript script, std::string outDir);

    // Call once per frame, after the game has updated and drawn and before the
    // frame is shown. Runs the script up to the next frame's keys.
    void EndFrame(PlaytestHost& host);

    bool Finished() const { return m_Finished; }
    int Failures() const { return m_Failures; }
    int Frame() const { return m_Frame; }
    // Every check and problem, in order ("line 12: expect ...: OK").
    const std::vector<std::string>& Report() const { return m_Report; }

    // InputSource
    bool IsKeyPressed(Util::Keycode key) const override { return m_Held.count(key) > 0; }
    bool IsKeyDown(Util::Keycode key) const override {
        return m_Held.count(key) > 0 && m_Previous.count(key) == 0;
    }
    float DeltaMs() const override { return FRAME_MS; }

private:
    // Advances the current command by one frame. Returns true when it is done
    // (the next command then starts in the same frame); otherwise sets m_Next.
    bool Tick(const PlayCommand& cmd, PlaytestHost& host);
    void RunInstant(const PlayCommand& cmd, PlaytestHost& host);
    void Note(const PlayCommand& cmd, const std::string& message);
    void Fail(const PlayCommand& cmd, const std::string& message);
    // Ends the run after a command that later ones depend on failed.
    void Abort(const PlayCommand& cmd, const std::string& message);

    PlayScript m_Script;
    std::string m_OutDir;
    size_t m_Index = 0;
    bool m_Started = false;   // the current command has started
    int m_Ticks = 0;          // frames the current command has used
    int m_Frame = 0;
    bool m_Finished = false;
    int m_Failures = 0;
    std::vector<std::string> m_Report;

    // WALK
    int m_Moved = 0;
    int m_LastX = 0, m_LastY = 0;
    std::string m_LastMap;

    std::set<Util::Keycode> m_Held, m_Previous, m_Next;
};
