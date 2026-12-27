#pragma once
// Runs a play script (PlayScript.hpp) against the game: supplies its keys and
// a fixed frame time through GameInput, and checks and dumps the game's state.
// The game side is PlaytestHost, so the runner is tested without a window.
#include "GameInput.hpp"
#include "PlayScript.hpp"
#include <nlohmann/json.hpp>
#include <map>
#include <set>
#include <string>
#include <vector>

class PlaytestHost {
public:
    virtual ~PlaytestHost() = default;
    // The state dump: see PlayScript.hpp for the fields.
    virtual nlohmann::json Snapshot() const = 0;
    // Writes the frame just drawn as a PNG; false if it couldn't. Sets
    // `missingTexturePixels` to CountMissingTexturePixels of that frame.
    virtual bool SaveScreenshot(const std::string& pngPath, int& missingTexturePixels) = 0;
    // Runs effects (JSON as in npcs.json "then"). Returns an error message
    // (bad effects, or not possible now), or "" when done.
    virtual std::string Do(const nlohmann::json& effects) = 0;
    // Loads a map ("all": each one) and returns how it differs from the map
    // preview, one message per map; empty if it doesn't.
    virtual std::vector<std::string> CheckMap(const std::string& map) = 0;
    // Talks to the NPC with this id on the current map, as walking up to them
    // and pressing Z does. An error message, or "".
    virtual std::string Talk(int npc) { return "talk: this game can't (NPC " + std::to_string(npc) + ")"; }
    // What pressing Z facing cell (x, y) does. An error message, or "".
    virtual std::string Interact(int x, int y) {
        return "interact: this game can't (" + std::to_string(x) + "," + std::to_string(y) + ")";
    }
};

// Pixels in the pink of PTSD's missing-texture checkerboard (255, 0, 220 and
// its darker shades), in RGBA bytes. A dump with more than
// Playtest::MISSING_TEXTURE_LIMIT of them fails: an image didn't load.
int CountMissingTexturePixels(const unsigned char* rgba, size_t pixelCount);

class Playtest : public InputSource {
public:
    static constexpr float FRAME_MS = 1000.0f / 60.0f;
    // A run that takes longer than this (10 minutes of game time) is stopped.
    static constexpr int MAX_FRAMES = 36000;
    // More missing-texture pixels than this in a dump fails it (the texture is
    // drawn in large squares, so a real one is far above this).
    static constexpr int MISSING_TEXTURE_LIMIT = 16;
    // settle: frames in a row in the overworld with nothing about to happen
    // (events are handled at the start of the next overworld frame, a zone
    // entered on the one after).
    static constexpr int SETTLE_QUIET = 4;

    // `outDir` receives dumps; it must exist.
    Playtest(PlayScript script, std::string outDir);

    // Call once per frame, after the game has updated and drawn and before the
    // frame is shown. Runs the script up to the next frame's keys.
    void EndFrame(PlaytestHost& host);

    // A message the game logged at error level or above (main sends them here).
    // While the script drives the game it is a failure: one line in the report
    // for each text, with how often it came. The runner's own messages ("[play]
    // ...") are failures already; after `play` nothing counts.
    void Logged(const std::string& text);

    bool Finished() const { return m_Finished; }
    // The script ended with `play`: the game goes on with the real keyboard
    // and clock (main stops calling EndFrame and takes the source away).
    bool HandedOver() const { return m_HandedOver; }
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
    bool m_HandedOver = false;
    int m_Failures = 0;
    std::vector<std::string> m_Report;
    // Logged: each text's line in m_Report and how often it came.
    struct LoggedError {
        size_t line;
        int times;
    };
    std::map<std::string, LoggedError> m_Logged;

    // ANSWER, SETTLE: a key held for one frame is let go in the next.
    void Press(Util::Keycode key);
    bool m_Pressed = false;
    bool m_Chose = false;   // ANSWER: the choice was picked
    int m_Quiet = 0;        // SETTLE: quiet overworld frames in a row

    // WALK
    int m_Moved = 0;
    int m_LastX = 0, m_LastY = 0;
    std::string m_LastMap;

    std::set<Util::Keycode> m_Held, m_Previous, m_Next;
};
