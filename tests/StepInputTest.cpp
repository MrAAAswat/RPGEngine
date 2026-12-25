// The keyboard as the fixed steps of real play see it.
#include "StepInput.hpp"

#include <gtest/gtest.h>
#include <set>

namespace {
using Util::Keycode;

// Keys as PTSD reports them for one frame.
struct FakeKeys : InputSource {
    std::set<Keycode> held, down;
    bool exit = false;
    bool IsKeyPressed(Keycode key) const override { return held.count(key) > 0; }
    bool IsKeyDown(Keycode key) const override { return down.count(key) > 0; }
    float DeltaMs() const override { return 99.0f; }
    bool IfExit() const override { return exit; }
    // A new frame: what went down is now only held.
    void NextFrame() { down.clear(); }
    void Press(Keycode key) {
        held.insert(key);
        down.insert(key);
    }
};
}  // namespace

TEST(StepInputTest, KeyDownOnlyInFirstStep) {
    FakeKeys keys;
    StepInput input(keys);
    keys.Press(Keycode::Z);
    input.BeginFrame();
    EXPECT_TRUE(input.IsKeyDown(Keycode::Z));   // step 1 of a catch-up frame
    input.EndStep();
    EXPECT_FALSE(input.IsKeyDown(Keycode::Z));   // step 2: the press was used
    input.EndStep();
    EXPECT_FALSE(input.IsKeyDown(Keycode::X));
}

TEST(StepInputTest, HeldInEveryStep) {
    FakeKeys keys;
    StepInput input(keys);
    keys.Press(Keycode::RIGHT);
    input.BeginFrame();
    for (int step = 0; step < 3; ++step) {
        EXPECT_TRUE(input.IsKeyPressed(Keycode::RIGHT)) << step;
        input.EndStep();
    }
    keys.NextFrame();
    input.BeginFrame();
    EXPECT_TRUE(input.IsKeyPressed(Keycode::RIGHT));
    EXPECT_FALSE(input.IsKeyDown(Keycode::RIGHT));
}

TEST(StepInputTest, KeyDownCarriedOverZeroStepFrame) {
    FakeKeys keys;
    StepInput input(keys);
    keys.Press(Keycode::Z);
    input.BeginFrame();   // a fast screen: this frame runs no step
    keys.NextFrame();     // next frame Z is only held, as PTSD sees it
    input.BeginFrame();
    EXPECT_TRUE(input.IsKeyDown(Keycode::Z));   // the first step to run still gets the press
    input.EndStep();
    EXPECT_FALSE(input.IsKeyDown(Keycode::Z));

    // A tap let go before any step ran is held for the step that uses it.
    keys.Press(Keycode::X);
    input.BeginFrame();
    keys.held.clear();
    keys.NextFrame();
    input.BeginFrame();
    EXPECT_TRUE(input.IsKeyDown(Keycode::X));
    EXPECT_TRUE(input.IsKeyPressed(Keycode::X));
    input.EndStep();
    EXPECT_FALSE(input.IsKeyPressed(Keycode::X));
}

TEST(StepInputTest, DeltaIsFixedStep) {
    FakeKeys keys;   // its 99 ms aren't used
    StepInput input(keys);
    EXPECT_FLOAT_EQ(input.DeltaMs(), static_cast<float>(1000.0 / 60.0));
    EXPECT_FALSE(input.IsScript());   // random seeds and volume stay the player's
}

TEST(StepInputTest, ExitIsSticky) {
    FakeKeys keys;
    StepInput input(keys);
    input.BeginFrame();
    EXPECT_FALSE(input.IfExit());
    keys.exit = true;   // the window closed in a frame that ran no step
    input.BeginFrame();
    keys.exit = false;   // a later event; PTSD forgets the close
    input.BeginFrame();
    EXPECT_TRUE(input.IfExit());
}
