#pragma once
#include <utility>

// A key that acts only while the player stands (the menu, the quick save): pressed in the middle
// of a step, it is kept and acts when the step is done.
class KeptKey {
public:
    // Asked every step of the overworld: whether it acts now.
    bool Acts(bool pressed, bool standing) {
        m_Kept = m_Kept || pressed;
        return standing && std::exchange(m_Kept, false);
    }
    void Forget() { m_Kept = false; }   // something opened, or another map loaded

private:
    bool m_Kept = false;
};
