#include "StepInput.hpp"

void StepInput::BeginFrame() {
    for (int k = 0; k < KEY_COUNT; ++k)
        if (m_Inner.IsKeyDown(static_cast<Util::Keycode>(k))) m_Pending.set(static_cast<size_t>(k));
    if (m_Inner.IfExit()) m_Exit = true;
}

bool StepInput::IsKeyDown(Util::Keycode key) const {
    return InRange(key) && m_Pending.test(static_cast<size_t>(key));
}

bool StepInput::IsKeyPressed(Util::Keycode key) const {
    return m_Inner.IsKeyPressed(key) || IsKeyDown(key);
}
