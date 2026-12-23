#include "Playtest.hpp"

#include "Util/Logger.hpp"
#include <filesystem>
#include <fstream>

using json = nlohmann::json;
namespace fs = std::filesystem;
using Kind = PlayCommand::Kind;

Playtest::Playtest(PlayScript script, std::string outDir)
    : m_Script(std::move(script)), m_OutDir(std::move(outDir)) {}

void Playtest::EndFrame(PlaytestHost& host) {
    ++m_Frame;
    m_Next.clear();

    while (!m_Finished) {
        if (m_Index >= m_Script.commands.size()) {
            m_Finished = true;
            break;
        }
        const PlayCommand& cmd = m_Script.commands[m_Index];
        if (!m_Started) {
            m_Started = true;
            m_Ticks = 0;
        }
        if (!Tick(cmd, host)) break;   // the command needs this frame
        ++m_Index;
        m_Started = false;
    }

    if (!m_Finished && m_Frame >= MAX_FRAMES) {
        const PlayCommand& cmd = m_Script.commands[m_Index];
        Abort(cmd, "the run took more than " + std::to_string(MAX_FRAMES) + " frames");
    }
    if (m_Finished) m_Next.clear();

    m_Previous = m_Held;
    m_Held = m_Next;
}

bool Playtest::Tick(const PlayCommand& cmd, PlaytestHost& host) {
    const std::set<Util::Keycode> keys(cmd.keys.begin(), cmd.keys.end());
    const int tick = m_Ticks++;

    switch (cmd.kind) {
        case Kind::WAIT:
            return tick >= cmd.count;

        case Kind::PRESS:   // held one frame, released one frame
            if (tick == 0) m_Next = keys;
            return tick >= 2;

        case Kind::HOLD:    // held N frames, released one frame
            if (tick < cmd.count) m_Next = keys;
            return tick >= cmd.count + 1;

        case Kind::WALK: {
            const json state = host.Snapshot();
            const int x = state.value("x", 0), y = state.value("y", 0);
            const std::string map = state.value("map", "");
            if (tick == 0) {
                m_Moved = 0;
            } else if (x != m_LastX || y != m_LastY || map != m_LastMap) {
                ++m_Moved;
            }
            m_LastX = x;
            m_LastY = y;
            m_LastMap = map;

            if (m_Moved < cmd.count) {
                // A step takes about 16 frames; allow for running into an NPC's walk-up.
                if (tick > 60 * cmd.count + 60) {
                    Abort(cmd, "moved " + std::to_string(m_Moved) + " of " + std::to_string(cmd.count) +
                                   " tiles (blocked?), at " + map + " " + std::to_string(x) + "," +
                                   std::to_string(y));
                    return true;
                }
                m_Next = keys;
                return false;
            }
            // Moved far enough: release and let the last step finish.
            if (state.value("moving", false)) {
                if (tick > 60 * cmd.count + 120) {
                    Abort(cmd, "the player didn't stop moving");
                    return true;
                }
                return false;
            }
            Note(cmd, "OK, at " + map + " " + std::to_string(x) + "," + std::to_string(y));
            return true;
        }

        case Kind::WAIT_UNTIL: {
            const json actual = LookupStatePath(host.Snapshot(), cmd.path);
            if (actual == cmd.value) {
                Note(cmd, "OK after " + std::to_string(tick) + " frames");
                return true;
            }
            if (tick >= cmd.count) {
                Abort(cmd, "still " + actual.dump() + " after " + std::to_string(cmd.count) + " frames");
                return true;
            }
            return false;
        }

        case Kind::DO:
            // Changes the game, then gives it one frame so a dump after it
            // shows the change in both the JSON and the picture.
            if (tick == 0) {
                RunInstant(cmd, host);
                return false;
            }
            return true;

        case Kind::EXPECT:
        case Kind::DUMP:
        case Kind::CHECK_MAP:
        case Kind::QUIT:
        case Kind::PLAY:
            RunInstant(cmd, host);
            return true;
    }
    return true;
}

void Playtest::RunInstant(const PlayCommand& cmd, PlaytestHost& host) {
    switch (cmd.kind) {
        case Kind::EXPECT: {
            const json actual = LookupStatePath(host.Snapshot(), cmd.path);
            if (actual == cmd.value)
                Note(cmd, "OK");
            else
                Fail(cmd, "FAILED: is " + actual.dump());
            break;
        }
        case Kind::DUMP: {
            const fs::path base = fs::u8path(m_OutDir) / fs::u8path(cmd.name);
            const std::string jsonPath = fs::path(base).concat(".json").u8string();
            const std::string pngPath = fs::path(base).concat(".png").u8string();
            std::ofstream f(fs::u8path(jsonPath));
            if (!f.is_open()) {
                Fail(cmd, "cannot write " + jsonPath);
                break;
            }
            json state = host.Snapshot();
            state["frame"] = m_Frame;
            f << state.dump(2) << '\n';
            int missing = 0;
            if (!host.SaveScreenshot(pngPath, missing))
                Fail(cmd, "cannot write " + pngPath);
            else if (missing > MISSING_TEXTURE_LIMIT)
                Fail(cmd, "FAILED: " + std::to_string(missing) +
                              " pixels of the missing-texture pattern on screen (an image didn't load; see " +
                              pngPath + ")");
            else
                Note(cmd, "wrote " + jsonPath + " and .png");
            break;
        }
        case Kind::CHECK_MAP: {
            const auto problems = host.CheckMap(cmd.name);
            for (const auto& problem : problems) Fail(cmd, "FAILED: " + problem);
            if (problems.empty()) Note(cmd, "OK");
            break;
        }
        case Kind::DO:
            if (const auto error = host.Do(cmd.value); !error.empty()) Abort(cmd, error);
            break;
        case Kind::QUIT:
            Note(cmd, "quit");
            m_Finished = true;
            break;
        case Kind::PLAY:
            Note(cmd, "the player has the game now");
            m_HandedOver = true;
            m_Finished = true;
            break;
        default:
            break;
    }
}

void Playtest::Note(const PlayCommand& cmd, const std::string& message) {
    const std::string line = m_Script.file + ":" + std::to_string(cmd.line) + ": " + cmd.text + ": " + message;
    m_Report.push_back(line);
    LOG_INFO("[play] {}", line);
}

void Playtest::Fail(const PlayCommand& cmd, const std::string& message) {
    ++m_Failures;
    const std::string line = m_Script.file + ":" + std::to_string(cmd.line) + ": " + cmd.text + ": " + message;
    m_Report.push_back(line);
    LOG_ERROR("[play] {}", line);
}

void Playtest::Abort(const PlayCommand& cmd, const std::string& message) {
    Fail(cmd, message + " (run stopped)");
    m_Finished = true;
}

int CountMissingTexturePixels(const unsigned char* rgba, size_t pixelCount) {
    int count = 0;
    for (size_t i = 0; i < pixelCount; ++i) {
        const unsigned char r = rgba[i * 4], g = rgba[i * 4 + 1], b = rgba[i * 4 + 2];
        if (r >= 190 && g <= 8 && b >= 160 && b <= 235) ++count;
    }
    return count;
}
