#include "Playtest.hpp"

#include "Util/Logger.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>

using json = nlohmann::json;
namespace fs = std::filesystem;
using Kind = PlayCommand::Kind;

namespace {

// Whether a page of an ending is up (the snapshot's screen.over: whether it ends the game).
bool OnPage(const json& state) { return state.value("state", "") == "SCREEN" && LookupStatePath(state, "screen.over").is_boolean(); }

// Which ending the game is over with, its page still up; "" if it isn't over.
std::string GameOver(const json& state) {
    if (!OnPage(state) || LookupStatePath(state, "screen.over") != true) return "";
    return "the game is over (" + LookupStatePath(state, "screen.title").dump() + ")";
}

}  // namespace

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

void Playtest::Logged(const std::string& text) {
    if (m_HandedOver || text.rfind("[play] ", 0) == 0) return;
    std::string line = text;
    std::replace(line.begin(), line.end(), '\n', ' ');   // a report line stays one line
    std::replace(line.begin(), line.end(), '\r', ' ');
    const std::string message = "the game logged an error: " + line;
    const auto [it, first] = m_Logged.try_emplace(line, LoggedError{m_Report.size(), 1});
    if (first) {
        ++m_Failures;
        m_Report.push_back(message);
    } else {
        m_Report[it->second.line] = message + " (" + std::to_string(++it->second.times) + " times)";
    }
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
            if (tick == 0) m_Pressed = false;
            if (m_Pressed) {   // a frame without keys after each press
                m_Pressed = false;
                return false;
            }
            const json state = host.Snapshot(), actual = LookupStatePath(state, cmd.path);
            if (actual == cmd.value) {
                Note(cmd, "OK after " + std::to_string(tick) + " frames");
                return true;
            }
            const std::string over = GameOver(state);
            if (tick >= cmd.count) {
                Abort(cmd, "still " + actual.dump() + " after " + std::to_string(cmd.count) + " frames" + (over.empty() ? "" : ": " + over));
                return true;
            }
            if (OnPage(state) && over.empty()) Press(Util::Keycode::Z);   // the game goes on after it
            return false;
        }

        case Kind::DO:
        case Kind::TALK:
        case Kind::INTERACT:
            // Changes the game, then gives it one frame so a dump after it
            // shows the change in both the JSON and the picture.
            if (tick == 0) {
                RunInstant(cmd, host);
                return false;
            }
            return true;

        case Kind::ANSWER: {
            if (tick == 0) {
                m_Pressed = false;
                m_Chose = false;
            }
            if (m_Pressed) {   // a frame without keys after each press
                m_Pressed = false;
                return false;
            }
            if (m_Chose) {   // done once a frame without keys has passed, so a press after it is a new one
                Note(cmd, "OK after " + std::to_string(tick) + " frames");
                return true;
            }
            const json state = host.Snapshot();
            if (tick >= cmd.count) {
                Abort(cmd, "no choice \"" + cmd.name + "\" after " + std::to_string(cmd.count) + " frames (" +
                               state.value("state", "?") + ")");
                return true;
            }
            if (const std::string over = GameOver(state); !over.empty()) {
                Abort(cmd, "no choice \"" + cmd.name + "\": " + over);
                return true;
            }
            if (OnPage(state)) Press(Util::Keycode::Z);
            if (state.value("state", "") != "DIALOGUE") return false;   // one may be about to open
            const json choices = state.value("choices", json::array());
            if (choices.empty()) {
                Press(Util::Keycode::Z);   // a line: on to the next
                return false;
            }
            const auto at = [&](const json& text) {
                const auto it = std::find(choices.begin(), choices.end(), text);
                return it == choices.end() ? -1 : static_cast<int>(it - choices.begin());
            };
            const int want = at(json(cmd.name)), cursor = at(state.value("choice", json()));
            if (want < 0) {
                Abort(cmd, "the choices are " + choices.dump());
                return true;
            }
            if (cursor == want) {
                Press(Util::Keycode::Z);
                m_Chose = true;
            } else {
                Press(cursor < want ? Util::Keycode::DOWN : Util::Keycode::UP);
            }
            return false;
        }

        case Kind::SETTLE: {
            if (tick == 0) {
                m_Pressed = false;
                m_Quiet = 0;
            }
            if (m_Pressed) {
                m_Pressed = false;
                return false;
            }
            const json state = host.Snapshot();
            const std::string now = state.value("state", "");
            if (now == "OVERWORLD" && !state.value("approaching", false)) {
                if (++m_Quiet >= SETTLE_QUIET) {
                    Note(cmd, "OK after " + std::to_string(tick) + " frames");
                    return true;
                }
                return false;
            }
            m_Quiet = 0;
            if (tick >= cmd.count) {
                Abort(cmd, "still " + now + " after " + std::to_string(cmd.count) + " frames");
                return true;
            }
            if (now == "DIALOGUE") {
                const json choices = state.value("choices", json::array());
                if (!choices.empty()) Note(cmd, "picked " + state.value("choice", json()).dump() + " of " + choices.dump());
                Press(Util::Keycode::Z);
            } else if (OnPage(state)) {
                // One that ends the game is as far as a script gets without leaving it.
                if (const std::string over = GameOver(state); !over.empty()) {
                    Note(cmd, "OK after " + std::to_string(tick) + " frames: " + over);
                    return true;
                }
                Press(Util::Keycode::Z);
            } else if (now != "OVERWORLD") {
                Abort(cmd, "the game is in " + now + ": settle only closes dialogues");
                return true;
            }
            return false;
        }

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
        case Kind::TALK:
            if (const auto error = host.Talk(cmd.value.get<int>()); !error.empty()) Abort(cmd, error);
            else Note(cmd, "OK");
            break;
        case Kind::INTERACT:
            if (const auto error = host.Interact(cmd.value[0].get<int>(), cmd.value[1].get<int>()); !error.empty())
                Abort(cmd, error);
            else
                Note(cmd, "OK");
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

void Playtest::Press(Util::Keycode key) {
    m_Next = {key};
    m_Pressed = true;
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
