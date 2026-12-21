#include "GameInput.hpp"

#include "Util/Input.hpp"
#include "Util/Time.hpp"

namespace {
const InputSource* s_Source = nullptr;
}

namespace GameInput {

bool IsKeyPressed(Util::Keycode key) {
    return s_Source ? s_Source->IsKeyPressed(key) : Util::Input::IsKeyPressed(key);
}

bool IsKeyDown(Util::Keycode key) {
    return s_Source ? s_Source->IsKeyDown(key) : Util::Input::IsKeyDown(key);
}

bool IfExit() { return Util::Input::IfExit(); }

float DeltaMs() { return s_Source ? s_Source->DeltaMs() : Util::Time::GetDeltaTimeMs(); }

void SetSource(const InputSource* source) { s_Source = source; }

bool IsScripted() { return s_Source != nullptr; }

}  // namespace GameInput
