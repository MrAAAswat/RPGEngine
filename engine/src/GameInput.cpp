#include "GameInput.hpp"

#include "Util/Input.hpp"
#include "Util/Time.hpp"

namespace {
const InputSource* s_Source = nullptr;

class DirectInput : public InputSource {
public:
    bool IsKeyPressed(Util::Keycode key) const override { return Util::Input::IsKeyPressed(key); }
    bool IsKeyDown(Util::Keycode key) const override { return Util::Input::IsKeyDown(key); }
    float DeltaMs() const override { return Util::Time::GetDeltaTimeMs(); }
    bool IfExit() const override { return Util::Input::IfExit(); }
    bool IsScript() const override { return false; }
};
}  // namespace

namespace GameInput {

bool IsKeyPressed(Util::Keycode key) {
    return s_Source ? s_Source->IsKeyPressed(key) : Util::Input::IsKeyPressed(key);
}

bool IsKeyDown(Util::Keycode key) {
    return s_Source ? s_Source->IsKeyDown(key) : Util::Input::IsKeyDown(key);
}

bool IfExit() { return Util::Input::IfExit() || (s_Source && s_Source->IfExit()); }

float DeltaMs() { return s_Source ? s_Source->DeltaMs() : Util::Time::GetDeltaTimeMs(); }

void SetSource(const InputSource* source) { s_Source = source; }

bool IsScripted() { return s_Source != nullptr && s_Source->IsScript(); }

const InputSource& Direct() {
    static const DirectInput direct;
    return direct;
}

}  // namespace GameInput
