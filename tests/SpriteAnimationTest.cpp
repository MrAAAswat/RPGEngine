// The clock walk cycles and the water run on (phase 33): the game's frame time, the
// remainder kept, straight back to the first frame. No pictures, no GL.
#include "SpriteAnimation.hpp"

#include <gtest/gtest.h>

TEST(AnimationClock, AdvancesByInterval) {
    AnimationClock clock(4, 150);
    clock.Play();
    clock.Advance(149);
    EXPECT_EQ(clock.Index(), 0u);
    clock.Advance(1);
    EXPECT_EQ(clock.Index(), 1u);
    clock.Advance(300);   // two frames at once
    EXPECT_EQ(clock.Index(), 3u);
}

TEST(AnimationClock, KeepsRemainder) {
    // Frames of 100 ms in steps of 60: the frame changes at 120, 300 (not 360), 420... as a
    // clock that drops the time left over would not.
    AnimationClock clock(10, 100);
    clock.Play();
    std::vector<std::size_t> seen;
    for (int i = 0; i < 10; ++i) {
        clock.Advance(60);
        seen.push_back(clock.Index());
    }
    EXPECT_EQ(seen, (std::vector<std::size_t>{0, 1, 1, 2, 3, 3, 4, 4, 5, 6}));
}

TEST(AnimationClock, LoopsWithoutLastFrameFlicker) {
    AnimationClock clock(3, 100);
    clock.Play();
    clock.Advance(200);
    EXPECT_EQ(clock.Index(), 2u);
    clock.Advance(100);   // past the last: the first again, not the last held
    EXPECT_EQ(clock.Index(), 0u);
    clock.Advance(100);
    EXPECT_EQ(clock.Index(), 1u);
}

TEST(AnimationClock, PausedDoesNotAdvance) {
    AnimationClock clock(4, 100);
    clock.Advance(1000);   // not playing yet
    EXPECT_EQ(clock.Index(), 0u);
    clock.Play();
    clock.Advance(150);
    EXPECT_EQ(clock.Index(), 1u);
    clock.Pause();
    clock.Advance(1000);
    EXPECT_EQ(clock.Index(), 1u);
    clock.SetIndex(0);   // a character standing still shows its first frame
    clock.Play();
    clock.Advance(50);   // the 50 left over from before the pause count
    EXPECT_EQ(clock.Index(), 1u);
}

TEST(AnimationClock, SingleFrameNeverChanges) {
    AnimationClock clock(1, 100);
    clock.Play();
    for (int i = 0; i < 100; ++i) clock.Advance(37);
    EXPECT_EQ(clock.Index(), 0u);
    AnimationClock none(0, 100);   // no frames is treated as one
    none.Play();
    none.Advance(500);
    EXPECT_EQ(none.Index(), 0u);
}

TEST(AnimationClock, RestartAndSetIndex) {
    AnimationClock clock(4, 100);
    clock.Play();
    clock.Advance(250);
    EXPECT_EQ(clock.Index(), 2u);
    clock.Restart();   // a new map's water: the first frame, nothing left over
    EXPECT_EQ(clock.Index(), 0u);
    clock.Advance(99);
    EXPECT_EQ(clock.Index(), 0u);
    clock.SetIndex(9);   // past the end: the last
    EXPECT_EQ(clock.Index(), 3u);
}

TEST(AnimationClock, SixtyFramesASecondIsTheSameEveryRun) {
    // A scripted run's frames are 1000/60 ms: the walk cycle (150 ms) changes frame on the
    // same frames every time.
    AnimationClock clock(4, 150);
    clock.Play();
    std::vector<int> changes;
    std::size_t last = 0;
    for (int frame = 1; frame <= 40; ++frame) {
        clock.Advance(1000.0f / 60.0f);
        if (clock.Index() != last) changes.push_back(frame);
        last = clock.Index();
    }
    EXPECT_EQ(changes, (std::vector<int>{10, 19, 28, 37}));
}
