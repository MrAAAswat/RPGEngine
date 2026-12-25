// How many fixed 1/60 s steps each real frame runs.
#include "FramePacer.hpp"

#include <gtest/gtest.h>

TEST(FramePacerTest, AccumulatesFraction) {
    FramePacer pacer;
    // A 144 Hz screen: frames of 6.94 ms make a step every 2.4 frames.
    int steps = 0;
    for (int i = 0; i < 144; ++i) steps += pacer.StepsFor(1000.0 / 144.0);
    // One second of frames is one second of steps (the last may still be adding up).
    EXPECT_NEAR(steps + pacer.Leftover() / FramePacer::STEP_MS, 60.0, 1e-6);
    EXPECT_GE(steps, 59);
    FramePacer slow;
    EXPECT_EQ(slow.StepsFor(25.0), 1);   // 1.5 steps: one now, the half kept
    EXPECT_EQ(slow.StepsFor(10.0), 1);   // the half and 10 ms make a whole one
}

TEST(FramePacerTest, ClampsCatchUp) {
    FramePacer pacer;
    EXPECT_EQ(pacer.StepsFor(1000.0), FramePacer::MAX_STEPS);   // a long load doesn't make the game race
    EXPECT_EQ(pacer.Leftover(), 0.0);                            // the rest is dropped
    EXPECT_EQ(pacer.StepsFor(0.0), 0);
    EXPECT_EQ(pacer.StepsFor(FramePacer::STEP_MS * 3), 3);
}

TEST(FramePacerTest, ZeroStepsWhenEarly) {
    FramePacer pacer;
    EXPECT_EQ(pacer.StepsFor(4.0), 0);
    EXPECT_EQ(pacer.StepsFor(4.0), 0);
    EXPECT_EQ(pacer.StepsFor(-3.0), 0);   // a clock that went back adds nothing
    EXPECT_NEAR(pacer.Leftover(), 8.0, 1e-9);
    pacer.Reset();
    EXPECT_EQ(pacer.Leftover(), 0.0);
}

TEST(FramePacerTest, SnapsVsyncJitter) {
    FramePacer pacer;
    // 60 Hz with vsync: frames a little early or late are still one step each.
    const double frames[] = {16.4, 16.9, 16.5, 16.8, 16.3, 17.0, 16.6};
    for (double ms : frames) EXPECT_EQ(pacer.StepsFor(ms), 1) << ms;
    EXPECT_EQ(pacer.StepsFor(33.1), 2);   // a missed vsync: two
}
