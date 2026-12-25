#pragma once
// How many fixed steps of the game a real frame runs (pure). The game always
// moves on in steps of 1/60 s, whatever the screen's refresh rate: real time
// is added up, and each whole step in it is one App::Step. A frame that comes
// early runs none (the last picture is drawn again), a late one catches up,
// but never by more than MAX_STEPS: time past that is dropped, so a long load
// doesn't make the game race afterwards. Scripted runs don't use it: they run
// exactly one step per frame.
class FramePacer {
public:
    static constexpr double STEP_MS = 1000.0 / 60.0;
    static constexpr int MAX_STEPS = 5;
    // A frame within this of a whole number of steps counts as exactly that
    // many: vsync frames come a little early or late, and that jitter
    // shouldn't turn one step a frame into 0, 2, 1, 0, 2...
    static constexpr double SNAP_MS = 0.5;

    explicit FramePacer(double stepMs = STEP_MS, int maxSteps = MAX_STEPS) : m_StepMs(stepMs), m_MaxSteps(maxSteps) {}

    // The steps to run for a frame that took `elapsedMs` of real time.
    int StepsFor(double elapsedMs);
    double StepMs() const { return m_StepMs; }
    double Leftover() const { return m_Leftover; }   // time added up but not yet a step
    // Forgets the time added up (after a load, or when the pacer takes over).
    void Reset() { m_Leftover = 0.0; }

private:
    double m_StepMs;
    int m_MaxSteps;
    double m_Leftover = 0.0;
};
