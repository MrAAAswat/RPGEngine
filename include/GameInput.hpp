#pragma once
// Keyboard and frame time for game code. Use these instead of Util::Input and
// Util::Time: normally they pass straight through to PTSD, but a play-test
// script (Playtest) can take over both, so a run is the same every time.
#include "Util/Keycode.hpp"

// Where keys and frame time come from while a script drives the game.
class InputSource {
public:
    virtual ~InputSource() = default;
    virtual bool IsKeyPressed(Util::Keycode key) const = 0;   // held down
    virtual bool IsKeyDown(Util::Keycode key) const = 0;      // went down this frame
    virtual float DeltaMs() const = 0;                        // length of this frame
};

namespace GameInput {

bool IsKeyPressed(Util::Keycode key);
bool IsKeyDown(Util::Keycode key);
// The window was closed. Always the real window, scripted or not.
bool IfExit();
float DeltaMs();
inline float DeltaSeconds() { return DeltaMs() / 1000.0f; }

// Takes keys and frame time from `source` (not owned); nullptr goes back to PTSD.
void SetSource(const InputSource* source);
bool IsScripted();

}  // namespace GameInput
