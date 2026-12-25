#include "FramePacer.hpp"

#include <cmath>

int FramePacer::StepsFor(double elapsedMs) {
    if (!(elapsedMs > 0.0)) elapsedMs = 0.0;   // a clock that went back, or NaN
    // Vsync jitter: a frame of 16.4 or 16.9 ms is one step, not 0.98 or 1.01.
    const double whole = std::round(elapsedMs / m_StepMs);
    if (whole >= 1.0 && std::abs(elapsedMs - whole * m_StepMs) <= SNAP_MS) elapsedMs = whole * m_StepMs;

    m_Leftover += elapsedMs;
    // (A hair's breadth over: 3 steps' time added up in floats is 3 steps.)
    int steps = static_cast<int>(std::floor(m_Leftover / m_StepMs + 1e-9));
    if (steps > m_MaxSteps) {   // too far behind: catch up this much, drop the rest
        steps = m_MaxSteps;
        m_Leftover = 0.0;
    } else {
        m_Leftover -= steps * m_StepMs;
    }
    if (m_Leftover < 0.0) m_Leftover = 0.0;   // rounding
    return steps;
}
