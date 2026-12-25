#pragma once
// The keyboard as the game's fixed steps see it in real play (pure: it reads
// another InputSource). A frame runs zero, one or a few App::Steps
// (FramePacer); a key that went down is "down" in exactly one step: the first
// that runs after the press, even if the frame it went down in ran none. So one
// press never opens and closes a menu in two catch-up steps, and is never lost
// on a fast screen (120 or 144 Hz) whose frames often run no step at all.
//   main, each frame:  BeginFrame(); for each step { app.Step(); EndStep(); }
// Held keys are held in every step; a key pressed and let go before its step
// ran is held in that step too. DeltaMs is the fixed step. An exit is kept
// once seen. Scripted runs don't use it: Playtest is their source.
#include "FramePacer.hpp"
#include "GameInput.hpp"

#include <bitset>

class StepInput : public InputSource {
public:
    // Every key code there is (SDL scancodes, then the mouse buttons).
    static constexpr int KEY_COUNT = 516;

    explicit StepInput(const InputSource& inner, float stepMs = static_cast<float>(FramePacer::STEP_MS))
        : m_Inner(inner), m_StepMs(stepMs) {}

    // After the frame's events were read: remembers the keys that went down.
    void BeginFrame();
    // After a step: the presses it saw are used.
    void EndStep() { m_Pending.reset(); }

    bool IsKeyPressed(Util::Keycode key) const override;
    bool IsKeyDown(Util::Keycode key) const override;
    float DeltaMs() const override { return m_StepMs; }
    bool IfExit() const override { return m_Exit; }
    bool IsScript() const override { return false; }   // the player's own keyboard

private:
    static bool InRange(Util::Keycode key) {
        const int k = static_cast<int>(key);
        return k >= 0 && k < KEY_COUNT;
    }
    const InputSource& m_Inner;
    float m_StepMs;
    std::bitset<KEY_COUNT> m_Pending;   // went down, no step has run since
    bool m_Exit = false;
};
