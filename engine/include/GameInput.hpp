#pragma once
// Keyboard and frame time for game code. Use these instead of Util::Input and
// Util::Time: normally they pass straight through to PTSD, but a play-test
// script (Playtest) can take over both, so a run is the same every time.
#include "Util/Keycode.hpp"

// Where keys and frame time come from: a script (Playtest), or in real play
// the fixed steps' view of the keyboard (StepInput).
class InputSource {
public:
    virtual ~InputSource() = default;
    virtual bool IsKeyPressed(Util::Keycode key) const = 0;   // held down
    virtual bool IsKeyDown(Util::Keycode key) const = 0;      // went down this frame (or step)
    virtual float DeltaMs() const = 0;                        // length of this frame (or step)
    // An exit this source keeps (the real window's close is always seen too).
    virtual bool IfExit() const { return false; }
    // Whether a script drives the game (seeded randomness, no sound).
    virtual bool IsScript() const { return true; }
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
// A script drives the game: a source is set and it is a script.
bool IsScripted();
// PTSD's keyboard, window and clock as a source, for sources that wrap it.
const InputSource& Direct();

// While true the real keyboard's keys are ignored: a widget of the developer
// overlay (DevOverlay) has them. A script's keys are never taken.
void SetKeysTaken(bool taken);

}  // namespace GameInput
