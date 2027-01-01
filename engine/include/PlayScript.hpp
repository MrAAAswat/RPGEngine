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
//   do EFFECTS              run effects (JSON, as in npcs.json "then"), e.g.
//                           do {"add_clue": "torn_letter"}
//   flag NAME               same as do {"set_flag": NAME}
//   give ITEM [N]           same as do {"give_item": {"item": ITEM, "count": N}}
//   warp MAP X Y            same as do {"warp": "MAP X Y"}
//   check_map MAP|all       load the map (or each one) and compare everything on it
//                           with the map preview; each map with differences fails
//   talk NPC                talk to the NPC with this id on the map, as walking up
//                           to them and pressing Z does (wherever the player stands)
//   interact X Y            what pressing Z facing cell X,Y does: talk to who stands
//                           there, pick up what lies there, or examine the prop
//                           (talk and interact stop the run while somebody walks up
//                           to the player, when Z does nothing: settle first)
//   answer TEXT             in the dialogue (pressing Z through its lines, waiting
//                           while one is about to open): move to the choice TEXT
//                           and pick it; TEXT may be a JSON string ("Yes.")
//   settle [max N]          press Z until no dialogue is open and nothing is about
//                           to happen (no NPC walking up), at most N frames (600);
//                           a choice is answered with the one under the cursor. Pages
//                           of endings are turned too, as by `answer` and `wait_until`;
//                           one that ends the game stays up and settle is done (screen.over)
//   quit                    end the run (also at the end of the file)
//   play                    end the script and give the game to the player: the
//                           keyboard and the clock are real again and the window
//                           stays open (the last command; "Play from here" ends so)
//
// PATH is a dotted path in the state dump (state, map, x, y, facing, moving,
// offset ([x, y] in pixels: how far the map is drawn from its place for the player's cell),
// approaching (somebody walks up to the player), music (the file's name; null: none),
// dialogue, choices, choice (the one under the cursor), screen.name and what that screen adds, money, flags.NAME, items.NAME,
// settings.volume, settings.fullscreen, settings.vsync, settings.scale, settings.width, settings.height); a missing value is null. VALUE is
// JSON if it parses as JSON (true, 3, "two words", null), else a string.
// Frames are 1/60 s; a scripted run uses that fixed frame time.
#include "Util/Keycode.hpp"
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

struct PlayCommand {
    enum class Kind { WAIT, PRESS, HOLD, WALK, WAIT_UNTIL, EXPECT, DUMP, DO, CHECK_MAP, QUIT, PLAY, TALK, INTERACT, ANSWER, SETTLE };

    Kind kind = Kind::WAIT;
    int line = 0;                      // 1-based line in the script
    std::string text;                  // the line as written, for messages
    int count = 0;                     // frames (WAIT, HOLD, WAIT_UNTIL, ANSWER, SETTLE), tiles (WALK)
    std::vector<Util::Keycode> keys;   // PRESS, HOLD, WALK (one key)
    std::string path;                  // EXPECT, WAIT_UNTIL
    nlohmann::json value;              // EXPECT, WAIT_UNTIL; DO: the effects; TALK: the NPC's id; INTERACT: [x, y]
    std::string name;                  // DUMP, CHECK_MAP; ANSWER: the choice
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
