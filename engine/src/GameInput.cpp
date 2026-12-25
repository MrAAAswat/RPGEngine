#include "GameInput.hpp"

#include "Util/Input.hpp"
#include "Util/Time.hpp"

namespace {
const InputSource* s_Source = nullptr;
bool s_KeysTaken = false;   // by the developer overlay, while one of its boxes has the keyboard

// The real keyboard (real play reads it through StepInput), minus the keys the overlay has.
class DirectInput : public InputSource {
public:
    bool IsKeyPressed(Util::Keycode key) const override { return !s_KeysTaken && Util::Input::IsKeyPressed(key); }
    bool IsKeyDown(Util::Keycode key) const override { return !s_KeysTaken && Util::Input::IsKeyDown(key); }
    float DeltaMs() const override { return Util::Time::GetDeltaTimeMs(); }
    bool IfExit() const override { return Util::Input::IfExit(); }
    bool IsScript() const override { return false; }
};
}  // namespace

namespace GameInput {

bool IsKeyPressed(Util::Keycode key) {
    if (s_Source) return s_Source->IsKeyPressed(key);
    return !s_KeysTaken && Util::Input::IsKeyPressed(key);
}

bool IsKeyDown(Util::Keycode key) {
    if (s_Source) return s_Source->IsKeyDown(key);
    return !s_KeysTaken && Util::Input::IsKeyDown(key);
}

bool IfExit() { return Util::Input::IfExit() || (s_Source && s_Source->IfExit()); }

float DeltaMs() { return s_Source ? s_Source->DeltaMs() : Util::Time::GetDeltaTimeMs(); }

void SetSource(const InputSource* source) { s_Source = source; }

bool IsScripted() { return s_Source != nullptr && s_Source->IsScript(); }

const InputSource& Direct() {
    static const DirectInput direct;
    return direct;
}

void SetKeysTaken(bool taken) { s_KeysTaken = taken; }

}  // namespace GameInput
