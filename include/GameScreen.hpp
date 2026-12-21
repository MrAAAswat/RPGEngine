#pragma once
// A full screen of the game's own (a notebook, a map, an ending), opened from
// the start menu or by the effect open_screen. The engine keeps them by name.
#include <nlohmann/json.hpp>

class GameScreen {
public:
    virtual ~GameScreen() = default;
    virtual void Open() = 0;
    virtual void Close() = 0;   // hides everything
    // Reads the keys, once per frame while it is open. True = it is done and gets closed.
    virtual bool Update() = 0;
    // Asked when it is done: is the game over? Then the title screen comes back.
    virtual bool EndsGame() const { return false; }
    // What a play script can check ("screen.<field>").
    virtual nlohmann::json State() const { return nlohmann::json::object(); }
};
