#pragma once
// Play scripts: keyboard input and checks for a scripted run of the game
// (RPGEngine --script file.play). One command per line; '#' starts a comment.
//
//   wait N                  N frames without keys
//   press KEY [KEY...]      hold the keys for one frame, then release for one
//   hold KEY [KEY...] N     hold the keys for N frames, then release for one
//   walk DIR N              hold DIR (Up/Down/Left/Right) until the player has
//                           moved N tiles, then wait until the step ends
//   wait_until PATH VALUE [max N]   wait (at most N frames, default 600)
//                           until the state dump has VALUE at PATH
//   expect PATH VALUE       check the state dump; a failure is counted, the
//                           script goes on
//   dump NAME               write NAME.json (state) and NAME.png (the frame)
//   flag NAME               set a flag
//   give ITEM [N]           give an item (N times, default 1)
//   warp MAP X Y            warp the player
//   action NAME [DATA...]   run a registered NPC action with `data`
//   quit                    end the run (also at the end of the file)
//
// PATH is a dotted path in the state dump (state, map, x, y, facing, moving,
// dialogue, money, flags.NAME, items.NAME); a missing value is null. VALUE is
// JSON if it parses as JSON (true, 3, "two words", null), else a string.
// Frames are 1/60 s; a scripted run uses that fixed frame time.
#include "Util/Keycode.hpp"
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

struct PlayCommand {
    enum class Kind { WAIT, PRESS, HOLD, WALK, WAIT_UNTIL, EXPECT, DUMP, FLAG, GIVE, WARP, ACTION, QUIT };

    Kind kind = Kind::WAIT;
    int line = 0;                      // 1-based line in the script
    std::string text;                  // the line as written, for messages
    int count = 0;                     // frames (WAIT, HOLD, WAIT_UNTIL), tiles (WALK), quantity (GIVE)
    std::vector<Util::Keycode> keys;   // PRESS, HOLD, WALK (one key)
    std::string path;                  // EXPECT, WAIT_UNTIL
    nlohmann::json value;              // EXPECT, WAIT_UNTIL
    std::string name;                  // DUMP, FLAG, GIVE (item), ACTION
    std::string data;                  // ACTION data; WARP "MAP X Y"
};

struct PlayScript {
    std::string file;
    std::vector<PlayCommand> commands;
    std::vector<std::string> errors;   // "file:line: message"; a script with errors isn't run
};

PlayScript ParsePlayScript(const std::string& text, const std::string& file);
// Reads and parses a script file; a missing file is an error in the result.
PlayScript LoadPlayScript(const std::string& path);

// "Z", "up", "Escape", "LShift", ... (case-insensitive).
std::optional<Util::Keycode> KeyFromName(const std::string& name);

// The value at a dotted path ("flags.met_ta1") in a state dump; null if missing.
nlohmann::json LookupStatePath(const nlohmann::json& state, const std::string& path);
